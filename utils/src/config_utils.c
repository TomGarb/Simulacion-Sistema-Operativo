#include "config_utils.h"

#include <stdlib.h>
#include <string.h>
#include <stdio.h>

/* Info: Inicializa el logger del módulo con archivo y nivel dados. */
t_log *logger_crear(const char *nombre_modulo, const char *log_level)
{
    t_log_level level = log_level_from_string((char*)log_level);
    
    char *archivo = malloc(strlen(nombre_modulo) + 6);
    sprintf(archivo, "%s.log", nombre_modulo);
    
    t_log *logger = log_create(archivo, (char*)nombre_modulo, true, level);
    free(archivo);
    
    return logger;
}

/* Info: Abre el archivo de configuración y devuelve el handle. */
t_config *config_abrir(const char *path_config)
{
    return config_create((char*)path_config);
}

/* Info: Destruye el logger de forma segura. */
void logger_destruir(t_log *logger)
{
    if (logger != NULL)
    {
        log_destroy(logger);
    }
}

/* Info: Destruye el handle de configuración de forma segura. */
void config_destruir(t_config *config)
{
    if (config != NULL)
    {
        config_destroy(config);
    }
}