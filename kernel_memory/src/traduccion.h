#ifndef TRADUCCION_MEMORIA_H_
#define TRADUCCION_MEMORIA_H_

#include <stdint.h>
#include "estructuras.h"

/* Resultado de una operacion de lectura sobre memoria de usuario.
 * 'datos' apunta a un buffer de 'tamanio' bytes reservado en heap que el
 * caller debe liberar con free(). Es NULL si la operacion fallo. */
typedef struct {
    t_resultado_memoria resultado;
    void*               datos;
    uint32_t            tamanio;
} t_lectura_usuario;

/* Lee 'tamanio' bytes a partir de la direccion logica del Proceso 'pid'.
 *
 * Realiza la traduccion logica -> fisica usando la tabla de segmentos del
 * Proceso y el esquema de segmentacion del enunciado:
 *   num_segmento = dir_logica / SEGMENT_MAX_SIZE
 *   desplazamiento = dir_logica % SEGMENT_MAX_SIZE
 *
 * Si el desplazamiento + tamanio supera el limite del segmento, retorna
 * MEM_ERROR (la traduccion corresponderia a un Segmentation Fault, que el
 * Kernel Scheduler resolvera finalizando el Proceso).
 *
 * Si la direccion fisica abarca mas de un Memory Stick, divide el pedido y
 * consolida el resultado en un unico buffer. */
t_lectura_usuario traduccion_leer(uint32_t pid, uint32_t dir_logica, uint32_t tamanio);

/* Escribe 'tamanio' bytes de 'datos' a partir de la direccion logica del
 * Proceso 'pid'. Misma traduccion y validaciones que traduccion_leer().
 * Retorna MEM_OK, MEM_ERROR o MEM_OUT_OF_MEMORY. */
t_resultado_memoria traduccion_escribir(uint32_t pid, uint32_t dir_logica,
                                        uint32_t tamanio, void* datos);

/* Accesos por direccion fisica global, usados internamente para operar contra
 * Memory Sticks una vez validado el segmento. */
t_resultado_memoria traduccion_leer_fisico(uint32_t dir_fisica,
                                           uint32_t tamanio,
                                           void* destino);
t_resultado_memoria traduccion_escribir_fisico(uint32_t dir_fisica,
                                               uint32_t tamanio,
                                               void* datos);

#endif
