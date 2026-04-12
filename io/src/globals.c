#include "globals.h"
#include "configuracion.h"
#include "config_utils.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

t_log*    logger      = NULL;
t_tipo_io tipo_io_enum;
char*     tipo_io     = NULL;

void inicializar_globals(const char* tipo_str)
{
    logger   = logger_crear("IO", io_config.LOG_LEVEL);
    tipo_io  = strdup(tipo_str);

    if (strcmp(tipo_str, "STDIN") == 0) {
        tipo_io_enum = IO_STDIN;
    } else if (strcmp(tipo_str, "STDOUT") == 0) {
        tipo_io_enum = IO_STDOUT;
    } else if (strcmp(tipo_str, "SLEEP") == 0) {
        tipo_io_enum = IO_SLEEP;
    } else {
        printf("Tipo de IO desconocido: %s\n", tipo_str);
        exit(EXIT_FAILURE);
    }
}

void liberar_globals(void)
{
    free(tipo_io);
    logger_destruir(logger);
}