#include "scheduler.h"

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
    char path[128];
} t_memoria_llamada;

typedef struct
{
    t_memoria_llamada llamadas[8];
    size_t cantidad;
    bool rechazar_creacion;
} t_memoria_fake;

static bool registrar_memoria(t_scheduler_mem_op op, uint32_t pid, const char *path, void *ctx)
{
    t_memoria_fake *fake = ctx;
    assert(fake->cantidad < 8u);

    fake->llamadas[fake->cantidad].op = op;
    fake->llamadas[fake->cantidad].pid = pid;
    snprintf(fake->llamadas[fake->cantidad].path,
             sizeof(fake->llamadas[fake->cantidad].path),
             "%s",
             path != NULL ? path : "");
    fake->cantidad++;
    return !(op == SCHED_MEM_CREAR_PROCESO && fake->rechazar_creacion);
}

static void assert_llamada_crear(const t_memoria_fake *fake, size_t indice, uint32_t pid, const char *path)
{
    assert(fake->llamadas[indice].op == SCHED_MEM_CREAR_PROCESO);
    assert(fake->llamadas[indice].pid == pid);
    assert(strcmp(fake->llamadas[indice].path, path) == 0);
}

int run_test_scheduler_admission(void)
{
    t_memoria_fake memoria = {0};
    t_scheduler_state *scheduler = scheduler_crear(registrar_memoria, &memoria);
    assert(scheduler != NULL);
    assert(scheduler_cantidad_new(scheduler) == 0u);
    assert(scheduler_cantidad_ready(scheduler) == 0u);

    t_pcb *pid0 = scheduler_crear_proceso_inicial(scheduler, "/programas/init.ansisop", 4);
    assert(pid0 != NULL);
    assert(pid0->pid == 0u);
    assert(pid0->estado == ESTADO_NEW);
    assert(memoria.cantidad == 1u);
    assert_llamada_crear(&memoria, 0, 0, "/programas/init.ansisop");
    assert(scheduler_cantidad_new(scheduler) == 1u);
    assert(scheduler_cantidad_ready(scheduler) == 0u);

    t_pcb *admitido = scheduler_admitir_siguiente_new(scheduler);
    assert(admitido == pid0);
    assert(pid0->estado == ESTADO_READY);
    assert(scheduler_cantidad_new(scheduler) == 0u);
    assert(scheduler_cantidad_ready(scheduler) == 1u);

    t_pcb *hijo = scheduler_iniciar_proceso(scheduler, "/programas/hijo.ansisop", 9);
    assert(hijo != NULL);
    assert(hijo->pid == 1u);
    assert(hijo->prioridad_base == 9);
    assert(hijo->estado == ESTADO_NEW);
    assert(memoria.cantidad == 2u);
    assert_llamada_crear(&memoria, 1, 1, "/programas/hijo.ansisop");
    assert(scheduler_admitir_siguiente_new(scheduler) == hijo);
    assert(hijo->estado == ESTADO_READY);
    assert(scheduler_cantidad_ready(scheduler) == 2u);
    assert(scheduler_buscar_pcb(scheduler, 0) == pid0);
    assert(scheduler_buscar_pcb(scheduler, 1) == hijo);

    assert(scheduler_finalizar_proceso(scheduler, 0, "SUCCESS"));
    assert(memoria.cantidad == 3u);
    assert(memoria.llamadas[2].op == SCHED_MEM_FINALIZAR_PROCESO);
    assert(memoria.llamadas[2].pid == 0u);
    assert(pid0->estado == ESTADO_EXIT);
    assert(scheduler_cantidad_exit(scheduler) == 1u);

    scheduler_destruir(scheduler);

    t_memoria_fake memoria_rechazo = {.rechazar_creacion = true};
    scheduler = scheduler_crear(registrar_memoria, &memoria_rechazo);
    assert(scheduler != NULL);
    assert(scheduler_iniciar_proceso(scheduler, "/programas/sin-memoria.ansisop", 1) == NULL);
    assert(memoria_rechazo.cantidad == 1u);
    assert_llamada_crear(&memoria_rechazo, 0, 0, "/programas/sin-memoria.ansisop");
    assert(scheduler_cantidad_new(scheduler) == 0u);
    assert(scheduler_cantidad_ready(scheduler) == 0u);
    assert(scheduler_siguiente_pid(scheduler) == 0u);
    scheduler_destruir(scheduler);

    return 0;
}
