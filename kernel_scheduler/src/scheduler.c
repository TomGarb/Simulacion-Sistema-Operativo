#include "scheduler.h"
#include "io_scheduler.h"
#include "mutex_table.h"
#include "scheduler_log.h"

#include "globals.h"

#include <pthread.h>
#include <stdlib.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

typedef struct
{
    t_scheduler_state *scheduler;
    uint32_t pid;
    uint32_t dispatch_generation;
    int cpu_fd;
    uint32_t quantum_ms;
    t_scheduler_interrupt_sender enviar_interrupcion;
    void *ctx;
} t_rr_timer_args;

typedef struct
{
    t_scheduler_state *scheduler;
    uint32_t pid;
    uint32_t bloqueo_generation;
    uint32_t timeout_ms;
    struct timespec armado_monotonico;
} t_suspension_timer_args;

typedef struct
{
    uint32_t pid;
    uint32_t dispatch_generation;
} t_compactacion_pendiente;

typedef struct
{
    uint32_t pid;
    uint32_t segmento;
    uint32_t tamanio;
} t_memoria_pendiente;

static bool memoria_ok_sinop(t_scheduler_mem_op op, uint32_t pid, const char *path, void *ctx)
{
    (void) op;
    (void) pid;
    (void) path;
    (void) ctx;
    return true;
}

static bool prioridad_mas_alta(int candidata, int actual)
{
    return candidata < actual;
}

static uint64_t ahora_ms(void)
{
    struct timeval tv = {0};
    gettimeofday(&tv, NULL);
    return ((uint64_t) tv.tv_sec * 1000u) + ((uint64_t) tv.tv_usec / 1000u);
}

static void destruir_compactacion_pendiente(void *elemento)
{
    free(elemento);
}

static void destruir_memoria_pendiente(void *elemento)
{
    free(elemento);
}

static t_pcb *buscar_pcb_sin_lock(t_scheduler_state *scheduler, uint32_t pid)
{
    for (int i = 0; i < list_size(scheduler->pcbs); i++)
    {
        t_pcb *pcb = list_get(scheduler->pcbs, i);
        if (pcb != NULL && pcb->pid == pid)
        {
            return pcb;
        }
    }

    return NULL;
}

static void emitir_log_sin_lock(t_scheduler_state *scheduler, const char *mensaje)
{
    if (scheduler != NULL && scheduler->log_sink != NULL && mensaje != NULL)
    {
        scheduler->log_sink(mensaje, scheduler->log_ctx);
    }
}

static void emitir_log_cambio_estado_sin_lock(t_scheduler_state *scheduler,
                                              const t_pcb *pcb,
                                              t_estado_proceso anterior,
                                              t_estado_proceso actual)
{
    if (scheduler == NULL || scheduler->log_sink == NULL || pcb == NULL || anterior == actual)
    {
        return;
    }

    char *log = pcb_formatear_log_cambio_estado(pcb, anterior, actual);
    emitir_log_sin_lock(scheduler, log);
    free(log);
}

static bool transicionar_con_log_sin_lock(t_scheduler_state *scheduler, t_pcb *pcb, t_estado_proceso nuevo_estado)
{
    if (pcb == NULL)
    {
        return false;
    }
    t_estado_proceso anterior = pcb->estado;
    bool ok = pcb_transicionar(pcb, nuevo_estado);
    if (ok)
    {
        emitir_log_cambio_estado_sin_lock(scheduler, pcb, anterior, nuevo_estado);
    }
    return ok;
}

static bool quitar_de_cola_si_esta(t_cola_pcb *cola, uint32_t pid)
{
    return cola_pcb_quitar(cola, pid) != NULL;
}

static void quitar_de_todas_las_colas_activas_sin_lock(t_scheduler_state *scheduler, uint32_t pid)
{
    quitar_de_cola_si_esta(scheduler->cola_new, pid);
    quitar_de_cola_si_esta(scheduler->cola_ready, pid);
    quitar_de_cola_si_esta(scheduler->cola_block, pid);
    quitar_de_cola_si_esta(scheduler->cola_susp_block, pid);
    quitar_de_cola_si_esta(scheduler->cola_susp_ready, pid);
}

static bool memoria_pendiente_contiene_sin_lock(t_scheduler_state *scheduler, uint32_t pid)
{
    if (scheduler == NULL || scheduler->memoria_pendientes == NULL)
    {
        return false;
    }

    for (int i = 0; i < list_size(scheduler->memoria_pendientes); i++)
    {
        t_memoria_pendiente *pendiente = list_get(scheduler->memoria_pendientes, i);
        if (pendiente != NULL && pendiente->pid == pid)
        {
            return true;
        }
    }
    return false;
}

static size_t quitar_memoria_pendiente_sin_lock(t_scheduler_state *scheduler, uint32_t pid)
{
    if (scheduler == NULL || scheduler->memoria_pendientes == NULL)
    {
        return 0u;
    }

    size_t removidos = 0u;
    for (int i = 0; i < list_size(scheduler->memoria_pendientes);)
    {
        t_memoria_pendiente *pendiente = list_get(scheduler->memoria_pendientes, i);
        if (pendiente != NULL && pendiente->pid == pid)
        {
            destruir_memoria_pendiente(list_remove(scheduler->memoria_pendientes, i));
            removidos++;
        }
        else
        {
            i++;
        }
    }
    return removidos;
}

static bool reencolar_memoria_pendiente_sin_lock(t_scheduler_state *scheduler, t_memoria_pendiente *pendiente)
{
    if (scheduler == NULL || scheduler->memoria_pendientes == NULL || pendiente == NULL ||
        memoria_pendiente_contiene_sin_lock(scheduler, pendiente->pid))
    {
        return false;
    }
    list_add(scheduler->memoria_pendientes, pendiente);
    return true;
}

static bool prioridad_valida_cmn_sin_lock(t_scheduler_state *scheduler, int prioridad)
{
    if (scheduler == NULL || scheduler->algoritmo != SCHED_PLANIFICACION_CMN)
    {
        return true;
    }

    return prioridad >= 0 && (size_t) prioridad < scheduler->cantidad_colas_cmn;
}

static t_scheduler_algoritmo_cola algoritmo_cola_para_pcb_sin_lock(t_scheduler_state *scheduler, const t_pcb *pcb)
{
    if (scheduler == NULL || pcb == NULL || scheduler->algoritmo != SCHED_PLANIFICACION_CMN ||
        !prioridad_valida_cmn_sin_lock(scheduler, pcb->prioridad_efectiva))
    {
        return SCHED_COLA_FIFO;
    }

    return scheduler->algoritmos_cmn[(size_t) pcb->prioridad_efectiva];
}

static t_pcb *desencolar_siguiente_cmn_sin_lock(t_scheduler_state *scheduler)
{
    if (scheduler == NULL || scheduler->cola_ready == NULL || scheduler->cola_ready->elementos == NULL)
    {
        return NULL;
    }

    int indice_elegido = -1;
    int mejor_prioridad = 0;
    for (int i = 0; i < list_size(scheduler->cola_ready->elementos); i++)
    {
        t_pcb *pcb = list_get(scheduler->cola_ready->elementos, i);
        if (pcb == NULL || !prioridad_valida_cmn_sin_lock(scheduler, pcb->prioridad_efectiva))
        {
            continue;
        }
        if (indice_elegido == -1 || prioridad_mas_alta(pcb->prioridad_efectiva, mejor_prioridad))
        {
            indice_elegido = i;
            mejor_prioridad = pcb->prioridad_efectiva;
        }
    }

    return indice_elegido >= 0 ? list_remove(scheduler->cola_ready->elementos, indice_elegido) : NULL;
}

static t_pcb *mejor_ready_cmn_sin_lock(t_scheduler_state *scheduler)
{
    if (scheduler == NULL || scheduler->cola_ready == NULL || scheduler->cola_ready->elementos == NULL)
    {
        return NULL;
    }

    t_pcb *mejor = NULL;
    for (int i = 0; i < list_size(scheduler->cola_ready->elementos); i++)
    {
        t_pcb *pcb = list_get(scheduler->cola_ready->elementos, i);
        if (pcb == NULL || !prioridad_valida_cmn_sin_lock(scheduler, pcb->prioridad_efectiva))
        {
            continue;
        }
        if (mejor == NULL || prioridad_mas_alta(pcb->prioridad_efectiva, mejor->prioridad_efectiva))
        {
            mejor = pcb;
        }
    }
    return mejor;
}

static t_pcb *peor_exec_desalojable_sin_lock(t_scheduler_state *scheduler, int prioridad_nueva)
{
    if (scheduler == NULL || scheduler->pcbs == NULL)
    {
        return NULL;
    }

    t_pcb *peor = NULL;
    for (int i = 0; i < list_size(scheduler->pcbs); i++)
    {
        t_pcb *pcb = list_get(scheduler->pcbs, i);
        if (pcb == NULL || pcb->estado != ESTADO_EXEC || pcb->desalojo_prioridad_pendiente ||
            pcb->cpu_id == -1 || !prioridad_mas_alta(prioridad_nueva, pcb->prioridad_efectiva))
        {
            continue;
        }
        if (peor == NULL || pcb->prioridad_efectiva > peor->prioridad_efectiva)
        {
            peor = pcb;
        }
    }
    return peor;
}

static void *rr_timer_thread(void *arg)
{
    t_rr_timer_args *timer = arg;
    if (timer == NULL)
    {
        return NULL;
    }

    usleep((useconds_t) timer->quantum_ms * 1000u);
    scheduler_rr_quantum_expirado(timer->scheduler,
                                  timer->pid,
                                  timer->dispatch_generation,
                                  timer->cpu_fd,
                                  timer->enviar_interrupcion,
                                  timer->ctx);
    free(timer);
    return NULL;
}

static void iniciar_timer_rr(t_scheduler_state *scheduler,
                             const t_pcb *pcb,
                             const t_cpu_reserva *reserva,
                             uint32_t quantum_ms,
                             t_scheduler_interrupt_sender enviar_interrupcion,
                             void *ctx)
{
    if (scheduler == NULL || pcb == NULL || reserva == NULL || quantum_ms == 0u || enviar_interrupcion == NULL)
    {
        return;
    }

    t_rr_timer_args *timer = malloc(sizeof(*timer));
    if (timer == NULL)
    {
        return;
    }

    timer->scheduler = scheduler;
    timer->pid = pcb->pid;
    timer->dispatch_generation = pcb->dispatch_generation;
    timer->cpu_fd = reserva->fd;
    timer->quantum_ms = quantum_ms;
    timer->enviar_interrupcion = enviar_interrupcion;
    timer->ctx = ctx;

    pthread_t thread;
    if (pthread_create(&thread, NULL, rr_timer_thread, timer) == 0)
    {
        pthread_detach(thread);
    }
    else
    {
        free(timer);
    }
}

static void *suspension_timer_thread(void *arg)
{
    t_suspension_timer_args *timer = arg;
    if (timer == NULL)
    {
        return NULL;
    }

    usleep((useconds_t) timer->timeout_ms * 1000u);
    bool vigente = scheduler_suspension_timeout_expirado(timer->scheduler, timer->pid, timer->bloqueo_generation);

    /* Diagnostico con reloj MONOTONICO: el delta real entre armado y disparo
     * no depende del reloj de pared (que en WSL2 puede saltar y falsear los
     * timestamps de los logs). Debe rondar timeout_ms. Se loguea en DEBUG. */
    struct timespec ahora;
    clock_gettime(CLOCK_MONOTONIC, &ahora);
    long delta_ms = (ahora.tv_sec - timer->armado_monotonico.tv_sec) * 1000L +
                    (ahora.tv_nsec - timer->armado_monotonico.tv_nsec) / 1000000L;
    if (logger != NULL) {
        log_debug(logger, "SUSP_TIMER PID %u gen %u: disparado a los %ld ms (config %u ms, suspendio=%d)",
                  timer->pid, timer->bloqueo_generation, delta_ms, timer->timeout_ms, vigente);
    }
    free(timer);
    return NULL;
}

static void iniciar_timer_suspension(t_scheduler_state *scheduler, const t_pcb *pcb)
{
    if (scheduler == NULL || pcb == NULL || scheduler->suspension_timeout_ms == 0u)
    {
        return;
    }

    t_suspension_timer_args *timer = malloc(sizeof(*timer));
    if (timer == NULL)
    {
        return;
    }
    timer->scheduler = scheduler;
    timer->pid = pcb->pid;
    timer->bloqueo_generation = pcb->bloqueo_generation;
    timer->timeout_ms = scheduler->suspension_timeout_ms;
    clock_gettime(CLOCK_MONOTONIC, &timer->armado_monotonico);

    pthread_t thread;
    if (pthread_create(&thread, NULL, suspension_timer_thread, timer) == 0)
    {
        pthread_detach(thread);
    }
    else
    {
        free(timer);
    }
}

static t_pcb *crear_proceso(t_scheduler_state *scheduler, const char *path, int prioridad)
{
    pthread_mutex_lock(&scheduler->mutex);

    uint32_t pid = scheduler->siguiente_pid++;
    t_pcb *pcb = pcb_crear(pid, path, prioridad);
    bool prioridad_valida = prioridad_valida_cmn_sin_lock(scheduler, prioridad);
    pthread_mutex_unlock(&scheduler->mutex);

    bool creado = prioridad_valida && pcb != NULL &&
                  scheduler->enviar_memoria(SCHED_MEM_CREAR_PROCESO, pid, path, scheduler->memoria_ctx);

    pthread_mutex_lock(&scheduler->mutex);
    if (creado)
    {
        list_add(scheduler->pcbs, pcb);
        cola_pcb_encolar(scheduler->cola_new, pcb);
        char *log_creacion = pcb_formatear_log_creacion(pcb);
        emitir_log_sin_lock(scheduler, log_creacion);
        free(log_creacion);
        sem_post(&scheduler->sem_new);
    }
    else
    {
        if (pcb != NULL)
        {
            pcb_destruir(pcb);
            pcb = NULL;
        }
        /* No reutilizamos PID si memoria rechaza el alta: otros hilos pueden
         * haber observado el contador mientras la operacion estaba en curso. */
    }

    pthread_mutex_unlock(&scheduler->mutex);
    return pcb;
}

t_scheduler_state *scheduler_crear(t_scheduler_mem_sender enviar_memoria, void *memoria_ctx)
{
    t_scheduler_state *scheduler = calloc(1, sizeof(*scheduler));
    if (scheduler == NULL)
    {
        return NULL;
    }

    pthread_mutex_init(&scheduler->mutex, NULL);
    sem_init(&scheduler->sem_new, 0, 0);
    sem_init(&scheduler->sem_ready, 0, 0);
    scheduler->pcbs = list_create();
    scheduler->cola_new = cola_pcb_crear("NEW");
    scheduler->cola_ready = cola_pcb_crear("READY");
    scheduler->cola_block = cola_pcb_crear("BLOCK");
    scheduler->cola_susp_block = cola_pcb_crear("SUSP_BLOCK");
    scheduler->cola_susp_ready = cola_pcb_crear("SUSP_READY");
    scheduler->cola_exit = cola_pcb_crear("EXIT");
    scheduler->algoritmo = SCHED_PLANIFICACION_FIFO;
    scheduler->quantum_ms = 0u;
    scheduler->suspension_timeout_ms = 0u;
    scheduler->queue_preemption = false;
    scheduler->compactacion_en_curso = false;
    scheduler->compactacion_pendientes = list_create();
    scheduler->memoria_pendientes = list_create();
    scheduler->enviar_memoria = enviar_memoria != NULL ? enviar_memoria : memoria_ok_sinop;
    scheduler->memoria_ctx = memoria_ctx;

    if (scheduler->pcbs == NULL || scheduler->cola_new == NULL || scheduler->cola_ready == NULL ||
        scheduler->cola_block == NULL || scheduler->cola_susp_block == NULL ||
        scheduler->cola_susp_ready == NULL || scheduler->cola_exit == NULL ||
        scheduler->compactacion_pendientes == NULL || scheduler->memoria_pendientes == NULL)
    {
        scheduler_destruir(scheduler);
        return NULL;
    }

    return scheduler;
}

void scheduler_destruir(t_scheduler_state *scheduler)
{
    if (scheduler == NULL)
    {
        return;
    }

    cola_pcb_destruir(scheduler->cola_new, false);
    cola_pcb_destruir(scheduler->cola_ready, false);
    cola_pcb_destruir(scheduler->cola_block, false);
    cola_pcb_destruir(scheduler->cola_susp_block, false);
    cola_pcb_destruir(scheduler->cola_susp_ready, false);
    cola_pcb_destruir(scheduler->cola_exit, false);
    if (scheduler->compactacion_pendientes != NULL)
    {
        list_destroy_and_destroy_elements(scheduler->compactacion_pendientes, destruir_compactacion_pendiente);
    }
    if (scheduler->memoria_pendientes != NULL)
    {
        list_destroy_and_destroy_elements(scheduler->memoria_pendientes, destruir_memoria_pendiente);
    }
    free(scheduler->algoritmos_cmn);
    if (scheduler->pcbs != NULL)
    {
        list_destroy_and_destroy_elements(scheduler->pcbs, (void (*)(void *)) pcb_destruir);
    }
    sem_destroy(&scheduler->sem_new);
    sem_destroy(&scheduler->sem_ready);
    pthread_mutex_destroy(&scheduler->mutex);
    free(scheduler);
}

void scheduler_set_log_sink(t_scheduler_state *scheduler, t_scheduler_log_sink sink, void *ctx)
{
    if (scheduler == NULL)
    {
        return;
    }
    pthread_mutex_lock(&scheduler->mutex);
    scheduler->log_sink = sink;
    scheduler->log_ctx = ctx;
    pthread_mutex_unlock(&scheduler->mutex);
}

bool scheduler_configurar_planificacion(t_scheduler_state *scheduler,
                                        t_scheduler_algoritmo algoritmo,
                                        const t_scheduler_algoritmo_cola *algoritmos_cmn,
                                        size_t cantidad_colas_cmn,
                                        uint32_t quantum_ms,
                                        bool queue_preemption)
{
    if (scheduler == NULL)
    {
        return false;
    }
    if (algoritmo == SCHED_PLANIFICACION_CMN && (algoritmos_cmn == NULL || cantidad_colas_cmn == 0u))
    {
        return false;
    }
    if ((algoritmo == SCHED_PLANIFICACION_RR || algoritmo == SCHED_PLANIFICACION_CMN) && quantum_ms == 0u)
    {
        for (size_t i = 0; algoritmo == SCHED_PLANIFICACION_CMN && i < cantidad_colas_cmn; i++)
        {
            if (algoritmos_cmn[i] == SCHED_COLA_RR)
            {
                return false;
            }
        }
        if (algoritmo == SCHED_PLANIFICACION_RR)
        {
            return false;
        }
    }

    t_scheduler_algoritmo_cola *copia = NULL;
    if (algoritmo == SCHED_PLANIFICACION_CMN)
    {
        copia = calloc(cantidad_colas_cmn, sizeof(*copia));
        if (copia == NULL)
        {
            return false;
        }
        for (size_t i = 0; i < cantidad_colas_cmn; i++)
        {
            copia[i] = algoritmos_cmn[i];
        }
    }

    pthread_mutex_lock(&scheduler->mutex);
    free(scheduler->algoritmos_cmn);
    scheduler->algoritmos_cmn = copia;
    scheduler->cantidad_colas_cmn = algoritmo == SCHED_PLANIFICACION_CMN ? cantidad_colas_cmn : 0u;
    scheduler->algoritmo = algoritmo;
    scheduler->quantum_ms = quantum_ms;
    scheduler->queue_preemption = queue_preemption;
    pthread_mutex_unlock(&scheduler->mutex);
    return true;
}

bool scheduler_configurar_suspension(t_scheduler_state *scheduler, uint32_t timeout_ms)
{
    if (scheduler == NULL)
    {
        return false;
    }

    pthread_mutex_lock(&scheduler->mutex);
    scheduler->suspension_timeout_ms = timeout_ms;
    pthread_mutex_unlock(&scheduler->mutex);
    return true;
}

bool scheduler_enviar_memoria_mock(t_scheduler_state *scheduler, t_scheduler_mem_op op, uint32_t pid, const char *payload)
{
    if (scheduler == NULL)
    {
        return false;
    }
    return scheduler->enviar_memoria(op, pid, payload, scheduler->memoria_ctx);
}

t_pcb *scheduler_crear_proceso_inicial(t_scheduler_state *scheduler, const char *path, int prioridad)
{
    if (scheduler == NULL || scheduler_siguiente_pid(scheduler) != 0u)
    {
        return NULL;
    }

    return crear_proceso(scheduler, path, prioridad);
}

t_pcb *scheduler_iniciar_proceso(t_scheduler_state *scheduler, const char *path, int prioridad)
{
    if (scheduler == NULL)
    {
        return NULL;
    }

    return crear_proceso(scheduler, path, prioridad);
}

t_pcb *scheduler_admitir_siguiente_new(t_scheduler_state *scheduler)
{
    if (scheduler == NULL)
    {
        return NULL;
    }

    pthread_mutex_lock(&scheduler->mutex);
    t_pcb *pcb = cola_pcb_desencolar(scheduler->cola_new);
    if (pcb != NULL)
    {
        transicionar_con_log_sin_lock(scheduler, pcb, ESTADO_READY);
        cola_pcb_encolar(scheduler->cola_ready, pcb);
        sem_post(&scheduler->sem_ready);
    }
    pthread_mutex_unlock(&scheduler->mutex);
    return pcb;
}

bool scheduler_finalizar_proceso(t_scheduler_state *scheduler, uint32_t pid, const char *motivo)
{
    (void) motivo;
    if (scheduler == NULL)
    {
        return false;
    }

    pthread_mutex_lock(&scheduler->mutex);
    t_pcb *pcb = buscar_pcb_sin_lock(scheduler, pid);
    pthread_mutex_unlock(&scheduler->mutex);

    bool ok = pcb != NULL && scheduler->enviar_memoria(SCHED_MEM_FINALIZAR_PROCESO, pid, NULL, scheduler->memoria_ctx);
    if (ok)
    {
        pthread_mutex_lock(&scheduler->mutex);
        quitar_de_todas_las_colas_activas_sin_lock(scheduler, pid);
        quitar_memoria_pendiente_sin_lock(scheduler, pid);
        pcb_liberar_cpu(pcb);
        pcb->desalojo_prioridad_pendiente = false;
        pcb->suspendido_desde_ms = 0;
        transicionar_con_log_sin_lock(scheduler, pcb, ESTADO_EXIT);
        cola_pcb_encolar(scheduler->cola_exit, pcb);
        pthread_mutex_unlock(&scheduler->mutex);
    }
    return ok;
}

bool scheduler_finalizar_proceso_con_recursos(t_scheduler_state *scheduler,
                                              t_peer_registry *registry,
                                              t_mutex_table *mutex_table,
                                              t_io_scheduler *io_scheduler,
                                              uint32_t pid,
                                              const char *motivo,
                                              char **log_out)
{
    if (log_out != NULL)
    {
        *log_out = NULL;
    }
    if (scheduler == NULL)
    {
        return false;
    }

    t_pcb *pcb = scheduler_buscar_pcb(scheduler, pid);
    if (pcb == NULL)
    {
        return false;
    }

    t_mutex_desbloqueado desbloqueados[32] = {0};
    size_t cantidad_desbloqueados = mutex_table_liberar_tomados_por_pcb(mutex_table,
                                                                        pcb,
                                                                        desbloqueados,
                                                                        32u);
    for (size_t i = 0; i < cantidad_desbloqueados; i++)
    {
        t_pcb *desbloqueado = scheduler_buscar_pcb(scheduler, desbloqueados[i].pid_desbloqueado);
        if (desbloqueado != NULL)
        {
            mutex_table_asignar_a_pcb_desbloqueado(mutex_table, desbloqueado, desbloqueados[i].nombre);
            scheduler_desbloquear_proceso(scheduler, desbloqueados[i].pid_desbloqueado);
        }
        free(desbloqueados[i].nombre);
    }
    mutex_table_remover_esperas_de_pcb(mutex_table, pid);
    scheduler_recalcular_prioridades_mutex(scheduler, mutex_table);

    if (io_scheduler != NULL)
    {
        io_scheduler_remover_pid(io_scheduler, pid);
    }
    if (registry != NULL)
    {
        peer_registry_liberar_cpu_por_pid(registry, pid);
    }

    bool ok = scheduler_finalizar_proceso(scheduler, pid, motivo);
    if (ok && log_out != NULL)
    {
        *log_out = scheduler_log_formatear_finalizacion(pid, motivo);
    }
    return ok;
}

bool scheduler_bloquear_proceso(t_scheduler_state *scheduler, uint32_t pid)
{
    if (scheduler == NULL)
    {
        return false;
    }

    pthread_mutex_lock(&scheduler->mutex);
    t_pcb *pcb = buscar_pcb_sin_lock(scheduler, pid);
    bool ok = pcb != NULL && pcb->estado == ESTADO_EXEC;
    if (ok)
    {
        pcb_liberar_cpu(pcb);
        pcb->bloqueo_generation++;
        transicionar_con_log_sin_lock(scheduler, pcb, ESTADO_BLOCK);
        cola_pcb_encolar(scheduler->cola_block, pcb);
        iniciar_timer_suspension(scheduler, pcb);
    }
    pthread_mutex_unlock(&scheduler->mutex);
    return ok;
}

bool scheduler_bloquear_por_memoria(t_scheduler_state *scheduler,
                                    t_peer_registry *registry,
                                    uint32_t pid,
                                    uint32_t segmento,
                                    uint32_t tamanio)
{
    if (scheduler == NULL)
    {
        return false;
    }

    t_memoria_pendiente *pendiente = malloc(sizeof(*pendiente));
    if (pendiente == NULL)
    {
        return false;
    }
    pendiente->pid = pid;
    pendiente->segmento = segmento;
    pendiente->tamanio = tamanio;

    pthread_mutex_lock(&scheduler->mutex);
    t_pcb *pcb = buscar_pcb_sin_lock(scheduler, pid);
    bool ok = pcb != NULL && pcb->estado == ESTADO_EXEC &&
              !memoria_pendiente_contiene_sin_lock(scheduler, pid);
    if (ok)
    {
        pcb_liberar_cpu(pcb);
        pcb->bloqueo_generation++;   /* invalida timers de bloqueos previos */
        transicionar_con_log_sin_lock(scheduler, pcb, ESTADO_BLOCK);
        cola_pcb_encolar(scheduler->cola_block, pcb);
        list_add(scheduler->memoria_pendientes, pendiente);
        pendiente = NULL;
        /* Opcion A: un proceso que espera memoria tambien se suspende por
         * timeout. La suspension de otros procesos libera memoria; esto
         * evita el deadlock por espera circular de memoria. */
        iniciar_timer_suspension(scheduler, pcb);
    }
    pthread_mutex_unlock(&scheduler->mutex);

    if (ok && registry != NULL)
    {
        peer_registry_liberar_cpu_por_pid(registry, pid);
    }
    free(pendiente);
    return ok;
}

bool scheduler_desbloquear_proceso(t_scheduler_state *scheduler, uint32_t pid)
{
    if (scheduler == NULL)
    {
        return false;
    }

    pthread_mutex_lock(&scheduler->mutex);
    t_pcb *pcb = buscar_pcb_sin_lock(scheduler, pid);
    bool ok = pcb != NULL && (pcb->estado == ESTADO_BLOCK || pcb->estado == ESTADO_SUSP_BLOCK);
    if (ok && pcb->estado == ESTADO_BLOCK)
    {
        quitar_de_cola_si_esta(scheduler->cola_block, pid);
        transicionar_con_log_sin_lock(scheduler, pcb, ESTADO_READY);
        cola_pcb_encolar(scheduler->cola_ready, pcb);
        sem_post(&scheduler->sem_ready);
    }
    else if (ok && pcb->estado == ESTADO_SUSP_BLOCK)
    {
        quitar_de_cola_si_esta(scheduler->cola_susp_block, pid);
        transicionar_con_log_sin_lock(scheduler, pcb, ESTADO_SUSP_READY);
        cola_pcb_encolar(scheduler->cola_susp_ready, pcb);
    }
    pthread_mutex_unlock(&scheduler->mutex);
    return ok;
}

static bool memoria_pendiente_a_ready(t_scheduler_state *scheduler, uint32_t pid)
{
    pthread_mutex_lock(&scheduler->mutex);
    t_pcb *pcb = buscar_pcb_sin_lock(scheduler, pid);
    /* Un proceso que esperaba memoria pudo suspenderse mientras esperaba.
     * Al conseguir memoria hay que reintegrarlo a READY desde cualquiera de
     * los estados de espera, sacandolo de la cola correspondiente. */
    bool ok = pcb != NULL && (pcb->estado == ESTADO_BLOCK ||
                              pcb->estado == ESTADO_SUSP_BLOCK ||
                              pcb->estado == ESTADO_SUSP_READY);
    if (ok)
    {
        switch (pcb->estado)
        {
            case ESTADO_BLOCK:       quitar_de_cola_si_esta(scheduler->cola_block, pid);       break;
            case ESTADO_SUSP_BLOCK:  quitar_de_cola_si_esta(scheduler->cola_susp_block, pid);  break;
            case ESTADO_SUSP_READY:  quitar_de_cola_si_esta(scheduler->cola_susp_ready, pid);  break;
            default: break;
        }
        pcb->suspendido_desde_ms = 0;
        quitar_memoria_pendiente_sin_lock(scheduler, pid);
        transicionar_con_log_sin_lock(scheduler, pcb, ESTADO_READY);
        cola_pcb_encolar(scheduler->cola_ready, pcb);
        sem_post(&scheduler->sem_ready);
    }
    pthread_mutex_unlock(&scheduler->mutex);
    return ok;
}

static bool memoria_pendiente_rechazada_reencolar(t_scheduler_state *scheduler, t_memoria_pendiente *pendiente)
{
    bool reencolada = false;
    pthread_mutex_lock(&scheduler->mutex);
    t_pcb *pcb = pendiente != NULL ? buscar_pcb_sin_lock(scheduler, pendiente->pid) : NULL;
    if (pcb != NULL && (pcb->estado == ESTADO_BLOCK ||
                        pcb->estado == ESTADO_SUSP_BLOCK ||
                        pcb->estado == ESTADO_SUSP_READY))
    {
        reencolada = reencolar_memoria_pendiente_sin_lock(scheduler, pendiente);
    }
    pthread_mutex_unlock(&scheduler->mutex);
    return reencolada;
}

size_t scheduler_reintentar_memoria_pendiente(t_scheduler_state *scheduler,
                                              t_peer_registry *registry,
                                              t_mutex_table *mutex_table,
                                              t_io_scheduler *io_scheduler)
{
    if (scheduler == NULL)
    {
        return 0u;
    }

    pthread_mutex_lock(&scheduler->mutex);
    size_t restantes = scheduler->memoria_pendientes != NULL ?
                       (size_t) list_size(scheduler->memoria_pendientes) : 0u;
    pthread_mutex_unlock(&scheduler->mutex);

    size_t reanudados = 0u;
    for (size_t intento = 0; intento < restantes; intento++)
    {
        pthread_mutex_lock(&scheduler->mutex);
        t_memoria_pendiente *pendiente = NULL;
        if (scheduler->memoria_pendientes != NULL && !list_is_empty(scheduler->memoria_pendientes))
        {
            pendiente = list_remove(scheduler->memoria_pendientes, 0);
        }
        pthread_mutex_unlock(&scheduler->mutex);

        if (pendiente == NULL)
        {
            break;
        }

        char payload[64];
        snprintf(payload, sizeof(payload), "%u:%u", pendiente->segmento, pendiente->tamanio);
        bool ok = scheduler->enviar_memoria(SCHED_MEM_ALLOC,
                                            pendiente->pid,
                                            payload,
                                            scheduler->memoria_ctx);
        if (ok)
        {
            if (memoria_pendiente_a_ready(scheduler, pendiente->pid))
            {
                reanudados++;
            }
            free(pendiente);
            continue;
        }

        t_scheduler_mem_result resultado = scheduler_ultimo_resultado_memoria();
        if (resultado == SCHED_MEM_RESULT_OUT_OF_MEMORY ||
            resultado == SCHED_MEM_RESULT_REQUIERE_COMPACTACION)
        {
            if (!memoria_pendiente_rechazada_reencolar(scheduler, pendiente))
            {
                free(pendiente);
            }
            continue;
        }

        char *log_finalizacion = NULL;
        scheduler_finalizar_proceso_con_recursos(scheduler,
                                                 registry,
                                                 mutex_table,
                                                 io_scheduler,
                                                 pendiente->pid,
                                                 "ERROR_MEMORIA",
                                                 &log_finalizacion);
        emitir_log_sin_lock(scheduler, log_finalizacion);
        free(log_finalizacion);
        free(pendiente);
    }
    return reanudados;
}

bool scheduler_suspension_timeout_expirado(t_scheduler_state *scheduler, uint32_t pid, uint32_t bloqueo_generation)
{
    if (scheduler == NULL)
    {
        return false;
    }

    pthread_mutex_lock(&scheduler->mutex);
    t_pcb *pcb = buscar_pcb_sin_lock(scheduler, pid);
    bool vigente = pcb != NULL && pcb->estado == ESTADO_BLOCK && pcb->bloqueo_generation == bloqueo_generation;
    if (!vigente)
    {
        pthread_mutex_unlock(&scheduler->mutex);
        return false;
    }

    quitar_de_cola_si_esta(scheduler->cola_block, pid);
    pcb->suspendido_desde_ms = ahora_ms();
    transicionar_con_log_sin_lock(scheduler, pcb, ESTADO_SUSP_BLOCK);
    cola_pcb_encolar(scheduler->cola_susp_block, pcb);
    pthread_mutex_unlock(&scheduler->mutex);

    bool ok = scheduler->enviar_memoria(SCHED_MEM_SUSPENDER_PROCESO, pid, NULL, scheduler->memoria_ctx);
    if (ok)
    {
        return true;
    }

    pthread_mutex_lock(&scheduler->mutex);
    pcb = buscar_pcb_sin_lock(scheduler, pid);
    if (pcb != NULL && pcb->bloqueo_generation == bloqueo_generation)
    {
        if (pcb->estado == ESTADO_SUSP_BLOCK)
        {
            quitar_de_cola_si_esta(scheduler->cola_susp_block, pid);
            pcb->suspendido_desde_ms = 0;
            transicionar_con_log_sin_lock(scheduler, pcb, ESTADO_BLOCK);
            cola_pcb_encolar(scheduler->cola_block, pcb);
            iniciar_timer_suspension(scheduler, pcb);
        }
        else if (pcb->estado == ESTADO_SUSP_READY)
        {
            quitar_de_cola_si_esta(scheduler->cola_susp_ready, pid);
            pcb->suspendido_desde_ms = 0;
            transicionar_con_log_sin_lock(scheduler, pcb, ESTADO_READY);
            cola_pcb_encolar(scheduler->cola_ready, pcb);
            sem_post(&scheduler->sem_ready);
        }
    }
    pthread_mutex_unlock(&scheduler->mutex);
    return false;
}

static int indice_mejor_susp_ready_sin_lock(t_scheduler_state *scheduler)
{
    int mejor_indice = -1;
    t_pcb *mejor = NULL;

    for (int i = 0; scheduler != NULL && scheduler->cola_susp_ready != NULL &&
                    i < list_size(scheduler->cola_susp_ready->elementos); i++)
    {
        t_pcb *pcb = list_get(scheduler->cola_susp_ready->elementos, i);
        if (pcb == NULL)
        {
            continue;
        }

        bool es_mejor = mejor == NULL ||
                        prioridad_mas_alta(pcb->prioridad_efectiva, mejor->prioridad_efectiva) ||
                        (pcb->prioridad_efectiva == mejor->prioridad_efectiva &&
                         pcb->suspendido_desde_ms < mejor->suspendido_desde_ms);
        if (es_mejor)
        {
            mejor = pcb;
            mejor_indice = i;
        }
    }

    return mejor_indice;
}

size_t scheduler_reintentar_desuspender(t_scheduler_state *scheduler)
{
    if (scheduler == NULL)
    {
        return 0u;
    }

    size_t reanudados = 0u;
    pthread_mutex_lock(&scheduler->mutex);
    size_t restantes = scheduler->cola_susp_ready != NULL ? (size_t) list_size(scheduler->cola_susp_ready->elementos) : 0u;
    t_list *rechazados = list_create();
    if (rechazados == NULL)
    {
        pthread_mutex_unlock(&scheduler->mutex);
        return 0u;
    }
    for (size_t intentos = 0; intentos < restantes; intentos++)
    {
        int indice = indice_mejor_susp_ready_sin_lock(scheduler);
        if (indice < 0)
        {
            break;
        }

        t_pcb *pcb = list_remove(scheduler->cola_susp_ready->elementos, indice);
        if (pcb == NULL)
        {
            continue;
        }

        pthread_mutex_unlock(&scheduler->mutex);
        bool ok = scheduler->enviar_memoria(SCHED_MEM_DESUSPENDER_PROCESO, pcb->pid, NULL, scheduler->memoria_ctx);
        pthread_mutex_lock(&scheduler->mutex);
        if (ok && pcb->estado == ESTADO_SUSP_READY)
        {
            pcb->suspendido_desde_ms = 0;
            transicionar_con_log_sin_lock(scheduler, pcb, ESTADO_READY);
            cola_pcb_encolar(scheduler->cola_ready, pcb);
            sem_post(&scheduler->sem_ready);
            reanudados++;
        }
        else if (!ok && pcb->estado == ESTADO_SUSP_READY)
        {
            list_add(rechazados, pcb);
        }
    }
    for (int i = 0; rechazados != NULL && i < list_size(rechazados); i++)
    {
        t_pcb *pcb = list_get(rechazados, i);
        cola_pcb_encolar(scheduler->cola_susp_ready, pcb);
    }
    if (rechazados != NULL)
    {
        list_destroy(rechazados);
    }
    pthread_mutex_unlock(&scheduler->mutex);
    return reanudados;
}

size_t scheduler_dispatch_fifo(t_scheduler_state *scheduler,
                               t_peer_registry *registry,
                               t_scheduler_dispatch_sender enviar_dispatch,
                               void *ctx)
{
    if (scheduler == NULL || registry == NULL || enviar_dispatch == NULL)
    {
        return 0u;
    }

    size_t enviados = 0;
    bool continuar = true;

    while (continuar)
    {
        t_pcb *pcb = NULL;
        t_cpu_reserva reserva = {0};

        if (peer_registry_cpu_disponibles_count(registry) == 0u)
        {
            break;
        }

        pthread_mutex_lock(&scheduler->mutex);
        if (scheduler->compactacion_en_curso || cola_pcb_cantidad(scheduler->cola_ready) == 0u)
        {
            continuar = false;
        }
        else
        {
            pcb = cola_pcb_desencolar(scheduler->cola_ready);
        }
        pthread_mutex_unlock(&scheduler->mutex);

        if (!continuar)
        {
            break;
        }

        if (pcb == NULL || !peer_registry_reservar_cpu_disponible(registry, pcb->pid, &reserva))
        {
            pthread_mutex_lock(&scheduler->mutex);
            if (pcb != NULL)
            {
                cola_pcb_encolar(scheduler->cola_ready, pcb);
            }
            pthread_mutex_unlock(&scheduler->mutex);
            break;
        }

        pthread_mutex_lock(&scheduler->mutex);
        pcb_asignar_cpu(pcb, (int) reserva.cpu_runtime_id);
        transicionar_con_log_sin_lock(scheduler, pcb, ESTADO_EXEC);
        pthread_mutex_unlock(&scheduler->mutex);

        if (!enviar_dispatch(reserva.fd, OP_DISPATCH, pcb->pid, pcb->dispatch_generation, ctx))
        {
            peer_registry_liberar_cpu_por_id(registry, reserva.cpu_runtime_id);
            pthread_mutex_lock(&scheduler->mutex);
            pcb_liberar_cpu(pcb);
            transicionar_con_log_sin_lock(scheduler, pcb, ESTADO_READY);
            cola_pcb_encolar(scheduler->cola_ready, pcb);
            pthread_mutex_unlock(&scheduler->mutex);
            break;
        }

        enviados++;
    }

    return enviados;
}

size_t scheduler_dispatch_rr(t_scheduler_state *scheduler,
                             t_peer_registry *registry,
                             t_scheduler_dispatch_sender enviar_dispatch,
                             void *dispatch_ctx,
                             uint32_t quantum_ms,
                             t_scheduler_interrupt_sender enviar_interrupcion,
                             void *interrupcion_ctx)
{
    if (scheduler == NULL || registry == NULL || enviar_dispatch == NULL)
    {
        return 0u;
    }

    size_t enviados = 0;
    bool continuar = true;

    while (continuar)
    {
        t_pcb *pcb = NULL;
        t_cpu_reserva reserva = {0};

        if (peer_registry_cpu_disponibles_count(registry) == 0u)
        {
            break;
        }

        pthread_mutex_lock(&scheduler->mutex);
        if (scheduler->compactacion_en_curso || cola_pcb_cantidad(scheduler->cola_ready) == 0u)
        {
            continuar = false;
        }
        else
        {
            pcb = cola_pcb_desencolar(scheduler->cola_ready);
        }
        pthread_mutex_unlock(&scheduler->mutex);

        if (!continuar)
        {
            break;
        }

        if (pcb == NULL || !peer_registry_reservar_cpu_disponible(registry, pcb->pid, &reserva))
        {
            pthread_mutex_lock(&scheduler->mutex);
            if (pcb != NULL)
            {
                cola_pcb_encolar(scheduler->cola_ready, pcb);
            }
            pthread_mutex_unlock(&scheduler->mutex);
            break;
        }

        pthread_mutex_lock(&scheduler->mutex);
        pcb_asignar_cpu(pcb, (int) reserva.cpu_runtime_id);
        transicionar_con_log_sin_lock(scheduler, pcb, ESTADO_EXEC);
        pthread_mutex_unlock(&scheduler->mutex);

        if (!enviar_dispatch(reserva.fd, OP_DISPATCH, pcb->pid, pcb->dispatch_generation, dispatch_ctx))
        {
            peer_registry_liberar_cpu_por_id(registry, reserva.cpu_runtime_id);
            pthread_mutex_lock(&scheduler->mutex);
            pcb_liberar_cpu(pcb);
            transicionar_con_log_sin_lock(scheduler, pcb, ESTADO_READY);
            cola_pcb_encolar(scheduler->cola_ready, pcb);
            pthread_mutex_unlock(&scheduler->mutex);
            break;
        }

        iniciar_timer_rr(scheduler, pcb, &reserva, quantum_ms, enviar_interrupcion, interrupcion_ctx);
        enviados++;
    }

    return enviados;
}

size_t scheduler_dispatch_cmn(t_scheduler_state *scheduler,
                              t_peer_registry *registry,
                              t_scheduler_dispatch_sender enviar_dispatch,
                              void *dispatch_ctx,
                              t_scheduler_interrupt_sender enviar_interrupcion,
                              void *interrupcion_ctx)
{
    if (scheduler == NULL || registry == NULL || enviar_dispatch == NULL)
    {
        return 0u;
    }

    size_t enviados = 0u;
    bool continuar = true;

    while (continuar)
    {
        t_pcb *pcb = NULL;
        t_cpu_reserva reserva = {0};
        t_scheduler_algoritmo_cola algoritmo_cola = SCHED_COLA_FIFO;

        if (peer_registry_cpu_disponibles_count(registry) == 0u)
        {
            break;
        }

        pthread_mutex_lock(&scheduler->mutex);
        if (scheduler->compactacion_en_curso ||
            scheduler->algoritmo != SCHED_PLANIFICACION_CMN ||
            cola_pcb_cantidad(scheduler->cola_ready) == 0u)
        {
            continuar = false;
        }
        else
        {
            pcb = desencolar_siguiente_cmn_sin_lock(scheduler);
            algoritmo_cola = algoritmo_cola_para_pcb_sin_lock(scheduler, pcb);
        }
        pthread_mutex_unlock(&scheduler->mutex);

        if (!continuar)
        {
            break;
        }

        if (pcb == NULL || !peer_registry_reservar_cpu_disponible(registry, pcb->pid, &reserva))
        {
            pthread_mutex_lock(&scheduler->mutex);
            if (pcb != NULL)
            {
                cola_pcb_encolar(scheduler->cola_ready, pcb);
            }
            pthread_mutex_unlock(&scheduler->mutex);
            break;
        }

        pthread_mutex_lock(&scheduler->mutex);
        pcb_asignar_cpu(pcb, (int) reserva.cpu_runtime_id);
        pcb->desalojo_prioridad_pendiente = false;
        transicionar_con_log_sin_lock(scheduler, pcb, ESTADO_EXEC);
        pthread_mutex_unlock(&scheduler->mutex);

        if (!enviar_dispatch(reserva.fd, OP_DISPATCH, pcb->pid, pcb->dispatch_generation, dispatch_ctx))
        {
            peer_registry_liberar_cpu_por_id(registry, reserva.cpu_runtime_id);
            pthread_mutex_lock(&scheduler->mutex);
            pcb_liberar_cpu(pcb);
            transicionar_con_log_sin_lock(scheduler, pcb, ESTADO_READY);
            cola_pcb_encolar(scheduler->cola_ready, pcb);
            pthread_mutex_unlock(&scheduler->mutex);
            break;
        }

        if (algoritmo_cola == SCHED_COLA_RR)
        {
            iniciar_timer_rr(scheduler,
                             pcb,
                             &reserva,
                             scheduler->quantum_ms,
                             enviar_interrupcion,
                             interrupcion_ctx);
        }
        enviados++;
    }

    return enviados;
}

bool scheduler_cmn_solicitar_desalojo_prioritario(t_scheduler_state *scheduler,
                                                  t_peer_registry *registry,
                                                  t_scheduler_interrupt_sender enviar_interrupcion,
                                                  void *ctx,
                                                  t_scheduler_desalojo_prioridad *desalojo_out)
{
    if (scheduler == NULL || registry == NULL || enviar_interrupcion == NULL)
    {
        return false;
    }

    uint32_t pid_victima = 0u;
    uint32_t pid_nuevo = 0u;
    uint32_t generacion = 0u;
    int prioridad_victima = 0;
    int prioridad_nueva = 0;
    bool hay_victima = false;

    pthread_mutex_lock(&scheduler->mutex);
    bool habilitado = scheduler->algoritmo == SCHED_PLANIFICACION_CMN &&
                      scheduler->queue_preemption &&
                      !scheduler->compactacion_en_curso;
    t_pcb *nuevo = habilitado ? mejor_ready_cmn_sin_lock(scheduler) : NULL;
    t_pcb *victima = nuevo != NULL ? peor_exec_desalojable_sin_lock(scheduler, nuevo->prioridad_efectiva) : NULL;
    if (victima != NULL)
    {
        victima->desalojo_prioridad_pendiente = true;
        pid_victima = victima->pid;
        prioridad_victima = victima->prioridad_efectiva;
        generacion = victima->dispatch_generation;
        pid_nuevo = nuevo->pid;
        prioridad_nueva = nuevo->prioridad_efectiva;
        hay_victima = true;
    }
    pthread_mutex_unlock(&scheduler->mutex);

    if (!hay_victima)
    {
        return false;
    }

    t_cpu_reserva cpu = {0};
    if (!peer_registry_cpu_reserva_por_pid(registry, pid_victima, &cpu) ||
        !enviar_interrupcion(cpu.fd, OP_INTERRUMPIR, pid_victima, SCHED_INT_DESALOJO_PRIORIDAD, ctx))
    {
        pthread_mutex_lock(&scheduler->mutex);
        t_pcb *pcb = buscar_pcb_sin_lock(scheduler, pid_victima);
        if (pcb != NULL && pcb->dispatch_generation == generacion)
        {
            pcb->desalojo_prioridad_pendiente = false;
        }
        pthread_mutex_unlock(&scheduler->mutex);
        return false;
    }

    if (desalojo_out != NULL)
    {
        desalojo_out->pid_desalojado = pid_victima;
        desalojo_out->prioridad_desalojado = prioridad_victima;
        desalojo_out->pid_nuevo = pid_nuevo;
        desalojo_out->prioridad_nueva = prioridad_nueva;
    }
    return true;
}

bool scheduler_rr_quantum_expirado(t_scheduler_state *scheduler,
                                   uint32_t pid,
                                   uint32_t dispatch_generation,
                                   int cpu_fd,
                                   t_scheduler_interrupt_sender enviar_interrupcion,
                                   void *ctx)
{
    if (scheduler == NULL || enviar_interrupcion == NULL)
    {
        return false;
    }

    pthread_mutex_lock(&scheduler->mutex);
    t_pcb *pcb = buscar_pcb_sin_lock(scheduler, pid);
    bool vigente = pcb != NULL && pcb->estado == ESTADO_EXEC && pcb->dispatch_generation == dispatch_generation && pcb->cpu_id != -1;
    pthread_mutex_unlock(&scheduler->mutex);

    if (!vigente)
    {
        return false;
    }

    return enviar_interrupcion(cpu_fd, OP_INTERRUMPIR, pid, SCHED_INT_FIN_QUANTUM, ctx);
}

bool scheduler_registrar_desalojo_quantum(t_scheduler_state *scheduler,
                                          t_peer_registry *registry,
                                          uint32_t pid,
                                          uint32_t dispatch_generation,
                                          char **log_out)
{
    if (scheduler == NULL || registry == NULL)
    {
        return false;
    }

    pthread_mutex_lock(&scheduler->mutex);
    t_pcb *pcb = buscar_pcb_sin_lock(scheduler, pid);
    bool vigente = pcb != NULL && pcb->estado == ESTADO_EXEC && pcb->dispatch_generation == dispatch_generation && pcb->cpu_id != -1;
    if (vigente)
    {
        pcb_liberar_cpu(pcb);
        transicionar_con_log_sin_lock(scheduler, pcb, ESTADO_READY);
        cola_pcb_encolar(scheduler->cola_ready, pcb);
        sem_post(&scheduler->sem_ready);
        if (log_out != NULL)
        {
            *log_out = scheduler_log_formatear_desalojo_quantum(pid);
        }
    }
    pthread_mutex_unlock(&scheduler->mutex);

    if (!vigente)
    {
        return false;
    }

    peer_registry_liberar_cpu_por_pid(registry, pid);
    return true;
}

bool scheduler_registrar_desalojo_prioridad(t_scheduler_state *scheduler,
                                            t_peer_registry *registry,
                                            uint32_t pid,
                                            uint32_t dispatch_generation)
{
    if (scheduler == NULL || registry == NULL)
    {
        return false;
    }

    pthread_mutex_lock(&scheduler->mutex);
    t_pcb *pcb = buscar_pcb_sin_lock(scheduler, pid);
    bool vigente = pcb != NULL && pcb->estado == ESTADO_EXEC &&
                   pcb->dispatch_generation == dispatch_generation && pcb->cpu_id != -1;
    if (vigente)
    {
        pcb_liberar_cpu(pcb);
        pcb->desalojo_prioridad_pendiente = false;
        transicionar_con_log_sin_lock(scheduler, pcb, ESTADO_READY);
        cola_pcb_encolar_frente(scheduler->cola_ready, pcb);
        sem_post(&scheduler->sem_ready);
    }
    pthread_mutex_unlock(&scheduler->mutex);

    if (!vigente)
    {
        return false;
    }

    peer_registry_liberar_cpu_por_pid(registry, pid);
    return true;
}

bool scheduler_compactacion_en_curso(t_scheduler_state *scheduler)
{
    if (scheduler == NULL)
    {
        return false;
    }

    pthread_mutex_lock(&scheduler->mutex);
    bool en_curso = scheduler->compactacion_en_curso;
    pthread_mutex_unlock(&scheduler->mutex);
    return en_curso;
}

static void limpiar_pendientes_compactacion_sin_lock(t_scheduler_state *scheduler)
{
    if (scheduler == NULL || scheduler->compactacion_pendientes == NULL)
    {
        return;
    }

    while (!list_is_empty(scheduler->compactacion_pendientes))
    {
        t_compactacion_pendiente *pendiente = list_remove(scheduler->compactacion_pendientes, 0);
        destruir_compactacion_pendiente(pendiente);
    }
}

static bool agregar_pendiente_compactacion_sin_lock(t_scheduler_state *scheduler, uint32_t pid, uint32_t dispatch_generation)
{
    if (scheduler == NULL || scheduler->compactacion_pendientes == NULL)
    {
        return false;
    }

    t_compactacion_pendiente *pendiente = malloc(sizeof(*pendiente));
    if (pendiente == NULL)
    {
        return false;
    }

    pendiente->pid = pid;
    pendiente->dispatch_generation = dispatch_generation;
    list_add(scheduler->compactacion_pendientes, pendiente);
    return true;
}

static bool remover_pendiente_compactacion_sin_lock(t_scheduler_state *scheduler,
                                                    uint32_t pid,
                                                    uint32_t dispatch_generation)
{
    if (scheduler == NULL || scheduler->compactacion_pendientes == NULL)
    {
        return false;
    }

    for (int i = 0; i < list_size(scheduler->compactacion_pendientes); i++)
    {
        t_compactacion_pendiente *pendiente = list_get(scheduler->compactacion_pendientes, i);
        if (pendiente != NULL && pendiente->pid == pid &&
            (dispatch_generation == UINT32_MAX || pendiente->dispatch_generation == dispatch_generation))
        {
            t_compactacion_pendiente *removido = list_remove(scheduler->compactacion_pendientes, i);
            destruir_compactacion_pendiente(removido);
            return true;
        }
    }
    return false;
}

size_t scheduler_compactacion_solicitar_desalojos(t_scheduler_state *scheduler,
                                                  t_peer_registry *registry,
                                                  t_scheduler_interrupt_sender enviar_interrupcion,
                                                  void *ctx,
                                                  bool excluir_pid_actual,
                                                  uint32_t pid_actual)
{
    if (scheduler == NULL || registry == NULL || enviar_interrupcion == NULL)
    {
        return 0u;
    }

    pthread_mutex_lock(&scheduler->mutex);
    limpiar_pendientes_compactacion_sin_lock(scheduler);
    scheduler->compactacion_en_curso = true;

    size_t max_exec = scheduler->pcbs != NULL ? (size_t) list_size(scheduler->pcbs) : 0u;
    uint32_t *pids = max_exec > 0u ? calloc(max_exec, sizeof(*pids)) : NULL;
    uint32_t *generaciones = max_exec > 0u ? calloc(max_exec, sizeof(*generaciones)) : NULL;
    size_t cantidad = 0u;

    for (int i = 0; pids != NULL && generaciones != NULL && i < list_size(scheduler->pcbs); i++)
    {
        t_pcb *pcb = list_get(scheduler->pcbs, i);
        if (pcb != NULL && pcb->estado == ESTADO_EXEC && pcb->cpu_id != -1)
        {
            if (excluir_pid_actual && pcb->pid == pid_actual)
            {
                pcb_liberar_cpu(pcb);
                pcb->desalojo_prioridad_pendiente = false;
                transicionar_con_log_sin_lock(scheduler, pcb, ESTADO_READY);
                cola_pcb_encolar_frente(scheduler->cola_ready, pcb);
                sem_post(&scheduler->sem_ready);
                continue;
            }
            pids[cantidad] = pcb->pid;
            generaciones[cantidad] = pcb->dispatch_generation;
            agregar_pendiente_compactacion_sin_lock(scheduler, pcb->pid, pcb->dispatch_generation);
            cantidad++;
        }
    }
    pthread_mutex_unlock(&scheduler->mutex);

    size_t enviadas = 0u;
    if (excluir_pid_actual)
    {
        peer_registry_liberar_cpu_por_pid(registry, pid_actual);
    }
    for (size_t i = 0; i < cantidad; i++)
    {
        t_cpu_reserva cpu = {0};
        if (peer_registry_cpu_reserva_por_pid(registry, pids[i], &cpu) &&
            enviar_interrupcion(cpu.fd, OP_INTERRUMPIR, pids[i], SCHED_INT_COMPACTACION, ctx))
        {
            enviadas++;
        }
        else
        {
            pthread_mutex_lock(&scheduler->mutex);
            remover_pendiente_compactacion_sin_lock(scheduler, pids[i], generaciones[i]);
            pthread_mutex_unlock(&scheduler->mutex);
        }
    }

    free(pids);
    free(generaciones);
    return enviadas;
}

bool scheduler_registrar_desalojo_compactacion(t_scheduler_state *scheduler,
                                               t_peer_registry *registry,
                                               uint32_t pid,
                                               uint32_t dispatch_generation,
                                               bool *compactacion_lista_out)
{
    if (compactacion_lista_out != NULL)
    {
        *compactacion_lista_out = false;
    }
    if (scheduler == NULL || registry == NULL)
    {
        return false;
    }

    pthread_mutex_lock(&scheduler->mutex);
    t_pcb *pcb = buscar_pcb_sin_lock(scheduler, pid);
    bool pendiente = scheduler->compactacion_en_curso &&
                     remover_pendiente_compactacion_sin_lock(scheduler, pid, dispatch_generation);
    bool vigente = pendiente && pcb != NULL && pcb->estado == ESTADO_EXEC &&
                   (dispatch_generation == UINT32_MAX || pcb->dispatch_generation == dispatch_generation) &&
                   pcb->cpu_id != -1;
    if (vigente)
    {
        pcb_liberar_cpu(pcb);
        pcb->desalojo_prioridad_pendiente = false;
        transicionar_con_log_sin_lock(scheduler, pcb, ESTADO_READY);
        cola_pcb_encolar_frente(scheduler->cola_ready, pcb);
        sem_post(&scheduler->sem_ready);
    }
    bool lista = scheduler->compactacion_en_curso &&
                 (scheduler->compactacion_pendientes == NULL ||
                  list_is_empty(scheduler->compactacion_pendientes));
    pthread_mutex_unlock(&scheduler->mutex);

    if (!vigente)
    {
        return false;
    }

    peer_registry_liberar_cpu_por_pid(registry, pid);
    if (compactacion_lista_out != NULL)
    {
        *compactacion_lista_out = lista;
    }
    return true;
}

bool scheduler_compactacion_finalizar(t_scheduler_state *scheduler)
{
    if (scheduler == NULL)
    {
        return false;
    }

    pthread_mutex_lock(&scheduler->mutex);
    scheduler->compactacion_en_curso = false;
    limpiar_pendientes_compactacion_sin_lock(scheduler);
    pthread_mutex_unlock(&scheduler->mutex);
    return true;
}

size_t scheduler_finalizar_todos_por_bsod(t_scheduler_state *scheduler, t_peer_registry *registry)
{
    if (scheduler == NULL)
    {
        return 0u;
    }

    pthread_mutex_lock(&scheduler->mutex);
    size_t max_pcbs = scheduler->pcbs != NULL ? (size_t) list_size(scheduler->pcbs) : 0u;
    uint32_t *pids = max_pcbs > 0u ? calloc(max_pcbs, sizeof(*pids)) : NULL;
    size_t cantidad = 0u;

    limpiar_pendientes_compactacion_sin_lock(scheduler);
    scheduler->compactacion_en_curso = false;
    while (scheduler->memoria_pendientes != NULL && !list_is_empty(scheduler->memoria_pendientes))
    {
        destruir_memoria_pendiente(list_remove(scheduler->memoria_pendientes, 0));
    }

    for (int i = 0; pids != NULL && i < list_size(scheduler->pcbs); i++)
    {
        t_pcb *pcb = list_get(scheduler->pcbs, i);
        if (pcb == NULL || pcb->estado == ESTADO_EXIT)
        {
            continue;
        }

        pids[cantidad++] = pcb->pid;
        quitar_de_todas_las_colas_activas_sin_lock(scheduler, pcb->pid);
        pcb_liberar_cpu(pcb);
        pcb->desalojo_prioridad_pendiente = false;
        pcb->suspendido_desde_ms = 0;
        transicionar_con_log_sin_lock(scheduler, pcb, ESTADO_EXIT);
        cola_pcb_encolar(scheduler->cola_exit, pcb);
        char *log_fin = scheduler_log_formatear_finalizacion(pcb->pid, "BSOD");
        emitir_log_sin_lock(scheduler, log_fin);
        free(log_fin);
    }
    pthread_mutex_unlock(&scheduler->mutex);

    if (registry != NULL)
    {
        for (size_t i = 0; i < cantidad; i++)
        {
            peer_registry_liberar_cpu_por_pid(registry, pids[i]);
        }
    }
    free(pids);
    return cantidad;
}

size_t scheduler_recalcular_prioridades_mutex(t_scheduler_state *scheduler, t_mutex_table *mutex_table)
{
    if (scheduler == NULL || mutex_table == NULL)
    {
        return 0u;
    }

    pthread_mutex_lock(&scheduler->mutex);
    size_t max_cambios = scheduler->pcbs != NULL ? (size_t) list_size(scheduler->pcbs) : 0u;
    t_cambio_prioridad_mutex *cambios = max_cambios > 0u ? calloc(max_cambios, sizeof(*cambios)) : NULL;
    size_t cantidad_cambios = mutex_table_recalcular_herencias(mutex_table,
                                                               scheduler->pcbs,
                                                               cambios,
                                                               max_cambios);
    for (size_t i = 0; cambios != NULL && i < cantidad_cambios && i < max_cambios; i++)
    {
        char *log = scheduler_log_formatear_cambio_prioridad(cambios[i].pid,
                                                             cambios[i].prioridad_anterior,
                                                             cambios[i].prioridad_nueva);
        emitir_log_sin_lock(scheduler, log);
        free(log);
    }
    free(cambios);
    pthread_mutex_unlock(&scheduler->mutex);
    return cantidad_cambios;
}

t_pcb *scheduler_buscar_pcb(t_scheduler_state *scheduler, uint32_t pid)
{
    if (scheduler == NULL)
    {
        return NULL;
    }

    pthread_mutex_lock(&scheduler->mutex);
    t_pcb *pcb = buscar_pcb_sin_lock(scheduler, pid);
    pthread_mutex_unlock(&scheduler->mutex);
    return pcb;
}

uint32_t scheduler_siguiente_pid(t_scheduler_state *scheduler)
{
    if (scheduler == NULL)
    {
        return 0u;
    }

    pthread_mutex_lock(&scheduler->mutex);
    uint32_t siguiente = scheduler->siguiente_pid;
    pthread_mutex_unlock(&scheduler->mutex);
    return siguiente;
}

static size_t cantidad_cola(t_scheduler_state *scheduler, t_cola_pcb *cola)
{
    if (scheduler == NULL || cola == NULL)
    {
        return 0u;
    }

    pthread_mutex_lock(&scheduler->mutex);
    size_t cantidad = cola_pcb_cantidad(cola);
    pthread_mutex_unlock(&scheduler->mutex);
    return cantidad;
}

size_t scheduler_cantidad_new(t_scheduler_state *scheduler)
{
    return cantidad_cola(scheduler, scheduler != NULL ? scheduler->cola_new : NULL);
}

size_t scheduler_cantidad_ready(t_scheduler_state *scheduler)
{
    return cantidad_cola(scheduler, scheduler != NULL ? scheduler->cola_ready : NULL);
}

size_t scheduler_cantidad_block(t_scheduler_state *scheduler)
{
    return cantidad_cola(scheduler, scheduler != NULL ? scheduler->cola_block : NULL);
}

size_t scheduler_cantidad_susp_block(t_scheduler_state *scheduler)
{
    return cantidad_cola(scheduler, scheduler != NULL ? scheduler->cola_susp_block : NULL);
}

size_t scheduler_cantidad_susp_ready(t_scheduler_state *scheduler)
{
    return cantidad_cola(scheduler, scheduler != NULL ? scheduler->cola_susp_ready : NULL);
}

size_t scheduler_cantidad_exit(t_scheduler_state *scheduler)
{
    return cantidad_cola(scheduler, scheduler != NULL ? scheduler->cola_exit : NULL);
}
