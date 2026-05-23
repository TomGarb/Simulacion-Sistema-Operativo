#include "scheduler.h"
#include "peer_registry.h"

#include <assert.h>
#include <stdint.h>
#include <sys/socket.h>
#include <unistd.h>

typedef struct
{
    uint32_t pids[8];
    uint32_t generaciones[8];
    size_t cantidad;
} t_dispatch_fake;

typedef struct
{
    uint32_t pid;
    uint32_t motivo;
    int cpu_fd;
    size_t cantidad;
} t_interrupcion_fake;

static bool dispatch_registrar(int cpu_fd, t_op_code op, uint32_t pid, uint32_t dispatch_generation, void *ctx)
{
    (void) cpu_fd;
    assert(op == OP_DISPATCH);
    t_dispatch_fake *fake = ctx;
    assert(fake->cantidad < 8u);
    fake->pids[fake->cantidad] = pid;
    fake->generaciones[fake->cantidad] = dispatch_generation;
    fake->cantidad++;
    return true;
}

static bool interrupcion_registrar(int cpu_fd, t_op_code op, uint32_t pid, uint32_t motivo, void *ctx)
{
    assert(op == OP_INTERRUMPIR);
    t_interrupcion_fake *fake = ctx;
    fake->pid = pid;
    fake->motivo = motivo;
    fake->cpu_fd = cpu_fd;
    fake->cantidad++;
    return true;
}

static t_pcb *crear_y_admitir(t_scheduler_state *scheduler, const char *path, int prioridad)
{
    t_pcb *pcb = scheduler_iniciar_proceso(scheduler, path, prioridad);
    assert(pcb != NULL);
    assert(scheduler_admitir_siguiente_new(scheduler) == pcb);
    return pcb;
}

int run_test_scheduler_cmn(void)
{
    int cpu_a[2];
    int cpu_b[2];
    assert(socketpair(AF_UNIX, SOCK_STREAM, 0, cpu_a) == 0);
    assert(socketpair(AF_UNIX, SOCK_STREAM, 0, cpu_b) == 0);

    t_scheduler_algoritmo_cola colas[] = {SCHED_COLA_FIFO, SCHED_COLA_FIFO, SCHED_COLA_FIFO};
    t_scheduler_state *scheduler = scheduler_crear(NULL, NULL);
    t_peer_registry *registry = peer_registry_create();
    assert(scheduler != NULL);
    assert(registry != NULL);
    assert(scheduler_configurar_planificacion(scheduler, SCHED_PLANIFICACION_CMN, colas, 3u, 10u, false));

    assert(peer_registry_add_cpu(registry, cpu_a[0]) != NULL);
    assert(peer_registry_add_cpu(registry, cpu_b[0]) != NULL);

    t_pcb *p2 = crear_y_admitir(scheduler, "/p2", 2);
    t_pcb *p0 = crear_y_admitir(scheduler, "/p0", 0);
    t_pcb *p1 = crear_y_admitir(scheduler, "/p1", 1);

    t_dispatch_fake dispatch = {0};
    assert(scheduler_dispatch_cmn(scheduler, registry, dispatch_registrar, &dispatch, interrupcion_registrar, NULL) == 2u);
    assert(dispatch.cantidad == 2u);
    assert(dispatch.pids[0] == p0->pid);
    assert(dispatch.pids[1] == p1->pid);
    assert(p0->estado == ESTADO_EXEC);
    assert(p1->estado == ESTADO_EXEC);
    assert(p2->estado == ESTADO_READY);

    scheduler_destruir(scheduler);
    peer_registry_destroy(registry);
    close(cpu_a[1]);
    close(cpu_b[1]);

    int cpu_c[2];
    assert(socketpair(AF_UNIX, SOCK_STREAM, 0, cpu_c) == 0);
    scheduler = scheduler_crear(NULL, NULL);
    registry = peer_registry_create();
    assert(scheduler != NULL);
    assert(registry != NULL);
    assert(scheduler_configurar_planificacion(scheduler, SCHED_PLANIFICACION_CMN, colas, 3u, 10u, true));
    assert(peer_registry_add_cpu(registry, cpu_c[0]) != NULL);

    t_pcb *baja = crear_y_admitir(scheduler, "/baja", 2);
    dispatch = (t_dispatch_fake) {0};
    assert(scheduler_dispatch_cmn(scheduler, registry, dispatch_registrar, &dispatch, interrupcion_registrar, NULL) == 1u);
    assert(baja->estado == ESTADO_EXEC);
    uint32_t generacion_baja = baja->dispatch_generation;

    t_pcb *alta = crear_y_admitir(scheduler, "/alta", 0);
    t_interrupcion_fake interrupcion = {0};
    t_scheduler_desalojo_prioridad desalojo = {0};
    assert(scheduler_cmn_solicitar_desalojo_prioritario(scheduler, registry, interrupcion_registrar, &interrupcion, &desalojo));
    assert(interrupcion.cantidad == 1u);
    assert(interrupcion.pid == baja->pid);
    assert(interrupcion.motivo == SCHED_INT_DESALOJO_PRIORIDAD);
    assert(desalojo.pid_desalojado == baja->pid);
    assert(desalojo.pid_nuevo == alta->pid);

    assert(scheduler_registrar_desalojo_prioridad(scheduler, registry, baja->pid, generacion_baja));
    assert(baja->estado == ESTADO_READY);
    dispatch = (t_dispatch_fake) {0};
    assert(scheduler_dispatch_cmn(scheduler, registry, dispatch_registrar, &dispatch, interrupcion_registrar, NULL) == 1u);
    assert(dispatch.pids[0] == alta->pid);
    assert(alta->estado == ESTADO_EXEC);

    scheduler_destruir(scheduler);
    peer_registry_destroy(registry);
    close(cpu_c[1]);

    return 0;
}
