#include "memoria_contexto.h"
#include "contexto.h"
#include "globals.h"
#include "conexiones.h"

#include <conexion.h>
#include <commons/collections/list.h>
#include <stdlib.h>

/*
 * enviar_proceso_finalizado — ver contrato en memoria_contexto.h.
 */
static void enviar_finalizacion_con_opcode(uint32_t pid, uint32_t motivo, t_op_code opcode){
    t_buffer *buffer = buffer_crear(sizeof(uint32_t) * 2);
    buffer_agregar_uint32(buffer, pid);
    buffer_agregar_uint32(buffer, motivo);

    t_paquete *paquete = paquete_crear(opcode, buffer);
    enviar_paquete(paquete, fd_scheduler);
    paquete_destruir(paquete);

    log_debug(logger, "%s enviado — PID: %u, motivo: %u",
              opcode == OP_SEG_FAULT ? "OP_SEG_FAULT" : "OP_PROCESO_FINALIZADO",
              pid, motivo);
}

void enviar_proceso_finalizado(uint32_t pid, uint32_t motivo){
    enviar_finalizacion_con_opcode(pid, motivo, OP_PROCESO_FINALIZADO);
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

    /* Esperar el ACK de Kernel Memory antes de continuar. Garantiza que el
     * contexto quedo persistido antes de devolver el PID al Scheduler
     * (evita que otra CPU obtenga un contexto viejo). recibir_paquete_memory
     * ya filtra las notificaciones OP_NUEVO_STICK que puedan intercalarse. */
    t_paquete *ack = recibir_paquete_memory();
    if (ack == NULL) {
        log_error(logger,
                  "actualizar_contexto: Kernel Memory no confirmó (PID %u) — abortando",
                  pid);
        exit(EXIT_FAILURE);
    }
    if (ack->codigo_operacion != OP_ACTUALIZAR_CONTEXTO) {
        log_error(logger,
                  "actualizar_contexto: opcode inesperado %d (esperado OP_ACTUALIZAR_CONTEXTO=%d)",
                  ack->codigo_operacion, OP_ACTUALIZAR_CONTEXTO);
        paquete_destruir(ack);
        exit(EXIT_FAILURE);
    }
    paquete_destruir(ack);

    log_debug(logger, "OP_ACTUALIZAR_CONTEXTO enviado — PID: %u", pid);
}

/*
 * obtener_contexto — ver contrato en memoria_contexto.h.
 *
 * Formato de respuesta: idéntico al wire de `actualizar_contexto` y al
 * formato compartido de serializacion de contexto implementado en utils.
 */
t_cpu_context *
obtener_contexto(uint32_t pid){
    t_buffer *req_buf = buffer_crear(sizeof(uint32_t));
    buffer_agregar_uint32(req_buf, pid);

    t_paquete *req = paquete_crear(OP_OBTENER_CONTEXTO, req_buf);
    enviar_paquete(req, fd_memory);
    paquete_destruir(req);

    t_paquete *resp = recibir_paquete_memory();
    if (resp == NULL){
        log_error(logger,
                  "obtener_contexto: Kernel Memory no respondió (PID %u) — abortando",
                  pid);
        exit(EXIT_FAILURE);
    }
    if (resp->codigo_operacion != OP_OBTENER_CONTEXTO){
        log_error(logger,
                  "obtener_contexto: opcode inesperado %d (esperado OP_OBTENER_CONTEXTO=%d)",
                  resp->codigo_operacion, OP_OBTENER_CONTEXTO);
        paquete_destruir(resp);
        exit(EXIT_FAILURE);
    }

    t_buffer *b = resp->buffer;

    uint32_t pid_wire = buffer_leer_uint32(b);
    if (pid_wire != pid){
        log_debug(logger,
                  "obtener_contexto: pid en payload (%u) distinto al pedido (%u) — se usan datos recibidos",
                  pid_wire, pid);
    }

    t_cpu_context *ctx = contexto_crear();
    if (ctx == NULL){
        log_error(logger, "obtener_contexto: contexto_crear falló (PID %u)", pid);
        paquete_destruir(resp);
        exit(EXIT_FAILURE);
    }

    ctx->pc  = buffer_leer_uint32(b);
    ctx->ax  = buffer_leer_uint8(b);
    ctx->bx  = buffer_leer_uint8(b);
    ctx->cx  = buffer_leer_uint8(b);
    ctx->dx  = buffer_leer_uint8(b);
    ctx->eax = buffer_leer_uint32(b);
    ctx->ebx = buffer_leer_uint32(b);
    ctx->ecx = buffer_leer_uint32(b);
    ctx->edx = buffer_leer_uint32(b);
    ctx->si  = buffer_leer_uint32(b);
    ctx->di  = buffer_leer_uint32(b);

    uint32_t n = buffer_leer_uint32(b);
    for (uint32_t i = 0; i < n; i++){
        t_segmento *seg = malloc(sizeof(t_segmento));
        if (seg == NULL){
            log_error(logger, "obtener_contexto: malloc segmento falló (PID %u)", pid);
            contexto_destruir(ctx);
            paquete_destruir(resp);
            exit(EXIT_FAILURE);
        }
        seg->id     = buffer_leer_uint32(b);
        seg->base   = buffer_leer_uint32(b);
        seg->limite = buffer_leer_uint32(b);
        list_add(ctx->tabla_segmentos, seg);
    }

    paquete_destruir(resp);

    log_debug(logger,
              "obtener_contexto OK — PID pedido=%u, PC=%u, segmentos=%u",
              pid, ctx->pc, n);

    return ctx;
}

/*
 * enviar_proceso_finalizado_success — ver contrato en memoria_contexto.h.
 */
void enviar_proceso_finalizado_success(uint32_t pid){
    /* FIN_SUCCESS = 0 en utils/src/estructuras.h (t_motivo_finalizacion). */
    enviar_proceso_finalizado(pid, 0u);
}

/*
 * enviar_proceso_finalizado_segfault — ver contrato en memoria_contexto.h.
 */
void enviar_proceso_finalizado_segfault(uint32_t pid){
    /* FIN_SEG_FAULT = 1 en utils/src/estructuras.h (t_motivo_finalizacion). */
    enviar_finalizacion_con_opcode(pid, 1u, OP_SEG_FAULT);
}