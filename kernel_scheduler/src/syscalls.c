#include "syscalls.h"
#include "globals.h"
#include "io_scheduler.h"
#include "mutex_table.h"
#include "scheduler_log.h"

#include <stdlib.h>
#include <stdio.h>

__attribute__((weak)) t_scheduler_mem_result scheduler_ultimo_resultado_memoria(void)
{
    return SCHED_MEM_RESULT_OUT_OF_MEMORY;
}

const char *scheduler_syscall_nombre(t_scheduler_syscall_tipo tipo)
{
    switch (tipo)
    {
        case SCHED_SYSCALL_MUTEX_CREATE: return "MUTEX_CREATE";
        case SCHED_SYSCALL_MUTEX_LOCK: return "MUTEX_LOCK";
        case SCHED_SYSCALL_MUTEX_UNLOCK: return "MUTEX_UNLOCK";
        case SCHED_SYSCALL_MEM_ALLOC: return "MEM_ALLOC";
        case SCHED_SYSCALL_MEM_FREE: return "MEM_FREE";
        case SCHED_SYSCALL_SLEEP: return "SLEEP";
        case SCHED_SYSCALL_STDOUT: return "STDOUT";
        case SCHED_SYSCALL_STDIN: return "STDIN";
        case SCHED_SYSCALL_INIT_PROC: return "INIT_PROC";
        case SCHED_SYSCALL_EXIT: return "EXIT";
        default: return "UNKNOWN";
    }
}

static bool request_tiene_parametros(const t_scheduler_syscall_request *request, uint32_t cantidad)
{
    return request != NULL && request->cantidad_parametros == cantidad &&
           (cantidad == 0u || request->parametros != NULL);
}

static t_scheduler_syscall_resultado bloquear_por_syscall(t_scheduler_state *scheduler,
                                                          t_peer_registry *registry,
                                                          t_io_scheduler *io_scheduler,
                                                          const t_scheduler_syscall_request *request,
                                                          uint32_t pid)
{
    if (io_scheduler != NULL && !io_scheduler_encolar_syscall(io_scheduler, request))
    {
        return SCHED_SYSCALL_ERROR;
    }
    if (!scheduler_bloquear_proceso(scheduler, pid))
    {
        return SCHED_SYSCALL_ERROR;
    }
    if (registry != NULL)
    {
        peer_registry_liberar_cpu_por_pid(registry, pid);
    }
    return SCHED_SYSCALL_BLOQUEA;
}

static t_tipo_io_sched tipo_io_para_syscall(t_scheduler_syscall_tipo tipo)
{
    switch (tipo)
    {
        case SCHED_SYSCALL_STDIN: return IO_STDIN;
        case SCHED_SYSCALL_STDOUT: return IO_STDOUT;
        case SCHED_SYSCALL_SLEEP: return IO_SLEEP;
        default: return IO_UNKNOWN;
    }
}

static t_scheduler_syscall_resultado finalizar_liberando_cpu(t_scheduler_state *scheduler,
                                                             t_peer_registry *registry,
                                                             uint32_t pid,
                                                             const char *motivo)
{
    if (registry != NULL)
    {
        peer_registry_liberar_cpu_por_pid(registry, pid);
    }
    return scheduler_finalizar_proceso(scheduler, pid, motivo) ?
           SCHED_SYSCALL_FINALIZA : SCHED_SYSCALL_ERROR;
}

static uint32_t parse_uint32_param(const char *valor)
{
    return valor != NULL ? (uint32_t) strtoul(valor, NULL, 10) : 0u;
}

static t_scheduler_syscall_resultado bloquear_por_mem_alloc(t_scheduler_state *scheduler,
                                                            t_peer_registry *registry,
                                                            uint32_t pid,
                                                            const char *segmento,
                                                            const char *tamanio)
{
    bool ok = scheduler_bloquear_mem_alloc_pendiente(scheduler,
                                                     pid,
                                                     parse_uint32_param(segmento),
                                                     parse_uint32_param(tamanio));
    if (!ok)
    {
        return SCHED_SYSCALL_ERROR;
    }
    if (registry != NULL)
    {
        peer_registry_liberar_cpu_por_pid(registry, pid);
    }
    return SCHED_SYSCALL_BLOQUEA;
}

static t_scheduler_syscall_resultado atender_init_proc(t_scheduler_state *scheduler,
                                                       const t_scheduler_syscall_request *request)
{
    if (!request_tiene_parametros(request, 2u))
    {
        return SCHED_SYSCALL_ERROR;
    }

    int prioridad = (int) strtol(request->parametros[1], NULL, 10);
    t_pcb *nuevo = scheduler_iniciar_proceso(scheduler, request->parametros[0], prioridad);
    if (nuevo == NULL)
    {
        return SCHED_SYSCALL_ERROR;
    }
    scheduler_admitir_siguiente_new(scheduler);
    return SCHED_SYSCALL_CONTINUA;
}

static bool request_tiene_nombre_mutex(const t_scheduler_syscall_request *request)
{
    return request_tiene_parametros(request, 1u) && request->parametros[0] != NULL && request->parametros[0][0] != '\0';
}

static t_scheduler_syscall_resultado finalizar_por_mutex_invalido(t_scheduler_state *scheduler,
                                                                  t_peer_registry *registry,
                                                                  uint32_t pid)
{
    if (registry != NULL)
    {
        peer_registry_liberar_cpu_por_pid(registry, pid);
    }
    return scheduler_finalizar_proceso(scheduler, pid, "MUTEX_INVALIDO") ?
           SCHED_SYSCALL_FINALIZA : SCHED_SYSCALL_ERROR;
}

static t_scheduler_syscall_resultado atender_mutex(t_scheduler_state *scheduler,
                                                   t_peer_registry *registry,
                                                   t_mutex_table *mutex_table,
                                                   const t_scheduler_syscall_request *request)
{
    if (mutex_table == NULL || !request_tiene_nombre_mutex(request))
    {
        return SCHED_SYSCALL_ERROR;
    }

    const char *nombre = request->parametros[0];
    if (request->tipo == SCHED_SYSCALL_MUTEX_CREATE)
    {
        mutex_table_crear_mutex(mutex_table, nombre);
        return SCHED_SYSCALL_CONTINUA;
    }

    t_pcb *pcb = scheduler_buscar_pcb(scheduler, request->pid);
    if (pcb == NULL)
    {
        return SCHED_SYSCALL_ERROR;
    }

    if (request->tipo == SCHED_SYSCALL_MUTEX_LOCK)
    {
        bool bloqueado = false;
        if (!mutex_table_lock(mutex_table, pcb, nombre, &bloqueado))
        {
            return finalizar_por_mutex_invalido(scheduler, registry, request->pid);
        }
        if (!bloqueado)
        {
            scheduler_recalcular_prioridades_mutex(scheduler, mutex_table);
            char *log = scheduler_log_formatear_mutex_tomado(request->pid, nombre);
            if (scheduler != NULL && scheduler->log_sink != NULL)
            {
                scheduler->log_sink(log, scheduler->log_ctx);
            }
            free(log);
            return SCHED_SYSCALL_CONTINUA;
        }
        if (!scheduler_bloquear_proceso(scheduler, request->pid))
        {
            return SCHED_SYSCALL_ERROR;
        }
        if (registry != NULL)
        {
            peer_registry_liberar_cpu_por_pid(registry, request->pid);
        }
        scheduler_recalcular_prioridades_mutex(scheduler, mutex_table);
        return SCHED_SYSCALL_BLOQUEA;
    }

    if (request->tipo == SCHED_SYSCALL_MUTEX_UNLOCK)
    {
        uint32_t pid_desbloqueado = MUTEX_TABLE_SIN_OWNER;
        if (!mutex_table_unlock(mutex_table, pcb, nombre, &pid_desbloqueado))
        {
            return finalizar_por_mutex_invalido(scheduler, registry, request->pid);
        }
        char *log = scheduler_log_formatear_mutex_liberado(request->pid, nombre);
        if (scheduler != NULL && scheduler->log_sink != NULL)
        {
            scheduler->log_sink(log, scheduler->log_ctx);
        }
        free(log);
        if (pid_desbloqueado != MUTEX_TABLE_SIN_OWNER)
        {
            t_pcb *desbloqueado = scheduler_buscar_pcb(scheduler, pid_desbloqueado);
            if (desbloqueado == NULL || !mutex_table_asignar_a_pcb_desbloqueado(mutex_table, desbloqueado, nombre))
            {
                return SCHED_SYSCALL_ERROR;
            }
            char *log_tomado = scheduler_log_formatear_mutex_tomado(pid_desbloqueado, nombre);
            if (scheduler != NULL && scheduler->log_sink != NULL)
            {
                scheduler->log_sink(log_tomado, scheduler->log_ctx);
            }
            free(log_tomado);
            if (!scheduler_desbloquear_proceso(scheduler, pid_desbloqueado))
            {
                return SCHED_SYSCALL_ERROR;
            }
        }
        scheduler_recalcular_prioridades_mutex(scheduler, mutex_table);
        return SCHED_SYSCALL_CONTINUA;
    }

    return SCHED_SYSCALL_ERROR;
}

static t_scheduler_syscall_resultado atender_mem_mock(t_scheduler_state *scheduler,
                                                      t_peer_registry *registry,
                                                      const t_scheduler_syscall_request *request)
{
    if (request == NULL)
    {
        return SCHED_SYSCALL_ERROR;
    }

    if ((request->tipo == SCHED_SYSCALL_MEM_ALLOC && !request_tiene_parametros(request, 2u)) ||
        (request->tipo == SCHED_SYSCALL_MEM_FREE && !request_tiene_parametros(request, 1u)))
    {
        return SCHED_SYSCALL_ERROR;
    }

    char payload[64];
    if (request->tipo == SCHED_SYSCALL_MEM_ALLOC)
    {
        snprintf(payload, sizeof(payload), "%s:%s", request->parametros[0], request->parametros[1]);
        if (scheduler_enviar_memoria_mock(scheduler, SCHED_MEM_ALLOC, request->pid, payload))
        {
            return SCHED_SYSCALL_CONTINUA;
        }
        if (scheduler_ultimo_resultado_memoria() == SCHED_MEM_RESULT_OUT_OF_MEMORY)
        {
            return bloquear_por_mem_alloc(scheduler,
                                          registry,
                                          request->pid,
                                          request->parametros[0],
                                          request->parametros[1]);
        }
        return finalizar_liberando_cpu(scheduler, registry, request->pid, "ERROR_MEMORIA");
    }

    snprintf(payload, sizeof(payload), "%s", request->parametros[0]);
    return scheduler_enviar_memoria_mock(scheduler, SCHED_MEM_FREE, request->pid, payload) ?
           SCHED_SYSCALL_CONTINUA :
           finalizar_liberando_cpu(scheduler, registry, request->pid, "ERROR_MEMORIA");
}

static t_scheduler_syscall_resultado atender_mem_con_recursos(t_scheduler_state *scheduler,
                                                              t_peer_registry *registry,
                                                              t_mutex_table *mutex_table,
                                                              t_io_scheduler *io_scheduler,
                                                              const t_scheduler_syscall_request *request,
                                                              char **log_finalizacion_out)
{
    if (request == NULL)
    {
        return SCHED_SYSCALL_ERROR;
    }

    if ((request->tipo == SCHED_SYSCALL_MEM_ALLOC && !request_tiene_parametros(request, 2u)) ||
        (request->tipo == SCHED_SYSCALL_MEM_FREE && !request_tiene_parametros(request, 1u)))
    {
        return SCHED_SYSCALL_ERROR;
    }

    char payload[64];
    bool ok = false;
    if (request->tipo == SCHED_SYSCALL_MEM_ALLOC)
    {
        snprintf(payload, sizeof(payload), "%s:%s", request->parametros[0], request->parametros[1]);
        ok = scheduler_enviar_memoria_mock(scheduler, SCHED_MEM_ALLOC, request->pid, payload);
    }
    else
    {
        snprintf(payload, sizeof(payload), "%s", request->parametros[0]);
        ok = scheduler_enviar_memoria_mock(scheduler, SCHED_MEM_FREE, request->pid, payload);
    }

    if (ok)
    {
        return SCHED_SYSCALL_CONTINUA;
    }

    if (request->tipo == SCHED_SYSCALL_MEM_ALLOC &&
        scheduler_ultimo_resultado_memoria() == SCHED_MEM_RESULT_OUT_OF_MEMORY)
    {
        return bloquear_por_mem_alloc(scheduler,
                                      registry,
                                      request->pid,
                                      request->parametros[0],
                                      request->parametros[1]);
    }

    /* Motivo descriptivo: OUT_OF_MEMORY queda para un MEM_ALLOC imposible;
     * ERROR_MEMORIA queda reservado para errores genuinos del modulo. */
    const char *motivo =
        scheduler_ultimo_resultado_memoria() == SCHED_MEM_RESULT_OUT_OF_MEMORY ?
        "OUT_OF_MEMORY" : "ERROR_MEMORIA";

    return scheduler_finalizar_proceso_con_recursos(scheduler,
                                                    registry,
                                                    mutex_table,
                                                    io_scheduler,
                                                    request->pid,
                                                    motivo,
                                                    log_finalizacion_out) ?
           SCHED_SYSCALL_FINALIZA : SCHED_SYSCALL_ERROR;
}

t_scheduler_syscall_resultado scheduler_atender_syscall(t_scheduler_state *scheduler,
                                                        t_peer_registry *registry,
                                                        const t_scheduler_syscall_request *request)
{
    return scheduler_atender_syscall_io(scheduler, registry, NULL, request);
}

t_scheduler_syscall_resultado scheduler_atender_syscall_io(t_scheduler_state *scheduler,
                                                           t_peer_registry *registry,
                                                           t_io_scheduler *io_scheduler,
                                                           const t_scheduler_syscall_request *request)
{
    if (scheduler == NULL || request == NULL)
    {
        return SCHED_SYSCALL_ERROR;
    }

    switch (request->tipo)
    {
        case SCHED_SYSCALL_MUTEX_CREATE:
        case SCHED_SYSCALL_MUTEX_LOCK:
        case SCHED_SYSCALL_MUTEX_UNLOCK:
            return SCHED_SYSCALL_CONTINUA;

        case SCHED_SYSCALL_MEM_ALLOC:
        case SCHED_SYSCALL_MEM_FREE:
            return atender_mem_mock(scheduler, registry, request);

        case SCHED_SYSCALL_SLEEP:
            if (!request_tiene_parametros(request, 1u))
            {
                return SCHED_SYSCALL_ERROR;
            }
            if (registry != NULL && peer_registry_io_count(registry, tipo_io_para_syscall(request->tipo)) == 0u)
            {
                return finalizar_liberando_cpu(scheduler, registry, request->pid, "ERROR_RECURSO");
            }
            return bloquear_por_syscall(scheduler, registry, io_scheduler, request, request->pid);

        case SCHED_SYSCALL_STDOUT:
        case SCHED_SYSCALL_STDIN:
            if (!request_tiene_parametros(request, 2u))
            {
                return SCHED_SYSCALL_ERROR;
            }
            if (registry != NULL && peer_registry_io_count(registry, tipo_io_para_syscall(request->tipo)) == 0u)
            {
                return finalizar_liberando_cpu(scheduler, registry, request->pid, "ERROR_RECURSO");
            }
            return bloquear_por_syscall(scheduler, registry, io_scheduler, request, request->pid);

        case SCHED_SYSCALL_INIT_PROC:
            return atender_init_proc(scheduler, request);

        case SCHED_SYSCALL_EXIT:
            if (!request_tiene_parametros(request, 0u))
            {
                return SCHED_SYSCALL_ERROR;
            }
            if (registry != NULL)
            {
                peer_registry_liberar_cpu_por_pid(registry, request->pid);
            }
            return scheduler_finalizar_proceso(scheduler, request->pid, "SUCCESS") ?
                   SCHED_SYSCALL_FINALIZA : SCHED_SYSCALL_ERROR;

        default:
            return SCHED_SYSCALL_ERROR;
    }
}

t_scheduler_syscall_resultado scheduler_atender_syscall_mutex(t_scheduler_state *scheduler,
                                                              t_peer_registry *registry,
                                                              t_mutex_table *mutex_table,
                                                              const t_scheduler_syscall_request *request)
{
    if (request == NULL)
    {
        return SCHED_SYSCALL_ERROR;
    }

    switch (request->tipo)
    {
        case SCHED_SYSCALL_MUTEX_CREATE:
        case SCHED_SYSCALL_MUTEX_LOCK:
        case SCHED_SYSCALL_MUTEX_UNLOCK:
            return atender_mutex(scheduler, registry, mutex_table, request);
        default:
            return scheduler_atender_syscall_io(scheduler, registry, NULL, request);
    }
}

t_scheduler_syscall_resultado scheduler_atender_syscall_con_recursos(t_scheduler_state *scheduler,
                                                                     t_peer_registry *registry,
                                                                     t_mutex_table *mutex_table,
                                                                     t_io_scheduler *io_scheduler,
                                                                     const t_scheduler_syscall_request *request,
                                                                     char **log_finalizacion_out)
{
    if (request == NULL)
    {
        return SCHED_SYSCALL_ERROR;
    }

    if (request->tipo == SCHED_SYSCALL_EXIT)
    {
        if (!request_tiene_parametros(request, 0u))
        {
            return SCHED_SYSCALL_ERROR;
        }
        return scheduler_finalizar_proceso_con_recursos(scheduler,
                                                        registry,
                                                        mutex_table,
                                                        io_scheduler,
                                                        request->pid,
                                                        "SUCCESS",
                                                        log_finalizacion_out) ?
               SCHED_SYSCALL_FINALIZA : SCHED_SYSCALL_ERROR;
    }

    if (request->tipo == SCHED_SYSCALL_MEM_ALLOC || request->tipo == SCHED_SYSCALL_MEM_FREE)
    {
        return atender_mem_con_recursos(scheduler,
                                        registry,
                                        mutex_table,
                                        io_scheduler,
                                        request,
                                        log_finalizacion_out);
    }

    if (request->tipo == SCHED_SYSCALL_SLEEP || request->tipo == SCHED_SYSCALL_STDIN ||
        request->tipo == SCHED_SYSCALL_STDOUT)
    {
        uint32_t parametros_esperados = request->tipo == SCHED_SYSCALL_SLEEP ? 1u : 2u;
        if (!request_tiene_parametros(request, parametros_esperados))
        {
            return SCHED_SYSCALL_ERROR;
        }
        if (registry != NULL && peer_registry_io_count(registry, tipo_io_para_syscall(request->tipo)) == 0u)
        {
            return scheduler_finalizar_proceso_con_recursos(scheduler,
                                                            registry,
                                                            mutex_table,
                                                            io_scheduler,
                                                            request->pid,
                                                            "ERROR_RECURSO",
                                                            log_finalizacion_out) ?
                   SCHED_SYSCALL_FINALIZA : SCHED_SYSCALL_ERROR;
        }
    }

    switch (request->tipo)
    {
        case SCHED_SYSCALL_MUTEX_CREATE:
        case SCHED_SYSCALL_MUTEX_LOCK:
        case SCHED_SYSCALL_MUTEX_UNLOCK:
            return scheduler_atender_syscall_mutex(scheduler, registry, mutex_table, request);
        default:
            return scheduler_atender_syscall_io(scheduler, registry, io_scheduler, request);
    }
}
