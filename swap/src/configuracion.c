#include "configuracion.h"
#include <config_utils.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

t_swap_config swap_config;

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

    swap_config.LOG_LEVEL               = campo_obligatorio(cfg, "LOG_LEVEL",               config_path);
    swap_config.SWAP_FILE_PATH          = campo_obligatorio(cfg, "SWAP_FILE_PATH",         config_path);
    swap_config.SWAP_FILE_SIZE          = (uint32_t)config_get_int_value(cfg, "SWAP_FILE_SIZE");
    swap_config.BLOCK_SIZE              = (uint32_t)config_get_int_value(cfg, "BLOCK_SIZE");
    swap_config.IP_KERNEL_MEMORY        = campo_obligatorio(cfg, "IP_KERNEL_MEMORY",       config_path);
    swap_config.PUERTO_KERNEL_MEMORY    = campo_obligatorio(cfg, "PUERTO_KERNEL_MEMORY",   config_path);

    config_destruir(cfg);
}

void
liberar_configuracion(void)
{
    free(swap_config.LOG_LEVEL);
    free(swap_config.SWAP_FILE_PATH);
    free(swap_config.IP_KERNEL_MEMORY);
    free(swap_config.PUERTO_KERNEL_MEMORY);
}
