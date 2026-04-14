#include "configuracion.h"
#include "globals.h"
#include "conexiones.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <globals_utils.h>

int
main(int argc, char* argv[])
{
    if (argc < 2)
    {
        fprintf(stderr, "Uso: %s [Archivo Config]\n", argv[0]);
        return EXIT_FAILURE;
    }

    /* 1. Leer archivo de configuración */
    inicializar_configuracion(argv[1]);

    /* 2. Inicializar logger compartido (desde globals_utils) */
    if (inicializar_logger_modulo("SWAP", swap_config.LOG_LEVEL) == NULL)
    {
        liberar_configuracion();
        return EXIT_FAILURE;
    }

    /* 3. Inicializar fd a Kernel Memory */
    inicializar_fd_kernel_memory();

    /* 4. Inicializar globals específicos (archivo de swap) */
    inicializar_globals();

    log_info(logger, "SWAP iniciando (tamaño: %u bytes, bloque: %u bytes)",
             swap_config.SWAP_FILE_SIZE, swap_config.BLOCK_SIZE);

    /* 5. Conectarse a Kernel Memory */
    conectar_kernel_memory();

    /*
     * TODO (Checkpoint 2+): Bucle principal que atienda peticiones de
     * lectura/escritura de bloques desde Kernel Memory.
     * Por ahora solo hacemos handshake y nos mantenemos conectado.
     */
    log_info(logger, "SWAP esperando peticiones de Kernel Memory...");
    
    /* Mantener la conexión activa */
    pause();

    /* Limpieza (no se llega aquí normalmente) */
    cerrar_fd_kernel_memory();
    liberar_globals();
    liberar_logger_modulo(logger);
    liberar_configuracion();

    return EXIT_SUCCESS;
}
