#ifndef KERNEL_SCHEDULER_GLOBALS_H_
#define KERNEL_SCHEDULER_GLOBALS_H_

#include <commons/log.h>
#include "peer_registry.h"
#include "scheduler.h"
#include <pthread.h>
#include <stdbool.h>

typedef struct t_mutex_table t_mutex_table;
typedef struct t_io_scheduler t_io_scheduler;

extern char *ruta_proceso_inicial;
extern int fd_escucha_scheduler;
extern pthread_t hilo_aceptacion_scheduler;
extern bool hilo_aceptacion_iniciado;
extern bool servidor_scheduler_activo;
extern pthread_mutex_t mutex_shutdown_scheduler;
extern t_peer_registry *peer_registry;
extern t_scheduler_state *scheduler_core;
extern t_mutex_table *mutex_table_global;
extern t_io_scheduler *io_scheduler_global;

extern t_log* logger;

/* Definida en main.c: ultimo resultado detallado (thread-local) de la ultima
 * operacion de memoria ejecutada por el hilo actual. */
t_scheduler_mem_result scheduler_ultimo_resultado_memoria(void);
extern int    fd_kernel_memory;

bool inicializar_globals(const char *initial_process_path);
void cerrar_sockets_scheduler(void);
void liberar_globals(void);

#endif