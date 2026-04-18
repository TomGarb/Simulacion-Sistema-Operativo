#include "../src/estructuras.h"

#include <assert.h>
#include <stdint.h>

static uint32_t contexto_serializado_size(void)
{
    return (sizeof(uint32_t) * 9u) + (sizeof(uint8_t) * 4u);
}

static void cargar_registros(t_contexto *contexto)
{
    contexto->registros.PC = 11;
    contexto->registros.AX = 1;
    contexto->registros.BX = 2;
    contexto->registros.CX = 3;
    contexto->registros.DX = 4;
    contexto->registros.EAX = 100;
    contexto->registros.EBX = 101;
    contexto->registros.ECX = 102;
    contexto->registros.EDX = 103;
    contexto->registros.SI = 104;
    contexto->registros.DI = 105;
}

int run_test_estructuras(void)
{
    t_contexto *creado = contexto_crear(42);
    assert(creado != NULL);
    assert(creado->pid == 42u);
    assert(creado->registros.PC == 0u);
    assert(creado->registros.AX == 0u);
    assert(creado->registros.BX == 0u);
    assert(creado->registros.CX == 0u);
    assert(creado->registros.DX == 0u);
    assert(creado->registros.EAX == 0u);
    assert(creado->registros.EBX == 0u);
    assert(creado->registros.ECX == 0u);
    assert(creado->registros.EDX == 0u);
    assert(creado->registros.SI == 0u);
    assert(creado->registros.DI == 0u);
    contexto_destruir(creado);

    t_contexto *original = contexto_crear(7);
    assert(original != NULL);
    cargar_registros(original);

    t_buffer *buffer = buffer_crear(contexto_serializado_size());
    assert(buffer != NULL);
    buffer_agregar_contexto(buffer, original);
    assert(buffer->offset == contexto_serializado_size());

    buffer->offset = 0;
    t_contexto *leido = buffer_leer_contexto(buffer);
    assert(leido != NULL);
    assert(leido != original);
    assert(leido->pid == original->pid);
    assert(leido->registros.PC == original->registros.PC);
    assert(leido->registros.AX == original->registros.AX);
    assert(leido->registros.BX == original->registros.BX);
    assert(leido->registros.CX == original->registros.CX);
    assert(leido->registros.DX == original->registros.DX);
    assert(leido->registros.EAX == original->registros.EAX);
    assert(leido->registros.EBX == original->registros.EBX);
    assert(leido->registros.ECX == original->registros.ECX);
    assert(leido->registros.EDX == original->registros.EDX);
    assert(leido->registros.SI == original->registros.SI);
    assert(leido->registros.DI == original->registros.DI);

    contexto_destruir(leido);
    buffer_destruir(buffer);
    contexto_destruir(original);
    return 0;
}
