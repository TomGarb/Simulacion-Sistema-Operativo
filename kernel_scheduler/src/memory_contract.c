#include "memory_contract.h"

#include <stdlib.h>
#include <string.h>

static t_op_code opcode_memoria(t_scheduler_mem_op op)
{
    switch (op)
    {
        case SCHED_MEM_ALLOC: return OP_CREAR_SEGMENTO;
        case SCHED_MEM_FREE: return OP_ELIMINAR_SEGMENTO;
        case SCHED_MEM_READ: return OP_LEER_MEMORIA;
        case SCHED_MEM_WRITE: return OP_ESCRIBIR_MEMORIA;
        case SCHED_MEM_SUSPENDER_PROCESO: return OP_SUSPENDER_PROCESO;
        case SCHED_MEM_DESUSPENDER_PROCESO: return OP_DESUSPENDER_PROCESO;
        default: return OP_RESULTADO_OPERACION_MEMORIA;
    }
}

static bool op_lleva_direccion(t_scheduler_mem_op op)
{
    return op == SCHED_MEM_ALLOC || op == SCHED_MEM_FREE || op == SCHED_MEM_READ || op == SCHED_MEM_WRITE;
}

static bool op_lleva_cantidad(t_scheduler_mem_op op)
{
    return op == SCHED_MEM_ALLOC || op == SCHED_MEM_READ || op == SCHED_MEM_WRITE;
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

    uint32_t size = sizeof(uint32_t);
    if (op_lleva_direccion(op))
    {
        size += sizeof(uint32_t);
    }
    if (op_lleva_cantidad(op))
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
    if (op_lleva_direccion(op))
    {
        buffer_agregar_uint32(buffer, direccion_o_segmento);
    }
    if (op_lleva_cantidad(op))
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

t_scheduler_mem_result memory_contract_esperar_resultado(int fd_memoria)
{
    t_paquete *respuesta = recibir_paquete(fd_memoria);
    if (respuesta == NULL)
    {
        return SCHED_MEM_RESULT_ERROR;
    }
    respuesta->buffer->offset = 0;
    t_scheduler_mem_result resultado = respuesta->buffer != NULL && respuesta->buffer->size >= sizeof(uint32_t) ?
                                       (t_scheduler_mem_result) buffer_leer_uint32(respuesta->buffer) :
                                       SCHED_MEM_RESULT_ERROR;
    paquete_destruir(respuesta);
    return resultado;
}

bool memory_contract_esperar_ok(int fd_memoria)
{
    return memory_contract_esperar_resultado(fd_memoria) == SCHED_MEM_RESULT_OK;
}

t_scheduler_mem_result memory_contract_ejecutar_operacion_resultado(int fd_memoria,
                                                                    t_scheduler_mem_op op,
                                                                    uint32_t pid,
                                                                    uint32_t direccion_o_segmento,
                                                                    uint32_t cantidad,
                                                                    const void *datos,
                                                                    uint32_t datos_size)
{
    if (!memory_contract_enviar_operacion(fd_memoria,
                                          op,
                                          pid,
                                          direccion_o_segmento,
                                          cantidad,
                                          datos,
                                          datos_size))
    {
        return SCHED_MEM_RESULT_ERROR;
    }

    return memory_contract_esperar_resultado(fd_memoria);
}

bool memory_contract_ejecutar_operacion(int fd_memoria,
                                        t_scheduler_mem_op op,
                                        uint32_t pid,
                                        uint32_t direccion_o_segmento,
                                        uint32_t cantidad,
                                        const void *datos,
                                        uint32_t datos_size)
{
    return memory_contract_ejecutar_operacion_resultado(fd_memoria,
                                                        op,
                                                        pid,
                                                        direccion_o_segmento,
                                                        cantidad,
                                                        datos,
                                                        datos_size) == SCHED_MEM_RESULT_OK;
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
    if (!memory_contract_enviar_operacion(fd_memoria, SCHED_MEM_READ, pid, direccion, cantidad, NULL, 0u))
    {
        return false;
    }
    t_paquete *respuesta = recibir_paquete(fd_memoria);
    if (respuesta == NULL)
    {
        return false;
    }
    if (respuesta->codigo_operacion != OP_LEER_MEMORIA)
    {
        bool ok = false;
        if (respuesta->codigo_operacion == OP_RESULTADO_OPERACION_MEMORIA &&
            respuesta->buffer != NULL &&
            respuesta->buffer->size >= sizeof(uint32_t))
        {
            respuesta->buffer->offset = 0;
            ok = buffer_leer_uint32(respuesta->buffer) == SCHED_MEM_RESULT_OK;
        }
        paquete_destruir(respuesta);
        return ok;
    }
    uint32_t len = 0u;
    char *contenido = buffer_leer_string(respuesta->buffer, &len);
    paquete_destruir(respuesta);
    if (contenido == NULL)
    {
        return false;
    }
    if (len < cantidad)
    {
        char *ajustado = realloc(contenido, (size_t)cantidad + 1u);
        if (ajustado != NULL)
        {
            contenido = ajustado;
            memset(contenido + len, 0, cantidad - len + 1u);
        }
    }
    if (contenido_out != NULL)
    {
        *contenido_out = contenido;
    }
    else
    {
        free(contenido);
    }
    return true;
}
