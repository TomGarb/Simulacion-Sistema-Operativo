#include "contexto.h"

#include <stdlib.h>
#include <string.h>

/* -------------------------------------------------------------------------
 * destruir_segmento — callback para list_destroy_and_destroy_elements.
 *                     Libera un t_segmento* del heap.
 * ------------------------------------------------------------------------- */
static void destruir_segmento(void *elemento) {
    free(elemento);
}

/* -------------------------------------------------------------------------
 * contexto_crear — reserva e inicializa un t_cpu_context con todos los
 *                  registros en 0 y una tabla_segmentos vacía.
 *
 * Retorna: puntero al contexto creado; NULL si falla malloc o list_create.
 * ------------------------------------------------------------------------- */
t_cpu_context *
contexto_crear(void)
{
    t_cpu_context *ctx = malloc(sizeof(t_cpu_context));
    if (ctx == NULL)
    {
        return NULL;
    }

    memset(ctx, 0, sizeof(t_cpu_context));

    ctx->tabla_segmentos = list_create();
    if (ctx->tabla_segmentos == NULL)
    {
        free(ctx);
        return NULL;
    }

    return ctx;
}

/* -------------------------------------------------------------------------
 * contexto_destruir — libera todos los recursos de un t_cpu_context:
 *                     destruye la lista de segmentos (y cada t_segmento*),
 *                     luego libera el struct.
 *
 * Recibe: ctx — puntero al contexto a destruir (puede ser NULL; no-op).
 * ------------------------------------------------------------------------- */
void
contexto_destruir(t_cpu_context *ctx)
{
    if (ctx == NULL)
    {
        return;
    }

    if (ctx->tabla_segmentos != NULL)
    {
        list_destroy_and_destroy_elements(ctx->tabla_segmentos,
                                          destruir_segmento);
    }

    free(ctx);
}
