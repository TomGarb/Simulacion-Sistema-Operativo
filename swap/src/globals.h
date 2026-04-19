#ifndef GLOBALS_H_
#define GLOBALS_H_

#include <commons/log.h>
#include <stdint.h>

/* Logger del modulo (definido en globals.c). */
extern t_log* logger;

/* File descriptor de la conexion persistente con Kernel Memory. */
extern int fd_kernel_memory;

/* Variables especificas de SWAP. */
extern int swap_file_fd;
extern uint32_t block_size;
extern uint32_t swap_file_size;

/**
 * inicializar_logger_modulo
 * Crea e inicializa el logger para el modulo SWAP.
 */
t_log* inicializar_logger_modulo(const char *nombre_modulo, const char *log_level);

/**
 * liberar_logger_modulo
 * Destruye el logger de forma segura.
 */
void liberar_logger_modulo(t_log *log);

/**
 * inicializar_fd_kernel_memory
 * Inicializa el file descriptor a Kernel Memory en -1.
 */
void inicializar_fd_kernel_memory(void);

/**
 * cerrar_fd_kernel_memory
 * Cierra la conexion a Kernel Memory si esta abierta.
 */
void cerrar_fd_kernel_memory(void);

/**
 * inicializar_globals
 * Inicializa los globals especificos de SWAP (archivo de swap).
 */
void inicializar_globals(void);

/**
 * liberar_globals
 * Libera los recursos especificos de SWAP.
 */
void liberar_globals(void);

#endif /* GLOBALS_H_ */
