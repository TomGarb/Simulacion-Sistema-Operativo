#include "estructuras.h"
#include <stdlib.h>
#include <string.h>

void buffer_agregar_contexto(t_buffer *buffer, t_contexto *contexto)
{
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
}

t_contexto *buffer_leer_contexto(t_buffer *buffer)
{
    t_contexto *contexto = malloc(sizeof(t_contexto));
    if (!contexto) return NULL;

    contexto->pid = buffer_leer_uint32(buffer);
    contexto->registros.PC = buffer_leer_uint32(buffer);
    contexto->registros.AX = buffer_leer_uint8(buffer);
    contexto->registros.BX = buffer_leer_uint8(buffer);
    contexto->registros.CX = buffer_leer_uint8(buffer);
    contexto->registros.DX = buffer_leer_uint8(buffer);
    contexto->registros.EAX = buffer_leer_uint32(buffer);
    contexto->registros.EBX = buffer_leer_uint32(buffer);
    contexto->registros.ECX = buffer_leer_uint32(buffer);
    contexto->registros.EDX = buffer_leer_uint32(buffer);
    contexto->registros.SI = buffer_leer_uint32(buffer);
    contexto->registros.DI = buffer_leer_uint32(buffer);

    return contexto;
}

t_contexto *contexto_crear(uint32_t pid)
{
    t_contexto *contexto = malloc(sizeof(t_contexto));
    if (contexto)
    {
        memset(contexto, 0, sizeof(t_contexto));
        contexto->pid = pid;
    }
    return contexto;
}

void contexto_destruir(t_contexto *contexto)
{
    if (contexto)
    {
        free(contexto);
    }
}
