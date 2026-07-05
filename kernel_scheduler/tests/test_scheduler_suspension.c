#include "conexiones.h"
#include "scheduler.h"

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

static t_paquete *paquete_vacio_susp(t_op_code op)
{
    t_buffer *buffer = buffer_crear(0u);
    assert(buffer != NULL);
    t_paquete *paquete = paquete_crear(op, buffer);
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
    return 0;
}
