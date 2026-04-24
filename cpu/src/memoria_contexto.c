#include "memoria_contexto.h"
#include "contexto.h"
#include "globals.h"

#include <conexion.h>
#include <commons/collections/list.h>

/*
 * enviar_proceso_finalizado — ver contrato en memoria_contexto.h.
 */
void enviar_proceso_finalizado(uint32_t pid, uint32_t motivo){
    t_buffer *buffer = buffer_crear(sizeof(uint32_t) * 2);
    buffer_agregar_uint32(buffer, pid);
    buffer_agregar_uint32(buffer, motivo);

    t_paquete *paquete = paquete_crear(OP_PROCESO_FINALIZADO, buffer);
    enviar_paquete(paquete, fd_scheduler);
    paquete_destruir(paquete);

    log_debug(logger, "OP_PROCESO_FINALIZADO enviado — PID: %u, motivo: %u",
              pid, motivo);
}

/*
 * actualizar_contexto — ver contrato en memoria_contexto.h.
 *
 * Formato binario alineado con utils/src/estructuras.c buffer_agregar_contexto.
 */
void actualizar_contexto(uint32_t pid, t_cpu_context *ctx){
    if (ctx == NULL){
        log_error(logger, "actualizar_contexto: contexto NULL (PID %u)", pid);
        return;
    }

    uint32_t n = (uint32_t) list_size(ctx->tabla_segmentos);
    uint32_t size = 40u + n * 12u;

    t_buffer *buffer = buffer_crear(size);

    buffer_agregar_uint32(buffer, pid);
    buffer_agregar_uint32(buffer, ctx->pc);
    buffer_agregar_uint8(buffer, ctx->ax);
    buffer_agregar_uint8(buffer, ctx->bx);
    buffer_agregar_uint8(buffer, ctx->cx);
    buffer_agregar_uint8(buffer, ctx->dx);
    buffer_agregar_uint32(buffer, ctx->eax);
    buffer_agregar_uint32(buffer, ctx->ebx);
    buffer_agregar_uint32(buffer, ctx->ecx);
    buffer_agregar_uint32(buffer, ctx->edx);
    buffer_agregar_uint32(buffer, ctx->si);
    buffer_agregar_uint32(buffer, ctx->di);

    buffer_agregar_uint32(buffer, n);
    for (uint32_t i = 0; i < n; i++){
        t_segmento *seg = (t_segmento *) list_get(ctx->tabla_segmentos, i);
        buffer_agregar_uint32(buffer, seg->id);
        buffer_agregar_uint32(buffer, seg->base);
        buffer_agregar_uint32(buffer, seg->limite);
    }

    t_paquete *paquete = paquete_crear(OP_ACTUALIZAR_CONTEXTO, buffer);
    enviar_paquete(paquete, fd_memory);
    paquete_destruir(paquete);

    log_debug(logger, "OP_ACTUALIZAR_CONTEXTO enviado — PID: %u", pid);
}

/*
 * enviar_proceso_finalizado_success — ver contrato en memoria_contexto.h.
 */
void enviar_proceso_finalizado_success(uint32_t pid){
    /* FIN_SUCCESS = 0 en utils/src/estructuras.h (t_motivo_finalizacion). */
    enviar_proceso_finalizado(pid, 0u);
}
