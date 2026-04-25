#include "pcb.h"

#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

static void assert_estado(t_pcb *pcb, t_estado_proceso esperado)
{
    assert(pcb != NULL);
    assert(pcb->estado == esperado);
}

int run_test_pcb_state(void)
{
    t_pcb *pid0 = pcb_crear(0, "/tmp/init.ansisop", 7);
    assert(pid0 != NULL);
    assert(pid0->pid == 0u);
    assert(strcmp(pid0->path, "/tmp/init.ansisop") == 0);
    assert(pid0->prioridad_base == 7);
    assert(pid0->prioridad_efectiva == 7);
    assert(pid0->cpu_id == -1);
    assert(pid0->dispatch_generation == 0u);
    assert_estado(pid0, ESTADO_NEW);

    char *log_creacion = pcb_formatear_log_creacion(pid0);
    assert(strcmp(log_creacion, "## (0) Se crea el proceso - Estado: NEW") == 0);
    free(log_creacion);

    assert(pcb_transicionar(pid0, ESTADO_READY));
    assert_estado(pid0, ESTADO_READY);
    char *log_ready = pcb_formatear_log_cambio_estado(pid0, ESTADO_NEW, ESTADO_READY);
    assert(strcmp(log_ready, "## (0) Pasa del estado NEW al estado READY") == 0);
    free(log_ready);

    pcb_asignar_cpu(pid0, 3);
    assert(pid0->cpu_id == 3);
    assert(pid0->dispatch_generation == 1u);
    assert(pcb_transicionar(pid0, ESTADO_EXEC));
    assert(pcb_transicionar(pid0, ESTADO_BLOCK));
    assert(pcb_transicionar(pid0, ESTADO_READY));
    pcb_liberar_cpu(pid0);
    assert(pid0->cpu_id == -1);
    assert(pcb_transicionar(pid0, ESTADO_EXIT));

    char *log_fin = pcb_formatear_log_fin(pid0, "SUCCESS");
    assert(strcmp(log_fin, "## (0) finalizó su ejecución con motivo de SUCCESS") == 0);
    free(log_fin);

    t_cola_pcb *cola_ready = cola_pcb_crear("READY");
    assert(cola_ready != NULL);
    assert(cola_pcb_encolar(cola_ready, pid0));
    assert(!cola_pcb_encolar(cola_ready, pid0));
    assert(cola_pcb_contiene(cola_ready, 0));
    assert(cola_pcb_cantidad(cola_ready) == 1u);
    assert(cola_pcb_desencolar(cola_ready) == pid0);
    assert(cola_pcb_cantidad(cola_ready) == 0u);

    cola_pcb_destruir(cola_ready, false);
    pcb_destruir(pid0);
    return 0;
}
