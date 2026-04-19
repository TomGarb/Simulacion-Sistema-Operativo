#ifndef GLOBALS_H_
#define GLOBALS_H_

#include <globals_utils.h>
#include <commons/log.h>
#include <stdint.h>

/* Variables específicas de SWAP */
extern int swap_file_fd;
extern uint32_t block_size;
extern uint32_t swap_file_size;

/**
 * inicializar_logger_modulo
 * Crea e inicializa el logger para el módulo SWAP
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
 * Inicializa los globals específicos de SWAP (archivo de swap)
 */
void inicializar_globals(void);

/**
 * liberar_globals
 * Libera los recursos específicos de SWAP
 */
void liberar_globals(void);

#endif /* GLOBALS_H_ */
