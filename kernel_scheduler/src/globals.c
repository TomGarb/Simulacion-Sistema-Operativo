#include "globals.h"

#include "configuracion.h"
#include <config_utils.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

char *ruta_proceso_inicial = NULL;
int fd_escucha_scheduler = -1;
pthread_t hilo_aceptacion_scheduler;
bool hilo_aceptacion_iniciado = false;
bool servidor_scheduler_activo = false;
pthread_mutex_t mutex_shutdown_scheduler;
t_peer_registry *peer_registry = NULL;

bool inicializar_globals(const char *initial_process_path)
{
    if (inicializar_logger_modulo("KERNEL_SCHEDULER", scheduler_config.LOG_LEVEL) == NULL)
    {
        return false;
    }

    inicializar_fd_kernel_memory();
    fd_escucha_scheduler = -1;
    ruta_proceso_inicial = strdup(initial_process_path);
    peer_registry = peer_registry_create();

    pthread_mutex_init(&mutex_shutdown_scheduler, NULL);

    if (ruta_proceso_inicial == NULL || peer_registry == NULL)
    {
        liberar_globals();
        return false;
    }

    return true;
}

void cerrar_sockets_scheduler(void)
{
    pthread_mutex_lock(&mutex_shutdown_scheduler);

    if (fd_escucha_scheduler != -1)
    {
        close(fd_escucha_scheduler);
        fd_escucha_scheduler = -1;
    }

    if (fd_kernel_memory != -1)
    {
        close(fd_kernel_memory);
        fd_kernel_memory = -1;
    }

    if (peer_registry != NULL)
    {
        peer_registry_set_kernel_memory_fd(peer_registry, -1);
    }

    pthread_mutex_unlock(&mutex_shutdown_scheduler);
}

void liberar_globals(void)
{
    cerrar_sockets_scheduler();

    if (peer_registry != NULL)
    {
        peer_registry_destroy(peer_registry);
        peer_registry = NULL;
    }

    free(ruta_proceso_inicial);
    ruta_proceso_inicial = NULL;

    pthread_mutex_destroy(&mutex_shutdown_scheduler);
    liberar_logger_modulo(logger);
}
