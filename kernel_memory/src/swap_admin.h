#ifndef SWAP_ADMIN_H_
#define SWAP_ADMIN_H_

#include "estructuras.h"
#include <stdbool.h>
#include <stdint.h>

void swap_admin_configurar(uint32_t block_size, uint32_t total_size);
t_resultado_memoria swap_admin_suspender_proceso(uint32_t pid);
t_resultado_memoria swap_admin_desuspender_proceso(uint32_t pid);
void swap_admin_liberar_proceso(uint32_t pid);

bool swap_admin_proceso_suspendido(uint32_t pid);
t_resultado_memoria swap_admin_escribir_memoria_suspendida(uint32_t pid, uint32_t dir_logica, uint32_t tamanio, void* datos);
t_resultado_memoria swap_admin_leer_memoria_suspendida(uint32_t pid, uint32_t dir_logica, uint32_t tamanio, void* destino);

#endif
