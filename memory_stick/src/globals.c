#include "globals.h"
#include "configuracion.h"
#include "config_utils.h"
#include <commons/log.h>
#include <stdlib.h>
#include <stdio.h>
#include <unistd.h>

/* Logger y fd de conexion a Kernel Memory, propios del modulo. */
t_log* logger = NULL;
int    fd_kernel_memory = -1;

/* Variables especificas de Memory Stick. */
void*    memoria_simulada = NULL;
uint32_t tamanio_memoria = 0;

/* Implementar funciones para manejo de logger (especificas del modulo). */
t_log* inicializar_logger_modulo(const char *nombre_modulo, const char *log_level) {
    if (nombre_modulo == NULL || log_level == NULL) {
        fprintf(stderr, "Error: nombre_modulo o log_level es NULL\n");
        return NULL;
    }

    logger = logger_crear(nombre_modulo, log_level);
    if (logger == NULL) {
        fprintf(stderr, "Error: no se pudo crear el logger '%s.log'\n", nombre_modulo);
        return NULL;
    }

    return logger;
}

void liberar_logger_modulo(t_log *log) {
    if (log != NULL) {
        logger_destruir(log);
    }
}

void inicializar_fd_kernel_memory(void) {
    fd_kernel_memory = -1;
}

void cerrar_fd_kernel_memory(void) {
    if (fd_kernel_memory != -1) {
        close(fd_kernel_memory);
        fd_kernel_memory = -1;
    }
}

void inicializar_globals(uint32_t tamanio) {
    tamanio_memoria = tamanio;

    /* Inicializar memoria simulada (especifico de Memory Stick). */
    memoria_simulada = malloc(tamanio_memoria);
    if (memoria_simulada == NULL) {
        log_error(logger, "No se pudo reservar %u bytes de memoria", tamanio_memoria);
        exit(EXIT_FAILURE);
    }

    log_info(logger, "Memoria simulada de %u bytes reservada", tamanio_memoria);
}

void liberar_globals(void) {
    if (memoria_simulada != NULL) {
        free(memoria_simulada);
        memoria_simulada = NULL;
    }
}