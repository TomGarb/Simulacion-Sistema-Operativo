#include "contexto.h"
#include "globals.h"

#include <stddef.h>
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
t_cpu_context * contexto_crear(void){
    t_cpu_context *ctx = malloc(sizeof(t_cpu_context));
    if (ctx == NULL){
        return NULL;
    }

    memset(ctx, 0, sizeof(t_cpu_context));

    ctx->tabla_segmentos = list_create();
    if (ctx->tabla_segmentos == NULL){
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
void contexto_destruir(t_cpu_context *ctx){
    if (ctx == NULL){
        return;
    }

    if (ctx->tabla_segmentos != NULL){
        list_destroy_and_destroy_elements(ctx->tabla_segmentos, destruir_segmento);
    }

    free(ctx);
}

/* -------------------------------------------------------------------------
 * Tabla de registros por nombre (DECISIÓN D-09).
 *
 * offset  — posición del campo dentro de t_cpu_context (via offsetof).
 * tamanio — 1 para AX/BX/CX/DX; 4 para el resto.
 *
 * El orden de la tabla no es relevante: la búsqueda es O(n) con n=11.
 * ------------------------------------------------------------------------- */
typedef struct {
    const char *nombre;
    size_t      offset;
    size_t      tamanio;
} t_registro_info;

static const t_registro_info tabla_registros[] = {
    { "PC",  offsetof(t_cpu_context, pc),  4 },
    { "AX",  offsetof(t_cpu_context, ax),  1 },
    { "BX",  offsetof(t_cpu_context, bx),  1 },
    { "CX",  offsetof(t_cpu_context, cx),  1 },
    { "DX",  offsetof(t_cpu_context, dx),  1 },
    { "EAX", offsetof(t_cpu_context, eax), 4 },
    { "EBX", offsetof(t_cpu_context, ebx), 4 },
    { "ECX", offsetof(t_cpu_context, ecx), 4 },
    { "EDX", offsetof(t_cpu_context, edx), 4 },
    { "SI",  offsetof(t_cpu_context, si),  4 },
    { "DI",  offsetof(t_cpu_context, di),  4 }
};

static const size_t cantidad_registros =
    sizeof(tabla_registros) / sizeof(tabla_registros[0]);

/* -------------------------------------------------------------------------
 * buscar_registro — retorna el descriptor del registro indicado, o NULL si
 *                   el nombre no corresponde a ningún registro.
 * ------------------------------------------------------------------------- */
static const t_registro_info * buscar_registro(const char *nombre){
    for (size_t i = 0; i < cantidad_registros; i++){
        if (strcmp(tabla_registros[i].nombre, nombre) == 0){
            return &tabla_registros[i];
        }
    }
    return NULL;
}

bool registro_leer(t_cpu_context *ctx, const char *nombre, uint32_t *valor_out){
    const t_registro_info *info = buscar_registro(nombre);
    if (info == NULL){
        return false;
    }

    void *campo = (char *)ctx + info->offset;
    if (info->tamanio == 1){
        *valor_out = (uint32_t) *((uint8_t *) campo);
    } else {
        *valor_out = *((uint32_t *) campo);
    }
    return true;
}

bool registro_escribir(t_cpu_context *ctx, const char *nombre, uint32_t valor){
    const t_registro_info *info = buscar_registro(nombre);
    if (info == NULL){
        return false;
    }

    void *campo = (char *)ctx + info->offset;
    if (info->tamanio == 1){
        *((uint8_t *) campo) = (uint8_t)(valor & 0xFF);
    } else {
        *((uint32_t *) campo) = valor;
    }
    /* SDD §3: cualquier escritura a PC cuenta como modificación (omite PC+1). */
    if (strcmp(nombre, "PC") == 0){
        pc_modificado = true;
    }
    return true;
}
