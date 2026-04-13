#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <commons/config.h>
#include <commons/log.h>

#include <config_utils.h>

int main(int argc, char *argv[]) {
    if (argc < 3) {
        fprintf(stderr, "Uso: %s [Archivo Config] [Identificador]\n", argv[0]);
        return EXIT_FAILURE;
    }

    const char *path_config  = argv[1];
    const char *identificador = argv[2];

    t_config *config = config_abrir(path_config);
    if (config == NULL) {
        fprintf(stderr, "Error: no se pudo abrir el archivo de configuración '%s'\n", path_config);
        return EXIT_FAILURE;
    }

    char *log_level = config_get_string_value(config, "LOG_LEVEL");
    if (log_level == NULL) {
        fprintf(stderr, "Error: campo LOG_LEVEL no encontrado en '%s'\n", path_config);
        config_destruir(config);
        return EXIT_FAILURE;
    }

    /* Nombre del módulo: "cpu_<ID>" → archivo de log: "cpu_<ID>.log" */
    char nombre_modulo[64];
    snprintf(nombre_modulo, sizeof(nombre_modulo), "cpu_%s", identificador);

    t_log *logger = logger_crear(nombre_modulo, log_level);
    if (logger == NULL) {
        fprintf(stderr, "Error: no se pudo crear el logger '%s.log'\n", nombre_modulo);
        config_destruir(config);
        return EXIT_FAILURE;
    }

    log_info(logger, "LOG_LEVEL: %s", log_level);

    logger_destruir(logger);
    config_destruir(config);
    return EXIT_SUCCESS;
}
