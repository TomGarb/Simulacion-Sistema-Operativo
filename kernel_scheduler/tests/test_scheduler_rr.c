#include "scheduler.h"
#include "peer_registry.h"
#include "conexion.h"

#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

typedef struct
{
    int cpu_fd;
    t_op_code op;
    uint32_t pid;
} t_dispatch_llamada;

typedef struct
{
    int cpu_fd;
    t_op_code op;
    uint32_t pid;
    uint32_t motivo;
} t_interrupcion_llamada;

typedef struct
{
    t_dispatch_llamada dispatches[8];
    size_t dispatch_count;
    t_interrupcion_llamada interrupciones[8];
    size_t interrupcion_count;
} t_rr_fake;

static bool registrar_dispatch_rr(int cpu_fd, t_op_code op, uint32_t pid, uint32_t dispatch_generation, void *ctx)
{
    (void) dispatch_generation;
    t_rr_fake *fake = ctx;
    assert(fake->dispatch_count < 8u);
    fake->dispatches[fake->dispatch_count].cpu_fd = cpu_fd;
    fake->dispatches[fake->dispatch_count].op = op;
    fake->dispatches[fake->dispatch_count].pid = pid;
    fake->dispatch_count++;
    return true;
}

static bool registrar_interrupcion_rr(int cpu_fd, t_op_code op, uint32_t pid, uint32_t motivo, void *ctx)
{
    t_rr_fake *fake = ctx;
    assert(fake->interrupcion_count < 8u);
    fake->interrupciones[fake->interrupcion_count].cpu_fd = cpu_fd;
    fake->interrupciones[fake->interrupcion_count].op = op;
    fake->interrupciones[fake->interrupcion_count].pid = pid;
    fake->interrupciones[fake->interrupcion_count].motivo = motivo;
    fake->interrupcion_count++;
    return true;
}

static void crear_socket_pair(int sockets[2])
{
    int result = socketpair(AF_UNIX, SOCK_STREAM, 0, sockets);
    assert(result == 0);
}

static t_pcb *crear_y_admitir_rr(t_scheduler_state *scheduler, const char *path, int prioridad)
{
    t_pcb *pcb = scheduler_iniciar_proceso(scheduler, path, prioridad);
    assert(pcb != NULL);
    assert(scheduler_admitir_siguiente_new(scheduler) == pcb);
    return pcb;
}

static void esperar_interrupciones(t_rr_fake *fake, size_t esperadas)
{
    for (int intento = 0; intento < 50 && fake->interrupcion_count < esperadas; intento++)
    {
        usleep(1000);
    }
}

int run_test_scheduler_rr(void)
{
    int cpu_a[2];
    crear_socket_pair(cpu_a);

    t_peer_registry *registry = peer_registry_create();
    assert(registry != NULL);
    t_cpu_peer *cpu = peer_registry_add_cpu(registry, cpu_a[0]);
    assert(cpu != NULL);

    t_scheduler_state *scheduler = scheduler_crear(NULL, NULL);
    assert(scheduler != NULL);
    t_pcb *pid0 = crear_y_admitir_rr(scheduler, "/programas/init.ansisop", 0);
    t_pcb *pid1 = crear_y_admitir_rr(scheduler, "/programas/editor.ansisop", 4);

    t_rr_fake fake = {0};
    size_t enviados = scheduler_dispatch_rr(scheduler, registry, registrar_dispatch_rr, &fake, 25u, NULL, NULL);
    assert(enviados == 1u);
    assert(fake.dispatch_count == 1u);
    assert(fake.dispatches[0].op == OP_DISPATCH);
    assert(fake.dispatches[0].pid == pid0->pid);
    assert(pid0->estado == ESTADO_EXEC);
    assert(pid1->estado == ESTADO_READY);
    uint32_t generacion_pid0 = pid0->dispatch_generation;

    bool interrumpio = scheduler_rr_quantum_expirado(scheduler,
                                                     pid0->pid,
                                                     generacion_pid0,
                                                     fake.dispatches[0].cpu_fd,
                                                     registrar_interrupcion_rr,
                                                     &fake);
    assert(interrumpio);
    assert(fake.interrupcion_count == 1u);
    assert(fake.interrupciones[0].cpu_fd == cpu_a[0]);
    assert(fake.interrupciones[0].op == OP_INTERRUMPIR);
    assert(fake.interrupciones[0].pid == pid0->pid);
    assert(fake.interrupciones[0].motivo == SCHED_INT_FIN_QUANTUM);
    assert(pid0->estado == ESTADO_EXEC);
    assert(scheduler_cantidad_ready(scheduler) == 1u);

    bool stale = scheduler_registrar_desalojo_quantum(scheduler,
                                                      registry,
                                                      pid0->pid,
                                                      generacion_pid0 - 1u,
                                                      NULL);
    assert(!stale);
    assert(pid0->estado == ESTADO_EXEC);
    assert(scheduler_cantidad_ready(scheduler) == 1u);
    assert(peer_registry_cpu_disponibles_count(registry) == 0u);

    char *log_desalojo = NULL;
    bool valido = scheduler_registrar_desalojo_quantum(scheduler,
                                                       registry,
                                                       pid0->pid,
                                                       generacion_pid0,
                                                       &log_desalojo);
    assert(valido);
    assert(log_desalojo != NULL);
    assert(strcmp(log_desalojo, "## (0) - Desalojado por fin de quantum") == 0);
    assert(pid0->estado == ESTADO_READY);
    assert(pid0->cpu_id == -1);
    assert(scheduler_cantidad_ready(scheduler) == 2u);
    assert(peer_registry_cpu_disponibles_count(registry) == 1u);
    free(log_desalojo);

    enviados = scheduler_dispatch_rr(scheduler,
                                     registry,
                                     registrar_dispatch_rr,
                                     &fake,
                                     1u,
                                     registrar_interrupcion_rr,
                                     &fake);
    assert(enviados == 1u);
    assert(fake.dispatch_count == 2u);
    assert(fake.dispatches[1].pid == pid1->pid);
    assert(pid1->estado == ESTADO_EXEC);
    assert(pid0->estado == ESTADO_READY);
    esperar_interrupciones(&fake, 2u);
    assert(fake.interrupcion_count == 2u);
    assert(fake.interrupciones[1].cpu_fd == cpu_a[0]);
    assert(fake.interrupciones[1].op == OP_INTERRUMPIR);
    assert(fake.interrupciones[1].pid == pid1->pid);
    assert(fake.interrupciones[1].motivo == SCHED_INT_FIN_QUANTUM);

    scheduler_destruir(scheduler);
    peer_registry_destroy(registry);
    close(cpu_a[1]);
    return 0;
}
