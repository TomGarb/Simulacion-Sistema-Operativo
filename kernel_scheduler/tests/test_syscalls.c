#include "scheduler.h"
#include "scheduler_log.h"
#include "syscalls.h"

#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct
{
    t_scheduler_mem_op ops[32];
    uint32_t pids[32];
    char paths[32][128];
    bool rechazar_alloc;
    bool rechazar_free;
    bool oom_alloc;
    size_t cantidad;
} t_memoria_fake;

static bool memoria_registrar(t_scheduler_mem_op op, uint32_t pid, const char *path, void *ctx)
{
    t_memoria_fake *fake = ctx;
    scheduler_registrar_resultado_memoria(SCHED_MEM_RESULT_OK);
    assert(fake->cantidad < 32u);
    fake->ops[fake->cantidad] = op;
    fake->pids[fake->cantidad] = pid;
    snprintf(fake->paths[fake->cantidad], sizeof(fake->paths[fake->cantidad]), "%s", path != NULL ? path : "");
    fake->cantidad++;
    if (op == SCHED_MEM_ALLOC && fake->oom_alloc)
    {
        scheduler_registrar_resultado_memoria(SCHED_MEM_RESULT_OUT_OF_MEMORY);
        return false;
    }
    if (op == SCHED_MEM_ALLOC && fake->rechazar_alloc)
    {
        return false;
    }
    if (op == SCHED_MEM_FREE && fake->rechazar_free)
    {
        return false;
    }
    return true;
}

typedef struct
{
    char mensajes[64][160];
    size_t cantidad;
} t_log_fake;

static void log_registrar(const char *mensaje, void *ctx)
{
    t_log_fake *fake = ctx;
    assert(fake->cantidad < 64u);
    snprintf(fake->mensajes[fake->cantidad], sizeof(fake->mensajes[fake->cantidad]), "%s", mensaje != NULL ? mensaje : "");
    fake->cantidad++;
}

typedef struct
{
    uint32_t pids[8];
    size_t cantidad;
} t_dispatch_fake;

static bool dispatch_registrar(int cpu_fd, t_op_code op, uint32_t pid, uint32_t dispatch_generation, void *ctx)
{
    (void) cpu_fd;
    (void) dispatch_generation;
    assert(op == OP_DISPATCH);
    t_dispatch_fake *fake = ctx;
    fake->pids[fake->cantidad++] = pid;
    return true;
}

static t_pcb *crear_y_despachar(t_scheduler_state *scheduler, t_peer_registry *registry)
{
    t_pcb *pcb = scheduler_iniciar_proceso(scheduler, "/programas/syscall.ansisop", 1);
    assert(pcb != NULL);
    assert(scheduler_admitir_siguiente_new(scheduler) == pcb);
    size_t disponibles_antes = peer_registry_cpu_disponibles_count(registry);
    assert(peer_registry_add_cpu(registry, 44) != NULL);
    disponibles_antes++;
    t_dispatch_fake dispatch = {0};
    assert(scheduler_dispatch_fifo(scheduler, registry, dispatch_registrar, &dispatch) >= 1u);
    bool despacho_pid = false;
    for (size_t i = 0; i < dispatch.cantidad; i++)
    {
        if (dispatch.pids[i] == pcb->pid)
        {
            despacho_pid = true;
        }
    }
    assert(despacho_pid);
    assert(pcb->estado == ESTADO_EXEC);
    assert(peer_registry_cpu_disponibles_count(registry) <= disponibles_antes - 1u);
    return pcb;
}

int run_test_syscalls(void)
{
    char *log = scheduler_log_formatear_syscall(7u, scheduler_syscall_nombre(SCHED_SYSCALL_STDIN));
    assert(log != NULL);
    assert(strcmp(log, "## (7) - Solicitó syscall: STDIN") == 0);
    free(log);

    t_memoria_fake memoria = {0};
    t_scheduler_state *scheduler = scheduler_crear(memoria_registrar, &memoria);
    t_peer_registry *registry = peer_registry_create();
    t_log_fake logs = {0};
    assert(scheduler != NULL);
    assert(registry != NULL);
    scheduler_set_log_sink(scheduler, log_registrar, &logs);

    t_pcb *exec = crear_y_despachar(scheduler, registry);
    const char *stdin_args[] = {"4096", "32"};
    t_scheduler_syscall_request stdin_req = {
        .pid = exec->pid,
        .tipo = SCHED_SYSCALL_STDIN,
        .cantidad_parametros = 2,
        .parametros = stdin_args,
    };
    assert(scheduler_atender_syscall(scheduler, registry, &stdin_req) == SCHED_SYSCALL_FINALIZA);
    assert(exec->estado == ESTADO_EXIT);
    assert(scheduler_cantidad_block(scheduler) == 0u);
    assert(peer_registry_cpu_disponibles_count(registry) == 1u);

    assert(peer_registry_add_io(registry, 701, IO_SLEEP, "sleep-1") != NULL);
    assert(peer_registry_add_io(registry, 702, IO_STDOUT, "stdout-1") != NULL);

    t_pcb *exec_sleep = crear_y_despachar(scheduler, registry);
    const char *sleep_args[] = {"250"};
    t_scheduler_syscall_request sleep_req = {
        .pid = exec_sleep->pid,
        .tipo = SCHED_SYSCALL_SLEEP,
        .cantidad_parametros = 1,
        .parametros = sleep_args,
    };
    assert(scheduler_atender_syscall(scheduler, registry, &sleep_req) == SCHED_SYSCALL_BLOQUEA);
    assert(exec_sleep->estado == ESTADO_BLOCK);

    t_pcb *exec_stdout = crear_y_despachar(scheduler, registry);
    const char *stdout_args[] = {"8192", "16"};
    t_scheduler_syscall_request stdout_req = {
        .pid = exec_stdout->pid,
        .tipo = SCHED_SYSCALL_STDOUT,
        .cantidad_parametros = 2,
        .parametros = stdout_args,
    };
    assert(scheduler_atender_syscall(scheduler, registry, &stdout_req) == SCHED_SYSCALL_BLOQUEA);
    assert(exec_stdout->estado == ESTADO_BLOCK);

    t_pcb *exec2 = crear_y_despachar(scheduler, registry);
    const char *init_args[] = {"/programas/hijo.ansisop", "5"};
    t_scheduler_syscall_request init_req = {
        .pid = exec2->pid,
        .tipo = SCHED_SYSCALL_INIT_PROC,
        .cantidad_parametros = 2,
        .parametros = init_args,
    };
    assert(scheduler_atender_syscall(scheduler, registry, &init_req) == SCHED_SYSCALL_CONTINUA);
    assert(memoria.cantidad >= 3u);
    assert(memoria.ops[memoria.cantidad - 1u] == SCHED_MEM_CREAR_PROCESO);
    assert(strcmp(memoria.paths[memoria.cantidad - 1u], "/programas/hijo.ansisop") == 0);
    assert(scheduler_cantidad_ready(scheduler) >= 1u);
    assert(exec2->estado == ESTADO_EXEC);

    const char *mem_args[] = {"0", "64"};
    t_scheduler_syscall_request mem_req = {
        .pid = exec2->pid,
        .tipo = SCHED_SYSCALL_MEM_ALLOC,
        .cantidad_parametros = 2,
        .parametros = mem_args,
    };
    assert(scheduler_atender_syscall(scheduler, registry, &mem_req) == SCHED_SYSCALL_CONTINUA);
    assert(exec2->estado == ESTADO_EXEC);
    assert(memoria.ops[memoria.cantidad - 1u] == SCHED_MEM_ALLOC);
    assert(memoria.pids[memoria.cantidad - 1u] == exec2->pid);

    t_scheduler_syscall_request mem_free_req = {
        .pid = exec2->pid,
        .tipo = SCHED_SYSCALL_MEM_FREE,
        .cantidad_parametros = 1,
        .parametros = mem_args,
    };
    assert(scheduler_atender_syscall(scheduler, registry, &mem_free_req) == SCHED_SYSCALL_CONTINUA);
    assert(exec2->estado == ESTADO_EXEC);
    assert(memoria.ops[memoria.cantidad - 1u] == SCHED_MEM_FREE);
    assert(memoria.pids[memoria.cantidad - 1u] == exec2->pid);

    t_pcb *exec_mem_fail = crear_y_despachar(scheduler, registry);
    memoria.rechazar_alloc = true;
    t_scheduler_syscall_request mem_fail_req = {
        .pid = exec_mem_fail->pid,
        .tipo = SCHED_SYSCALL_MEM_ALLOC,
        .cantidad_parametros = 2,
        .parametros = mem_args,
    };
    assert(scheduler_atender_syscall(scheduler, registry, &mem_fail_req) == SCHED_SYSCALL_FINALIZA);
    assert(exec_mem_fail->estado == ESTADO_EXIT);
    assert(peer_registry_cpu_disponibles_count(registry) >= 1u);
    memoria.rechazar_alloc = false;

    t_pcb *exec_mem_wait = crear_y_despachar(scheduler, registry);
    memoria.oom_alloc = true;
    t_scheduler_syscall_request mem_wait_req = {
        .pid = exec_mem_wait->pid,
        .tipo = SCHED_SYSCALL_MEM_ALLOC,
        .cantidad_parametros = 2,
        .parametros = mem_args,
    };
    assert(scheduler_atender_syscall_con_recursos(scheduler,
                                                  registry,
                                                  NULL,
                                                  NULL,
                                                  &mem_wait_req,
                                                  NULL) == SCHED_SYSCALL_BLOQUEA);
    assert(exec_mem_wait->estado == ESTADO_BLOCK);
    assert(peer_registry_cpu_disponibles_count(registry) >= 1u);

    memoria.oom_alloc = false;
    assert(scheduler_reintentar_memoria_pendiente(scheduler, registry, NULL, NULL) == 1u);
    assert(exec_mem_wait->estado == ESTADO_READY);
    assert(memoria.ops[memoria.cantidad - 1u] == SCHED_MEM_ALLOC);
    assert(memoria.pids[memoria.cantidad - 1u] == exec_mem_wait->pid);

    t_pcb *exec_mem_wait_susp = crear_y_despachar(scheduler, registry);
    memoria.oom_alloc = true;
    t_scheduler_syscall_request mem_wait_susp_req = {
        .pid = exec_mem_wait_susp->pid,
        .tipo = SCHED_SYSCALL_MEM_ALLOC,
        .cantidad_parametros = 2,
        .parametros = mem_args,
    };
    assert(scheduler_atender_syscall_con_recursos(scheduler,
                                                  registry,
                                                  NULL,
                                                  NULL,
                                                  &mem_wait_susp_req,
                                                  NULL) == SCHED_SYSCALL_BLOQUEA);
    assert(exec_mem_wait_susp->estado == ESTADO_BLOCK);
    assert(scheduler_suspension_timeout_expirado(scheduler,
                                                 exec_mem_wait_susp->pid,
                                                 exec_mem_wait_susp->bloqueo_generation));
    assert(exec_mem_wait_susp->estado == ESTADO_SUSP_BLOCK);
    assert(scheduler_reintentar_memoria_pendiente(scheduler, registry, NULL, NULL) == 0u);
    assert(exec_mem_wait_susp->estado == ESTADO_SUSP_BLOCK);

    memoria.oom_alloc = false;
    assert(scheduler_reintentar_memoria_pendiente(scheduler, registry, NULL, NULL) == 1u);
    assert(exec_mem_wait_susp->estado == ESTADO_READY);
    assert(memoria.ops[memoria.cantidad - 1u] == SCHED_MEM_ALLOC);
    assert(memoria.pids[memoria.cantidad - 1u] == exec_mem_wait_susp->pid);

    const char *mutex_args[] = {"MUTEX_1"};
    t_scheduler_syscall_request mutex_req = {
        .pid = exec2->pid,
        .tipo = SCHED_SYSCALL_MUTEX_CREATE,
        .cantidad_parametros = 1,
        .parametros = mutex_args,
    };
    assert(scheduler_atender_syscall(scheduler, registry, &mutex_req) == SCHED_SYSCALL_CONTINUA);
    mutex_req.tipo = SCHED_SYSCALL_MUTEX_LOCK;
    assert(scheduler_atender_syscall(scheduler, registry, &mutex_req) == SCHED_SYSCALL_CONTINUA);
    mutex_req.tipo = SCHED_SYSCALL_MUTEX_UNLOCK;
    assert(scheduler_atender_syscall(scheduler, registry, &mutex_req) == SCHED_SYSCALL_CONTINUA);
    assert(exec2->estado == ESTADO_EXEC);

    t_scheduler_syscall_request exit_req = {
        .pid = exec2->pid,
        .tipo = SCHED_SYSCALL_EXIT,
        .cantidad_parametros = 0,
        .parametros = NULL,
    };
    size_t disponibles_pre_exit = peer_registry_cpu_disponibles_count(registry);
    assert(scheduler_atender_syscall(scheduler, registry, &exit_req) == SCHED_SYSCALL_FINALIZA);
    assert(exec2->estado == ESTADO_EXIT);
    assert(peer_registry_cpu_disponibles_count(registry) == disponibles_pre_exit + 1u);

    peer_registry_destroy(registry);
    scheduler_destruir(scheduler);
    return 0;
}
