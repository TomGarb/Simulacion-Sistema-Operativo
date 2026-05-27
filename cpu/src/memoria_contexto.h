#ifndef MEMORIA_CONTEXTO_H_
#define MEMORIA_CONTEXTO_H_

#include "contexto.h"
#include <stdint.h>

/*
 * memoria_contexto.h — Persistencia del contexto de ejecución hacia Kernel Memory.
 *
 * Serializa según el formato de utils `buffer_agregar_contexto` (SSD_UTILS §5.3)
 * sin incluir `estructuras.h` (evita choque de `t_segmento` con contexto.h).
 */

/*
 * actualizar_contexto — envía OP_ACTUALIZAR_CONTEXTO a Kernel Memory con el
 *                     estado actual de registros y tabla de segmentos.
 *
 * Recibe: pid — PID del proceso; ctx — contexto a persistir (no NULL).
 * Retorna: void.
 * Efecto: empaqueta y envía por fd_memory; loguea debug o error si ctx es NULL.
 */
void actualizar_contexto(uint32_t pid, t_cpu_context *ctx);

/*
 * obtener_contexto — solicita a Kernel Memory el contexto persistido del PID
 *                    tras un OP_DISPATCH (contratos §CPU↔Kernel Memory).
 *
 * Recibe: pid — proceso despachado.
 * Retorna: puntero a t_cpu_context en heap (tabla de segmentos incluida);
 *          el llamador debe liberar con contexto_destruir.
 * Efecto: OP_OBTENER_CONTEXTO por fd_memory; bloquea en la respuesta.
 *          Si Memory no responde, cierra el canal o viola protocolo: log_error
 *          y exit(EXIT_FAILURE) (mismo criterio fatal que fetch_instruccion, D-12).
 */
t_cpu_context *obtener_contexto(uint32_t pid);

/*
 * enviar_proceso_finalizado — notifica al Kernel Scheduler que el proceso
 *                             terminó con el motivo indicado.
 *
 * Recibe: pid — PID finalizado; motivo — valor de t_motivo_finalizacion (utils),
 *          p. ej. FIN_SUCCESS = 0.
 * Retorna: void.
 * Efecto: OP_PROCESO_FINALIZADO {pid, motivo} por fd_scheduler.
 */
void enviar_proceso_finalizado(uint32_t pid, uint32_t motivo);

/*
 * enviar_proceso_finalizado_success — envía OP_PROCESO_FINALIZADO con motivo
 *                                     FIN_SUCCESS (0, utils t_motivo_finalizacion).
 */
void enviar_proceso_finalizado_success(uint32_t pid);

/*
 * enviar_proceso_finalizado_segfault — envía OP_PROCESO_FINALIZADO con motivo
 *                                      FIN_SEG_FAULT (1, utils t_motivo_finalizacion).
 *
 * Recibe: pid — PID del proceso que causó la violación de segmento.
 * Retorna: void.
 * Efecto: OP_PROCESO_FINALIZADO {pid, FIN_SEG_FAULT} por fd_scheduler.
 */
void enviar_proceso_finalizado_segfault(uint32_t pid);

#endif /* MEMORIA_CONTEXTO_H_ */
