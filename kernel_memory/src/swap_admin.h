#ifndef SWAP_ADMIN_H_
#define SWAP_ADMIN_H_

#include "estructuras.h"
#include <stdint.h>

void swap_admin_configurar(uint32_t block_size, uint32_t total_size);
t_resultado_memoria swap_admin_suspender_proceso(uint32_t pid);
t_resultado_memoria swap_admin_desuspender_proceso(uint32_t pid);
void swap_admin_liberar_proceso(uint32_t pid);

#endif
