#include "estructuras.h"
#include <stdlib.h>
#include <string.h>

void buffer_agregar_contexto(t_buffer* buffer, t_contexto* contexto) {
    buffer_agregar_uint32(buffer, contexto->pid);
    buffer_agregar_uint32(buffer, contexto->registros.PC);
    buffer_agregar_uint8(buffer, contexto->registros.AX);
    buffer_agregar_uint8(buffer, contexto->registros.BX);
    buffer_agregar_uint8(buffer, contexto->registros.CX);
    buffer_agregar_uint8(buffer, contexto->registros.DX);
    buffer_agregar_uint32(buffer, contexto->registros.EAX);
    buffer_agregar_uint32(buffer, contexto->registros.EBX);
    buffer_agregar_uint32(buffer, contexto->registros.ECX);
    buffer_agregar_uint32(buffer, contexto->registros.EDX);
    buffer_agregar_uint32(buffer, contexto->registros.SI);
    buffer_agregar_uint32(buffer, contexto->registros.DI);

    uint32_t cant_seg = contexto->tabla_segmentos ? list_size(contexto->tabla_segmentos) : 0;
    buffer_agregar_uint32(buffer, cant_seg);

    for (uint32_t i = 0; i < cant_seg; i++) {
        t_segmento* seg = list_get(contexto->tabla_segmentos, i);
        buffer_agregar_uint32(buffer, seg->id);
        buffer_agregar_uint32(buffer, seg->base);
        buffer_agregar_uint32(buffer, seg->tamanio);
    }
}

t_contexto* buffer_leer_contexto(t_buffer* buffer) {
    t_contexto* contexto = malloc(sizeof(t_contexto));
    if (!contexto) {
        return NULL;
    }

    contexto->pid           = buffer_leer_uint32(buffer);
    contexto->registros.PC  = buffer_leer_uint32(buffer);
    contexto->registros.AX  = buffer_leer_uint8(buffer);
    contexto->registros.BX  = buffer_leer_uint8(buffer);
    contexto->registros.CX  = buffer_leer_uint8(buffer);
    contexto->registros.DX  = buffer_leer_uint8(buffer);
    contexto->registros.EAX = buffer_leer_uint32(buffer);
    contexto->registros.EBX = buffer_leer_uint32(buffer);
    contexto->registros.ECX = buffer_leer_uint32(buffer);
    contexto->registros.EDX = buffer_leer_uint32(buffer);
    contexto->registros.SI  = buffer_leer_uint32(buffer);
    contexto->registros.DI  = buffer_leer_uint32(buffer);

    contexto->tabla_segmentos = list_create();
    uint32_t cant_seg = buffer_leer_uint32(buffer);

    for (uint32_t i = 0; i < cant_seg; i++) {
        t_segmento* seg = malloc(sizeof(t_segmento));
        seg->id      = buffer_leer_uint32(buffer);
        seg->base    = buffer_leer_uint32(buffer);
        seg->tamanio = buffer_leer_uint32(buffer);
        list_add(contexto->tabla_segmentos, seg);
    }

    return contexto;
}

t_contexto* contexto_crear(uint32_t pid) {
    t_contexto* contexto = malloc(sizeof(t_contexto));
    if (contexto) {
        memset(contexto, 0, sizeof(t_contexto));
        contexto->pid             = pid;
        contexto->tabla_segmentos = list_create();
    }
    return contexto;
}

void contexto_destruir(t_contexto* contexto) {
    if (contexto) {
        if (contexto->tabla_segmentos) {
            list_destroy_and_destroy_elements(contexto->tabla_segmentos, free);
        }
        free(contexto);
    }
}