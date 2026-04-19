#include "configuracion.h"
#include "globals.h"
#include "conexion_scheduler.h"
#include <stdio.h>
#include <stdlib.h>
 
int main(int argc, char** argv) {
    if (argc < 3) {
        fprintf(stderr, "Uso: %s [Archivo Config] [Tipo]\n", argv[0]);
        fprintf(stderr, "Tipos validos: STDIN | STDOUT | SLEEP\n");
        return EXIT_FAILURE;
    }
 
    inicializar_configuracion(argv[1]);
    inicializar_globals(argv[2]);
 
    log_info(logger, "IO [%s] Inicializando...", tipo_io);
 
    conectar_y_atender_scheduler();
 
    liberar_globals();
    liberar_configuracion();
 
    return EXIT_SUCCESS;
}