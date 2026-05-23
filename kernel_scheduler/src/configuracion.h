#ifndef KERNEL_SCHEDULER_CONFIGURACION_H_
#define KERNEL_SCHEDULER_CONFIGURACION_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <commons/config.h>

typedef enum
{
    PLANIFICACION_INVALIDA = 0,
    PLANIFICACION_FIFO,
    PLANIFICACION_RR,
    PLANIFICACION_CMN
} t_algoritmo_planificacion;

typedef enum
{
    COLA_PLANIFICACION_FIFO = 0,
    COLA_PLANIFICACION_RR
} t_algoritmo_cola_planificacion;

typedef struct
{
    char *LOG_LEVEL;
    char *PLANIFICATION_ALGORITHM;
    char *QUEUES_ALGORITHMS;
    t_algoritmo_cola_planificacion *QUEUES_ALGORITHMS_PARSEADOS;
    size_t CANTIDAD_COLAS;
    uint32_t RR_QUANTUM;
    bool QUEUE_PREEMPTION;
    uint32_t SUSPENSION_TIMEOUT;
    char *IP_KERNEL_MEMORY;
    char *PUERTO_KERNEL_MEMORY;
    char *PUERTO_ESCUCHA;
    t_algoritmo_planificacion ALGORITMO_PLANIFICACION;
} t_scheduler_config;

extern t_scheduler_config scheduler_config;

bool configuracion_tiene_campos_requeridos(t_config *cfg, const char **campo_faltante);
bool inicializar_configuracion(const char *config_path);
void liberar_configuracion(void);

#endif
