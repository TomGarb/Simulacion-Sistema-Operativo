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
    if (argc < 3)
    {
        fprintf(stderr, "Uso: %s [Archivo Config] [Tamaño]\n", argv[0]);
        return EXIT_FAILURE;
    }

    /* 1. Leer archivo de configuración */
    inicializar_configuracion(argv[1]);

    /* 2. Inicializar logger compartido (desde globals_utils) */
    if (inicializar_logger_modulo("MEMORY_STICK", memory_stick_config.LOG_LEVEL) == NULL)
    {
        liberar_configuracion();
        return EXIT_FAILURE;
    }

    /* 3. Inicializar fd a Kernel Memory */
    inicializar_fd_kernel_memory();

    /* 4. Parsear tamaño de memoria desde línea de comandos */
    uint32_t tamanio = (uint32_t)atoi(argv[2]);
    if (tamanio == 0)
    {
        fprintf(stderr, "Error: tamaño de memoria inválido o cero\n");
        liberar_logger_modulo(logger);
        liberar_configuracion();
        return EXIT_FAILURE;
    }

    /* 5. Inicializar globals específicos (memoria simulada) */
    inicializar_globals(tamanio);

    log_info(logger, "Memory Stick iniciando con tamaño de memoria: %u bytes", tamanio);

    /* 6. Conectarse a Kernel Memory */
    conectar_kernel_memory();

    /* 7. Iniciar servidor para recibir conexiones de CPUs */
    iniciar_servidor_memory_stick();

    /* Limpieza (no se llega aquí en operación normal) */
    cerrar_fd_kernel_memory();
    liberar_globals();
    liberar_logger_modulo(logger);
    liberar_configuracion();

    return EXIT_SUCCESS;
}

