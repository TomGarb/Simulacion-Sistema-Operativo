#include "conexiones.h"
#include "configuracion.h"
#include "globals.h"
#include <conexion.h>
#include <estructuras.h>
#include <pthread.h>
#include <unistd.h>
#include <stdlib.h>
#include <string.h>

void conectar_kernel_memory(void) {
    log_debug(logger, "Conectando a Kernel Memory en %s:%s...",
              memory_stick_config.IP_KERNEL_MEMORY,
              memory_stick_config.PUERTO_KERNEL_MEMORY);

    fd_kernel_memory = conectar_a_servidor(
        memory_stick_config.IP_KERNEL_MEMORY,
        memory_stick_config.PUERTO_KERNEL_MEMORY
    );

    if (fd_kernel_memory == -1) {
        log_error(logger, "No se pudo conectar a Kernel Memory en %s:%s",
                  memory_stick_config.IP_KERNEL_MEMORY,
                  memory_stick_config.PUERTO_KERNEL_MEMORY);
        exit(EXIT_FAILURE);
    }

    if (handshake_enviar(fd_kernel_memory, MODULO_MEMORY_STICK) == -1) {
        log_error(logger, "Handshake con Kernel Memory fallido");
        close(fd_kernel_memory);
        fd_kernel_memory = -1;
        exit(EXIT_FAILURE);
    }

    t_buffer *id_buf = buffer_crear(
        sizeof(uint32_t)
        + sizeof(uint32_t) + strlen(memory_stick_config.IP_ESCUCHA)
        + sizeof(uint32_t) + strlen(memory_stick_config.PUERTO_ESCUCHA)
    );
    buffer_agregar_uint32(id_buf, tamanio_memoria);
    buffer_agregar_string(id_buf, strlen(memory_stick_config.IP_ESCUCHA),
                          memory_stick_config.IP_ESCUCHA);
    buffer_agregar_string(id_buf, strlen(memory_stick_config.PUERTO_ESCUCHA),
                          memory_stick_config.PUERTO_ESCUCHA);
    t_paquete *id_paq = paquete_crear(OP_IDENTIFICACION, id_buf);
    enviar_paquete(id_paq, fd_kernel_memory);
    paquete_destruir(id_paq);

    log_info(logger, "## Conectado a Kernel Memory");
}

static void* atender_cpu(void* arg) {
    int socket_cliente = *(int*)arg;
    free(arg);

    int id_modulo = handshake_recibir(socket_cliente);
    if (id_modulo == -1) {
        log_warning(logger, "Handshake fallido, cerrando conexion");
        close(socket_cliente);
        return NULL;
    }

    t_modulo modulo = (t_modulo)id_modulo;

    if (modulo == MODULO_CPU || modulo == MODULO_KERNEL_MEMORY) {
        char *cpu_id_str = NULL;
        t_paquete *id_paq = NULL;
        if (modulo == MODULO_CPU) {
            id_paq = recibir_paquete(socket_cliente);
            if (id_paq && id_paq->codigo_operacion == OP_IDENTIFICACION) {
                uint32_t len;
                cpu_id_str = buffer_leer_string(id_paq->buffer, &len);
            }
            log_info(logger, "## CPU %s Conectada",
                     cpu_id_str ? cpu_id_str : "??");
            log_debug(logger, "Inicializando handler para CPU %s (socket_fd=%d)",
                     cpu_id_str ? cpu_id_str : "??", socket_cliente);
        } else {
            log_info(logger, "## Kernel Memory Conectada");
            log_debug(logger, "Inicializando handler para Kernel Memory (socket_fd=%d)",
                     socket_cliente);
        }
        free(cpu_id_str);
        if (id_paq) paquete_destruir(id_paq);

        t_paquete *paquete;
        while ((paquete = recibir_paquete(socket_cliente)) != NULL) {
            switch (paquete->codigo_operacion) {
                case OP_LEER_FISICO: {
                    uint32_t direccion = buffer_leer_uint32(paquete->buffer);
                    uint32_t tamanio = buffer_leer_uint32(paquete->buffer);

                    log_debug(logger, "OP_LEER_FISICO - Dirección: %u, Tamaño: %u", 
                              direccion, tamanio);

                    /* Validar parámetros básicos */
                    if (tamanio == 0) {
                        log_warning(logger, "OP_LEER_FISICO solicitado con tamaño 0");
                        t_buffer *buffer_respuesta = buffer_crear(0);
                        // <-- CAMBIADO ACA: OP_LEER_FISICO_OK
                        t_paquete *respuesta = paquete_crear(OP_LEER_FISICO_OK, buffer_respuesta);
                        enviar_paquete(respuesta, socket_cliente);
                        paquete_destruir(respuesta);
                        paquete_destruir(paquete);
                        break;
                    }

                    /* Validar que la dirección + tamaño no supere los límites del stick */
                    if (direccion + tamanio > tamanio_memoria) {
                        log_error(logger, "Lectura fuera de rango: dirección %u + tamaño %u > "
                                  "tamaño total %u", direccion, tamanio, tamanio_memoria);
                        /* Enviar buffer vacío para indicar error */
                        t_buffer *buffer_respuesta = buffer_crear(0);
                        // <-- CAMBIADO ACA: OP_LEER_FISICO_OK
                        t_paquete *respuesta = paquete_crear(OP_LEER_FISICO_OK, buffer_respuesta);
                        enviar_paquete(respuesta, socket_cliente);
                        paquete_destruir(respuesta);
                        paquete_destruir(paquete);
                        break;
                    }

                    /* Simular delay de memoria según configuración */
                    usleep(memory_stick_config.MEMORY_DELAY * 1000);

                    /* Crear respuesta con los datos leídos desde memoria simulada */
                    t_buffer *buffer_respuesta = buffer_crear(tamanio);
                    buffer_agregar(buffer_respuesta, 
                                   (char*)memoria_simulada + direccion, 
                                   tamanio);

                    // <-- CAMBIADO ACA: OP_LEER_FISICO_OK
                    t_paquete *respuesta = paquete_crear(OP_LEER_FISICO_OK, buffer_respuesta);
                    enviar_paquete(respuesta, socket_cliente);
                    paquete_destruir(respuesta);

                    log_info(logger, "## Lectura de %u bytes", tamanio);
                    break;
                }

                case OP_ESCRIBIR_FISICO: {
                    uint32_t direccion = buffer_leer_uint32(paquete->buffer);
                    uint32_t tamanio = buffer_leer_uint32(paquete->buffer);

                    log_debug(logger, "OP_ESCRIBIR_FISICO - Dirección: %u, Tamaño: %u", 
                              direccion, tamanio);

                    /* Validar parámetros básicos */
                    if (tamanio == 0) {
                        log_warning(logger, "OP_ESCRIBIR_FISICO solicitado con tamaño 0");
                        t_buffer *buffer_respuesta = buffer_crear(sizeof(uint32_t));
                        buffer_agregar_uint32(buffer_respuesta, MEM_ERROR);
                        // <-- CAMBIADO ACA: OP_ESCRIBIR_FISICO_OK
                        t_paquete *respuesta = paquete_crear(OP_ESCRIBIR_FISICO_OK, buffer_respuesta);
                        enviar_paquete(respuesta, socket_cliente);
                        paquete_destruir(respuesta);
                        paquete_destruir(paquete);
                        break;
                    }

                    /* Reservar espacio para los datos a escribir */
                    void *datos = malloc(tamanio);
                    if (datos == NULL) {
                        log_error(logger, "No se pudo asignar memoria para %u bytes", tamanio);
                        t_buffer *buffer_respuesta = buffer_crear(sizeof(uint32_t));
                        buffer_agregar_uint32(buffer_respuesta, MEM_ERROR);
                        // <-- CAMBIADO ACA: OP_ESCRIBIR_FISICO_OK
                        t_paquete *respuesta = paquete_crear(OP_ESCRIBIR_FISICO_OK, buffer_respuesta);
                        enviar_paquete(respuesta, socket_cliente);
                        paquete_destruir(respuesta);
                        paquete_destruir(paquete);
                        break;
                    }

                    /* Leer los datos del buffer */
                    buffer_leer(paquete->buffer, datos, tamanio);

                    /* Validar que la dirección + tamaño no supere los límites del stick */
                    if (direccion + tamanio > tamanio_memoria) {
                        log_error(logger, "Escritura fuera de rango: dirección %u + tamaño %u > "
                                  "tamaño total %u", direccion, tamanio, tamanio_memoria);
                        t_buffer *buffer_respuesta = buffer_crear(sizeof(uint32_t));
                        buffer_agregar_uint32(buffer_respuesta, MEM_ERROR);
                        // <-- CAMBIADO ACA: OP_ESCRIBIR_FISICO_OK
                        t_paquete *respuesta = paquete_crear(OP_ESCRIBIR_FISICO_OK, buffer_respuesta);
                        enviar_paquete(respuesta, socket_cliente);
                        paquete_destruir(respuesta);
                        free(datos);
                        paquete_destruir(paquete);
                        break;
                    }

                    /* Simular delay de memoria según configuración */
                    usleep(memory_stick_config.MEMORY_DELAY * 1000);

                    /* Escribir datos en memoria simulada */
                    memcpy((char*)memoria_simulada + direccion, datos, tamanio);
                    free(datos);

                    /* Enviar confirmación de escritura exitosa */
                    t_buffer *buffer_respuesta = buffer_crear(sizeof(uint32_t));
                    buffer_agregar_uint32(buffer_respuesta, MEM_OK);
                    // <-- CAMBIADO ACA: OP_ESCRIBIR_FISICO_OK
                    t_paquete *respuesta = paquete_crear(OP_ESCRIBIR_FISICO_OK, buffer_respuesta);
                    enviar_paquete(respuesta, socket_cliente);
                    paquete_destruir(respuesta);

                    log_info(logger, "## Escritura de %u bytes", tamanio);
                    break;
                }

                default:
                    log_debug(logger, "Opcode inesperado: %d — ignorado",
                              paquete->codigo_operacion);
                    break;
            }
            paquete_destruir(paquete);
        }

        /* Conexión cerrada (recibir_paquete retornó NULL) */
        log_info(logger, "Conexión con CPU cerrada (socket_fd=%d)", socket_cliente);
        log_debug(logger, "Cerrando socket y terminando handler (fd=%d)", socket_cliente);
        
        if (socket_cliente >= 0) {
            close(socket_cliente);
        }
    } else {
        log_warning(logger, "Módulo desconocido conectado: %d (socket_fd=%d)", id_modulo, socket_cliente);
        close(socket_cliente);
    }

    return NULL;
}

void iniciar_servidor_memory_stick(void) {
    int fd_escucha = crear_servidor(memory_stick_config.PUERTO_ESCUCHA);
    if (fd_escucha == -1) {
        log_error(logger, "No se pudo iniciar el servidor en el puerto %s", 
                  memory_stick_config.PUERTO_ESCUCHA);
        exit(EXIT_FAILURE);
    }

    log_info(logger, "Servidor Memory Stick escuchando en puerto %s", 
             memory_stick_config.PUERTO_ESCUCHA);

    while (1) {
        int fd_cliente = aceptar_cliente(fd_escucha);
        if (fd_cliente == -1) {
            log_warning(logger, "Error al aceptar cliente, reintentando...");
            continue;
        }

        log_debug(logger, "Nueva conexión aceptada (fd=%d), creando thread...", fd_cliente);

        pthread_t thread_cliente;
        int* arg_fd = malloc(sizeof(int));
        if (arg_fd == NULL) {
            log_error(logger, "No se pudo asignar memoria para socket descriptor");
            close(fd_cliente);
            continue;
        }
        *arg_fd = fd_cliente;

        int ret_pthread = pthread_create(&thread_cliente, NULL, atender_cpu, arg_fd);
        if (ret_pthread != 0) {
            log_error(logger, "Error al crear thread para cliente (errno=%d)", ret_pthread);
            free(arg_fd);
            close(fd_cliente);
            continue;
        }

        if (pthread_detach(thread_cliente) != 0) {
            log_warning(logger, "Error al detach thread (errno=%d), continuando...", ret_pthread);
        }

        log_debug(logger, "Thread creado y detached exitosamente (fd=%d)", fd_cliente);
    }
}
