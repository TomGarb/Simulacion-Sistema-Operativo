#include "globals.h"

#include "configuracion.h"
#include "io_scheduler.h"
#include "mutex_table.h"
#include "scheduler.h"
#include <config_utils.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

char *ruta_proceso_inicial = NULL;
int fd_escucha_scheduler = -1;
int fd_kernel_memory = -1;
pthread_t hilo_aceptacion_scheduler;
bool hilo_aceptacion_iniciado = false;
bool servidor_scheduler_activo = false;
pthread_mutex_t mutex_shutdown_scheduler;
t_peer_registry *peer_registry = NULL;
t_scheduler_state *scheduler_core = NULL;
t_mutex_table *mutex_table_global = NULL;
t_io_scheduler *io_scheduler_global = NULL;

t_log* logger = NULL;
int    fd_kernel_scheduler = -1;

bool inicializar_globals(const char *initial_process_path)
{
    logger = logger_crear("KERNEL_SCHEDULER", scheduler_config.LOG_LEVEL);
    if (logger == NULL) {
        fprintf(stderr, "Error fatal: no se pudo crear el logger de KERNEL_SCHEDULER\n");
        exit(EXIT_FAILURE);
}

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

    if (io_scheduler_global != NULL)
    {
        io_scheduler_destruir(io_scheduler_global);
        io_scheduler_global = NULL;
    }

    if (mutex_table_global != NULL)
    {
        mutex_table_destruir(mutex_table_global);
        mutex_table_global = NULL;
    }

    if (scheduler_core != NULL)
    {
        scheduler_destruir(scheduler_core);
        scheduler_core = NULL;
    }

    free(ruta_proceso_inicial);
    ruta_proceso_inicial = NULL;

    pthread_mutex_destroy(&mutex_shutdown_scheduler);
    if (fd_kernel_memory != -1) {
    close(fd_kernel_memory);
    fd_kernel_memory = -1;
}

if (logger != NULL) {
    logger_destruir(logger);
    logger = NULL;
}
}
