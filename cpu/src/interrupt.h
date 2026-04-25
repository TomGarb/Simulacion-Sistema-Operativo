#ifndef INTERRUPT_H_
#define INTERRUPT_H_

/*
 * interrupt.h — Etapa de Check Interrupt del ciclo de instrucción (SDD §4.4).
 *
 * Responsable de detectar, sin bloquear, las interrupciones enviadas por el
 * Kernel Scheduler al final de cada ciclo de instrucción.
 *
 * Decisiones aplicadas:
 *   D-02 — recv no bloqueante (MSG_DONTWAIT) para el opcode; lectura bloqueante
 *          (MSG_WAITALL) para el resto del paquete. Firma con parámetros
 *          explícitos para no acoplar implícitamente con globals.
 *   D-16 — OP_INTERRUMPIR (31): payload {uint32_t pid, uint32_t motivo}.
 *          OP_PROCESO_DESALOJADO (41): mismo payload, enviado como respuesta.
 */

#include "contexto.h"

#include <stdbool.h>
#include <stdint.h>

/* -------------------------------------------------------------------------
 * t_motivo_interrupcion — motivo por el cual el Scheduler desaloja un proceso.
 *
 * Los valores están fijados por el protocolo (D-16) y deben espejarse en
 * el Kernel Scheduler. Documentados en
 * docs/planificacion-tp/contratos-integracion.md §Motivos tipados.
 * ------------------------------------------------------------------------- */
typedef enum {
    MOTIVO_FIN_QUANTUM        = 0,
    MOTIVO_DESALOJO_PRIORIDAD = 1,
    MOTIVO_COMPACTACION       = 2
} t_motivo_interrupcion;

/* -------------------------------------------------------------------------
 * check_interrupt — verifica si el Kernel Scheduler envió una interrupción
 *                    para el PID en ejecución, sin bloquear el ciclo.
 *
 * Recibe:
 *   fd_kernel_scheduler — socket hacia el Kernel Scheduler.
 *   current_pid         — PID del proceso actualmente en ejecución.
 *   contexto            — contexto del proceso (registros + tabla); se persiste
 *                         en Kernel Memory antes de OP_PROCESO_DESALOJADO.
 *
 * Retorna:
 *   true  — había una interrupción válida para current_pid; se llamó a
 *           actualizar_contexto y OP_PROCESO_DESALOJADO fue enviado al Scheduler.
 *   false — no había interrupción, el PID no coincidía, opcode inesperado tras
 *           leer un paquete completo, o fallo de red. Si el stream queda
 *           desincronizado respecto a [opcode|size|payload], cierra el socket
 *           y deja fd_scheduler = -1 (CI-NOTA-2); main corta el ciclo interno.
 *
 * Flujo (D-02):
 *   1. recv(fd, &op, 4, MSG_DONTWAIT). fd<0 → false. EAGAIN/EWOULDBLOCK → false.
 *      bytes==0, errno grave, u opcode parcial (1..3 bytes) → log_error,
 *      cierre del socket y false.
 *   2. Lee size + payload con MSG_WAITALL. Fallo → log_error, cierre del socket,
 *      false (no se reutiliza el fd con stream corrupto).
 *   3. Opcode distinto de OP_INTERRUMPIR tras paquete completo → log_error,
 *      false (sin cierre: el stream sigue alineado).
 *   4. Lee {pid, motivo}. Si pid != current_pid → descarta (log_debug), false.
 *   5. Log INFO obligatorio "## Interrupción recibida" (SDD §6).
 *   6. actualizar_contexto(current_pid, contexto) vía Kernel Memory (CI-NOTA-3).
 *   7. Envía OP_PROCESO_DESALOJADO {current_pid, motivo}.
 *   8. Retorna true.
 *
 * Efecto: puede asignar fd_scheduler = -1 y cerrar el socket ante desincronización
 *         o FIN (CI-NOTA-2). El llamador debe setear debe_devolver_control = true
 *         cuando la función retorna true.
 * ------------------------------------------------------------------------- */
bool check_interrupt(int fd_kernel_scheduler, uint32_t current_pid,
                     uint32_t dispatch_generation, t_cpu_context *contexto);

#endif /* INTERRUPT_H_ */
