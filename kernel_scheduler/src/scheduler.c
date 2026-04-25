#include "scheduler.h"
#include "io_scheduler.h"
#include "mutex_table.h"
#include "scheduler_log.h"

#include <pthread.h>
#include <stdlib.h>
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

static bool memoria_ok_sinop(t_scheduler_mem_op op, uint32_t pid, const char *path, void *ctx)
{
    (void) op;
    (void) pid;
    (void) path;
    (void) ctx;
    return true;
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
    if (cola == NULL || cola->elementos == NULL)
    {
        return false;
    }

    for (int i = 0; i < list_size(cola->elementos); i++)
    {
        t_pcb *pcb = list_get(cola->elementos, i);
        if (pcb != NULL && pcb->pid == pid)
        {
            list_remove(cola->elementos, i);
            return true;
        }
    }

    return false;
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

static t_pcb *crear_proceso(t_scheduler_state *scheduler, const char *path, int prioridad)
{
    pthread_mutex_lock(&scheduler->mutex);

    uint32_t pid = scheduler->siguiente_pid++;
    t_pcb *pcb = pcb_crear(pid, path, prioridad);
    bool creado = pcb != NULL && scheduler->enviar_memoria(SCHED_MEM_CREAR_PROCESO, pid, path, scheduler->memoria_ctx);

    if (creado)
    {
        list_add(scheduler->pcbs, pcb);
        cola_pcb_encolar(scheduler->cola_new, pcb);
        char *log_creacion = pcb_formatear_log_creacion(pcb);
        emitir_log_sin_lock(scheduler, log_creacion);
        free(log_creacion);
        sem_post(&scheduler->sem_new);
    }
    else if (pcb != NULL)
    {
        pcb_destruir(pcb);
        pcb = NULL;
        scheduler->siguiente_pid--;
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
    scheduler->cola_exit = cola_pcb_crear("EXIT");
    scheduler->enviar_memoria = enviar_memoria != NULL ? enviar_memoria : memoria_ok_sinop;
    scheduler->memoria_ctx = memoria_ctx;

    if (scheduler->pcbs == NULL || scheduler->cola_new == NULL || scheduler->cola_ready == NULL ||
        scheduler->cola_block == NULL || scheduler->cola_exit == NULL)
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
    cola_pcb_destruir(scheduler->cola_exit, false);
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
    bool ok = pcb != NULL && scheduler->enviar_memoria(SCHED_MEM_FINALIZAR_PROCESO, pid, NULL, scheduler->memoria_ctx);
    if (ok)
    {
        quitar_de_cola_si_esta(scheduler->cola_new, pid);
        quitar_de_cola_si_esta(scheduler->cola_ready, pid);
        quitar_de_cola_si_esta(scheduler->cola_block, pid);
        pcb_liberar_cpu(pcb);
        transicionar_con_log_sin_lock(scheduler, pcb, ESTADO_EXIT);
        cola_pcb_encolar(scheduler->cola_exit, pcb);
    }
    pthread_mutex_unlock(&scheduler->mutex);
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
        transicionar_con_log_sin_lock(scheduler, pcb, ESTADO_BLOCK);
        cola_pcb_encolar(scheduler->cola_block, pcb);
    }
    pthread_mutex_unlock(&scheduler->mutex);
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
    bool ok = pcb != NULL && pcb->estado == ESTADO_BLOCK;
    if (ok)
    {
        quitar_de_cola_si_esta(scheduler->cola_block, pid);
        transicionar_con_log_sin_lock(scheduler, pcb, ESTADO_READY);
        cola_pcb_encolar(scheduler->cola_ready, pcb);
        sem_post(&scheduler->sem_ready);
    }
    pthread_mutex_unlock(&scheduler->mutex);
    return ok;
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
        if (cola_pcb_cantidad(scheduler->cola_ready) == 0u)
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
        if (cola_pcb_cantidad(scheduler->cola_ready) == 0u)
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

size_t scheduler_cantidad_exit(t_scheduler_state *scheduler)
{
    return cantidad_cola(scheduler, scheduler != NULL ? scheduler->cola_exit : NULL);
}
