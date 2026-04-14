#include "globals.h"
#include "configuracion.h"
#include <config_utils.h>
#include <globals_utils.h>
#include <stdlib.h>
#include <stdio.h>

/* Variables específicas de Memory Stick */
void *memoria_simulada = NULL;
uint32_t tamanio_memoria = 0;

void
inicializar_globals(uint32_t tamanio)
{
    tamanio_memoria = tamanio;

    /* Inicializar memoria simulada (específico de Memory Stick) */
    memoria_simulada = malloc(tamanio_memoria);
    if (memoria_simulada == NULL)
    {
        log_error(logger, "No se pudo reservar %u bytes de memoria", tamanio_memoria);
        exit(EXIT_FAILURE);
    }

    log_info(logger, "Memoria simulada de %u bytes reservada", tamanio_memoria);
}

void
liberar_globals(void)
{
    if (memoria_simulada != NULL)
    {
        free(memoria_simulada);
        memoria_simulada = NULL;
    }
}
