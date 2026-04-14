#ifndef GLOBALS_H_
#define GLOBALS_H_

#include <globals_utils.h>
#include <stdint.h>

/* Variables específicas de SWAP */
extern int swap_file_fd;
extern uint32_t block_size;
extern uint32_t swap_file_size;

/**
 * inicializar_globals
 * Inicializa los globals específicos de SWAP (archivo de swap)
 * Los globals comunes se inicializan desde main.c usando funciones de globals_utils.h
 */
void inicializar_globals(void);

/**
 * liberar_globals
 * Libera los recursos específicos de SWAP
 */
void liberar_globals(void);

#endif /* GLOBALS_H_ */
