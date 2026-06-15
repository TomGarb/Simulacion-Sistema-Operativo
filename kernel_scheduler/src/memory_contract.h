#ifndef KERNEL_SCHEDULER_MEMORY_CONTRACT_H_
#define KERNEL_SCHEDULER_MEMORY_CONTRACT_H_

#include "scheduler.h"

#include <stdbool.h>
#include <stdint.h>

bool memory_contract_enviar_operacion(int fd_memoria,
                                      t_scheduler_mem_op op,
                                      uint32_t pid,
                                      uint32_t direccion_o_segmento,
                                      uint32_t cantidad,
                                      const void *datos,
                                      uint32_t datos_size);
bool memory_contract_ejecutar_operacion(int fd_memoria,
                                        t_scheduler_mem_op op,
                                        uint32_t pid,
                                        uint32_t direccion_o_segmento,
                                        uint32_t cantidad,
                                        const void *datos,
                                        uint32_t datos_size);
t_scheduler_mem_result memory_contract_esperar_resultado(int fd_memoria);
t_scheduler_mem_result memory_contract_ejecutar_operacion_resultado(int fd_memoria,
                                                                    t_scheduler_mem_op op,
                                                                    uint32_t pid,
                                                                    uint32_t direccion_o_segmento,
                                                                    uint32_t cantidad,
                                                                    const void *datos,
                                                                    uint32_t datos_size);
bool memory_contract_esperar_ok(int fd_memoria);
bool memory_contract_leer(int fd_memoria, uint32_t pid, uint32_t direccion, uint32_t cantidad, char **contenido_out);
bool memory_contract_escribir(int fd_memoria, uint32_t pid, uint32_t direccion, const void *datos, uint32_t cantidad);

#endif
