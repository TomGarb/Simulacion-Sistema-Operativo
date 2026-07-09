#include "conexiones.h"
#include "io_scheduler.h"
#include "scheduler.h"
#include "syscalls.h"

#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

typedef struct
{
    t_scheduler_mem_op ops[32];
    uint32_t pids[32];
    bool rechazar_susp_pid[32];
    bool rechazar_desusp_pid[32];
    bool rechazar_alloc;
    size_t cantidad;
} t_mem_susp_fake;

static bool memoria_suspension(t_scheduler_mem_op op, uint32_t pid, const char *path, void *ctx)
{
    (void) path;
    t_mem_susp_fake *fake = ctx;
    assert(fake->cantidad < 32u);
    fake->ops[fake->cantidad] = op;
    fake->pids[fake->cantidad] = pid;
    fake->cantidad++;
    if (op == SCHED_MEM_SUSPENDER_PROCESO && fake->rechazar_susp_pid[pid])
    {
        return false;
    }
    if (op == SCHED_MEM_DESUSPENDER_PROCESO && fake->rechazar_desusp_pid[pid])
    {
        return false;
    }
    if (op == SCHED_MEM_ALLOC && fake->rechazar_alloc)
    {
        return false;
    }
    return true;
}

typedef struct
{
    uint32_t pids[8];
    size_t cantidad;
} t_dispatch_susp_fake;

static bool dispatch_suspension(int cpu_fd, t_op_code op, uint32_t pid, uint32_t dispatch_generation, void *ctx)
{
    (void) cpu_fd;
    (void) dispatch_generation;
    assert(op == OP_DISPATCH);
    t_dispatch_susp_fake *fake = ctx;
    fake->pids[fake->cantidad++] = pid;
    return true;
}

static t_pcb *crear_exec_susp(t_scheduler_state *scheduler, t_peer_registry *registry, int cpu_fd, int prioridad)
{
    t_pcb *pcb = scheduler_iniciar_proceso(scheduler, "/programas/susp.ansisop", prioridad);
    assert(pcb != NULL);
    assert(scheduler_admitir_siguiente_new(scheduler) == pcb);
    assert(peer_registry_add_cpu(registry, cpu_fd) != NULL);
    t_dispatch_susp_fake dispatch = {0};
    assert(scheduler_dispatch_fifo(scheduler, registry, dispatch_suspension, &dispatch) >= 1u);
    assert(pcb->estado == ESTADO_EXEC);
    return pcb;
}

typedef struct
{
    uint32_t pids[8];
    uint32_t milisegundos[8];
    size_t cantidad;
} t_io_susp_fake;

static bool sleep_suspension(int fd_io, uint32_t pid, uint32_t milisegundos, void *ctx)
{
    (void) fd_io;
    t_io_susp_fake *fake = ctx;
    assert(fake->cantidad < 8u);
    fake->pids[fake->cantidad] = pid;
    fake->milisegundos[fake->cantidad] = milisegundos;
    fake->cantidad++;
    return true;
}

static t_paquete *paquete_vacio_susp(t_op_code op)
{
    t_buffer *buffer = buffer_crear(0u);
    assert(buffer != NULL);
    t_paquete *paquete = paquete_crear(op, buffer);
    assert(paquete != NULL);
    return paquete;
}

static t_paquete *paquete_io_finalizada_susp(uint32_t pid)
{
    t_buffer *buffer = buffer_crear(sizeof(uint32_t));
    assert(buffer != NULL);
    buffer_agregar_uint32(buffer, pid);
    t_paquete *paquete = paquete_crear(OP_IO_FINALIZADA, buffer);
    assert(paquete != NULL);
    return paquete;
}

int run_test_scheduler_suspension(void)
{
    t_mem_susp_fake memoria = {0};
    t_scheduler_state *scheduler = scheduler_crear(memoria_suspension, &memoria);
    t_peer_registry *registry = peer_registry_create();
    assert(scheduler != NULL);
    assert(registry != NULL);

    t_pcb *p0 = crear_exec_susp(scheduler, registry, 501, 2);
    assert(scheduler_bloquear_proceso(scheduler, p0->pid));
    assert(peer_registry_liberar_cpu_por_pid(registry, p0->pid));
    uint32_t gen_p0 = p0->bloqueo_generation;
    assert(scheduler_suspension_timeout_expirado(scheduler, p0->pid, gen_p0));
    assert(p0->estado == ESTADO_SUSP_BLOCK);
    assert(scheduler_cantidad_block(scheduler) == 0u);
    assert(scheduler_cantidad_susp_block(scheduler) == 1u);
    assert(memoria.ops[memoria.cantidad - 1u] == SCHED_MEM_SUSPENDER_PROCESO);

    assert(scheduler_desbloquear_proceso(scheduler, p0->pid));
    assert(p0->estado == ESTADO_SUSP_READY);
    assert(scheduler_cantidad_susp_block(scheduler) == 0u);
    assert(scheduler_cantidad_susp_ready(scheduler) == 1u);

    t_pcb *p1 = crear_exec_susp(scheduler, registry, 502, 0);
    assert(scheduler_bloquear_proceso(scheduler, p1->pid));
    assert(peer_registry_liberar_cpu_por_pid(registry, p1->pid));
    assert(scheduler_suspension_timeout_expirado(scheduler, p1->pid, p1->bloqueo_generation));
    assert(scheduler_desbloquear_proceso(scheduler, p1->pid));
    assert(p1->estado == ESTADO_SUSP_READY);

    memoria.rechazar_desusp_pid[p1->pid] = true;
    assert(scheduler_reintentar_desuspender(scheduler) == 1u);
    assert(p1->estado == ESTADO_SUSP_READY);
    assert(p0->estado == ESTADO_READY);
    assert(scheduler_cantidad_ready(scheduler) == 1u);
    assert(scheduler_cantidad_susp_ready(scheduler) == 1u);

    memoria.rechazar_desusp_pid[p1->pid] = false;
    t_conexiones_runtime runtime = {
        .scheduler = scheduler,
        .registry = NULL,
        .algoritmo = CONEXIONES_PLANIFICACION_FIFO,
        .enviar_dispatch = dispatch_suspension,
    };
    t_paquete *memoria_disponible = paquete_vacio_susp(OP_MEMORIA_DISPONIBLE);
    assert(conexiones_procesar_paquete_kernel_memory(&runtime, memoria_disponible));
    paquete_destruir(memoria_disponible);
    assert(p1->estado == ESTADO_READY);
    assert(scheduler_cantidad_susp_ready(scheduler) == 0u);

    t_pcb *p2 = crear_exec_susp(scheduler, registry, 503, 1);
    assert(scheduler_bloquear_proceso(scheduler, p2->pid));
    assert(peer_registry_liberar_cpu_por_pid(registry, p2->pid));
    memoria.rechazar_susp_pid[p2->pid] = true;
    assert(!scheduler_suspension_timeout_expirado(scheduler, p2->pid, p2->bloqueo_generation));
    assert(p2->estado == ESTADO_BLOCK);
    assert(scheduler_cantidad_block(scheduler) == 1u);
    assert(scheduler_cantidad_susp_block(scheduler) == 0u);
    assert(scheduler_desbloquear_proceso(scheduler, p2->pid));
    assert(p2->estado == ESTADO_READY);

    assert(scheduler_finalizar_todos_por_bsod(scheduler, registry) == 3u);
    assert(p0->estado == ESTADO_EXIT);
    assert(p1->estado == ESTADO_EXIT);
    assert(p2->estado == ESTADO_EXIT);

    peer_registry_destroy(registry);
    scheduler_destruir(scheduler);

    t_mem_susp_fake memoria_alloc = {0};
    scheduler = scheduler_crear(memoria_suspension, &memoria_alloc);
    registry = peer_registry_create();
    assert(scheduler != NULL);
    assert(registry != NULL);

    t_pcb *p_mem = crear_exec_susp(scheduler, registry, 505, 1);
    memoria_alloc.rechazar_alloc = true;
    const char *mem_args[] = {"3", "32"};
    t_scheduler_syscall_request mem_req = {
        .pid = p_mem->pid,
        .tipo = SCHED_SYSCALL_MEM_ALLOC,
        .cantidad_parametros = 2,
        .parametros = mem_args,
    };
    assert(scheduler_atender_syscall(scheduler, registry, &mem_req) == SCHED_SYSCALL_BLOQUEA);
    assert(p_mem->estado == ESTADO_BLOCK);
    assert(p_mem->mem_alloc_pendiente);

    t_dispatch_susp_fake dispatch_mem = {0};
    t_conexiones_runtime runtime_mem = {
        .scheduler = scheduler,
        .registry = registry,
        .algoritmo = CONEXIONES_PLANIFICACION_FIFO,
        .enviar_dispatch = dispatch_suspension,
        .dispatch_ctx = &dispatch_mem,
    };
    memoria_alloc.rechazar_alloc = false;
    t_paquete *memoria_disponible_alloc = paquete_vacio_susp(OP_MEMORIA_DISPONIBLE);
    assert(conexiones_procesar_paquete_kernel_memory(&runtime_mem, memoria_disponible_alloc));
    paquete_destruir(memoria_disponible_alloc);
    assert(!p_mem->mem_alloc_pendiente);
    assert(p_mem->estado == ESTADO_READY || p_mem->estado == ESTADO_EXEC);
    assert(memoria_alloc.ops[memoria_alloc.cantidad - 1u] == SCHED_MEM_ALLOC);

    peer_registry_destroy(registry);
    scheduler_destruir(scheduler);

    t_mem_susp_fake memoria_io = {0};
    scheduler = scheduler_crear(memoria_suspension, &memoria_io);
    registry = peer_registry_create();
    assert(scheduler != NULL);
    assert(registry != NULL);

    t_io_susp_fake io = {0};
    t_io_scheduler *io_scheduler = io_scheduler_crear(scheduler,
                                                       registry,
                                                       sleep_suspension,
                                                       NULL,
                                                       NULL,
                                                       &io,
                                                       NULL,
                                                       NULL,
                                                       NULL);
    assert(io_scheduler != NULL);
    assert(peer_registry_add_io(registry, 601, IO_SLEEP, "sleep-1") != NULL);

    t_pcb *p3 = crear_exec_susp(scheduler, registry, 504, 1);
    const char *sleep_args[] = {"30000"};
    t_scheduler_syscall_request sleep_req = {
        .pid = p3->pid,
        .tipo = SCHED_SYSCALL_SLEEP,
        .cantidad_parametros = 1,
        .parametros = sleep_args,
    };
    assert(scheduler_atender_syscall_io(scheduler, registry, io_scheduler, &sleep_req) == SCHED_SYSCALL_BLOQUEA);
    assert(io_scheduler_despachar_disponibles(io_scheduler, IO_SLEEP) == 1u);
    assert(io.pids[0] == p3->pid);
    assert(io.milisegundos[0] == 30000u);
    assert(scheduler_suspension_timeout_expirado(scheduler, p3->pid, p3->bloqueo_generation));
    assert(p3->estado == ESTADO_SUSP_BLOCK);

    t_dispatch_susp_fake dispatch_io = {0};
    t_conexiones_runtime runtime_io = {
        .scheduler = scheduler,
        .registry = registry,
        .io_scheduler = io_scheduler,
        .algoritmo = CONEXIONES_PLANIFICACION_FIFO,
        .enviar_dispatch = dispatch_suspension,
        .dispatch_ctx = &dispatch_io,
    };
    t_paquete *io_finalizada = paquete_io_finalizada_susp(p3->pid);
    size_t llamadas_antes_io = memoria_io.cantidad;
    assert(conexiones_procesar_paquete_io(&runtime_io, 601, io_finalizada));
    paquete_destruir(io_finalizada);
    assert(p3->estado == ESTADO_EXEC);
    assert(dispatch_io.cantidad == 1u);
    assert(dispatch_io.pids[0] == p3->pid);
    assert(memoria_io.cantidad == llamadas_antes_io + 1u);
    assert(memoria_io.ops[memoria_io.cantidad - 1u] == SCHED_MEM_DESUSPENDER_PROCESO);
    assert(memoria_io.pids[memoria_io.cantidad - 1u] == p3->pid);
    assert(scheduler_cantidad_susp_ready(scheduler) == 0u);

    io_scheduler_destruir(io_scheduler);
    peer_registry_destroy(registry);
    scheduler_destruir(scheduler);
    return 0;
}
