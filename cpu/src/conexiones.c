#include "conexiones.h"
#include "configuracion.h"
#include "globals.h"
#include <conexion.h>
#include <unistd.h>
#include <stdlib.h>

/* DECISIÓN D-10: falla en conexión o handshake → EXIT_FAILURE sin reintentos. */

void
conectar_scheduler(void)
{
    log_debug(logger, "Conectando a Kernel Scheduler en %s:%s...",
              cpu_config.IP_KERNEL_SCHEDULER,
              cpu_config.PUERTO_KERNEL_SCHEDULER);

    fd_scheduler = conectar_a_servidor(
        cpu_config.IP_KERNEL_SCHEDULER,
        cpu_config.PUERTO_KERNEL_SCHEDULER
    );

    if (fd_scheduler == -1)
    {
        log_error(logger, "No se pudo conectar al Kernel Scheduler en %s:%s",
                  cpu_config.IP_KERNEL_SCHEDULER,
                  cpu_config.PUERTO_KERNEL_SCHEDULER);
        exit(EXIT_FAILURE);
    }

    if (handshake_enviar(fd_scheduler, MODULO_CPU) == -1)
    {
        log_error(logger, "Handshake con Kernel Scheduler fallido");
        close(fd_scheduler);
        fd_scheduler = -1;
        exit(EXIT_FAILURE);
    }

    log_info(logger, "## Conectado a Kernel Scheduler");
}

void
conectar_memory(void)
{
    log_debug(logger, "Conectando a Kernel Memory en %s:%s...",
              cpu_config.IP_KERNEL_MEMORY,
              cpu_config.PUERTO_KERNEL_MEMORY);

    fd_memory = conectar_a_servidor(
        cpu_config.IP_KERNEL_MEMORY,
        cpu_config.PUERTO_KERNEL_MEMORY
    );

    if (fd_memory == -1)
    {
        log_error(logger, "No se pudo conectar al Kernel Memory en %s:%s",
                  cpu_config.IP_KERNEL_MEMORY,
                  cpu_config.PUERTO_KERNEL_MEMORY);
        exit(EXIT_FAILURE);
    }

    if (handshake_enviar(fd_memory, MODULO_CPU) == -1)
    {
        log_error(logger, "Handshake con Kernel Memory fallido");
        close(fd_memory);
        fd_memory = -1;
        exit(EXIT_FAILURE);
    }

    log_info(logger, "## Conectado a Kernel Memory");
}
