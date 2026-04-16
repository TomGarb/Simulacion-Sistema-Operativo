#include "conexion_scheduler.h"
#include "configuracion.h"
#include "globals.h"
#include "operaciones_io.h"
#include "conexion.h"
#include <string.h>
#include <unistd.h>
#include <stdlib.h>

void conectar_y_atender_scheduler(void)
{
    int fd_scheduler = conectar_a_servidor(
        io_config.IP_KERNEL_SCHEDULER,
        io_config.PUERTO_KERNEL_SCHEDULER
    );

    if (fd_scheduler == -1) {
        log_error(logger, "No se pudo conectar al Kernel Scheduler");
        exit(EXIT_FAILURE);
    }

    /* Identificarse como módulo IO durante el handshake */
    if (handshake_enviar(fd_scheduler, MODULO_IO) == -1) {
        log_error(logger, "Handshake con Kernel Scheduler fallido");
        close(fd_scheduler);
        exit(EXIT_FAILURE);
    }

    t_buffer *id_buf = buffer_crear(sizeof(uint32_t) + strlen(tipo_io));
    buffer_agregar_string(id_buf, strlen(tipo_io), tipo_io);
    t_paquete *id_paq = paquete_crear(OP_IDENTIFICACION, id_buf);
    enviar_paquete(id_paq, fd_scheduler);
    paquete_destruir(id_paq);

    log_info(logger, "## Conectado a Kernel Scheduler");

    /* Loop principal: esperar peticiones del Scheduler */
    while (1) {
        t_paquete* paquete = recibir_paquete(fd_scheduler);
        if (paquete == NULL) {
            log_warning(logger, "Kernel Scheduler desconectado");
            close(fd_scheduler);
            break;
        }

        switch (paquete->codigo_operacion) {
            case OP_EJECUTAR_IO:
                ejecutar_operacion_io(fd_scheduler, paquete);
                break;
            default:
                log_warning(logger, "Operacion desconocida recibida del Scheduler: %d",
                            paquete->codigo_operacion);
                break;
        }

        paquete_destruir(paquete);
    }
}