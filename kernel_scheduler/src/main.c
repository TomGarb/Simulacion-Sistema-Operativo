#include "configuracion.h"
#include "conexiones.h"
#include "globals.h"

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>

static bool validar_argumentos(int argc, char *argv[])
{
    if (argc != 3)
    {
        fprintf(stderr, "Uso: %s [config_path] [initial_process_path]\n", argv[0]);
        return false;
    }

    if (argv[1][0] == '\0' || argv[2][0] == '\0')
    {
        fprintf(stderr, "Error: config_path e initial_process_path son obligatorios\n");
        return false;
    }

    return true;
}

int main(int argc, char *argv[])
{
    if (!validar_argumentos(argc, argv))
    {
        return EXIT_FAILURE;
    }

    if (!inicializar_configuracion(argv[1]))
    {
        return EXIT_FAILURE;
    }

    if (!inicializar_globals(argv[2]))
    {
        liberar_configuracion();
        return EXIT_FAILURE;
    }

    log_info(logger, "Kernel Scheduler CP1 inicializando...");

    if (!conectar_kernel_memory())
    {
        liberar_globals();
        liberar_configuracion();
        return EXIT_FAILURE;
    }

    if (!iniciar_servidor_scheduler())
    {
        liberar_globals();
        liberar_configuracion();
        return EXIT_FAILURE;
    }

    /* Checkpoint 1 boundary: PID 0 queda diferido hasta confirmar si puede
     * reutilizarse OP_CREAR_PROCESO sin ampliar el alcance del bootstrap. */
    esperar_servidor_scheduler();

    liberar_globals();
    liberar_configuracion();
    return EXIT_SUCCESS;
}
