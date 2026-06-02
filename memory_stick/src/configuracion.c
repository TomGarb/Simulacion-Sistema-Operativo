#include "configuracion.h"
#include "config_utils.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

t_memory_stick_config memory_stick_config;

static char* campo_obligatorio(t_config *cfg, const char *campo, const char *config_path) {
    char *valor = config_get_string_value(cfg, (char *)campo);
    if (valor == NULL) {
        fprintf(stderr, "Error: campo '%s' no encontrado en '%s'\n",
                campo, config_path);
        config_destruir(cfg);
        exit(EXIT_FAILURE);
    }
    return strdup(valor);
}

void inicializar_configuracion(const char *config_path) {
    t_config *cfg = config_abrir(config_path);
    if (cfg == NULL) {
        fprintf(stderr, "Error fatal: no se pudo abrir '%s'\n", config_path);
        exit(EXIT_FAILURE);
    }

    memory_stick_config.LOG_LEVEL            = campo_obligatorio(cfg, "LOG_LEVEL",            config_path);
    memory_stick_config.IP_ESCUCHA           = campo_obligatorio(cfg, "IP_ESCUCHA",           config_path);
    memory_stick_config.PUERTO_ESCUCHA       = campo_obligatorio(cfg, "PUERTO_ESCUCHA",       config_path);
    memory_stick_config.IP_KERNEL_MEMORY     = campo_obligatorio(cfg, "IP_KERNEL_MEMORY",     config_path);
    memory_stick_config.PUERTO_KERNEL_MEMORY = campo_obligatorio(cfg, "PUERTO_KERNEL_MEMORY", config_path);
    memory_stick_config.MEMORY_DELAY         = (uint32_t)config_get_int_value(cfg, "MEMORY_DELAY");

    config_destruir(cfg);
}

void liberar_configuracion(void) {
    free(memory_stick_config.LOG_LEVEL);
    free(memory_stick_config.IP_ESCUCHA);
    free(memory_stick_config.PUERTO_ESCUCHA);
    free(memory_stick_config.IP_KERNEL_MEMORY);
    free(memory_stick_config.PUERTO_KERNEL_MEMORY);
}

