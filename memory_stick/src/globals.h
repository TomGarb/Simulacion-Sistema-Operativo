#ifndef GLOBALS_H_
#define GLOBALS_H_

#include <globals_utils.h>
#include <stdint.h>

/* Variables específicas de Memory Stick */
extern void *memoria_simulada;
extern uint32_t tamanio_memoria;

/**
 * inicializar_globals
 * Inicializa los globals específicos de Memory Stick (memoria simulada)
 * Los globals comunes se inicializan desde main.c usando funciones de globals_utils.h
 */
void inicializar_globals(uint32_t tamanio);

/**
 * liberar_globals
 * Libera los recursos específicos de Memory Stick
 */
void liberar_globals(void);

#endif /* GLOBALS_H_ */
