#include "globals.h"
#include "configuracion.h"
#include <config_utils.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

t_log *logger       = NULL;
char  *cpu_id       = NULL;
int    fd_scheduler = -1;
int    fd_memory    = -1;

void
inicializar_globals(const char *id)
{
    cpu_id = strdup(id);

    /* Nombre del módulo: "cpu_<ID>" → archivo de log: "cpu_<ID>.log" */
    char nombre_modulo[64];
    snprintf(nombre_modulo, sizeof(nombre_modulo), "cpu_%s", id);

    logger = logger_crear(nombre_modulo, cpu_config.LOG_LEVEL);
    if (logger == NULL)
    {
        fprintf(stderr, "Error: no se pudo crear el logger '%s.log'\n",
                nombre_modulo);
        free(cpu_id);
        exit(EXIT_FAILURE);
    }
}

void
liberar_globals(void)
{
    free(cpu_id);
    logger_destruir(logger);
}
