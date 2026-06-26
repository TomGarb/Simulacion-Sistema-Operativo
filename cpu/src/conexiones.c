#include "conexiones.h"
#include "configuracion.h"
#include "globals.h"
#include <conexion.h>
#include <unistd.h>
#include <stdlib.h>
#include <string.h>

/* DECISIÓN D-10: falla en conexión o handshake con Scheduler/Memory → EXIT_FAILURE. */
/* DECISIÓN D-11: falla en conexión a un stick individual → log_error y continúa.    */

void conectar_scheduler(void){
    log_debug(logger, "Conectando a Kernel Scheduler en %s:%s...", cpu_config.IP_KERNEL_SCHEDULER, cpu_config.PUERTO_KERNEL_SCHEDULER);

    fd_scheduler = conectar_a_servidor(cpu_config.IP_KERNEL_SCHEDULER, cpu_config.PUERTO_KERNEL_SCHEDULER);

    if (fd_scheduler == -1){
        log_error(logger, "No se pudo conectar al Kernel Scheduler en %s:%s", cpu_config.IP_KERNEL_SCHEDULER, cpu_config.PUERTO_KERNEL_SCHEDULER);
        exit(EXIT_FAILURE);
    }

    if (handshake_enviar(fd_scheduler, MODULO_CPU) == -1){
        log_error(logger, "Handshake con Kernel Scheduler fallido");
        close(fd_scheduler);
        fd_scheduler = -1;
        exit(EXIT_FAILURE);
    }

    t_buffer *id_buf = buffer_crear(sizeof(uint32_t) + strlen(cpu_id));
    buffer_agregar_string(id_buf, strlen(cpu_id), cpu_id);
    t_paquete *id_paq = paquete_crear(OP_IDENTIFICACION, id_buf);
    enviar_paquete(id_paq, fd_scheduler);
    paquete_destruir(id_paq);

    log_info(logger, "## Conectado a Kernel Scheduler");
}

void conectar_memory(void){
    log_debug(logger, "Conectando a Kernel Memory en %s:%s...", cpu_config.IP_KERNEL_MEMORY, cpu_config.PUERTO_KERNEL_MEMORY);

    fd_memory = conectar_a_servidor(cpu_config.IP_KERNEL_MEMORY, cpu_config.PUERTO_KERNEL_MEMORY);

    if (fd_memory == -1){
        log_error(logger, "No se pudo conectar al Kernel Memory en %s:%s", cpu_config.IP_KERNEL_MEMORY, cpu_config.PUERTO_KERNEL_MEMORY);
        exit(EXIT_FAILURE);
    }

    if (handshake_enviar(fd_memory, MODULO_CPU) == -1){
        log_error(logger, "Handshake con Kernel Memory fallido");
        close(fd_memory);
        fd_memory = -1;
        exit(EXIT_FAILURE);
    }

    t_buffer *id_buf = buffer_crear(sizeof(uint32_t) + strlen(cpu_id));
    buffer_agregar_string(id_buf, strlen(cpu_id), cpu_id);
    t_paquete *id_paq = paquete_crear(OP_IDENTIFICACION, id_buf);
    enviar_paquete(id_paq, fd_memory);
    paquete_destruir(id_paq);

    log_info(logger, "## Conectado a Kernel Memory");
}

void conectar_sticks(void){
    log_debug(logger, "Solicitando lista de Memory Sticks a Kernel Memory...");

    /* Enviar OP_OBTENER_STICKS con payload vacío. */
    t_buffer  *req_buf = buffer_crear(0);
    t_paquete *req     = paquete_crear(OP_OBTENER_STICKS, req_buf);
    enviar_paquete(req, fd_memory);
    paquete_destruir(req);

    /* Recibir OP_LISTA_STICKS con la lista de sticks conectados. */
    t_paquete *resp = recibir_paquete(fd_memory);
    if (resp == NULL){
        log_error(logger, "Kernel Memory no respondió a OP_OBTENER_STICKS — abortando");
        exit(EXIT_FAILURE);
    }

    if (resp->codigo_operacion != OP_LISTA_STICKS){
        log_error(logger,
                  "Opcode inesperado al obtener lista de sticks: %d (esperado %d)",
                  resp->codigo_operacion, OP_LISTA_STICKS);
        paquete_destruir(resp);
        exit(EXIT_FAILURE);
    }

    segment_max_size = buffer_leer_uint32(resp->buffer);
    if (segment_max_size == 0){
        log_error(logger, "SEGMENT_MAX_SIZE recibido de Kernel Memory es 0 — abortando");
        paquete_destruir(resp);
        exit(EXIT_FAILURE);
    }
    log_debug(logger, "SEGMENT_MAX_SIZE recibido de Kernel Memory: %u (D-20)", segment_max_size);

    uint32_t cantidad = buffer_leer_uint32(resp->buffer);
    log_debug(logger, "Kernel Memory informa %u Memory Stick(s) disponibles", cantidad);

    uint32_t base_global = 0;
    for (uint32_t i = 0; i < cantidad; i++){
        uint32_t stick_id = buffer_leer_uint32(resp->buffer);
        uint32_t tamanio  = buffer_leer_uint32(resp->buffer);
        uint32_t len_ip, len_puerto;
        char    *ip     = buffer_leer_string(resp->buffer, &len_ip);
        char    *puerto = buffer_leer_string(resp->buffer, &len_puerto);

        log_debug(logger,"Conectando a Memory Stick %u en %s:%s (tamaño: %u bytes, base global: %u)", stick_id, ip, puerto, tamanio, base_global);

        int fd_stick = conectar_a_servidor(ip, puerto);
        if (fd_stick == -1){
            log_error(logger, "No se pudo conectar al Memory Stick %u en %s:%s — omitido", stick_id, ip, puerto);
            free(ip);
            free(puerto);
            base_global += tamanio;
            continue;
        }

        if (handshake_enviar(fd_stick, MODULO_CPU) == -1){
            log_error(logger, "Handshake con Memory Stick %u en %s:%s fallido — omitido", stick_id, ip, puerto);
            close(fd_stick);
            free(ip);
            free(puerto);
            base_global += tamanio;
            continue;
        }

        t_buffer *id_buf_stick = buffer_crear(sizeof(uint32_t) + strlen(cpu_id));
        buffer_agregar_string(id_buf_stick, strlen(cpu_id), cpu_id);
        t_paquete *id_paq_stick = paquete_crear(OP_IDENTIFICACION, id_buf_stick);
        enviar_paquete(id_paq_stick, fd_stick);
        paquete_destruir(id_paq_stick);

        t_stick_info *stick = malloc(sizeof(t_stick_info));
        stick->stick_id     = stick_id;
        stick->tamanio      = tamanio;
        stick->base_global  = base_global;
        stick->fd           = fd_stick;
        stick->ip           = ip;
        stick->puerto       = puerto;
        list_add(lista_sticks, stick);

        log_info(logger, "## Conectado a Memory Stick %u (base: %u, tamaño: %u bytes)", stick_id, base_global, tamanio);

        base_global += tamanio;
    }

    paquete_destruir(resp);

    espacio_fisico_total = base_global;

    log_debug(logger, "Memory Sticks conectados al arranque: %d (espacio físico total: %u bytes)",
              list_size(lista_sticks), espacio_fisico_total);
}

/* DECISIÓN D-03: hot-plug de Memory Sticks. */

void procesar_nuevo_stick(t_paquete *paquete){
    uint32_t stick_id = buffer_leer_uint32(paquete->buffer);
    uint32_t tamanio  = buffer_leer_uint32(paquete->buffer);
    uint32_t len_ip, len_puerto;
    char    *ip     = buffer_leer_string(paquete->buffer, &len_ip);
    char    *puerto = buffer_leer_string(paquete->buffer, &len_puerto);

    uint32_t base_global = espacio_fisico_total;

    log_debug(logger,
              "OP_NUEVO_STICK recibido — stick_id=%u, tamaño=%u, ip=%s, puerto=%s, base_global=%u",
              stick_id, tamanio, ip, puerto, base_global);

    int fd_stick = conectar_a_servidor(ip, puerto);
    if (fd_stick == -1){
        log_error(logger,
                  "Hot-plug: no se pudo conectar al Memory Stick %u en %s:%s — omitido",
                  stick_id, ip, puerto);
        free(ip);
        free(puerto);
        espacio_fisico_total += tamanio;
        return;
    }

    if (handshake_enviar(fd_stick, MODULO_CPU) == -1){
        log_error(logger,
                  "Hot-plug: handshake con Memory Stick %u en %s:%s fallido — omitido",
                  stick_id, ip, puerto);
        close(fd_stick);
        free(ip);
        free(puerto);
        espacio_fisico_total += tamanio;
        return;
    }

    t_buffer *id_buf = buffer_crear(sizeof(uint32_t) + strlen(cpu_id));
    buffer_agregar_string(id_buf, strlen(cpu_id), cpu_id);
    t_paquete *id_paq = paquete_crear(OP_IDENTIFICACION, id_buf);
    enviar_paquete(id_paq, fd_stick);
    paquete_destruir(id_paq);

    t_stick_info *stick = malloc(sizeof(t_stick_info));
    stick->stick_id     = stick_id;
    stick->tamanio      = tamanio;
    stick->base_global  = base_global;
    stick->fd           = fd_stick;
    stick->ip           = ip;
    stick->puerto       = puerto;
    list_add(lista_sticks, stick);

    espacio_fisico_total += tamanio;

    log_info(logger,
             "## Conectado a Memory Stick %u (hot-plug, base: %u, tamaño: %u bytes)",
             stick_id, base_global, tamanio);
}

t_paquete *recibir_paquete_memory(void){
    while (1){
        t_paquete *paq = recibir_paquete(fd_memory);
        if (paq == NULL){
            return NULL;
        }

        if (paq->codigo_operacion == OP_NUEVO_STICK){
            procesar_nuevo_stick(paq);
            paquete_destruir(paq);
            continue;
        }

        return paq;
    }
}
