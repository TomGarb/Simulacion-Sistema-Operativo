#include "configuracion.h"
#include <commons/config.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include "config_utils.h"

t_memoria_config memoria_config;

/* Carga la configuracion desde archivo. */
void inicializar_configuracion(const char* config_path) {
    t_config* cfg = config_abrir(config_path);
    if (!cfg) {
        printf("Error fatal: No se pudo abrir %s\n", config_path);
        exit(EXIT_FAILURE);
    }
    
    memoria_config.LOG_LEVEL           = strdup(config_get_string_value(cfg, "LOG_LEVEL"));
    memoria_config.PUERTO_ESCUCHA      = strdup(config_get_string_value(cfg, "PUERTO_ESCUCHA"));
    memoria_config.SEGMENT_MAX_SIZE    = (uint32_t)config_get_int_value(cfg, "SEGMENT_MAX_SIZE");
    memoria_config.ALLOCATION_STRATEGY = strdup(config_get_string_value(cfg, "ALLOCATION_STRATEGY"));
    memoria_config.INSTRUCTION_DELAY   = (uint32_t)config_get_int_value(cfg, "INSTRUCTION_DELAY");
    memoria_config.COMPACTION_DELAY    = (uint32_t)config_get_int_value(cfg, "COMPACTION_DELAY");
    memoria_config.SCRIPTS_BASEPATH    = strdup(config_get_string_value(cfg, "SCRIPTS_BASEPATH"));

    config_destruir(cfg);
}

/* Libera los valores copiados de configuracion. */
void liberar_configuracion(void) {
    free(memoria_config.LOG_LEVEL);
    free(memoria_config.PUERTO_ESCUCHA);
    free(memoria_config.ALLOCATION_STRATEGY);
    free(memoria_config.SCRIPTS_BASEPATH);
}
