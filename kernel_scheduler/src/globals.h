#ifndef KERNEL_SCHEDULER_GLOBALS_H_
#define KERNEL_SCHEDULER_GLOBALS_H_

#include "peer_registry.h"
#include <globals_utils.h>
#include <pthread.h>
#include <stdbool.h>

extern char *ruta_proceso_inicial;
extern int fd_escucha_scheduler;
extern pthread_t hilo_aceptacion_scheduler;
extern bool hilo_aceptacion_iniciado;
extern bool servidor_scheduler_activo;
extern pthread_mutex_t mutex_shutdown_scheduler;
extern t_peer_registry *peer_registry;

bool inicializar_globals(const char *initial_process_path);
void cerrar_sockets_scheduler(void);
void liberar_globals(void);

#endif
