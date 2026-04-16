#include "globals.h"
#include "configuracion.h"
#include <config_utils.h>
#include <globals_utils.h>
#include <stdlib.h>
#include <stdio.h>
#include <fcntl.h>
#include <unistd.h>

/* Variables específicas de SWAP */
int swap_file_fd = -1;
uint32_t block_size = 0;
uint32_t swap_file_size = 0;

void
inicializar_globals(void)
{
    block_size = swap_config.BLOCK_SIZE;
    swap_file_size = swap_config.SWAP_FILE_SIZE;

    /* Abrir o crear archivo de swap */
    swap_file_fd = open(swap_config.SWAP_FILE_PATH, 
                        O_CREAT | O_RDWR, 
                        0644);
    
    if (swap_file_fd == -1)
    {
        log_error(logger, "No se pudo abrir/crear archivo de swap: %s", 
                  swap_config.SWAP_FILE_PATH);
        exit(EXIT_FAILURE);
    }

    if (ftruncate(swap_file_fd, swap_file_size) == -1)
    {
        log_error(logger, "No se pudo dimensionar archivo de swap a %u bytes", swap_file_size);
        close(swap_file_fd);
        exit(EXIT_FAILURE);
    }

    log_info(logger, "Archivo de SWAP inicializado: %s (tamaño: %u bytes, bloque: %u bytes)", 
             swap_config.SWAP_FILE_PATH, swap_file_size, block_size);
}

void
liberar_globals(void)
{
    if (swap_file_fd != -1)
    {
        close(swap_file_fd);
        swap_file_fd = -1;
    }
}
