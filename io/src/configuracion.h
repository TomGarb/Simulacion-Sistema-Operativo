#ifndef CONFIGURACION_H_
#define CONFIGURACION_H_

typedef struct
{
    char* LOG_LEVEL;
    char* IP_KERNEL_SCHEDULER;
    char* PUERTO_KERNEL_SCHEDULER;
} t_io_config;

extern t_io_config io_config;

void inicializar_configuracion(const char* config_path);
void liberar_configuracion(void);

#endif