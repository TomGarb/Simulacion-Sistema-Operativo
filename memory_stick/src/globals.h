#ifndef GLOBALS_H_
#define GLOBALS_H_

#include <globals_utils.h>
#include <commons/log.h>
#include <stdint.h>

/* Variables específicas de Memory Stick */
extern void *memoria_simulada;
extern uint32_t tamanio_memoria;

/**
 * inicializar_logger_modulo
 * Crea e inicializa el logger para el módulo Memory Stick
 */
t_log* inicializar_logger_modulo(const char *nombre_modulo, const char *log_level);

/**
 * liberar_logger_modulo
 * Destruye el logger de forma segura
 */
void liberar_logger_modulo(t_log *log);

/**
 * inicializar_fd_kernel_memory
 * Inicializa el file descriptor a Kernel Memory
 */
void inicializar_fd_kernel_memory(void);

/**
 * cerrar_fd_kernel_memory
 * Cierra la conexión a Kernel Memory
 */
void cerrar_fd_kernel_memory(void);

/**
 * inicializar_globals
 * Inicializa los globals específicos de Memory Stick (memoria simulada)
 */
void inicializar_globals(uint32_t tamanio);

/**
 * liberar_globals
 * Libera los recursos específicos de Memory Stick
 */
void liberar_globals(void);

#endif /* GLOBALS_H_ */
