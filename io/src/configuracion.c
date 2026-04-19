#include "configuracion.h"
#include "config_utils.h"
#include <commons/config.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
 
t_io_config io_config;
 
void inicializar_configuracion(const char* config_path) {
    t_config* cfg = config_abrir(config_path);
    if (!cfg) {
        fprintf(stderr, "Error fatal: No se pudo abrir %s\n", config_path);
        exit(EXIT_FAILURE);
    }
 
    io_config.LOG_LEVEL              = strdup(config_get_string_value(cfg, "LOG_LEVEL"));
    io_config.IP_KERNEL_SCHEDULER    = strdup(config_get_string_value(cfg, "IP_KERNEL_SCHEDULER"));
    io_config.PUERTO_KERNEL_SCHEDULER = strdup(config_get_string_value(cfg, "PUERTO_KERNEL_SCHEDULER"));
 
    config_destruir(cfg);
}
 
void liberar_configuracion(void) {
    free(io_config.LOG_LEVEL);
    free(io_config.IP_KERNEL_SCHEDULER);
    free(io_config.PUERTO_KERNEL_SCHEDULER);
}