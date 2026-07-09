#include "configuracion.h"
#include "conexiones.h"
#include "globals.h"
#include "io_scheduler.h"
#include "memory_contract.h"
#include "mutex_table.h"
#include "scheduler.h"

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static pthread_mutex_t mutex_kernel_memory = PTHREAD_MUTEX_INITIALIZER;
static bool hay_pid_operacion_memoria_actual = false;
static uint32_t pid_operacion_memoria_actual = 0u;
static bool memoria_disponible_pendiente = false;

static void log_scheduler_runtime(const char *mensaje, void *ctx)
{
    (void) ctx;
    if (logger != NULL && mensaje != NULL)
    {
        log_info(logger, "%s", mensaje);
    }
}

static uint32_t parse_uint_default(const char *texto, uint32_t valor_default)
{
    return texto != NULL && texto[0] != '\0' ? (uint32_t) strtoul(texto, NULL, 10) : valor_default;
}

static t_conexiones_runtime runtime_kernel_memory_desde_globals(void)
{
    t_conexiones_planificacion algoritmo = CONEXIONES_PLANIFICACION_FIFO;
    if (scheduler_config.ALGORITMO_PLANIFICACION == PLANIFICACION_RR)
    {
        algoritmo = CONEXIONES_PLANIFICACION_RR;
    }
    else if (scheduler_config.ALGORITMO_PLANIFICACION == PLANIFICACION_CMN)
    {
        algoritmo = CONEXIONES_PLANIFICACION_CMN;
    }

    return (t_conexiones_runtime) {
        .scheduler = scheduler_core,
        .registry = peer_registry,
        .mutex_table = mutex_table_global,
        .io_scheduler = io_scheduler_global,
        .algoritmo = algoritmo,
        .quantum_ms = scheduler_config.RR_QUANTUM,
        .excluir_pid_actual_de_compactacion = hay_pid_operacion_memoria_actual,
        .pid_actual_en_memoria = pid_operacion_memoria_actual,
    };
}

static void procesar_memoria_disponible_pendiente(void)
{
    if (!memoria_disponible_pendiente)
    {
        return;
    }

    memoria_disponible_pendiente = false;
    t_buffer *buffer = buffer_crear(0u);
    if (buffer == NULL)
    {
        memoria_disponible_pendiente = true;
        return;
    }

    t_paquete *paquete = paquete_crear(OP_MEMORIA_DISPONIBLE, buffer);
    if (paquete == NULL)
    {
        buffer_destruir(buffer);
        memoria_disponible_pendiente = true;
        return;
    }

    t_conexiones_runtime runtime = runtime_kernel_memory_desde_globals();
    (void) conexiones_procesar_paquete_kernel_memory(&runtime, paquete);
    paquete_destruir(paquete);
}

/* Notificaciones de Kernel Memory que pueden llegar mientras este hilo espera
 * el resultado de una operacion sincronica. Se difieren para evitar reentrar
 * en mutex_kernel_memory (no recursivo) desde el mismo hilo, lo que produce
 * deadlock. Devuelve true si el paquete fue consumido. */
static bool diferir_notificacion_memoria(t_paquete *respuesta) {
    if (respuesta->codigo_operacion == OP_MEMORIA_DISPONIBLE) {
        memoria_disponible_pendiente = true;
        paquete_destruir(respuesta);
        return true;
    }

    if (respuesta->codigo_operacion == OP_FIN_COMPACTACION) {
        scheduler_compactacion_finalizar(scheduler_core);
        if (logger != NULL) {
            log_info(logger, "## Fin de compactación");
        }
        /* El reintento de des-suspension y la replanificacion NO pueden
         * ejecutarse aca: reintentar_desuspender() llama a enviar_memoria(),
         * que toma mutex_kernel_memory, ya tomado por este mismo hilo.
         * Se difieren via el mismo mecanismo que OP_MEMORIA_DISPONIBLE y se
         * procesan en procesar_memoria_disponible_pendiente() tras liberar
         * el mutex. */
        memoria_disponible_pendiente = true;
        paquete_destruir(respuesta);
        return true;
    }

    return false;
}

static t_scheduler_mem_result esperar_resultado_memoria_kernel(void)
{
    while (true)
    {
        t_paquete *respuesta = recibir_paquete(fd_kernel_memory);
        if (respuesta == NULL)
        {
            return SCHED_MEM_RESULT_ERROR;
        }

        if (respuesta->codigo_operacion == OP_RESULTADO_OPERACION_MEMORIA)
        {
            if (respuesta->buffer != NULL)
            {
                respuesta->buffer->offset = 0;
            }
            t_scheduler_mem_result resultado =
                respuesta->buffer != NULL && respuesta->buffer->size >= sizeof(uint32_t) ?
                (t_scheduler_mem_result) buffer_leer_uint32(respuesta->buffer) :
                SCHED_MEM_RESULT_ERROR;
            paquete_destruir(respuesta);
            return resultado;
        }

        if (diferir_notificacion_memoria(respuesta)) {
            continue;
        }

        bool corrupcion_memoria = respuesta->codigo_operacion == OP_CORRUPCION_MEMORIA;
        t_conexiones_runtime runtime = runtime_kernel_memory_desde_globals();
        bool procesado = conexiones_procesar_paquete_kernel_memory(&runtime, respuesta);
        paquete_destruir(respuesta);
        if (!procesado || corrupcion_memoria)
        {
            return SCHED_MEM_RESULT_ERROR;
        }
    }
}

static t_scheduler_mem_result ejecutar_operacion_memoria_kernel_resultado(t_scheduler_mem_op op,
                                                                          uint32_t pid,
                                                                          uint32_t direccion_o_segmento,
                                                                          uint32_t cantidad,
                                                                          const void *datos,
                                                                          uint32_t datos_size)
{
    if (!memory_contract_enviar_operacion(fd_kernel_memory,
                                          op,
                                          pid,
                                          direccion_o_segmento,
                                          cantidad,
                                          datos,
                                          datos_size))
    {
        return SCHED_MEM_RESULT_ERROR;
    }
    return esperar_resultado_memoria_kernel();
}

/* Ultimo resultado detallado de una operacion de memoria del hilo actual.
 * Permite que el llamador (syscalls.c) distinga OUT_OF_MEMORY de un error
 * generico sin cambiar la firma bool del callback enviar_memoria.
 * Es thread-local: cada hilo de syscall lee el resultado de SU llamada. */
static __thread t_scheduler_mem_result ultimo_resultado_memoria_hilo = SCHED_MEM_RESULT_OK;

t_scheduler_mem_result scheduler_ultimo_resultado_memoria(void)
{
    return ultimo_resultado_memoria_hilo;
}

static bool enviar_memoria_kernel(t_scheduler_mem_op op, uint32_t pid, const char *path, void *ctx)
{
    (void) ctx;
    ultimo_resultado_memoria_hilo = SCHED_MEM_RESULT_OK;
    if (op == SCHED_MEM_ALLOC || op == SCHED_MEM_FREE)
    {
        char *separador = path != NULL ? strchr(path, ':') : NULL;
        uint32_t segmento = parse_uint_default(path, 0u);
        uint32_t tamanio = separador != NULL ? parse_uint_default(separador + 1, 0u) : 0u;
        pthread_mutex_lock(&mutex_kernel_memory);
        hay_pid_operacion_memoria_actual = true;
        pid_operacion_memoria_actual = pid;
        ultimo_resultado_memoria_hilo =
            ejecutar_operacion_memoria_kernel_resultado(op, pid, segmento, tamanio, NULL, 0u);
        bool ok = ultimo_resultado_memoria_hilo == SCHED_MEM_RESULT_OK;
        hay_pid_operacion_memoria_actual = false;
        pthread_mutex_unlock(&mutex_kernel_memory);
        procesar_memoria_disponible_pendiente();
        return ok;
    }

    if (op == SCHED_MEM_SUSPENDER_PROCESO || op == SCHED_MEM_DESUSPENDER_PROCESO)
    {
        pthread_mutex_lock(&mutex_kernel_memory);
        bool ok = ejecutar_operacion_memoria_kernel_resultado(op, pid, 0u, 0u, NULL, 0u) ==
                  SCHED_MEM_RESULT_OK;
        pthread_mutex_unlock(&mutex_kernel_memory);
        procesar_memoria_disponible_pendiente();
        return ok;
    }

    t_op_code codigo = op == SCHED_MEM_CREAR_PROCESO ? OP_CREAR_PROCESO : OP_FINALIZAR_PROCESO;
    uint32_t len_path = path != NULL ? (uint32_t) strlen(path) : 0u;
    uint32_t size = sizeof(uint32_t) + (op == SCHED_MEM_CREAR_PROCESO ? sizeof(uint32_t) + len_path : 0u);
    t_buffer *buffer = buffer_crear(size);
    if (buffer == NULL)
    {
        return false;
    }
    buffer_agregar_uint32(buffer, pid);
    if (op == SCHED_MEM_CREAR_PROCESO)
    {
        buffer_agregar_string(buffer, len_path, (char *) path);
    }
    t_paquete *paquete = paquete_crear(codigo, buffer);
    if (paquete == NULL)
    {
        buffer_destruir(buffer);
        return false;
    }
    pthread_mutex_lock(&mutex_kernel_memory);
    enviar_paquete(paquete, fd_kernel_memory);
    paquete_destruir(paquete);
    bool ok = op != SCHED_MEM_CREAR_PROCESO ||
              esperar_resultado_memoria_kernel() == SCHED_MEM_RESULT_OK;
    pthread_mutex_unlock(&mutex_kernel_memory);
    procesar_memoria_disponible_pendiente();
    return ok;
}

static t_scheduler_mem_result leer_memoria_kernel(uint32_t pid,
                                                  uint32_t direccion,
                                                  uint32_t cantidad,
                                                  char **contenido_out,
                                                  void *ctx)
{
    (void) ctx;
    if (contenido_out != NULL)
    {
        *contenido_out = NULL;
    }
    pthread_mutex_lock(&mutex_kernel_memory);
    hay_pid_operacion_memoria_actual = true;
    pid_operacion_memoria_actual = pid;

    t_scheduler_mem_result resultado = memory_contract_enviar_operacion(fd_kernel_memory,
                                                                        SCHED_MEM_READ,
                                                                        pid,
                                                                        direccion,
                                                                        cantidad,
                                                                        NULL,
                                                                        0u) ?
                                       SCHED_MEM_RESULT_OK : SCHED_MEM_RESULT_ERROR;
    char *contenido = NULL;
    while (resultado == SCHED_MEM_RESULT_OK)
    {
        t_paquete *respuesta = recibir_paquete(fd_kernel_memory);
        if (respuesta == NULL)
        {
            resultado = SCHED_MEM_RESULT_ERROR;
            break;
        }

        if (respuesta->codigo_operacion == OP_LEER_MEMORIA)
        {
            uint32_t len = 0u;
            contenido = buffer_leer_string(respuesta->buffer, &len);
            if (len < cantidad)
            {
                char *ajustado = realloc(contenido, (size_t)cantidad + 1u);
                if (ajustado != NULL)
                {
                    contenido = ajustado;
                    memset(contenido + len, 0, cantidad - len + 1u);
                }
            }
            paquete_destruir(respuesta);
            break;
        }

        if (respuesta->codigo_operacion == OP_RESULTADO_OPERACION_MEMORIA)
        {
            if (respuesta->buffer != NULL)
            {
                respuesta->buffer->offset = 0;
            }
            resultado = respuesta->buffer != NULL && respuesta->buffer->size >= sizeof(uint32_t) ?
                        (t_scheduler_mem_result) buffer_leer_uint32(respuesta->buffer) :
                        SCHED_MEM_RESULT_ERROR;
            paquete_destruir(respuesta);
            break;
        }

        if (diferir_notificacion_memoria(respuesta)) {
            continue;
        }

        bool corrupcion_memoria = respuesta->codigo_operacion == OP_CORRUPCION_MEMORIA;
        t_conexiones_runtime runtime = runtime_kernel_memory_desde_globals();
        bool procesado = conexiones_procesar_paquete_kernel_memory(&runtime, respuesta);
        paquete_destruir(respuesta);
        if (!procesado || corrupcion_memoria)
        {
            resultado = SCHED_MEM_RESULT_ERROR;
            break;
        }
    }

    hay_pid_operacion_memoria_actual = false;
    pthread_mutex_unlock(&mutex_kernel_memory);
    procesar_memoria_disponible_pendiente();
    if (contenido_out != NULL)
    {
        *contenido_out = resultado == SCHED_MEM_RESULT_OK ? contenido : NULL;
        if (resultado == SCHED_MEM_RESULT_OK && *contenido_out == NULL)
        {
            resultado = SCHED_MEM_RESULT_ERROR;
        }
    }
    else
    {
        free(contenido);
    }
    return resultado;
}

static t_scheduler_mem_result escribir_memoria_kernel(uint32_t pid,
                                                      uint32_t direccion,
                                                      const void *datos,
                                                      uint32_t cantidad,
                                                      void *ctx)
{
    (void) ctx;
    pthread_mutex_lock(&mutex_kernel_memory);
    hay_pid_operacion_memoria_actual = true;
    pid_operacion_memoria_actual = pid;
    t_scheduler_mem_result resultado =
        ejecutar_operacion_memoria_kernel_resultado(SCHED_MEM_WRITE, pid, direccion, cantidad, datos, cantidad);
    hay_pid_operacion_memoria_actual = false;
    pthread_mutex_unlock(&mutex_kernel_memory);
    procesar_memoria_disponible_pendiente();
    return resultado;
}

static t_scheduler_algoritmo algoritmo_scheduler_desde_config(void)
{
    switch (scheduler_config.ALGORITMO_PLANIFICACION)
    {
        case PLANIFICACION_RR: return SCHED_PLANIFICACION_RR;
        case PLANIFICACION_CMN: return SCHED_PLANIFICACION_CMN;
        case PLANIFICACION_FIFO:
        default: return SCHED_PLANIFICACION_FIFO;
    }
}

static bool configurar_planificacion_scheduler(t_scheduler_state *scheduler)
{
    t_scheduler_algoritmo_cola *algoritmos = NULL;
    if (scheduler_config.ALGORITMO_PLANIFICACION == PLANIFICACION_CMN)
    {
        algoritmos = calloc(scheduler_config.CANTIDAD_COLAS, sizeof(*algoritmos));
        if (algoritmos == NULL)
        {
            return false;
        }
        for (size_t i = 0; i < scheduler_config.CANTIDAD_COLAS; i++)
        {
            algoritmos[i] = scheduler_config.QUEUES_ALGORITHMS_PARSEADOS[i] == COLA_PLANIFICACION_RR ?
                            SCHED_COLA_RR : SCHED_COLA_FIFO;
        }
    }

    bool ok = scheduler_configurar_planificacion(scheduler,
                                                 algoritmo_scheduler_desde_config(),
                                                 algoritmos,
                                                 scheduler_config.CANTIDAD_COLAS,
                                                 scheduler_config.RR_QUANTUM,
                                                 scheduler_config.QUEUE_PREEMPTION);
    free(algoritmos);
    return ok;
}

static bool enviar_io_sleep(int fd_io, uint32_t pid, uint32_t milisegundos, void *ctx)
{
    (void) ctx;
    t_buffer *buffer = buffer_crear(sizeof(uint32_t) * 2u);
    buffer_agregar_uint32(buffer, pid);
    buffer_agregar_uint32(buffer, milisegundos);
    t_paquete *paquete = paquete_crear(OP_EJECUTAR_IO, buffer);
    enviar_paquete(paquete, fd_io);
    paquete_destruir(paquete);
    return true;
}

static bool enviar_io_stdin(int fd_io, uint32_t pid, uint32_t cantidad, void *ctx)
{
    (void) ctx;
    t_buffer *buffer = buffer_crear(sizeof(uint32_t) * 2u);
    buffer_agregar_uint32(buffer, pid);
    buffer_agregar_uint32(buffer, cantidad);
    t_paquete *paquete = paquete_crear(OP_EJECUTAR_IO, buffer);
    enviar_paquete(paquete, fd_io);
    paquete_destruir(paquete);
    return true;
}

static bool enviar_io_stdout(int fd_io, uint32_t pid, const char *contenido, uint32_t cantidad, void *ctx)
{
    (void) ctx;
    t_buffer *buffer = buffer_crear(sizeof(uint32_t) + sizeof(uint32_t) + cantidad);
    buffer_agregar_uint32(buffer, pid);
    buffer_agregar_string(buffer, cantidad, (char *) (contenido != NULL ? contenido : ""));
    t_paquete *paquete = paquete_crear(OP_EJECUTAR_IO, buffer);
    enviar_paquete(paquete, fd_io);
    paquete_destruir(paquete);
    return true;
}

static bool validar_argumentos(int argc, char *argv[])
{
    if (argc != 3)
    {
        fprintf(stderr, "Uso: %s [config_path] [initial_process_path]\n", argv[0]);
        return false;
    }

    if (argv[1][0] == '\0' || argv[2][0] == '\0')
    {
        fprintf(stderr, "Error: config_path e initial_process_path son obligatorios\n");
        return false;
    }

    return true;
}

int main(int argc, char *argv[])
{
    if (!validar_argumentos(argc, argv))
    {
        return EXIT_FAILURE;
    }

    if (!inicializar_configuracion(argv[1]))
    {
        return EXIT_FAILURE;
    }

    if (!inicializar_globals(argv[2]))
    {
        liberar_configuracion();
        return EXIT_FAILURE;
    }

    log_info(logger, "Kernel Scheduler inicializando...");

    if (!conectar_kernel_memory())
    {
        liberar_globals();
        liberar_configuracion();
        return EXIT_FAILURE;
    }

    scheduler_core = scheduler_crear(enviar_memoria_kernel, NULL);
    if (scheduler_core != NULL)
    {
        scheduler_set_log_sink(scheduler_core, log_scheduler_runtime, NULL);
        if (!configurar_planificacion_scheduler(scheduler_core))
        {
            liberar_globals();
            liberar_configuracion();
            return EXIT_FAILURE;
        }
        scheduler_configurar_suspension(scheduler_core, scheduler_config.SUSPENSION_TIMEOUT);
    }
    mutex_table_global = mutex_table_crear();
    io_scheduler_global = io_scheduler_crear(scheduler_core,
                                             peer_registry,
                                             enviar_io_sleep,
                                             enviar_io_stdin,
                                             enviar_io_stdout,
                                             NULL,
                                             leer_memoria_kernel,
                                             escribir_memoria_kernel,
                                             NULL);
    io_scheduler_set_mutex_table(io_scheduler_global, mutex_table_global);
    if (scheduler_core == NULL || mutex_table_global == NULL || io_scheduler_global == NULL)
    {
        liberar_globals();
        liberar_configuracion();
        return EXIT_FAILURE;
    }

    t_pcb *pid0 = scheduler_crear_proceso_inicial(scheduler_core, ruta_proceso_inicial, 0);
    if (pid0 == NULL || scheduler_admitir_siguiente_new(scheduler_core) == NULL)
    {
        liberar_globals();
        liberar_configuracion();
        return EXIT_FAILURE;
    }

    if (!iniciar_servidor_scheduler())
    {
        liberar_globals();
        liberar_configuracion();
        return EXIT_FAILURE;
    }

    esperar_servidor_scheduler();

    liberar_globals();
    liberar_configuracion();
    return EXIT_SUCCESS;
}