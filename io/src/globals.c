#include "globals.h"
#include "configuracion.h"
#include "config_utils.h"
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
 
t_log*    logger       = NULL;
char*     tipo_io      = NULL;
t_tipo_io tipo_io_enum = IO_STDIN;
 
/* Parsea el string recibido por argv y lo convierte al enum t_tipo_io.
 * Si el valor no es valido, corta la ejecucion del modulo. */
static t_tipo_io parsear_tipo(const char* tipo) {
    if (strcmp(tipo, "STDIN") == 0)  return IO_STDIN;
    if (strcmp(tipo, "STDOUT") == 0) return IO_STDOUT;
    if (strcmp(tipo, "SLEEP") == 0)  return IO_SLEEP;
 
    fprintf(stderr, "Error fatal: tipo de IO invalido '%s'. Valores posibles: STDIN | STDOUT | SLEEP\n", tipo);
    exit(EXIT_FAILURE);
}
 
void inicializar_globals(const char* tipo) {
    /* Un archivo de log por instancia de IO: las 3 IOs (SLEEP/STDIN/STDOUT)
     * corren en la misma maquina y compartian un unico IO.log. */
    char nombre_logger[32];
    snprintf(nombre_logger, sizeof(nombre_logger), "IO_%s", tipo);
    logger = logger_crear(nombre_logger, io_config.LOG_LEVEL);
    if (!logger) {
        fprintf(stderr, "Error fatal: no se pudo crear el logger de IO\n");
        exit(EXIT_FAILURE);
    }
 
    tipo_io_enum = parsear_tipo(tipo);
    tipo_io      = strdup(tipo);
}
 
void liberar_globals(void) {
    if (tipo_io) {
        free(tipo_io);
        tipo_io = NULL;
    }
    if (logger) {
        logger_destruir(logger);
        logger = NULL;
    }
}