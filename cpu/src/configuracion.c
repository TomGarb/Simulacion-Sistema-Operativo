#include "configuracion.h"
#include <config_utils.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

t_cpu_config cpu_config;

/*
 * campo_obligatorio — extrae un campo string del config; si no existe, imprime
 * error y termina el proceso.  Retorna una copia en heap del valor.
 */
static char *
campo_obligatorio(t_config *cfg, const char *campo, const char *config_path)
{
    char *valor = config_get_string_value(cfg, (char *)campo);
    if (valor == NULL)
    {
        fprintf(stderr, "Error: campo '%s' no encontrado en '%s'\n",
                campo, config_path);
        config_destruir(cfg);
        exit(EXIT_FAILURE);
    }
    return strdup(valor);
}

void
inicializar_configuracion(const char *config_path)
{
    t_config *cfg = config_abrir(config_path);
    if (cfg == NULL)
    {
        fprintf(stderr, "Error fatal: no se pudo abrir '%s'\n", config_path);
        exit(EXIT_FAILURE);
    }

    cpu_config.LOG_LEVEL               = campo_obligatorio(cfg, "LOG_LEVEL",               config_path);
    cpu_config.IP_KERNEL_SCHEDULER     = campo_obligatorio(cfg, "IP_KERNEL_SCHEDULER",     config_path);
    cpu_config.PUERTO_KERNEL_SCHEDULER = campo_obligatorio(cfg, "PUERTO_KERNEL_SCHEDULER", config_path);
    cpu_config.IP_KERNEL_MEMORY        = campo_obligatorio(cfg, "IP_KERNEL_MEMORY",        config_path);
    cpu_config.PUERTO_KERNEL_MEMORY    = campo_obligatorio(cfg, "PUERTO_KERNEL_MEMORY",    config_path);

    config_destruir(cfg);
}

void
liberar_configuracion(void)
{
    free(cpu_config.LOG_LEVEL);
    free(cpu_config.IP_KERNEL_SCHEDULER);
    free(cpu_config.PUERTO_KERNEL_SCHEDULER);
    free(cpu_config.IP_KERNEL_MEMORY);
    free(cpu_config.PUERTO_KERNEL_MEMORY);
}
