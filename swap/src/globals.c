#include "globals.h"
#include "configuracion.h"
#include "config_utils.h"
#include <commons/log.h>
#include <stdlib.h>
#include <stdio.h>
#include <fcntl.h>
#include <unistd.h>

/* Logger y fd de conexion a Kernel Memory, propios del modulo. */
t_log* logger = NULL;
int    fd_kernel_memory = -1;

/* Variables especificas de SWAP. */
int swap_file_fd = -1;
uint32_t block_size = 0;
uint32_t swap_file_size = 0;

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

void inicializar_globals(void) {
    block_size = swap_config.BLOCK_SIZE;
    swap_file_size = swap_config.SWAP_FILE_SIZE;

    /* Abrir o crear archivo de swap. */
    swap_file_fd = open(swap_config.SWAP_FILE_PATH,
                        O_CREAT | O_RDWR | O_TRUNC,
                        0644);

    if (swap_file_fd == -1) {
        log_error(logger, "No se pudo abrir/crear archivo de swap: %s",
                  swap_config.SWAP_FILE_PATH);
        exit(EXIT_FAILURE);
    }

    if (ftruncate(swap_file_fd, swap_file_size) == -1) {
        log_error(logger, "No se pudo dimensionar archivo de swap a %u bytes", swap_file_size);
        close(swap_file_fd);
        exit(EXIT_FAILURE);
    }

    log_info(logger, "Archivo de SWAP inicializado: %s (tamano: %u bytes, bloque: %u bytes)",
             swap_config.SWAP_FILE_PATH, swap_file_size, block_size);
}

void liberar_globals(void) {
    if (swap_file_fd != -1) {
        close(swap_file_fd);
        swap_file_fd = -1;
    }
}