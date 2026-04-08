#ifndef CONFIG_UTILS_H_
#define CONFIG_UTILS_H_

#include <commons/config.h>
#include <commons/log.h>

/* Info: Inicializa el logger del módulo con archivo y nivel dados. */
t_log    *logger_crear(const char *nombre_modulo, const char *log_level);

/* Info: Abre el archivo de configuración y devuelve el handle. */
t_config *config_abrir(const char *path_config);

/* Info: Destruye el logger de forma segura. */
void      logger_destruir(t_log *logger);

/* Info: Destruye el handle de configuración de forma segura. */
void      config_destruir(t_config *config);

#endif 