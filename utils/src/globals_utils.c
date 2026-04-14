#include "globals_utils.h"
#include "config_utils.h"
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

/**
 * VARIABLES GLOBALES COMUNES
 * Se definen aquí una sola vez y se linkean en todos los módulos
 */
t_log *logger = NULL;
int fd_kernel_memory = -1;

t_log *
inicializar_logger_modulo(const char *nombre_modulo, const char *log_level)
{
    if (nombre_modulo == NULL || log_level == NULL)
    {
        fprintf(stderr, "Error: nombre_modulo o log_level es NULL\n");
        return NULL;
    }

    logger = logger_crear(nombre_modulo, log_level);
    if (logger == NULL)
    {
        fprintf(stderr, "Error: no se pudo crear el logger '%s.log'\n", nombre_modulo);
        return NULL;
    }

    return logger;
}

void
liberar_logger_modulo(t_log *logger)
{
    if (logger != NULL)
    {
        logger_destruir(logger);
        logger = NULL;
    }
}

void
inicializar_fd_kernel_memory(void)
{
    fd_kernel_memory = -1;
}

void
cerrar_fd_kernel_memory(void)
{
    if (fd_kernel_memory != -1)
    {
        close(fd_kernel_memory);
        fd_kernel_memory = -1;
    }
}
