#ifndef CONFIGURACION_H_
#define CONFIGURACION_H_

/*
 * t_cpu_config — campos leídos del archivo de configuración de la CPU.
 * Todos los campos son strings en heap; liberar con liberar_configuracion().
 */
typedef struct
{
    char *LOG_LEVEL;
    char *IP_KERNEL_SCHEDULER;
    char *PUERTO_KERNEL_SCHEDULER;
    char *IP_KERNEL_MEMORY;
    char *PUERTO_KERNEL_MEMORY;
} t_cpu_config;

extern t_cpu_config cpu_config;

/*
 * inicializar_configuracion — abre config_path, carga los campos en cpu_config.
 * Termina el proceso con EXIT_FAILURE si el archivo no existe o falta algún campo.
 */
void inicializar_configuracion(const char *config_path);

/*
 * liberar_configuracion — libera todos los strings de cpu_config.
 */
void liberar_configuracion(void);

#endif /* CONFIGURACION_H_ */
