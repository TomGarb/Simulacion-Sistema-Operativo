#ifndef MMU_H_
#define MMU_H_

#include <stdint.h>
#include <stdbool.h>

/*
 * mmu.h — Memory Management Unit: traducción de direcciones lógicas a físicas.
 *
 * Esquema de memoria: segmentación pura (SDD §5, enunciado §CPU MMU).
 * Fórmulas ESPECIFICADAS (decimal, no binario):
 *   num_segmento   = floor(dir_logica / SEGMENT_MAX_SIZE)
 *   desplazamiento = dir_logica % SEGMENT_MAX_SIZE
 *
 * SEGMENT_MAX_SIZE se obtiene de Kernel Memory al arranque (D-20)
 * y reside en la global `segment_max_size` (globals.h).
 */

/*
 * t_dir_logica_traducida — resultado de dividir una dirección lógica en
 *                          número de segmento y desplazamiento dentro del mismo.
 */
typedef struct {
    uint32_t num_segmento;
    uint32_t desplazamiento;
} t_dir_logica_traducida;

/*
 * mmu_translate — divide una dirección lógica en num_segmento y desplazamiento
 *                 usando SEGMENT_MAX_SIZE (global obtenida de Kernel Memory, D-20).
 *
 * Recibe:
 *   dir_logica — dirección lógica a traducir (valor de SI o DI del proceso).
 *   resultado  — puntero donde se escriben num_segmento y desplazamiento (no NULL).
 *
 * Retorna: true si la traducción fue exitosa; false si segment_max_size es 0
 *          (configuración no inicializada, error de arranque).
 *
 * Efecto: no modifica estado global; log_debug con el resultado de la traducción.
 *
 * Fórmulas (ESPECIFICADO — SDD §5, enunciado §CPU MMU):
 *   resultado->num_segmento   = dir_logica / segment_max_size
 *   resultado->desplazamiento = dir_logica % segment_max_size
 */
bool mmu_translate(uint32_t dir_logica, t_dir_logica_traducida *resultado);

#endif /* MMU_H_ */
