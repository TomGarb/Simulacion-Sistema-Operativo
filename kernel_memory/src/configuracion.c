#include "configuracion.h"
#include <commons/config.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include "config_utils.h"

t_memoria_config memoria_config;

static const char* obtener_string_obligatorio(t_config* cfg,
                                              const char* config_path,
                                              const char* key) {
    char* valor = config_get_string_value(cfg, (char*) key);
    if (valor == NULL || valor[0] == '\0') {
        fprintf(stderr,
                "Error fatal: falta el campo requerido '%s' en '%s'\n",
                key,
                config_path);
        config_destruir(cfg);
        exit(EXIT_FAILURE);
    }
    return valor;
}

static uint32_t obtener_uint_obligatorio(t_config* cfg,
                                         const char* config_path,
                                         const char* key) {
    if (!config_has_property(cfg, (char*) key)) {
        fprintf(stderr,
                "Error fatal: falta el campo requerido '%s' en '%s'\n",
                key,
                config_path);
        config_destruir(cfg);
        exit(EXIT_FAILURE);
    }
    int valor = config_get_int_value(cfg, (char*) key);
    if (valor < 0) {
        fprintf(stderr,
                "Error fatal: %s no puede ser negativo en '%s'\n",
                key,
                config_path);
        config_destruir(cfg);
        exit(EXIT_FAILURE);
    }
    return (uint32_t) valor;
}

static void validar_configuracion(t_config* cfg, const char* config_path) {
    uint32_t segment_max_size = obtener_uint_obligatorio(cfg,
                                                         config_path,
                                                         "SEGMENT_MAX_SIZE");
    if (segment_max_size == 0) {
        fprintf(stderr,
                "Error fatal: SEGMENT_MAX_SIZE debe ser mayor a 0 en '%s'\n",
                config_path);
        config_destruir(cfg);
        exit(EXIT_FAILURE);
    }

    const char* estrategia = obtener_string_obligatorio(cfg,
                                                        config_path,
                                                        "ALLOCATION_STRATEGY");
    if (strcmp(estrategia, "BEST") != 0 && strcmp(estrategia, "WORST") != 0) {
        fprintf(stderr,
                "Error fatal: ALLOCATION_STRATEGY invalido '%s' en '%s'\n",
                estrategia,
                config_path);
        config_destruir(cfg);
        exit(EXIT_FAILURE);
    }
}

/* Carga la configuracion desde archivo. */
void inicializar_configuracion(const char* config_path) {
    t_config* cfg = config_abrir(config_path);
    if (!cfg) {
        printf("Error fatal: No se pudo abrir %s\n", config_path);
        exit(EXIT_FAILURE);
    }

    validar_configuracion(cfg, config_path);
    
    memoria_config.LOG_LEVEL           = strdup(obtener_string_obligatorio(cfg, config_path, "LOG_LEVEL"));
    memoria_config.PUERTO_ESCUCHA      = strdup(obtener_string_obligatorio(cfg, config_path, "PUERTO_ESCUCHA"));
    memoria_config.SEGMENT_MAX_SIZE    = obtener_uint_obligatorio(cfg, config_path, "SEGMENT_MAX_SIZE");
    memoria_config.ALLOCATION_STRATEGY = strdup(obtener_string_obligatorio(cfg, config_path, "ALLOCATION_STRATEGY"));
    memoria_config.INSTRUCTION_DELAY   = obtener_uint_obligatorio(cfg, config_path, "INSTRUCTION_DELAY");
    memoria_config.COMPACTION_DELAY    = obtener_uint_obligatorio(cfg, config_path, "COMPACTION_DELAY");
    memoria_config.SCRIPTS_BASEPATH    = strdup(obtener_string_obligatorio(cfg, config_path, "SCRIPTS_BASEPATH"));

    if (memoria_config.LOG_LEVEL == NULL ||
        memoria_config.PUERTO_ESCUCHA == NULL ||
        memoria_config.ALLOCATION_STRATEGY == NULL ||
        memoria_config.SCRIPTS_BASEPATH == NULL) {
        fprintf(stderr, "Error fatal: no se pudo reservar memoria para la configuracion\n");
        config_destruir(cfg);
        exit(EXIT_FAILURE);
    }

    config_destruir(cfg);
}

/* Libera los valores copiados de configuracion. */
void liberar_configuracion(void) {
    free(memoria_config.LOG_LEVEL);
    free(memoria_config.PUERTO_ESCUCHA);
    free(memoria_config.ALLOCATION_STRATEGY);
    free(memoria_config.SCRIPTS_BASEPATH);
}
