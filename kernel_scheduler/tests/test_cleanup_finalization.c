#include "io_scheduler.h"
#include "mutex_table.h"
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
    t_scheduler_mem_op op;
    uint32_t pid;
} t_mem_call;

typedef struct
{
    t_mem_call llamadas[16];
    bool rechazar_alloc;
    size_t cantidad;
} t_mem_fake;

typedef struct
{
    uint32_t pids[8];
    size_t cantidad;
} t_dispatch_fake;

static bool registrar_memoria(t_scheduler_mem_op op, uint32_t pid, const char *path, void *ctx)
{
    (void) path;
    t_mem_fake *fake = ctx;
    assert(fake->cantidad < 16u);
    fake->llamadas[fake->cantidad].op = op;
    fake->llamadas[fake->cantidad].pid = pid;
    fake->cantidad++;
    if (op == SCHED_MEM_ALLOC && fake->rechazar_alloc)
    {
        return false;
    }
    return true;
}

static bool dispatch_registrar(int cpu_fd, t_op_code op, uint32_t pid, uint32_t dispatch_generation, void *ctx)
{
    (void) cpu_fd;
    (void) dispatch_generation;
    assert(op == OP_DISPATCH);
    t_dispatch_fake *fake = ctx;
    fake->pids[fake->cantidad++] = pid;
    return true;
}

static t_pcb *crear_exec(t_scheduler_state *scheduler, t_peer_registry *registry, int cpu_fd)
{
    t_pcb *pcb = scheduler_iniciar_proceso(scheduler, "/programas/cleanup.ansisop", 1);
    assert(pcb != NULL);
    assert(scheduler_admitir_siguiente_new(scheduler) == pcb);
    assert(peer_registry_add_cpu(registry, cpu_fd) != NULL);
    t_dispatch_fake dispatch = {0};
    assert(scheduler_dispatch_fifo(scheduler, registry, dispatch_registrar, &dispatch) >= 1u);
    assert(dispatch.cantidad >= 1u);
    assert(pcb->estado == ESTADO_EXEC);
    return pcb;
}

static t_scheduler_syscall_request request_un_param(uint32_t pid,
                                                    t_scheduler_syscall_tipo tipo,
                                                    const char *valor,
                                                    const char **args_out)
{
    args_out[0] = valor;
    t_scheduler_syscall_request request = {
        .pid = pid,
        .tipo = tipo,
        .cantidad_parametros = 1,
        .parametros = args_out,
    };
    return request;
}

int run_test_cleanup_finalization(void)
{
    char *log = scheduler_log_formatear_finalizacion(42u, "SUCCESS");
    assert(log != NULL);
    assert(strcmp(log, "## (42) finalizó su ejecución con motivo de SUCCESS") == 0);
    free(log);

    t_mem_fake memoria = {0};
    t_scheduler_state *scheduler = scheduler_crear(registrar_memoria, &memoria);
    t_peer_registry *registry = peer_registry_create();
    t_mutex_table *mutexes = mutex_table_crear();
    assert(scheduler != NULL);
    assert(registry != NULL);
    assert(mutexes != NULL);

    assert(mutex_table_crear_mutex(mutexes, "MUTEX_A"));
    assert(mutex_table_crear_mutex(mutexes, "MUTEX_B"));

    t_pcb *owner = crear_exec(scheduler, registry, 61);
    const char *args_a[1];
    t_scheduler_syscall_request lock_a = request_un_param(owner->pid, SCHED_SYSCALL_MUTEX_LOCK, "MUTEX_A", args_a);
    assert(scheduler_atender_syscall_mutex(scheduler, registry, mutexes, &lock_a) == SCHED_SYSCALL_CONTINUA);
    const char *args_b[1];
    t_scheduler_syscall_request lock_b = request_un_param(owner->pid, SCHED_SYSCALL_MUTEX_LOCK, "MUTEX_B", args_b);
    assert(scheduler_atender_syscall_mutex(scheduler, registry, mutexes, &lock_b) == SCHED_SYSCALL_CONTINUA);

    t_pcb *waiter_a = crear_exec(scheduler, registry, 62);
    t_scheduler_syscall_request wait_a = request_un_param(waiter_a->pid, SCHED_SYSCALL_MUTEX_LOCK, "MUTEX_A", args_a);
    assert(scheduler_atender_syscall_mutex(scheduler, registry, mutexes, &wait_a) == SCHED_SYSCALL_BLOQUEA);
    assert(waiter_a->estado == ESTADO_BLOCK);

    char *final_log = NULL;
    assert(scheduler_finalizar_proceso_con_recursos(scheduler,
                                                    registry,
                                                    mutexes,
                                                    NULL,
                                                    owner->pid,
                                                    "SUCCESS",
                                                    &final_log));
    assert(final_log != NULL);
    assert(strcmp(final_log, "## (0) finalizó su ejecución con motivo de SUCCESS") == 0);
    free(final_log);
    assert(owner->estado == ESTADO_EXIT);
    assert(waiter_a->estado == ESTADO_READY);
    assert(mutex_table_owner(mutexes, "MUTEX_A") == waiter_a->pid);
    assert(mutex_table_pcb_tiene_mutex(waiter_a, "MUTEX_A"));
    assert(mutex_table_owner(mutexes, "MUTEX_B") == MUTEX_TABLE_SIN_OWNER);
    assert(!mutex_table_pcb_tiene_mutex(owner, "MUTEX_A"));
    assert(!mutex_table_pcb_tiene_mutex(owner, "MUTEX_B"));
    assert(peer_registry_cpu_disponibles_count(registry) == 2u);
    assert(memoria.llamadas[memoria.cantidad - 1u].op == SCHED_MEM_FINALIZAR_PROCESO);
    assert(memoria.llamadas[memoria.cantidad - 1u].pid == owner->pid);

    t_io_scheduler *io_scheduler = io_scheduler_crear(scheduler, registry, NULL, NULL, NULL, NULL, NULL, NULL, NULL);
    assert(io_scheduler != NULL);
    assert(peer_registry_add_io(registry, 899, IO_SLEEP, "SLEEP_PENDING") != NULL);
    t_pcb *io_pid = crear_exec(scheduler, registry, 63);
    const char *sleep_args[1] = {"50"};
    t_scheduler_syscall_request sleep_req = {
        .pid = io_pid->pid,
        .tipo = SCHED_SYSCALL_SLEEP,
        .cantidad_parametros = 1,
        .parametros = sleep_args,
    };
    assert(scheduler_atender_syscall_io(scheduler, registry, io_scheduler, &sleep_req) == SCHED_SYSCALL_BLOQUEA);
    assert(io_scheduler_pendientes(io_scheduler, IO_SLEEP) == 1u);
    assert(scheduler_finalizar_proceso_con_recursos(scheduler,
                                                    registry,
                                                    mutexes,
                                                    io_scheduler,
                                                    io_pid->pid,
                                                    "ERROR",
                                                    NULL));
    assert(io_pid->estado == ESTADO_EXIT);
    assert(io_scheduler_pendientes(io_scheduler, IO_SLEEP) == 0u);
    assert(scheduler_cantidad_block(scheduler) == 0u);
    assert(peer_registry_remove_io_by_fd(registry, 899));

    t_pcb *running_io_pid = crear_exec(scheduler, registry, 64);
    assert(peer_registry_add_io(registry, 900, IO_SLEEP, "SLEEP_A") != NULL);
    t_scheduler_syscall_request running_sleep = {
        .pid = running_io_pid->pid,
        .tipo = SCHED_SYSCALL_SLEEP,
        .cantidad_parametros = 1,
        .parametros = sleep_args,
    };
    assert(scheduler_atender_syscall_io(scheduler, registry, io_scheduler, &running_sleep) == SCHED_SYSCALL_BLOQUEA);
    assert(io_scheduler_despachar_disponibles(io_scheduler, IO_SLEEP) == 1u);
    assert(peer_registry_io_disponibles_count(registry, IO_SLEEP) == 0u);
    assert(scheduler_finalizar_proceso_con_recursos(scheduler,
                                                    registry,
                                                    mutexes,
                                                    io_scheduler,
                                                    running_io_pid->pid,
                                                    "DISCONNECT",
                                                    NULL));
    assert(running_io_pid->estado == ESTADO_EXIT);
    assert(peer_registry_io_disponibles_count(registry, IO_SLEEP) == 1u);

    t_pcb *mem_fail_owner = crear_exec(scheduler, registry, 66);
    const char *args_c[1];
    t_scheduler_syscall_request lock_c = request_un_param(mem_fail_owner->pid, SCHED_SYSCALL_MUTEX_LOCK, "MUTEX_B", args_c);
    assert(scheduler_atender_syscall_mutex(scheduler, registry, mutexes, &lock_c) == SCHED_SYSCALL_CONTINUA);
    assert(mutex_table_owner(mutexes, "MUTEX_B") == mem_fail_owner->pid);
    memoria.rechazar_alloc = true;
    const char *mem_args[] = {"0", "64"};
    t_scheduler_syscall_request mem_fail = {
        .pid = mem_fail_owner->pid,
        .tipo = SCHED_SYSCALL_MEM_ALLOC,
        .cantidad_parametros = 2,
        .parametros = mem_args,
    };
    assert(scheduler_atender_syscall_con_recursos(scheduler,
                                                  registry,
                                                  mutexes,
                                                  io_scheduler,
                                                  &mem_fail,
                                                  NULL) == SCHED_SYSCALL_BLOQUEA);
    assert(mem_fail_owner->estado == ESTADO_BLOCK);
    assert(mem_fail_owner->mem_alloc_pendiente);
    assert(mutex_table_owner(mutexes, "MUTEX_B") == mem_fail_owner->pid);
    memoria.rechazar_alloc = false;
    assert(scheduler_finalizar_proceso_con_recursos(scheduler,
                                                    registry,
                                                    mutexes,
                                                    io_scheduler,
                                                    mem_fail_owner->pid,
                                                    "ERROR",
                                                    NULL));
    assert(mem_fail_owner->estado == ESTADO_EXIT);
    assert(!mem_fail_owner->mem_alloc_pendiente);
    assert(mutex_table_owner(mutexes, "MUTEX_B") == MUTEX_TABLE_SIN_OWNER);

    t_pcb *exit_pid = crear_exec(scheduler, registry, 65);
    t_scheduler_syscall_request exit_request = {
        .pid = exit_pid->pid,
        .tipo = SCHED_SYSCALL_EXIT,
        .cantidad_parametros = 0,
        .parametros = NULL,
    };
    assert(scheduler_atender_syscall_con_recursos(scheduler,
                                                  registry,
                                                  mutexes,
                                                  io_scheduler,
                                                  &exit_request,
                                                  NULL) == SCHED_SYSCALL_FINALIZA);
    assert(exit_pid->estado == ESTADO_EXIT);

    io_scheduler_destruir(io_scheduler);
    mutex_table_destruir(mutexes);
    peer_registry_destroy(registry);
    scheduler_destruir(scheduler);
    return 0;
}
