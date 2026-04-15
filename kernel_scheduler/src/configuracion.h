#ifndef KERNEL_SCHEDULER_CONFIGURACION_H_
#define KERNEL_SCHEDULER_CONFIGURACION_H_

#include <stdbool.h>
#include <stdint.h>
#include <commons/config.h>

typedef struct
{
    char *LOG_LEVEL;
    char *PLANIFICATION_ALGORITHM;
    char *QUEUES_ALGORITHMS;
    uint32_t RR_QUANTUM;
    uint32_t QUEUE_PREEMPTION;
    uint32_t SUSPENSION_TIMEOUT;
    char *IP_KERNEL_MEMORY;
    char *PUERTO_KERNEL_MEMORY;
    char *PUERTO_ESCUCHA;
} t_scheduler_config;

extern t_scheduler_config scheduler_config;

bool configuracion_tiene_campos_requeridos(t_config *cfg, const char **campo_faltante);
bool inicializar_configuracion(const char *config_path);
void liberar_configuracion(void);

#endif
