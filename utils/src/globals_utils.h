#ifndef GLOBALS_UTILS_H_
#define GLOBALS_UTILS_H_

#include <commons/log.h>

/**
 * VARIABLES GLOBALES COMUNES A TODOS LOS MÓDULOS
 * Declaradas aquí para evitar duplicación en cada módulo
 * Se definen en utils/src/globals_utils.c
 */
extern t_log *logger;              // Logger del módulo
extern int fd_kernel_memory;       // File descriptor de conexión a Kernel Memory

#endif /* GLOBALS_UTILS_H_ */