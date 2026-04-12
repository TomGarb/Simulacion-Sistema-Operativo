#include "servidor_memoria.h"
#include "configuracion.h"
#include "globals.h"
#include "conexion.h"
#include "handler_cpu.h"
#include "handler_scheduler.h"
#include <pthread.h>
#include <unistd.h>
#include <stdio.h>
#include <stdlib.h>

static void* atender_cliente_nuevo(void* arg) {
    int socket_cliente = *(int*)arg;
    free(arg);

    int id_modulo = handshake_recibir(socket_cliente);
    if (id_modulo == -1) {
        log_warning(logger, "Handshake fallido, cerrando conexion");
        close(socket_cliente);
        return NULL;
    }

    t_modulo modulo = (t_modulo)id_modulo;

    switch (modulo) {
        case MODULO_KERNEL_SCHEDULER:
            log_info(logger, "Conexion de Kernel Scheduler aceptada");
            handler_scheduler(socket_cliente);
            break;
        case MODULO_CPU:
            log_info(logger, "Conexion de CPU aceptada");
            handler_cpu(socket_cliente);
            break;
        case MODULO_MEMORY_STICK:
            log_info(logger, "Conexion de Memory Stick aceptada");
            // handler_stick(socket_cliente); // Para futuros checkpoints
            break;
        case MODULO_SWAP:
            log_info(logger, "Conexion de SWAP aceptada");
            // handler_swap(socket_cliente); // Para futuros checkpoints
            break;
        default:
            log_warning(logger, "Modulo desconocido conectado: %d", id_modulo);
            close(socket_cliente);
            break;
    }

    return NULL;
}

void iniciar_servidor_memoria(void) {
    int fd_escucha = crear_servidor(memoria_config.PUERTO_ESCUCHA);
    if (fd_escucha == -1) {
        log_error(logger, "No se pudo iniciar el servidor en el puerto %s", memoria_config.PUERTO_ESCUCHA);
        exit(EXIT_FAILURE);
    }

    log_info(logger, "Servidor Kernel Memory escuchando en puerto %s", memoria_config.PUERTO_ESCUCHA);

    while (1) {
        int fd_cliente = aceptar_cliente(fd_escucha);
        if (fd_cliente == -1) continue;

        pthread_t thread_cliente;
        int* arg_fd = malloc(sizeof(int));
        *arg_fd = fd_cliente;
        pthread_create(&thread_cliente, NULL, atender_cliente_nuevo, arg_fd);
        pthread_detach(thread_cliente);
    }
}
