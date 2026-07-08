#include "configuracion.h"
#include "globals.h"
#include "conexiones.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

int main(int argc, char* argv[]) {
    if (argc < 3) {
        fprintf(stderr, "Uso: %s [Archivo Config] [Tamano]\n", argv[0]);
        return EXIT_FAILURE;
    }

    /* 1. Leer archivo de configuracion. */
    inicializar_configuracion(argv[1]);

    /* 2. Inicializar logger del modulo. Se incluye el puerto de escucha en el
     * nombre para que cada instancia de Memory Stick tenga su propio archivo
     * de log (varios sticks en la misma maquina compartian MEMORY_STICK.log). */
    char nombre_logger[64];
    snprintf(nombre_logger, sizeof(nombre_logger), "MEMORY_STICK_%s",
             memory_stick_config.PUERTO_ESCUCHA != NULL ? memory_stick_config.PUERTO_ESCUCHA : "0");
    if (inicializar_logger_modulo(nombre_logger, memory_stick_config.LOG_LEVEL) == NULL) {
        liberar_configuracion();
        return EXIT_FAILURE;
    }

    /* 3. Inicializar fd a Kernel Memory. */
    inicializar_fd_kernel_memory();

    /* 4. Parsear tamano de memoria desde linea de comandos. */
    uint32_t tamanio = (uint32_t)atoi(argv[2]);
    if (tamanio == 0) {
        fprintf(stderr, "Error: tamano de memoria invalido o cero\n");
        liberar_logger_modulo(logger);
        liberar_configuracion();
        return EXIT_FAILURE;
    }

    /* 5. Inicializar globals especificos (memoria simulada). */
    inicializar_globals(tamanio);

    log_info(logger, "Memory Stick iniciando con tamano de memoria: %u bytes", tamanio);

    /* 6. Conectarse a Kernel Memory. */
    conectar_kernel_memory();

    /* 7. Iniciar servidor para recibir conexiones de CPUs. */
    iniciar_servidor_memory_stick();

    /* Limpieza (no se llega aqui en operacion normal). */
    cerrar_fd_kernel_memory();
    liberar_globals();
    liberar_logger_modulo(logger);
    liberar_configuracion();

    return EXIT_SUCCESS;
}