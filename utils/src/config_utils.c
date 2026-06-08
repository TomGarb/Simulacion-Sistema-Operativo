#include "config_utils.h"

#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <sys/stat.h>

/* Crea el directorio de logs si no existe. */
static void crear_directorio_logs(void) {
    mkdir("logs", 0755);
}

/* Inicializa el logger del modulo con archivo en logs/<nombre>.log */
t_log *logger_crear(const char *nombre_modulo, const char *log_level) {
    crear_directorio_logs();

    t_log_level level = log_level_from_string((char *) log_level);

    /* Path: "logs/<nombre_modulo>.log" */
    char *archivo = malloc(strlen(nombre_modulo) + 11); /* "logs/" + ".log" + '\0' */
    sprintf(archivo, "logs/%s.log", nombre_modulo);

    t_log *logger = log_create(archivo, (char *) nombre_modulo, true, level);
    free(archivo);

    return logger;
}

/* Abre el archivo de configuracion y devuelve el handle. */
t_config *config_abrir(const char *path_config) {
    return config_create((char *) path_config);
}

/* Destruye el logger de forma segura. */
void logger_destruir(t_log *logger) {
    if (logger != NULL) {
        log_destroy(logger);
    }
}

/* Destruye el handle de configuracion de forma segura. */
void config_destruir(t_config *config) {
    if (config != NULL) {
        config_destroy(config);
    }
}