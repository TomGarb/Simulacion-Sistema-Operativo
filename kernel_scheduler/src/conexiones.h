#ifndef KERNEL_SCHEDULER_CONEXIONES_H_
#define KERNEL_SCHEDULER_CONEXIONES_H_

#include "peer_registry.h"
#include "scheduler.h"
#include "syscalls.h"
#include <stdbool.h>
#include <conexion.h>

typedef struct t_io_scheduler t_io_scheduler;
typedef struct t_mutex_table t_mutex_table;

typedef enum
{
    CONEXIONES_PLANIFICACION_FIFO = 0,
    CONEXIONES_PLANIFICACION_RR = 1,
    CONEXIONES_PLANIFICACION_CMN = 2,
} t_conexiones_planificacion;

typedef struct
{
    t_scheduler_state *scheduler;
    t_peer_registry *registry;
    t_mutex_table *mutex_table;
    t_io_scheduler *io_scheduler;
    t_conexiones_planificacion algoritmo;
    uint32_t quantum_ms;
    t_scheduler_dispatch_sender enviar_dispatch;
    void *dispatch_ctx;
    t_scheduler_interrupt_sender enviar_interrupcion;
    void *interrupcion_ctx;
    bool excluir_pid_actual_de_compactacion;
    uint32_t pid_actual_en_memoria;
} t_conexiones_runtime;

bool conectar_kernel_memory(void);
bool iniciar_servidor_scheduler(void);
void esperar_servidor_scheduler(void);
void detener_servidor_scheduler(void);

t_tipo_io_sched conexiones_clasificar_io_desde_paquete(t_paquete *paquete, char **nombre);
bool conexiones_procesar_paquete_cpu(t_conexiones_runtime *runtime, int fd_cpu, t_paquete *paquete);
bool conexiones_procesar_paquete_io(t_conexiones_runtime *runtime, int fd_io, t_paquete *paquete);
bool conexiones_procesar_paquete_kernel_memory(t_conexiones_runtime *runtime, t_paquete *paquete);

#endif
