#include "memory_contract.h"

#include <stdlib.h>

#define MEMORY_CONTRACT_MEM_OK 0u
#define MEMORY_CONTRACT_MEM_ERROR 3u

static t_op_code opcode_memoria(t_scheduler_mem_op op)
{
    switch (op)
    {
        case SCHED_MEM_ALLOC: return OP_CREAR_SEGMENTO;
        case SCHED_MEM_FREE: return OP_ELIMINAR_SEGMENTO;
        case SCHED_MEM_READ: return OP_LEER_MEMORIA;
        case SCHED_MEM_WRITE: return OP_ESCRIBIR_MEMORIA;
        default: return OP_RESULTADO_OPERACION_MEMORIA;
    }
}

bool memory_contract_enviar_operacion(int fd_memoria,
                                      t_scheduler_mem_op op,
                                      uint32_t pid,
                                      uint32_t direccion_o_segmento,
                                      uint32_t cantidad,
                                      const void *datos,
                                      uint32_t datos_size)
{
    if (fd_memoria < 0)
    {
        return false;
    }

    uint32_t size = sizeof(uint32_t) * 2u;
    if (op == SCHED_MEM_ALLOC || op == SCHED_MEM_READ || op == SCHED_MEM_WRITE)
    {
        size += sizeof(uint32_t);
    }
    if (op == SCHED_MEM_WRITE)
    {
        size += datos_size;
    }

    t_buffer *buffer = buffer_crear(size);
    if (buffer == NULL)
    {
        return false;
    }
    buffer_agregar_uint32(buffer, pid);
    buffer_agregar_uint32(buffer, direccion_o_segmento);
    if (op == SCHED_MEM_ALLOC || op == SCHED_MEM_READ || op == SCHED_MEM_WRITE)
    {
        buffer_agregar_uint32(buffer, cantidad);
    }
    if (op == SCHED_MEM_WRITE && datos_size > 0u)
    {
        buffer_agregar(buffer, (void *) datos, datos_size);
    }

    t_paquete *paquete = paquete_crear(opcode_memoria(op), buffer);
    if (paquete == NULL)
    {
        buffer_destruir(buffer);
        return false;
    }
    enviar_paquete(paquete, fd_memoria);
    paquete_destruir(paquete);
    return true;
}

bool memory_contract_esperar_ok(int fd_memoria)
{
    t_paquete *respuesta = recibir_paquete(fd_memoria);
    if (respuesta == NULL)
    {
        return false;
    }
    respuesta->buffer->offset = 0;
    uint32_t resultado = respuesta->buffer != NULL && respuesta->buffer->size >= sizeof(uint32_t) ?
                         buffer_leer_uint32(respuesta->buffer) : MEMORY_CONTRACT_MEM_ERROR;
    paquete_destruir(respuesta);
    return resultado == MEMORY_CONTRACT_MEM_OK;
}

bool memory_contract_ejecutar_operacion(int fd_memoria,
                                        t_scheduler_mem_op op,
                                        uint32_t pid,
                                        uint32_t direccion_o_segmento,
                                        uint32_t cantidad,
                                        const void *datos,
                                        uint32_t datos_size)
{
    return memory_contract_enviar_operacion(fd_memoria,
                                            op,
                                            pid,
                                            direccion_o_segmento,
                                            cantidad,
                                            datos,
                                            datos_size) &&
           memory_contract_esperar_ok(fd_memoria);
}

bool memory_contract_escribir(int fd_memoria, uint32_t pid, uint32_t direccion, const void *datos, uint32_t cantidad)
{
    return memory_contract_ejecutar_operacion(fd_memoria, SCHED_MEM_WRITE, pid, direccion, cantidad, datos, cantidad);
}

bool memory_contract_leer(int fd_memoria, uint32_t pid, uint32_t direccion, uint32_t cantidad, char **contenido_out)
{
    if (contenido_out != NULL)
    {
        *contenido_out = NULL;
    }
    if (!memory_contract_ejecutar_operacion(fd_memoria, SCHED_MEM_READ, pid, direccion, cantidad, NULL, 0u))
    {
        return false;
    }
    char *contenido = calloc((size_t) cantidad + 1u, sizeof(char));
    if (contenido_out != NULL)
    {
        *contenido_out = contenido;
    }
    return contenido != NULL;
}
