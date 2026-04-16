#include "conexiones.h"
#include "configuracion.h"
#include "globals.h"
#include <conexion.h>
#include <unistd.h>
#include <stdlib.h>

/* DECISIÓN: falla en conexión o handshake → EXIT_FAILURE sin reintentos. */

void
conectar_kernel_memory(void)
{
    log_debug(logger, "Conectando a Kernel Memory en %s:%s...",
              swap_config.IP_KERNEL_MEMORY,
              swap_config.PUERTO_KERNEL_MEMORY);

    fd_kernel_memory = conectar_a_servidor(
        swap_config.IP_KERNEL_MEMORY,
        swap_config.PUERTO_KERNEL_MEMORY
    );

    if (fd_kernel_memory == -1)
    {
        log_error(logger, "No se pudo conectar a Kernel Memory en %s:%s",
                  swap_config.IP_KERNEL_MEMORY,
                  swap_config.PUERTO_KERNEL_MEMORY);
        exit(EXIT_FAILURE);
    }

    if (handshake_enviar(fd_kernel_memory, MODULO_SWAP) == -1)
    {
        log_error(logger, "Handshake con Kernel Memory fallido");
        close(fd_kernel_memory);
        fd_kernel_memory = -1;
        exit(EXIT_FAILURE);
    }

    t_buffer *id_buf = buffer_crear(sizeof(uint32_t) * 2);
    buffer_agregar_uint32(id_buf, block_size);
    buffer_agregar_uint32(id_buf, swap_file_size);
    t_paquete *id_paq = paquete_crear(OP_IDENTIFICACION, id_buf);
    enviar_paquete(id_paq, fd_kernel_memory);
    paquete_destruir(id_paq);

    log_info(logger, "## Conectado a Kernel Memory");
}
