#include "configuracion.h"
#include "conexiones.h"
#include "globals.h"

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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

    uint32_t pid_inicial = 0;
    uint32_t len_path = strlen(ruta_proceso_inicial);
    t_buffer *buf_pid0 = buffer_crear(sizeof(uint32_t) + sizeof(uint32_t) + len_path);
    buffer_agregar_uint32(buf_pid0, pid_inicial);
    buffer_agregar_string(buf_pid0, len_path, ruta_proceso_inicial);
    t_paquete *paq_pid0 = paquete_crear(OP_CREAR_PROCESO, buf_pid0);
    enviar_paquete(paq_pid0, fd_kernel_memory);
    paquete_destruir(paq_pid0);

    log_info(logger, "## (%u) Se crea el proceso - Estado: NEW", pid_inicial);

    esperar_servidor_scheduler();

    liberar_globals();
    liberar_configuracion();
    return EXIT_SUCCESS;
}
