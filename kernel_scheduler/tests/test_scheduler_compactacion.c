#include "conexiones.h"
#include "peer_registry.h"
#include "scheduler.h"

#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>

typedef struct
{
    uint32_t pids[8];
    uint32_t generaciones[8];
    size_t cantidad;
} t_dispatch_compactacion_fake;

typedef struct
{
    uint32_t pids[8];
    uint32_t motivos[8];
    size_t cantidad;
} t_interrupcion_compactacion_fake;

static bool dispatch_compactacion_registrar(int cpu_fd, t_op_code op, uint32_t pid, uint32_t dispatch_generation, void *ctx)
{
    (void) cpu_fd;
    assert(op == OP_DISPATCH);
    t_dispatch_compactacion_fake *fake = ctx;
    assert(fake->cantidad < 8u);
    fake->pids[fake->cantidad] = pid;
    fake->generaciones[fake->cantidad] = dispatch_generation;
    fake->cantidad++;
    return true;
}

static bool interrupcion_compactacion_registrar(int cpu_fd, t_op_code op, uint32_t pid, uint32_t motivo, void *ctx)
{
    (void) cpu_fd;
    assert(op == OP_INTERRUMPIR);
    t_interrupcion_compactacion_fake *fake = ctx;
    assert(fake->cantidad < 8u);
    fake->pids[fake->cantidad] = pid;
    fake->motivos[fake->cantidad] = motivo;
    fake->cantidad++;
    return true;
}

static t_pcb *crear_y_admitir_compactacion(t_scheduler_state *scheduler, const char *path, int prioridad)
{
    t_pcb *pcb = scheduler_iniciar_proceso(scheduler, path, prioridad);
    assert(pcb != NULL);
    assert(scheduler_admitir_siguiente_new(scheduler) == pcb);
    return pcb;
}

static t_paquete *paquete_vacio(t_op_code op)
{
    t_buffer *buffer = buffer_crear(0u);
    assert(buffer != NULL);
    t_paquete *paquete = paquete_crear(op, buffer);
    assert(paquete != NULL);
    return paquete;
}

static t_paquete *paquete_pid_motivo_generacion(t_op_code op, uint32_t pid, uint32_t motivo, uint32_t dispatch_generation)
{
    t_buffer *buffer = buffer_crear(sizeof(uint32_t) * 3u);
    assert(buffer != NULL);
    buffer_agregar_uint32(buffer, pid);
    buffer_agregar_uint32(buffer, motivo);
    buffer_agregar_uint32(buffer, dispatch_generation);
    t_paquete *paquete = paquete_crear(op, buffer);
    assert(paquete != NULL);
    return paquete;
}

static bool socket_tiene_datos_compactacion(int fd, int timeout_ms)
{
    fd_set readfds;
    struct timeval timeout;

    FD_ZERO(&readfds);
    FD_SET(fd, &readfds);
    timeout.tv_sec = timeout_ms / 1000;
    timeout.tv_usec = (timeout_ms % 1000) * 1000;

    return select(fd + 1, &readfds, NULL, NULL, &timeout) > 0;
}

int run_test_scheduler_compactacion(void)
{
    int cpu_a[2];
    int cpu_b[2];
    int memoria[2];
    assert(socketpair(AF_UNIX, SOCK_STREAM, 0, cpu_a) == 0);
    assert(socketpair(AF_UNIX, SOCK_STREAM, 0, cpu_b) == 0);
    assert(socketpair(AF_UNIX, SOCK_STREAM, 0, memoria) == 0);

    t_scheduler_state *scheduler = scheduler_crear(NULL, NULL);
    t_peer_registry *registry = peer_registry_create();
    assert(scheduler != NULL);
    assert(registry != NULL);
    peer_registry_set_kernel_memory_fd(registry, memoria[0]);

    assert(peer_registry_add_cpu(registry, cpu_a[0]) != NULL);
    assert(peer_registry_add_cpu(registry, cpu_b[0]) != NULL);

    t_pcb *p0 = crear_y_admitir_compactacion(scheduler, "/p0", 0);
    t_pcb *p1 = crear_y_admitir_compactacion(scheduler, "/p1", 1);

    t_dispatch_compactacion_fake dispatch = {0};
    t_interrupcion_compactacion_fake interrupciones = {0};
    t_conexiones_runtime runtime = {
        .scheduler = scheduler,
        .registry = registry,
        .algoritmo = CONEXIONES_PLANIFICACION_FIFO,
        .enviar_dispatch = dispatch_compactacion_registrar,
        .dispatch_ctx = &dispatch,
        .enviar_interrupcion = interrupcion_compactacion_registrar,
        .interrupcion_ctx = &interrupciones,
    };

    assert(scheduler_dispatch_fifo(scheduler, registry, dispatch_compactacion_registrar, &dispatch) == 2u);
    assert(p0->estado == ESTADO_EXEC);
    assert(p1->estado == ESTADO_EXEC);

    t_paquete *pedido = paquete_vacio(OP_PEDIDO_COMPACTACION);
    assert(conexiones_procesar_paquete_kernel_memory(&runtime, pedido));
    paquete_destruir(pedido);

    assert(scheduler_compactacion_en_curso(scheduler));
    assert(interrupciones.cantidad == 2u);
    assert(interrupciones.motivos[0] == SCHED_INT_COMPACTACION);
    assert(interrupciones.motivos[1] == SCHED_INT_COMPACTACION);
    assert(scheduler_dispatch_fifo(scheduler, registry, dispatch_compactacion_registrar, &dispatch) == 0u);

    t_paquete *desalojo_0 = paquete_pid_motivo_generacion(OP_PROCESO_DESALOJADO,
                                                          dispatch.pids[0],
                                                          SCHED_INT_COMPACTACION,
                                                          dispatch.generaciones[0]);
    assert(conexiones_procesar_paquete_cpu(&runtime, cpu_a[0], desalojo_0));
    paquete_destruir(desalojo_0);
    assert(!socket_tiene_datos_compactacion(memoria[1], 100));

    t_paquete *desalojo_1 = paquete_pid_motivo_generacion(OP_PROCESO_DESALOJADO,
                                                          dispatch.pids[1],
                                                          SCHED_INT_COMPACTACION,
                                                          dispatch.generaciones[1]);
    assert(conexiones_procesar_paquete_cpu(&runtime, cpu_b[0], desalojo_1));
    paquete_destruir(desalojo_1);

    assert(socket_tiene_datos_compactacion(memoria[1], 250));
    t_paquete *confirmacion = recibir_paquete(memoria[1]);
    assert(confirmacion != NULL);
    assert(confirmacion->codigo_operacion == OP_CONFIRMAR_DESALOJO_COMPACTACION);
    paquete_destruir(confirmacion);

    assert(p0->estado == ESTADO_READY);
    assert(p1->estado == ESTADO_READY);
    assert(scheduler_cantidad_ready(scheduler) == 2u);
    assert(scheduler_dispatch_fifo(scheduler, registry, dispatch_compactacion_registrar, &dispatch) == 0u);

    t_paquete *fin = paquete_vacio(OP_FIN_COMPACTACION);
    assert(conexiones_procesar_paquete_kernel_memory(&runtime, fin));
    paquete_destruir(fin);

    assert(!scheduler_compactacion_en_curso(scheduler));
    assert(p0->estado == ESTADO_EXEC);
    assert(p1->estado == ESTADO_EXEC);

    scheduler_destruir(scheduler);
    peer_registry_destroy(registry);
    close(cpu_a[1]);
    close(cpu_b[1]);
    close(memoria[1]);
    return 0;
}
