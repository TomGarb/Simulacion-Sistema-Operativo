#include "mutex_table.h"
#include "peer_registry.h"
#include "scheduler.h"
#include "syscalls.h"

#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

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
    assert(fake->cantidad < 8u);
    fake->pids[fake->cantidad++] = pid;
    return true;
}

static bool interrupcion_ignorada(int cpu_fd, t_op_code op, uint32_t pid, uint32_t motivo, void *ctx)
{
    (void) cpu_fd;
    (void) op;
    (void) pid;
    (void) motivo;
    (void) ctx;
    return true;
}

typedef struct
{
    char mensajes[16][128];
    size_t cantidad;
} t_logs_fake;

static void capturar_log(const char *mensaje, void *ctx)
{
    t_logs_fake *logs = ctx;
    assert(logs->cantidad < 16u);
    snprintf(logs->mensajes[logs->cantidad], sizeof(logs->mensajes[logs->cantidad]), "%s", mensaje);
    logs->cantidad++;
}

static bool logs_contienen(const t_logs_fake *logs, const char *esperado)
{
    for (size_t i = 0; i < logs->cantidad; i++)
    {
        if (strcmp(logs->mensajes[i], esperado) == 0)
        {
            return true;
        }
    }
    return false;
}

static t_pcb *crear_y_admitir(t_scheduler_state *scheduler, const char *path, int prioridad)
{
    t_pcb *pcb = scheduler_iniciar_proceso(scheduler, path, prioridad);
    assert(pcb != NULL);
    assert(scheduler_admitir_siguiente_new(scheduler) == pcb);
    return pcb;
}

int run_test_mutex_priority_inheritance(void)
{
    int cpu_a[2];
    int cpu_b[2];
    assert(socketpair(AF_UNIX, SOCK_STREAM, 0, cpu_a) == 0);
    assert(socketpair(AF_UNIX, SOCK_STREAM, 0, cpu_b) == 0);

    t_scheduler_algoritmo_cola colas[] = {SCHED_COLA_FIFO, SCHED_COLA_FIFO, SCHED_COLA_FIFO};
    t_scheduler_state *scheduler = scheduler_crear(NULL, NULL);
    t_peer_registry *registry = peer_registry_create();
    t_mutex_table *mutexes = mutex_table_crear();
    t_logs_fake logs = {0};
    assert(scheduler != NULL);
    assert(registry != NULL);
    assert(mutexes != NULL);
    scheduler_set_log_sink(scheduler, capturar_log, &logs);
    assert(scheduler_configurar_planificacion(scheduler, SCHED_PLANIFICACION_CMN, colas, 3u, 10u, false));

    assert(peer_registry_add_cpu(registry, cpu_a[0]) != NULL);
    assert(peer_registry_add_cpu(registry, cpu_b[0]) != NULL);

    t_pcb *owner = crear_y_admitir(scheduler, "/owner", 2);
    t_pcb *waiter = crear_y_admitir(scheduler, "/waiter", 0);

    t_dispatch_fake dispatch = {0};
    assert(scheduler_dispatch_cmn(scheduler, registry, dispatch_registrar, &dispatch, interrupcion_ignorada, NULL) == 2u);
    assert(owner->estado == ESTADO_EXEC);
    assert(waiter->estado == ESTADO_EXEC);

    const char *mutex_param[] = {"MUTEX_A"};
    t_scheduler_syscall_request crear = {
        .pid = owner->pid,
        .tipo = SCHED_SYSCALL_MUTEX_CREATE,
        .cantidad_parametros = 1u,
        .parametros = mutex_param,
    };
    assert(scheduler_atender_syscall_mutex(scheduler, registry, mutexes, &crear) == SCHED_SYSCALL_CONTINUA);

    t_scheduler_syscall_request lock_owner = crear;
    lock_owner.tipo = SCHED_SYSCALL_MUTEX_LOCK;
    assert(scheduler_atender_syscall_mutex(scheduler, registry, mutexes, &lock_owner) == SCHED_SYSCALL_CONTINUA);
    assert(owner->prioridad_efectiva == owner->prioridad_base);

    t_scheduler_syscall_request lock_waiter = lock_owner;
    lock_waiter.pid = waiter->pid;
    assert(scheduler_atender_syscall_mutex(scheduler, registry, mutexes, &lock_waiter) == SCHED_SYSCALL_BLOQUEA);
    assert(waiter->estado == ESTADO_BLOCK);
    assert(owner->prioridad_efectiva == waiter->prioridad_efectiva);
    assert(logs_contienen(&logs, "## 0 Cambio de prioridad: 2 - 0"));

    t_scheduler_syscall_request unlock_owner = lock_owner;
    unlock_owner.tipo = SCHED_SYSCALL_MUTEX_UNLOCK;
    assert(scheduler_atender_syscall_mutex(scheduler, registry, mutexes, &unlock_owner) == SCHED_SYSCALL_CONTINUA);
    assert(owner->prioridad_efectiva == owner->prioridad_base);
    assert(waiter->estado == ESTADO_READY);
    assert(mutex_table_owner(mutexes, "MUTEX_A") == waiter->pid);
    assert(logs_contienen(&logs, "## 0 Cambio de prioridad: 0 - 2"));

    mutex_table_destruir(mutexes);
    scheduler_destruir(scheduler);
    peer_registry_destroy(registry);
    close(cpu_a[1]);
    close(cpu_b[1]);

    int cpu_c[2];
    int cpu_d[2];
    assert(socketpair(AF_UNIX, SOCK_STREAM, 0, cpu_c) == 0);
    assert(socketpair(AF_UNIX, SOCK_STREAM, 0, cpu_d) == 0);

    scheduler = scheduler_crear(NULL, NULL);
    registry = peer_registry_create();
    mutexes = mutex_table_crear();
    logs = (t_logs_fake) {0};
    assert(scheduler != NULL);
    assert(registry != NULL);
    assert(mutexes != NULL);
    scheduler_set_log_sink(scheduler, capturar_log, &logs);
    assert(scheduler_configurar_planificacion(scheduler, SCHED_PLANIFICACION_CMN, colas, 3u, 10u, false));

    assert(peer_registry_add_cpu(registry, cpu_c[0]) != NULL);
    assert(peer_registry_add_cpu(registry, cpu_d[0]) != NULL);

    owner = crear_y_admitir(scheduler, "/owner-finaliza", 2);
    waiter = crear_y_admitir(scheduler, "/waiter-finaliza", 0);

    dispatch = (t_dispatch_fake) {0};
    assert(scheduler_dispatch_cmn(scheduler, registry, dispatch_registrar, &dispatch, interrupcion_ignorada, NULL) == 2u);

    const char *mutex_b_param[] = {"MUTEX_B"};
    crear = (t_scheduler_syscall_request) {
        .pid = owner->pid,
        .tipo = SCHED_SYSCALL_MUTEX_CREATE,
        .cantidad_parametros = 1u,
        .parametros = mutex_b_param,
    };
    assert(scheduler_atender_syscall_mutex(scheduler, registry, mutexes, &crear) == SCHED_SYSCALL_CONTINUA);

    lock_owner = crear;
    lock_owner.tipo = SCHED_SYSCALL_MUTEX_LOCK;
    assert(scheduler_atender_syscall_mutex(scheduler, registry, mutexes, &lock_owner) == SCHED_SYSCALL_CONTINUA);

    lock_waiter = lock_owner;
    lock_waiter.pid = waiter->pid;
    assert(scheduler_atender_syscall_mutex(scheduler, registry, mutexes, &lock_waiter) == SCHED_SYSCALL_BLOQUEA);
    assert(owner->prioridad_efectiva == waiter->prioridad_efectiva);
    assert(mutex_table_esperando(mutexes, "MUTEX_B") == 1u);

    char *log_finalizacion = NULL;
    assert(scheduler_finalizar_proceso_con_recursos(scheduler,
                                                    registry,
                                                    mutexes,
                                                    NULL,
                                                    waiter->pid,
                                                    "SUCCESS",
                                                    &log_finalizacion));
    free(log_finalizacion);
    assert(waiter->estado == ESTADO_EXIT);
    assert(mutex_table_esperando(mutexes, "MUTEX_B") == 0u);
    assert(owner->prioridad_efectiva == owner->prioridad_base);

    mutex_table_destruir(mutexes);
    scheduler_destruir(scheduler);
    peer_registry_destroy(registry);
    close(cpu_c[1]);
    close(cpu_d[1]);

    return 0;
}
