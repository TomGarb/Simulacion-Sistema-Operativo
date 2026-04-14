#ifndef CONFIGURACION_H_
#define CONFIGURACION_H_

#include <stdint.h>

typedef struct {
    char* LOG_LEVEL;
    char* SWAP_FILE_PATH;
    uint32_t SWAP_FILE_SIZE;
    uint32_t BLOCK_SIZE;
    char* IP_KERNEL_MEMORY;
    char* PUERTO_KERNEL_MEMORY;
} t_swap_config;

extern t_swap_config swap_config;

void inicializar_configuracion(const char* config_path);
void liberar_configuracion(void);

#endif /* CONFIGURACION_H_ */
