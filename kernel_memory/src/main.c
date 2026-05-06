#include "configuracion.h"
#include "globals.h"
#include "servidor_memoria.h"
#include <stdio.h>
#include <stdlib.h>

/* Punto de entrada del modulo Kernel Memory. */
int main(int argc, char** argv) {
    if (argc < 2) {
        printf("Falta el parametro del archivo de configuracion\n");
        return EXIT_FAILURE;
    }

    inicializar_configuracion(argv[1]);
    inicializar_globals();

    log_info(logger, "Kernel Memory Inicializando...");
    
    iniciar_servidor_memoria();

    liberar_globals();
    liberar_configuracion();

    return EXIT_SUCCESS;
}
