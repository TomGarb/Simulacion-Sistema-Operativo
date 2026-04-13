#ifndef GLOBALS_H_
#define GLOBALS_H_

#include <commons/log.h>

/*
 * logger   — instancia de log compartida por todos los módulos de la CPU.
 * cpu_id   — string original de argv[2]; usado para nombrar el log.
 * fd_scheduler — file descriptor de la conexión TCP al Kernel Scheduler.
 * fd_memory    — file descriptor de la conexión TCP al Kernel Memory.
 */
extern t_log *logger;
extern char  *cpu_id;
extern int    fd_scheduler;
extern int    fd_memory;

/*
 * inicializar_globals — crea el logger con nombre "cpu_<id>" y nivel leído
 *                       del config; guarda el cpu_id en heap.
 *                       Termina el proceso si el logger no puede crearse.
 */
void inicializar_globals(const char *id);

/*
 * liberar_globals — destruye el logger y libera el string cpu_id.
 */
void liberar_globals(void);

#endif /* GLOBALS_H_ */
