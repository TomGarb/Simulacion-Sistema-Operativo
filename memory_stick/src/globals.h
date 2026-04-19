#ifndef GLOBALS_H_
#define GLOBALS_H_

#include <commons/log.h>
#include <stdint.h>

/* Logger del modulo (definido en globals.c). */
extern t_log* logger;

/* File descriptor de la conexion persistente con Kernel Memory. */
extern int fd_kernel_memory;

/* Variables especificas de Memory Stick. */
extern void*    memoria_simulada;
extern uint32_t tamanio_memoria;

/**
 * inicializar_logger_modulo
 * Crea e inicializa el logger para el modulo Memory Stick.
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
 * Inicializa los globals especificos de Memory Stick (memoria simulada).
 */
void inicializar_globals(uint32_t tamanio);

/**
 * liberar_globals
 * Libera los recursos especificos de Memory Stick.
 */
void liberar_globals(void);

#endif /* GLOBALS_H_ */