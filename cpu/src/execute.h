#ifndef EXECUTE_H_
#define EXECUTE_H_

/*
 * execute.h — Etapa de Execute del ciclo de instrucción.
 *
 * Define los ejecutores de las instrucciones locales (NOOP, SET, SUM, SUB, JNZ)
 * y de las syscalls (MUTEX_*, MEM_*, SLEEP, STDOUT, STDIN, INIT_PROC, EXIT).
 *
 * Todos los ejecutores tienen firma ejecutor_t (definida en decode.h) y
 * operan sobre el contexto global (DECISIÓN D-15).
 *
 * Decisiones aplicadas:
 *   D-09 — Resolución de registros por nombre via contexto.h.
 *   D-13 — Dispatch table estática + firma de ejecutor void(t_instruccion*).
 *   D-14 — Formato de OP_SYSCALL uniforme para syscalls (EXIT usa fin de proceso).
 *   D-15 — Contexto global + flags pc_modificado y debe_devolver_control.
 */

#include "decode.h"
#include <stdint.h>

/* 
 * t_tipo_syscall — identificador de tipo que viaja en OP_SYSCALL como segundo
 *                  campo del payload (DECISIÓN D-14).
 *
 * Valores numéricos explícitos para desacoplar el protocolo de red del orden
 * interno de t_opcode. Documentados en docs/planificacion-tp/contratos-integracion.md.
 * El Kernel Scheduler debe espejar este mapeo.
 */
typedef enum {
    SYSCALL_MUTEX_CREATE = 0,
    SYSCALL_MUTEX_LOCK   = 1,
    SYSCALL_MUTEX_UNLOCK = 2,
    SYSCALL_MEM_ALLOC    = 3,
    SYSCALL_MEM_FREE     = 4,
    SYSCALL_SLEEP        = 5,
    SYSCALL_STDOUT       = 6,
    SYSCALL_STDIN        = 7,
    SYSCALL_INIT_PROC    = 8,
    SYSCALL_EXIT         = 9 /* reservado; EXIT usa OP_PROCESO_FINALIZADO (D-18). */
} t_tipo_syscall;

/* 
 * cpu_log_instruccion_ejecutada — log INFO obligatorio SDD §6 para la etapa
 *                                 Execute (también usable desde stubs de decode).
 *
 * Recibe: instr — instrucción decodificada (usa pid_actual y opcode_to_string).
 * Retorna: void.
 * Efecto: emite "## PID: … - Ejecutando: … - …" en LOG_LEVEL_INFO.
 */
void cpu_log_instruccion_ejecutada(t_instruccion *instr);

/* 
 * Ejecutores de instrucciones locales (SDD §4.3.1).
 * Todos llaman a cpu_log_instruccion_ejecutada antes de aplicar su efecto.
 */
void ejecutar_noop    (t_instruccion *instr);
void ejecutar_set     (t_instruccion *instr);
void ejecutar_mov_in  (t_instruccion *instr);
void ejecutar_mov_out (t_instruccion *instr);
void ejecutar_sum     (t_instruccion *instr);
void ejecutar_sub     (t_instruccion *instr);
void ejecutar_jnz     (t_instruccion *instr);
void ejecutar_copy_mem(t_instruccion *instr);

/* 
 * Ejecutores de syscalls (SDD §4.3.2).
 * Todos llaman a cpu_log_instruccion_ejecutada, serializan la syscall en OP_SYSCALL
 * (DECISIÓN D-14) y envían el paquete a fd_scheduler. Setean
 * debe_devolver_control = true para que el bucle principal salga del ciclo
 * y espere un nuevo OP_DISPATCH del Scheduler.
 */
void ejecutar_mutex_create(t_instruccion *instr);
void ejecutar_mutex_lock  (t_instruccion *instr);
void ejecutar_mutex_unlock(t_instruccion *instr);
void ejecutar_mem_alloc   (t_instruccion *instr);
void ejecutar_mem_free    (t_instruccion *instr);
void ejecutar_sleep       (t_instruccion *instr);
void ejecutar_stdout      (t_instruccion *instr);
void ejecutar_stdin       (t_instruccion *instr);
void ejecutar_init_proc   (t_instruccion *instr);
/* EXIT: actualizar_contexto + OP_PROCESO_FINALIZADO (FIN_SUCCESS); no OP_SYSCALL. */
void ejecutar_exit        (t_instruccion *instr);

#endif /* EXECUTE_H_ */
