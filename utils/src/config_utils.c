#include "config_utils.h"

#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <stdbool.h>
#include <errno.h>
#include <sys/stat.h>

/* Crea el directorio de logs si no existe. */
static bool crear_directorio_logs(void) {
    if (mkdir("logs", 0755) == -1 && errno != EEXIST) {
        return false;
    }

    return true;
}

/* Inicializa el logger del modulo con archivo en logs/<nombre>.log, salvo que se pase una ruta. */
t_log *logger_crear(const char *nombre_modulo, const char *log_level) {
    if (nombre_modulo == NULL || log_level == NULL) {
        return NULL;
    }

    t_log_level level = log_level_from_string((char *) log_level);
    if (level < LOG_LEVEL_TRACE || level > LOG_LEVEL_ERROR) {
        return NULL;
    }

    bool usa_ruta = strchr(nombre_modulo, '/') != NULL;
    if (!usa_ruta && !crear_directorio_logs()) {
        return NULL;
    }

    size_t archivo_len = strlen(nombre_modulo) + (usa_ruta ? 5u : 10u);
    char *archivo = malloc(archivo_len + 1u);
    if (archivo == NULL) {
        return NULL;
    }
    snprintf(archivo, archivo_len + 1u, "%s%s.log", usa_ruta ? "" : "logs/", nombre_modulo);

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
