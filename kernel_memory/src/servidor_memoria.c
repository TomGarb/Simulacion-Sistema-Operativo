#include "servidor_memoria.h"
#include "configuracion.h"
#include "globals.h"
#include "conexion.h"
#include "handler_cpu.h"
#include "handler_scheduler.h"
#include "adm_memoria.h"
#include "notificaciones_scheduler.h"
#include "swap_admin.h"
#include <pthread.h>
#include <unistd.h>
#include <stdio.h>
#include <stdlib.h>

static void marcar_stick_control_desconectado(uint32_t stick_id, int socket_control) {
    pthread_mutex_lock(&mutex_list_sticks);
    for (int i = 0; i < list_size(list_sticks_conectados); i++) {
        t_stick_km_info* stick = list_get(list_sticks_conectados, i);
        if (stick->stick_id == stick_id && stick->fd_control == socket_control) {
            stick->fd_control = -1;
            break;
        }
    }
    pthread_mutex_unlock(&mutex_list_sticks);
}

static void monitorear_memory_stick(uint32_t stick_id, int socket_control) {
    t_paquete* paquete = NULL;
    while ((paquete = recibir_paquete(socket_control)) != NULL) {
        paquete_destruir(paquete);
    }

    marcar_stick_control_desconectado(stick_id, socket_control);
    close(socket_control);
    log_error(logger, "Memory Stick %u desconectado. Memoria corrupta", stick_id);
    scheduler_notificar_corrupcion_memoria();
}

/* Identifica el modulo conectado y deriva su atencion. */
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
            log_info(logger, "## Kernel Scheduler Conectado - FD del socket: %d", socket_cliente);
            pthread_mutex_lock(&mutex_envio_scheduler);
            fd_kernel_scheduler = socket_cliente;
            pthread_mutex_unlock(&mutex_envio_scheduler);
            handler_scheduler(socket_cliente);
            pthread_mutex_lock(&mutex_envio_scheduler);
            if (fd_kernel_scheduler == socket_cliente) {
                fd_kernel_scheduler = -1;
            }
            pthread_mutex_unlock(&mutex_envio_scheduler);
            break;
        case MODULO_CPU: {
            t_paquete *id_paq = recibir_paquete(socket_cliente);
            char *cpu_id_str = NULL;
            if (id_paq && id_paq->codigo_operacion == OP_IDENTIFICACION) {
                uint32_t len;
                cpu_id_str = buffer_leer_string(id_paq->buffer, &len);
            }
            log_info(logger, "## CPU %s Conectada", cpu_id_str ? cpu_id_str : "??");
            free(cpu_id_str);
            if (id_paq) paquete_destruir(id_paq);
            handler_cpu(socket_cliente);
            break;
        }
        case MODULO_MEMORY_STICK: {
            t_paquete *id_paq = recibir_paquete(socket_cliente);
            if (id_paq && id_paq->codigo_operacion == OP_IDENTIFICACION) {
                uint32_t tamanio = buffer_leer_uint32(id_paq->buffer);
                uint32_t len_ip, len_puerto;
                char *ip     = buffer_leer_string(id_paq->buffer, &len_ip);
                char *puerto = buffer_leer_string(id_paq->buffer, &len_puerto);

                t_stick_km_info *info = malloc(sizeof(t_stick_km_info));
                pthread_mutex_lock(&mutex_list_sticks);
                info->stick_id = next_stick_id++;
                info->tamanio  = tamanio;
                info->ip       = ip;
                info->puerto   = puerto;
                info->fd_control = socket_cliente;
                info->fd_operaciones = -1;
                list_add(list_sticks_conectados, info);
                pthread_mutex_unlock(&mutex_list_sticks);

                /* El nuevo stick amplia la memoria fisica total: lo reflejamos
                 * en la administracion de huecos para poder asignar su espacio. */
                administracion_memoria_ampliar(tamanio);

                log_info(logger, "## Memory Stick de %u bytes Conectada", tamanio);
                scheduler_notificar_memoria_disponible();
                if (id_paq) paquete_destruir(id_paq);
                monitorear_memory_stick(info->stick_id, socket_cliente);
                return NULL;
            } else {
                log_warning(logger, "Memory Stick no envio identificacion");
            }
            if (id_paq) paquete_destruir(id_paq);
            close(socket_cliente);
            break;
        }
        case MODULO_SWAP: {
            t_paquete *id_paq = recibir_paquete(socket_cliente);
            if (id_paq && id_paq->codigo_operacion == OP_IDENTIFICACION) {
                pthread_mutex_lock(&mutex_swap);
                swap_block_size = buffer_leer_uint32(id_paq->buffer);
                swap_total_size = buffer_leer_uint32(id_paq->buffer);
                fd_swap = socket_cliente;
                pthread_mutex_unlock(&mutex_swap);
                swap_admin_configurar(swap_block_size, swap_total_size);
                log_info(logger, "## SWAP Conectado (bloques: %u bytes, total: %u bytes)",
                         swap_block_size, swap_total_size);
            } else {
                log_warning(logger, "SWAP no envio identificacion");
                pthread_mutex_lock(&mutex_swap);
                fd_swap = socket_cliente;
                pthread_mutex_unlock(&mutex_swap);
            }
            if (id_paq) paquete_destruir(id_paq);
            break;
        }
        default:
            log_warning(logger, "Modulo desconocido conectado: %d", id_modulo);
            close(socket_cliente);
            break;
    }

    return NULL;
}

/* Levanta el servidor y acepta conexiones entrantes. */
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
