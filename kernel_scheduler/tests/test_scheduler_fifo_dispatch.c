#include "scheduler.h"
#include "peer_registry.h"
#include "conexion.h"

#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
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
    t_dispatch_llamada llamadas[8];
    size_t cantidad;
} t_dispatch_fake;

static bool registrar_dispatch(int cpu_fd, t_op_code op, uint32_t pid, uint32_t dispatch_generation, void *ctx)
{
    (void) dispatch_generation;
    t_dispatch_fake *fake = ctx;
    assert(fake->cantidad < 8u);
    fake->llamadas[fake->cantidad].cpu_fd = cpu_fd;
    fake->llamadas[fake->cantidad].op = op;
    fake->llamadas[fake->cantidad].pid = pid;
    fake->cantidad++;
    return true;
}

static void crear_socket_pair(int sockets[2])
{
    int result = socketpair(AF_UNIX, SOCK_STREAM, 0, sockets);
    assert(result == 0);
}

static t_pcb *crear_y_admitir(t_scheduler_state *scheduler, const char *path, int prioridad)
{
    t_pcb *pcb = scheduler_iniciar_proceso(scheduler, path, prioridad);
    assert(pcb != NULL);
    assert(scheduler_admitir_siguiente_new(scheduler) == pcb);
    return pcb;
}

int run_test_scheduler_fifo_dispatch(void)
{
    int cpu_a[2];
    int cpu_b[2];
    crear_socket_pair(cpu_a);
    crear_socket_pair(cpu_b);

    t_peer_registry *registry = peer_registry_create();
    assert(registry != NULL);
    t_cpu_peer *primer_cpu = peer_registry_add_cpu(registry, cpu_a[0]);
    t_cpu_peer *segundo_cpu = peer_registry_add_cpu(registry, cpu_b[0]);
    assert(primer_cpu != NULL);
    assert(segundo_cpu != NULL);
    assert(peer_registry_cpu_disponibles_count(registry) == 2u);

    t_scheduler_state *scheduler = scheduler_crear(NULL, NULL);
    assert(scheduler != NULL);
    t_pcb *pid0 = crear_y_admitir(scheduler, "/programas/init.ansisop", 0);
    t_pcb *pid1 = crear_y_admitir(scheduler, "/programas/editor.ansisop", 7);
    t_pcb *pid2 = crear_y_admitir(scheduler, "/programas/shell.ansisop", 2);
    assert(scheduler_cantidad_ready(scheduler) == 3u);

    t_dispatch_fake dispatch = {0};
    size_t enviados = scheduler_dispatch_fifo(scheduler, registry, registrar_dispatch, &dispatch);
    assert(enviados == 2u);
    assert(dispatch.cantidad == 2u);
    assert(dispatch.llamadas[0].cpu_fd == cpu_a[0]);
    assert(dispatch.llamadas[0].op == OP_DISPATCH);
    assert(dispatch.llamadas[0].pid == pid0->pid);
    assert(dispatch.llamadas[1].cpu_fd == cpu_b[0]);
    assert(dispatch.llamadas[1].op == OP_DISPATCH);
    assert(dispatch.llamadas[1].pid == pid1->pid);
    assert(pid0->estado == ESTADO_EXEC);
    assert(pid1->estado == ESTADO_EXEC);
    assert(pid2->estado == ESTADO_READY);
    assert(pid0->cpu_id == (int) primer_cpu->cpu_runtime_id);
    assert(pid1->cpu_id == (int) segundo_cpu->cpu_runtime_id);
    assert(scheduler_cantidad_ready(scheduler) == 1u);
    assert(peer_registry_cpu_disponibles_count(registry) == 0u);

    assert(peer_registry_liberar_cpu_por_pid(registry, pid0->pid));
    assert(peer_registry_cpu_disponibles_count(registry) == 1u);
    enviados = scheduler_dispatch_fifo(scheduler, registry, registrar_dispatch, &dispatch);
    assert(enviados == 1u);
    assert(dispatch.cantidad == 3u);
    assert(dispatch.llamadas[2].cpu_fd == cpu_a[0]);
    assert(dispatch.llamadas[2].op == OP_DISPATCH);
    assert(dispatch.llamadas[2].pid == pid2->pid);
    assert(pid2->estado == ESTADO_EXEC);
    assert(pid2->cpu_id == (int) primer_cpu->cpu_runtime_id);
    assert(scheduler_cantidad_ready(scheduler) == 0u);

    scheduler_destruir(scheduler);
    peer_registry_destroy(registry);
    close(cpu_a[1]);
    close(cpu_b[1]);
    return 0;
}
