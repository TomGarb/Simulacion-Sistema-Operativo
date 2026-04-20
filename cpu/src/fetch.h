#ifndef FETCH_H_
#define FETCH_H_

/*
 * fetch.h — Etapa de Fetch del ciclo de instrucción.
 *
 * Responsable de solicitar al Kernel Memory la instrucción correspondiente
 * al PC actual del proceso en ejecución (SDD §4.1).
 *
 * Decisiones aplicadas:
 *   D-12 — Protocolo de obtener_instruccion: request/response sobre fd_memory
 *          con opcode OP_OBTENER_INSTRUCCION en ambos sentidos.
 */

#include <stdint.h>

/* -------------------------------------------------------------------------
 * fetch_instruccion — solicita al Kernel Memory la instrucción en texto
 *                     correspondiente al (pid, pc) indicados.
 *
 * Recibe:
 *   pid — identificador del proceso en ejecución.
 *   pc  — valor actual del Program Counter.
 *
 * Retorna:
 *   string (heap-allocated, terminado en '\0') con el texto de la
 *   instrucción. El llamador es responsable de liberarlo con free().
 *   Termina el proceso con EXIT_FAILURE si Kernel Memory no responde o
 *   responde con un opcode inesperado (D-12: fallo de protocolo es fatal
 *   en Checkpoint 2).
 *
 * Efecto:
 *   - Emite el log INFO obligatorio del SDD §4.1:
 *       "## PID: <pid> - FETCH - Program Counter: <pc>"
 *   - Envía un OP_OBTENER_INSTRUCCION a fd_memory con {pid, pc}.
 *   - Bloquea esperando la respuesta de Kernel Memory.
 * ------------------------------------------------------------------------- */
char *fetch_instruccion(uint32_t pid, uint32_t pc);

#endif /* FETCH_H_ */
