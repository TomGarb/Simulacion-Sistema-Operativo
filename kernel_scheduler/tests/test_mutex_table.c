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
    uint32_t pids[8];
    size_t cantidad;
} t_dispatch_fake;

typedef struct
{
    char mensajes[32][160];
    size_t cantidad;
} t_log_fake;

static void log_registrar(const char *mensaje, void *ctx)
{
    t_log_fake *fake = ctx;
    assert(fake->cantidad < 32u);
    snprintf(fake->mensajes[fake->cantidad], sizeof(fake->mensajes[fake->cantidad]), "%s", mensaje != NULL ? mensaje : "");
    fake->cantidad++;
}

static bool logs_contienen(t_log_fake *fake, const char *esperado)
{
    for (size_t i = 0; i < fake->cantidad; i++)
    {
        if (strcmp(fake->mensajes[i], esperado) == 0)
        {
            return true;
        }
    }
    return false;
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
    t_pcb *pcb = scheduler_iniciar_proceso(scheduler, "/programas/mutex.ansisop", 1);
    assert(pcb != NULL);
    assert(scheduler_admitir_siguiente_new(scheduler) == pcb);
    assert(peer_registry_add_cpu(registry, cpu_fd) != NULL);
    t_dispatch_fake dispatch = {0};
    assert(scheduler_dispatch_fifo(scheduler, registry, dispatch_registrar, &dispatch) >= 1u);
    assert(dispatch.cantidad >= 1u);
    assert(pcb->estado == ESTADO_EXEC);
    return pcb;
}

static t_scheduler_syscall_request mutex_req(uint32_t pid,
                                             t_scheduler_syscall_tipo tipo,
                                             const char *nombre,
                                             const char **args_out)
{
    args_out[0] = nombre;
    t_scheduler_syscall_request request = {
        .pid = pid,
        .tipo = tipo,
        .cantidad_parametros = 1,
        .parametros = args_out,
    };
    return request;
}

int run_test_mutex_table(void)
{
    char *log_toma = scheduler_log_formatear_mutex_tomado(7u, "MUTEX_A");
    assert(log_toma != NULL);
    assert(strcmp(log_toma, "## (7) Toma el Mutex MUTEX_A") == 0);
    free(log_toma);

    char *log_libera = scheduler_log_formatear_mutex_liberado(7u, "MUTEX_A");
    assert(log_libera != NULL);
    assert(strcmp(log_libera, "## (7) Libera el Mutex MUTEX_A") == 0);
    free(log_libera);

    t_mutex_table *tabla = mutex_table_crear();
    assert(tabla != NULL);
    assert(mutex_table_crear_mutex(tabla, "MUTEX_A"));
    assert(mutex_table_existe(tabla, "MUTEX_A"));
    assert(!mutex_table_crear_mutex(tabla, "MUTEX_A"));
    assert(mutex_table_owner(tabla, "MUTEX_A") == MUTEX_TABLE_SIN_OWNER);

    t_scheduler_state *scheduler = scheduler_crear(NULL, NULL);
    t_peer_registry *registry = peer_registry_create();
    t_log_fake logs = {0};
    assert(scheduler != NULL);
    assert(registry != NULL);
    scheduler_set_log_sink(scheduler, log_registrar, &logs);

    t_pcb *owner = crear_exec(scheduler, registry, 51);
    const char *args_create_b[1];
    t_scheduler_syscall_request create_b = mutex_req(owner->pid, SCHED_SYSCALL_MUTEX_CREATE, "MUTEX_B", args_create_b);
    assert(scheduler_atender_syscall_mutex(scheduler, registry, tabla, &create_b) == SCHED_SYSCALL_CONTINUA);
    assert(mutex_table_existe(tabla, "MUTEX_B"));

    const char *args_owner[1];
    t_scheduler_syscall_request lock_owner = mutex_req(owner->pid, SCHED_SYSCALL_MUTEX_LOCK, "MUTEX_A", args_owner);
    assert(scheduler_atender_syscall_mutex(scheduler, registry, tabla, &lock_owner) == SCHED_SYSCALL_CONTINUA);
    assert(strcmp(logs.mensajes[logs.cantidad - 1u], "## (0) Toma el Mutex MUTEX_A") == 0);
    assert(owner->estado == ESTADO_EXEC);
    assert(mutex_table_owner(tabla, "MUTEX_A") == owner->pid);
    assert(mutex_table_pcb_tiene_mutex(owner, "MUTEX_A"));
    assert(peer_registry_cpu_disponibles_count(registry) == 0u);

    t_pcb *waiter_a = crear_exec(scheduler, registry, 52);
    const char *args_waiter_a[1];
    t_scheduler_syscall_request lock_waiter_a = mutex_req(waiter_a->pid, SCHED_SYSCALL_MUTEX_LOCK, "MUTEX_A", args_waiter_a);
    assert(scheduler_atender_syscall_mutex(scheduler, registry, tabla, &lock_waiter_a) == SCHED_SYSCALL_BLOQUEA);
    assert(waiter_a->estado == ESTADO_BLOCK);
    assert(owner->prioridad_efectiva == owner->prioridad_base);
    assert(waiter_a->prioridad_efectiva == waiter_a->prioridad_base);
    assert(scheduler_cantidad_block(scheduler) == 1u);
    assert(mutex_table_esperando(tabla, "MUTEX_A") == 1u);
    assert(peer_registry_cpu_disponibles_count(registry) == 1u);

    t_pcb *waiter_b = crear_exec(scheduler, registry, 53);
    const char *args_waiter_b[1];
    t_scheduler_syscall_request lock_waiter_b = mutex_req(waiter_b->pid, SCHED_SYSCALL_MUTEX_LOCK, "MUTEX_A", args_waiter_b);
    assert(scheduler_atender_syscall_mutex(scheduler, registry, tabla, &lock_waiter_b) == SCHED_SYSCALL_BLOQUEA);
    assert(waiter_b->estado == ESTADO_BLOCK);
    assert(mutex_table_esperando(tabla, "MUTEX_A") == 2u);

    const char *args_unlock[1];
    t_scheduler_syscall_request unlock_owner = mutex_req(owner->pid, SCHED_SYSCALL_MUTEX_UNLOCK, "MUTEX_A", args_unlock);
    assert(scheduler_atender_syscall_mutex(scheduler, registry, tabla, &unlock_owner) == SCHED_SYSCALL_CONTINUA);
    assert(logs_contienen(&logs, "## (0) Libera el Mutex MUTEX_A"));
    assert(!mutex_table_pcb_tiene_mutex(owner, "MUTEX_A"));
    assert(waiter_a->estado == ESTADO_READY);
    assert(waiter_b->estado == ESTADO_BLOCK);
    assert(mutex_table_owner(tabla, "MUTEX_A") == waiter_a->pid);
    assert(mutex_table_pcb_tiene_mutex(waiter_a, "MUTEX_A"));
    assert(mutex_table_esperando(tabla, "MUTEX_A") == 1u);

    t_scheduler_syscall_request invalid_unlock = mutex_req(waiter_b->pid, SCHED_SYSCALL_MUTEX_UNLOCK, "MUTEX_A", args_unlock);
    assert(scheduler_atender_syscall_mutex(scheduler, registry, tabla, &invalid_unlock) == SCHED_SYSCALL_FINALIZA);
    assert(waiter_b->estado == ESTADO_EXIT);

    t_scheduler_syscall_request lock_missing = mutex_req(owner->pid, SCHED_SYSCALL_MUTEX_LOCK, "NO_EXISTE", args_owner);
    assert(scheduler_atender_syscall_mutex(scheduler, registry, tabla, &lock_missing) == SCHED_SYSCALL_FINALIZA);
    assert(owner->estado == ESTADO_EXIT);

    peer_registry_destroy(registry);
    scheduler_destruir(scheduler);
    mutex_table_destruir(tabla);
    return 0;
}
