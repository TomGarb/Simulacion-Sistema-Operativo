#ifndef CONFIGURACION_H_
#define CONFIGURACION_H_

#include <stdint.h>

typedef struct {
    char* LOG_LEVEL;
    char* IP_ESCUCHA;
    char* PUERTO_ESCUCHA;
    char* IP_KERNEL_MEMORY;
    char* PUERTO_KERNEL_MEMORY;
    uint32_t MEMORY_DELAY;
} t_memory_stick_config;

extern t_memory_stick_config memory_stick_config;

void inicializar_configuracion(const char* config_path);
void liberar_configuracion(void);

#endif /* CONFIGURACION_H_ */
