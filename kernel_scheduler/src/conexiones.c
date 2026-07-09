#include "conexiones.h"

#include "configuracion.h"
#include "globals.h"
#include "io_scheduler.h"
#include "mutex_table.h"
#include "scheduler_log.h"
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>

#define CPU_IDENTIFICACION_TIMEOUT_MS 5000
#define IO_IDENTIFICACION_TIMEOUT_MS 5000
#define PEER_DESCONEXION_POLL_TIMEOUT_MS 100

typedef enum
{
    PEER_NO_REGISTRADO = 0,
    PEER_CPU_REGISTRADO,
    PEER_IO_REGISTRADO,
} t_peer_registrado_tipo;

typedef struct
{
    int fd_cliente;
} t_peer_thread_args;

typedef struct
{
    t_peer_registrado_tipo tipo;
    uint32_t cpu_runtime_id;
    char *cpu_id;
    t_tipo_io_sched io_tipo;
} t_peer_registrado;

static bool enviar_dispatch_socket(int cpu_fd, t_op_code op, uint32_t pid, uint32_t dispatch_generation, void *ctx);
static bool enviar_interrupcion_socket(int cpu_fd, t_op_code op, uint32_t pid, uint32_t motivo, void *ctx);
static void replanificar_cpu(t_conexiones_runtime *runtime);

static bool reanudar_syscall_continua(t_conexiones_runtime *runtime, int fd_cpu, uint32_t pid)
{
    if (runtime == NULL || runtime->scheduler == NULL)
    {
        return false;
    }

    t_pcb *pcb = scheduler_buscar_pcb(runtime->scheduler, pid);
    if (pcb == NULL || pcb->estado != ESTADO_EXEC)
    {
        return false;
    }

    t_scheduler_dispatch_sender enviar_dispatch = runtime->enviar_dispatch != NULL ?
                                                   runtime->enviar_dispatch : enviar_dispatch_socket;
    return enviar_dispatch(fd_cpu, OP_DISPATCH, pid, pcb->dispatch_generation, runtime->dispatch_ctx);
}

static bool recibir_paquete_con_timeout(int fd, int timeout_ms, t_paquete **paquete)
{
    fd_set readfds;
    struct timeval timeout;

    FD_ZERO(&readfds);
    FD_SET(fd, &readfds);

    timeout.tv_sec = timeout_ms / 1000;
    timeout.tv_usec = (timeout_ms % 1000) * 1000;

    int ready = select(fd + 1, &readfds, NULL, NULL, &timeout);
    if (ready <= 0)
    {
        *paquete = NULL;
        return false;
    }

    *paquete = recibir_paquete(fd);
    return *paquete != NULL;
}

static t_conexiones_runtime runtime_desde_globals(void)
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
        .enviar_dispatch = enviar_dispatch_socket,
        .dispatch_ctx = NULL,
        .enviar_interrupcion = enviar_interrupcion_socket,
        .interrupcion_ctx = NULL,
    };
}

static bool enviar_dispatch_socket(int cpu_fd, t_op_code op, uint32_t pid, uint32_t dispatch_generation, void *ctx)
{
    (void) ctx;
    t_buffer *buffer = buffer_crear(sizeof(uint32_t) * 2u);
    if (buffer == NULL)
    {
        return false;
    }
    buffer_agregar_uint32(buffer, pid);
    buffer_agregar_uint32(buffer, dispatch_generation);
    t_paquete *paquete = paquete_crear(op, buffer);
    if (paquete == NULL)
    {
        buffer_destruir(buffer);
        return false;
    }
    enviar_paquete(paquete, cpu_fd);
    paquete_destruir(paquete);
    return true;
}

static bool enviar_interrupcion_socket(int cpu_fd, t_op_code op, uint32_t pid, uint32_t motivo, void *ctx)
{
    (void) ctx;
    t_buffer *buffer = buffer_crear(sizeof(uint32_t) * 2u);
    if (buffer == NULL)
    {
        return false;
    }
    buffer_agregar_uint32(buffer, pid);
    buffer_agregar_uint32(buffer, motivo);
    t_paquete *paquete = paquete_crear(op, buffer);
    if (paquete == NULL)
    {
        buffer_destruir(buffer);
        return false;
    }
    enviar_paquete(paquete, cpu_fd);
    paquete_destruir(paquete);
    return true;
}

static bool enviar_confirmacion_desalojo_compactacion(t_peer_registry *registry)
{
    if (registry == NULL)
    {
        return false;
    }

    int fd_memoria = peer_registry_get_kernel_memory_fd(registry);
    if (fd_memoria == -1)
    {
        return false;
    }

    t_buffer *buffer = buffer_crear(0u);
    if (buffer == NULL)
    {
        return false;
    }
    t_paquete *paquete = paquete_crear(OP_CONFIRMAR_DESALOJO_COMPACTACION, buffer);
    if (paquete == NULL)
    {
        buffer_destruir(buffer);
        return false;
    }

    enviar_paquete(paquete, fd_memoria);
    paquete_destruir(paquete);
    return true;
}

static void replanificar_cpu(t_conexiones_runtime *runtime)
{
    if (runtime == NULL || runtime->scheduler == NULL || runtime->registry == NULL)
    {
        return;
    }
    if (scheduler_compactacion_en_curso(runtime->scheduler))
    {
        return;
    }

    t_scheduler_dispatch_sender enviar_dispatch = runtime->enviar_dispatch != NULL ?
                                                   runtime->enviar_dispatch : enviar_dispatch_socket;
    t_scheduler_interrupt_sender enviar_interrupcion = runtime->enviar_interrupcion != NULL ?
                                                       runtime->enviar_interrupcion : enviar_interrupcion_socket;
    if (runtime->algoritmo == CONEXIONES_PLANIFICACION_CMN)
    {
        t_scheduler_desalojo_prioridad desalojo = {0};
        if (scheduler_cmn_solicitar_desalojo_prioritario(runtime->scheduler,
                                                        runtime->registry,
                                                        enviar_interrupcion,
                                                        runtime->interrupcion_ctx,
                                                        &desalojo) &&
            logger != NULL)
        {
            char *log_desalojo = scheduler_log_formatear_desalojo_prioridad(desalojo.pid_desalojado,
                                                                            desalojo.prioridad_desalojado,
                                                                            desalojo.pid_nuevo,
                                                                            desalojo.prioridad_nueva);
            if (log_desalojo != NULL)
            {
                log_info(logger, "%s", log_desalojo);
                free(log_desalojo);
            }
        }

        scheduler_dispatch_cmn(runtime->scheduler,
                               runtime->registry,
                               enviar_dispatch,
                               runtime->dispatch_ctx,
                               enviar_interrupcion,
                               runtime->interrupcion_ctx);
        return;
    }

    if (runtime->algoritmo == CONEXIONES_PLANIFICACION_RR)
    {
        scheduler_dispatch_rr(runtime->scheduler,
                              runtime->registry,
                              enviar_dispatch,
                              runtime->dispatch_ctx,
                              runtime->quantum_ms,
                              enviar_interrupcion,
                              runtime->interrupcion_ctx);
    }
    else
    {
        scheduler_dispatch_fifo(runtime->scheduler,
                                runtime->registry,
                                enviar_dispatch,
                                runtime->dispatch_ctx);
    }
}

static void despachar_io_de_syscall(t_conexiones_runtime *runtime, t_scheduler_syscall_tipo tipo)
{
    if (runtime == NULL || runtime->io_scheduler == NULL)
    {
        return;
    }

    switch (tipo)
    {
        case SCHED_SYSCALL_SLEEP:
            io_scheduler_despachar_disponibles(runtime->io_scheduler, IO_SLEEP);
            break;
        case SCHED_SYSCALL_STDIN:
            io_scheduler_despachar_disponibles(runtime->io_scheduler, IO_STDIN);
            break;
        case SCHED_SYSCALL_STDOUT:
            io_scheduler_despachar_disponibles(runtime->io_scheduler, IO_STDOUT);
            break;
        default:
            break;
    }
}

static char **liberar_parametros(char **parametros, uint32_t cantidad)
{
    if (parametros == NULL)
    {
        return NULL;
    }
    for (uint32_t i = 0; i < cantidad; i++)
    {
        free(parametros[i]);
    }
    free(parametros);
    return NULL;
}

static bool leer_syscall(t_paquete *paquete, t_scheduler_syscall_request *request, char ***parametros_out)
{
    if (paquete == NULL || paquete->buffer == NULL || request == NULL || parametros_out == NULL ||
        paquete->buffer->size < sizeof(uint32_t) * 3u)
    {
        return false;
    }

    paquete->buffer->offset = 0;
    uint32_t pid = buffer_leer_uint32(paquete->buffer);
    uint32_t tipo = buffer_leer_uint32(paquete->buffer);
    uint32_t cantidad = buffer_leer_uint32(paquete->buffer);
    char **parametros = NULL;
    if (cantidad > 0u)
    {
        parametros = calloc(cantidad, sizeof(char *));
        if (parametros == NULL)
        {
            return false;
        }
    }

    for (uint32_t i = 0; i < cantidad; i++)
    {
        uint32_t largo = 0;
        parametros[i] = buffer_leer_string(paquete->buffer, &largo);
        if (parametros[i] == NULL)
        {
            liberar_parametros(parametros, cantidad);
            return false;
        }
    }

    request->pid = pid;
    request->tipo = (t_scheduler_syscall_tipo) tipo;
    request->cantidad_parametros = cantidad;
    request->parametros = (const char **) parametros;
    *parametros_out = parametros;
    return true;
}

static bool paquete_leer_pid_motivo_generacion(t_paquete *paquete, uint32_t *pid, uint32_t *motivo, uint32_t *dispatch_generation)
{
    if (paquete == NULL || paquete->buffer == NULL || paquete->buffer->size < sizeof(uint32_t))
    {
        return false;
    }
    paquete->buffer->offset = 0;
    *pid = buffer_leer_uint32(paquete->buffer);
    *motivo = paquete->buffer->size >= sizeof(uint32_t) * 2u ? buffer_leer_uint32(paquete->buffer) : 0u;
    *dispatch_generation = paquete->buffer->size >= sizeof(uint32_t) * 3u ? buffer_leer_uint32(paquete->buffer) : UINT32_MAX;
    return true;
}

bool conexiones_procesar_paquete_cpu(t_conexiones_runtime *runtime, int fd_cpu, t_paquete *paquete)
{
    (void) fd_cpu;
    if (runtime == NULL || runtime->scheduler == NULL || paquete == NULL)
    {
        return false;
    }

    switch (paquete->codigo_operacion)
    {
        case OP_SYSCALL:
        {
            paquete->buffer->offset = 0;
            t_scheduler_syscall_request request = {0};
            char **parametros = NULL;
            if (!leer_syscall(paquete, &request, &parametros))
            {
                return false;
            }

            /*
             * Guardar dispatch_generation antes de procesar la syscall.
             * Si durante el procesamiento ocurre compactación, el PID excluido
             * es re-despachado por replanificar_cpu (dispatch_generation se
             * incrementa). Comparando después evitamos enviar un OP_DISPATCH
             * duplicado desde reanudar_syscall_continua (BUG-7).
             */
            t_pcb *pcb_pre = scheduler_buscar_pcb(runtime->scheduler, request.pid);
            uint32_t gen_pre = pcb_pre != NULL ? pcb_pre->dispatch_generation : 0u;

            char *log_finalizacion = NULL;
            t_scheduler_syscall_resultado resultado = scheduler_atender_syscall_con_recursos(runtime->scheduler,
                                                                                            runtime->registry,
                                                                                            runtime->mutex_table,
                                                                                            runtime->io_scheduler,
                                                                                            &request,
                                                                                            &log_finalizacion);
            if (logger != NULL)
            {
                char *log_syscall = scheduler_log_formatear_syscall(request.pid, scheduler_syscall_nombre(request.tipo));
                if (log_syscall != NULL)
                {
                    log_info(logger, "%s", log_syscall);
                    free(log_syscall);
                }
                if (log_finalizacion != NULL)
                {
                    log_info(logger, "%s", log_finalizacion);
                }
            }
            free(log_finalizacion);
            if (resultado == SCHED_SYSCALL_BLOQUEA)
            {
                despachar_io_de_syscall(runtime, request.tipo);
            }
            if (resultado == SCHED_SYSCALL_CONTINUA)
            {
                t_pcb *pcb_post = scheduler_buscar_pcb(runtime->scheduler, request.pid);
                bool ya_despachado = pcb_post != NULL &&
                                     pcb_post->estado == ESTADO_EXEC &&
                                     pcb_post->dispatch_generation != gen_pre;
                if (!ya_despachado && !reanudar_syscall_continua(runtime, fd_cpu, request.pid))
                {
                    liberar_parametros(parametros, request.cantidad_parametros);
                    return false;
                }
            }
            if (resultado == SCHED_SYSCALL_CONTINUA || resultado == SCHED_SYSCALL_BLOQUEA || resultado == SCHED_SYSCALL_FINALIZA)
            {
                replanificar_cpu(runtime);
            }
            liberar_parametros(parametros, request.cantidad_parametros);
            return resultado != SCHED_SYSCALL_ERROR;
        }

        case OP_PROCESO_DESALOJADO:
        {
            paquete->buffer->offset = 0;
            uint32_t pid = 0;
            uint32_t motivo = 0;
            uint32_t dispatch_generation = 0;
            if (!paquete_leer_pid_motivo_generacion(paquete, &pid, &motivo, &dispatch_generation))
            {
                return false;
            }
            if ((runtime->algoritmo == CONEXIONES_PLANIFICACION_RR ||
                 runtime->algoritmo == CONEXIONES_PLANIFICACION_CMN) &&
                motivo == SCHED_INT_FIN_QUANTUM)
            {
                char *log_desalojo = NULL;
                bool ok = dispatch_generation != UINT32_MAX &&
                          scheduler_registrar_desalojo_quantum(runtime->scheduler,
                                                               runtime->registry,
                                                               pid,
                                                               dispatch_generation,
                                                               &log_desalojo);
                if (ok && logger != NULL && log_desalojo != NULL)
                {
                    log_info(logger, "%s", log_desalojo);
                }
                free(log_desalojo);
                if (ok)
                {
                    replanificar_cpu(runtime);
                }
                return ok;
            }
            if (motivo == SCHED_INT_COMPACTACION)
            {
                bool compactacion_lista = false;
                bool ok = scheduler_registrar_desalojo_compactacion(runtime->scheduler,
                                                                    runtime->registry,
                                                                    pid,
                                                                    dispatch_generation,
                                                                    &compactacion_lista);
                if (ok && compactacion_lista)
                {
                    enviar_confirmacion_desalojo_compactacion(runtime->registry);
                }
                return ok;
            }
            if (runtime->algoritmo == CONEXIONES_PLANIFICACION_CMN && motivo == SCHED_INT_DESALOJO_PRIORIDAD)
            {
                bool ok = dispatch_generation != UINT32_MAX &&
                          scheduler_registrar_desalojo_prioridad(runtime->scheduler,
                                                                 runtime->registry,
                                                                 pid,
                                                                 dispatch_generation);
                if (ok)
                {
                    replanificar_cpu(runtime);
                }
                return ok;
            }
            char *log_finalizacion = NULL;
            bool ok = scheduler_finalizar_proceso_con_recursos(runtime->scheduler,
                                                               runtime->registry,
                                                               runtime->mutex_table,
                                                               runtime->io_scheduler,
                                                               pid,
                                                               "DESALOJO",
                                                               &log_finalizacion);
            if (ok)
            {
                replanificar_cpu(runtime);
            }
            free(log_finalizacion);
            return ok;
        }

        case OP_PROCESO_FINALIZADO:
        case OP_SEG_FAULT:
        {
            paquete->buffer->offset = 0;
            uint32_t pid = 0;
            uint32_t motivo = 0;
            uint32_t dispatch_generation = 0;
            if (!paquete_leer_pid_motivo_generacion(paquete, &pid, &motivo, &dispatch_generation))
            {
                return false;
            }
            const char *motivo_texto = paquete->codigo_operacion == OP_SEG_FAULT ? "SEG_FAULT" : (motivo == 0u ? "SUCCESS" : "ERROR");
            char *log_finalizacion = NULL;
            bool ok = scheduler_finalizar_proceso_con_recursos(runtime->scheduler,
                                                               runtime->registry,
                                                               runtime->mutex_table,
                                                               runtime->io_scheduler,
                                                               pid,
                                                               motivo_texto,
                                                               &log_finalizacion);
            if (logger != NULL && log_finalizacion != NULL)
            {
                log_info(logger, "%s", log_finalizacion);
            }
            free(log_finalizacion);
            if (ok)
            {
                replanificar_cpu(runtime);
            }
            return ok;
        }

        default:
            return false;
    }
}

bool conexiones_procesar_paquete_io(t_conexiones_runtime *runtime, int fd_io, t_paquete *paquete)
{
    if (runtime == NULL || runtime->io_scheduler == NULL || paquete == NULL || paquete->codigo_operacion != OP_IO_FINALIZADA ||
        paquete->buffer == NULL || paquete->buffer->size < sizeof(uint32_t))
    {
        return false;
    }

    paquete->buffer->offset = 0;
    uint32_t pid = buffer_leer_uint32(paquete->buffer);
    uint32_t cantidad = paquete->buffer->size > sizeof(uint32_t) ? paquete->buffer->size - sizeof(uint32_t) : 0u;
    const void *datos = cantidad > 0u ? (char *) paquete->buffer->stream + paquete->buffer->offset : NULL;
    char *log_fin = NULL;
    bool ok = io_scheduler_completar(runtime->io_scheduler, fd_io, pid, datos, cantidad, &log_fin);
    if (logger != NULL && log_fin != NULL)
    {
        log_info(logger, "%s", log_fin);
    }
    free(log_fin);
    if (ok)
    {
        io_scheduler_despachar_disponibles(runtime->io_scheduler, IO_SLEEP);
        io_scheduler_despachar_disponibles(runtime->io_scheduler, IO_STDIN);
        io_scheduler_despachar_disponibles(runtime->io_scheduler, IO_STDOUT);
        scheduler_reintentar_desuspender(runtime->scheduler);
        replanificar_cpu(runtime);
    }
    return ok;
}

bool conexiones_procesar_paquete_kernel_memory(t_conexiones_runtime *runtime, t_paquete *paquete)
{
    if (runtime == NULL || runtime->scheduler == NULL || paquete == NULL)
    {
        return false;
    }

    switch (paquete->codigo_operacion)
    {
        case OP_PEDIDO_COMPACTACION:
        {
            if (logger != NULL)
            {
                log_info(logger, "## Inicio de compactación");
            }
            t_scheduler_interrupt_sender enviar_interrupcion = runtime->enviar_interrupcion != NULL ?
                                                               runtime->enviar_interrupcion : enviar_interrupcion_socket;
            size_t desalojos = scheduler_compactacion_solicitar_desalojos(runtime->scheduler,
                                                                          runtime->registry,
                                                                          enviar_interrupcion,
                                                                          runtime->interrupcion_ctx,
                                                                          runtime->excluir_pid_actual_de_compactacion,
                                                                          runtime->pid_actual_en_memoria);
            if (desalojos == 0u)
            {
                enviar_confirmacion_desalojo_compactacion(runtime->registry);
            }
            return true;
        }

        case OP_FIN_COMPACTACION:
            scheduler_compactacion_finalizar(runtime->scheduler);
            scheduler_reintentar_memoria_pendiente(runtime->scheduler,
                                                   runtime->registry,
                                                   runtime->mutex_table,
                                                   runtime->io_scheduler);
            scheduler_reintentar_desuspender(runtime->scheduler);
            if (logger != NULL)
            {
                log_info(logger, "## Fin de compactación");
            }
            replanificar_cpu(runtime);
            return true;

        case OP_CORRUPCION_MEMORIA:
            scheduler_finalizar_todos_por_bsod(runtime->scheduler, runtime->registry);
            detener_servidor_scheduler();
            return true;

        case OP_MEMORIA_DISPONIBLE:
            scheduler_reintentar_memoria_pendiente(runtime->scheduler,
                                                   runtime->registry,
                                                   runtime->mutex_table,
                                                   runtime->io_scheduler);
            scheduler_reintentar_desuspender(runtime->scheduler);
            replanificar_cpu(runtime);
            return true;

        default:
            return false;
    }
}

static bool peer_esperar_desconexion(int fd)
{
    while (servidor_scheduler_activo)
    {
        fd_set readfds;
        struct timeval timeout;
        char probe = '\0';

        FD_ZERO(&readfds);
        FD_SET(fd, &readfds);

        timeout.tv_sec = PEER_DESCONEXION_POLL_TIMEOUT_MS / 1000;
        timeout.tv_usec = (PEER_DESCONEXION_POLL_TIMEOUT_MS % 1000) * 1000;

        int ready = select(fd + 1, &readfds, NULL, NULL, &timeout);
        if (ready == -1)
        {
            if (errno == EINTR)
            {
                continue;
            }

            return true;
        }

        if (ready == 0)
        {
            continue;
        }

        ssize_t received = recv(fd, &probe, sizeof(probe), MSG_PEEK);
        if (received == 0)
        {
            return true;
        }

        if (received == -1 && errno != EAGAIN && errno != EWOULDBLOCK)
        {
            return true;
        }
    }

    return false;
}

t_tipo_io_sched conexiones_clasificar_io_desde_paquete(t_paquete *paquete, char **nombre)
{
    if (nombre != NULL)
    {
        *nombre = NULL;
    }

    if (paquete == NULL || paquete->buffer == NULL || paquete->buffer->size < sizeof(uint32_t))
    {
        return IO_UNKNOWN;
    }

    uint32_t largo = 0;
    char *tipo = buffer_leer_string(paquete->buffer, &largo);
    if (tipo == NULL)
    {
        return IO_UNKNOWN;
    }

    t_tipo_io_sched io_tipo = IO_UNKNOWN;
    if (!peer_registry_parse_io_type_name(tipo, &io_tipo))
    {
        io_tipo = IO_UNKNOWN;
    }

    if (nombre != NULL)
    {
        *nombre = tipo;
    }
    else
    {
        free(tipo);
    }

    return io_tipo;
}

static char *recibir_identificacion_cpu(int fd_cliente)
{
    t_paquete *paquete = NULL;
    if (!recibir_paquete_con_timeout(fd_cliente, CPU_IDENTIFICACION_TIMEOUT_MS, &paquete))
    {
        return NULL;
    }

    if (paquete->codigo_operacion != OP_IDENTIFICACION || paquete->buffer == NULL || paquete->buffer->size < sizeof(uint32_t))
    {
        paquete_destruir(paquete);
        return NULL;
    }

    uint32_t largo = 0;
    char *cpu_id = buffer_leer_string(paquete->buffer, &largo);
    paquete_destruir(paquete);
    return cpu_id;
}

static t_peer_registrado manejar_cpu(int fd_cliente)
{
    char *cpu_id = recibir_identificacion_cpu(fd_cliente);
    t_cpu_peer *peer = peer_registry_add_cpu_con_id(peer_registry, fd_cliente, cpu_id);
    free(cpu_id);
    if (peer == NULL)
    {
        log_error(logger, "No se pudo registrar la CPU fd=%d", fd_cliente);
        close(fd_cliente);
        return (t_peer_registrado) {0};
    }

    log_info(logger, "## CPU %s Conectada", peer->cpu_id);
    t_conexiones_runtime runtime = runtime_desde_globals();
    replanificar_cpu(&runtime);
    return (t_peer_registrado) {
        .tipo = PEER_CPU_REGISTRADO,
        .cpu_runtime_id = peer->cpu_runtime_id,
        .cpu_id = strdup(peer->cpu_id != NULL ? peer->cpu_id : "CPU_UNKNOWN"),
    };
}

static t_peer_registrado manejar_io(int fd_cliente)
{
    char *nombre = NULL;
    t_paquete *identificacion = NULL;
    t_tipo_io_sched tipo = IO_UNKNOWN;

    if (recibir_paquete_con_timeout(fd_cliente, IO_IDENTIFICACION_TIMEOUT_MS, &identificacion))
    {
        tipo = conexiones_clasificar_io_desde_paquete(identificacion, &nombre);
    }

    if (tipo == IO_UNKNOWN)
    {
        log_error(logger,
                  "IO fd=%d no envió identificación válida dentro del timeout — conexión rechazada",
                  fd_cliente);
        if (identificacion != NULL)
        {
            paquete_destruir(identificacion);
        }
        free(nombre);
        close(fd_cliente);
        return (t_peer_registrado) {0};
    }

    const char *nombre_tipo = nombre != NULL ? nombre : peer_registry_io_type_name(tipo);

    if (peer_registry_add_io(peer_registry, fd_cliente, tipo, nombre_tipo) == NULL)
    {
        log_error(logger, "No se pudo registrar la IO fd=%d", fd_cliente);
        if (identificacion != NULL)
        {
            paquete_destruir(identificacion);
        }
        free(nombre);
        close(fd_cliente);
        return (t_peer_registrado) {0};
    }

    log_info(logger, "## IO %s Conectada", nombre_tipo);

    if (identificacion != NULL)
    {
        paquete_destruir(identificacion);
    }
    free(nombre);

    return (t_peer_registrado) {
        .tipo = PEER_IO_REGISTRADO,
        .io_tipo = tipo,
    };
}

static void remover_peer_si_se_desconecta(int fd_cliente, t_peer_registrado peer)
{
    if (peer.tipo == PEER_NO_REGISTRADO)
    {
        return;
    }

    if (!peer_esperar_desconexion(fd_cliente))
    {
        return;
    }

    switch (peer.tipo)
    {
        case PEER_CPU_REGISTRADO:
        {
            uint32_t pid_asignado = 0;
            bool tenia_pid = peer_registry != NULL && peer_registry_cpu_pid_por_fd(peer_registry, fd_cliente, &pid_asignado);
            if (tenia_pid && scheduler_core != NULL)
            {
                char *log_finalizacion = NULL;
                scheduler_finalizar_proceso_con_recursos(scheduler_core,
                                                          peer_registry,
                                                          mutex_table_global,
                                                          io_scheduler_global,
                                                          pid_asignado,
                                                          "CPU_DESCONECTADA",
                                                          &log_finalizacion);
                if (logger != NULL && log_finalizacion != NULL)
                {
                    log_info(logger, "%s", log_finalizacion);
                }
                free(log_finalizacion);
            }
            if (peer_registry != NULL && peer_registry_remove_cpu_by_fd(peer_registry, fd_cliente))
            {
                log_info(logger, "## CPU %s Desconectada", peer.cpu_id != NULL ? peer.cpu_id : "CPU_UNKNOWN");
            }
            break;
        }
        case PEER_IO_REGISTRADO:
            if (peer_registry != NULL && peer_registry_remove_io_by_fd(peer_registry, fd_cliente))
            {
                log_info(logger,
                         "## IO %s Desconectada",
                         peer_registry_io_type_name(peer.io_tipo));
            }
            break;
        case PEER_NO_REGISTRADO:
        default:
            break;
    }
}

static void procesar_paquetes_peer(int fd_cliente, t_peer_registrado peer)
{
    while (servidor_scheduler_activo && peer.tipo != PEER_NO_REGISTRADO)
    {
        t_paquete *paquete = recibir_paquete(fd_cliente);
        if (paquete == NULL)
        {
            break;
        }

        t_conexiones_runtime runtime = runtime_desde_globals();
        switch (peer.tipo)
        {
            case PEER_CPU_REGISTRADO:
                conexiones_procesar_paquete_cpu(&runtime, fd_cliente, paquete);
                break;
            case PEER_IO_REGISTRADO:
                conexiones_procesar_paquete_io(&runtime, fd_cliente, paquete);
                break;
            case PEER_NO_REGISTRADO:
            default:
                break;
        }
        paquete_destruir(paquete);
    }
}

static void *atender_peer(void *raw_arg)
{
    t_peer_thread_args *args = raw_arg;
    int fd_cliente = args->fd_cliente;
    t_peer_registrado peer = {0};
    free(args);

    int id_modulo = handshake_recibir(fd_cliente);
    if (id_modulo == -1)
    {
        log_warning(logger, "Handshake fallido, cerrando conexion fd=%d", fd_cliente);
        close(fd_cliente);
        return NULL;
    }

    switch ((t_modulo) id_modulo)
    {
        case MODULO_CPU:
            peer = manejar_cpu(fd_cliente);
            break;
        case MODULO_IO:
            peer = manejar_io(fd_cliente);
            break;
        default:
            log_warning(logger, "Modulo no soportado conectado al scheduler: %d", id_modulo);
            close(fd_cliente);
            break;
    }

    procesar_paquetes_peer(fd_cliente, peer);
    remover_peer_si_se_desconecta(fd_cliente, peer);
    free(peer.cpu_id);

    return NULL;
}

static void *aceptar_peers(void *unused)
{
    (void) unused;

    while (servidor_scheduler_activo)
    {
        int fd_cliente = aceptar_cliente(fd_escucha_scheduler);
        if (fd_cliente == -1)
        {
            if (servidor_scheduler_activo)
            {
                if (errno == EINTR)
                {
                    continue;
                }
            }
            break;
        }

        pthread_t thread_cliente;
        t_peer_thread_args *args = malloc(sizeof(t_peer_thread_args));
        if (args == NULL)
        {
            close(fd_cliente);
            continue;
        }

        args->fd_cliente = fd_cliente;
        pthread_create(&thread_cliente, NULL, atender_peer, args);
        pthread_detach(thread_cliente);
    }

    return NULL;
}

bool conectar_kernel_memory(void)
{
    log_debug(logger,
              "Conectando a Kernel Memory en %s:%s...",
              scheduler_config.IP_KERNEL_MEMORY,
              scheduler_config.PUERTO_KERNEL_MEMORY);

    fd_kernel_memory = conectar_a_servidor(scheduler_config.IP_KERNEL_MEMORY,
                                           scheduler_config.PUERTO_KERNEL_MEMORY);
    if (fd_kernel_memory == -1)
    {
        log_error(logger,
                  "No se pudo conectar a Kernel Memory en %s:%s",
                  scheduler_config.IP_KERNEL_MEMORY,
                  scheduler_config.PUERTO_KERNEL_MEMORY);
        return false;
    }

    if (handshake_enviar(fd_kernel_memory, MODULO_KERNEL_SCHEDULER) == -1)
    {
        log_error(logger, "Handshake con Kernel Memory fallido");
        close(fd_kernel_memory);
        fd_kernel_memory = -1;
        return false;
    }

    peer_registry_set_kernel_memory_fd(peer_registry, fd_kernel_memory);
    log_info(logger, "## Conectado a Kernel Memory");
    return true;
}

bool iniciar_servidor_scheduler(void)
{
    fd_escucha_scheduler = crear_servidor(scheduler_config.PUERTO_ESCUCHA);
    if (fd_escucha_scheduler == -1)
    {
        log_error(logger,
                  "No se pudo iniciar el servidor del scheduler en el puerto %s",
                  scheduler_config.PUERTO_ESCUCHA);
        return false;
    }

    servidor_scheduler_activo = true;
    if (pthread_create(&hilo_aceptacion_scheduler, NULL, aceptar_peers, NULL) != 0)
    {
        servidor_scheduler_activo = false;
        close(fd_escucha_scheduler);
        fd_escucha_scheduler = -1;
        log_error(logger, "No se pudo lanzar el hilo de aceptacion del scheduler");
        return false;
    }

    hilo_aceptacion_iniciado = true;
    log_info(logger, "Kernel Scheduler escuchando en puerto %s", scheduler_config.PUERTO_ESCUCHA);
    return true;
}

void esperar_servidor_scheduler(void)
{
    if (hilo_aceptacion_iniciado)
    {
        pthread_join(hilo_aceptacion_scheduler, NULL);
        hilo_aceptacion_iniciado = false;
    }
}

void detener_servidor_scheduler(void)
{
    servidor_scheduler_activo = false;

    if (fd_escucha_scheduler != -1)
    {
        shutdown(fd_escucha_scheduler, SHUT_RDWR);
        close(fd_escucha_scheduler);
        fd_escucha_scheduler = -1;
    }

    if (hilo_aceptacion_iniciado)
    {
        pthread_join(hilo_aceptacion_scheduler, NULL);
        hilo_aceptacion_iniciado = false;
    }
}
