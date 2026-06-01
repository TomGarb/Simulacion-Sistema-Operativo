#ifndef MMU_H_
#define MMU_H_

#include "contexto.h"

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
 *
 * Decisiones aplicadas:
 *   D-20 — segment_max_size obtenido de OP_LISTA_STICKS.
 *   D-21 — Validación SEG_FAULT y notificación al Scheduler.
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

/*
 * mmu_buscar_segmento — busca un segmento por ID en la tabla de segmentos.
 *
 * Recibe:
 *   num_segmento    — ID del segmento a buscar (calculado por mmu_translate).
 *   tabla_segmentos — lista de t_segmento* del proceso (D-05).
 *
 * Retorna: puntero al t_segmento encontrado; NULL si no existe un segmento
 *          con ese ID en la tabla.
 *
 * Efecto: ninguno (función pura de búsqueda).
 */
t_segmento *mmu_buscar_segmento(uint32_t num_segmento, t_list *tabla_segmentos);

/*
 * mmu_hay_segfault — determina si un acceso a memoria viola el límite del segmento.
 *
 * Recibe:
 *   desplazamiento — offset dentro del segmento (de mmu_translate).
 *   tamanio        — cantidad de bytes a leer/escribir.
 *   segmento       — entrada de la tabla de segmentos (no NULL).
 *
 * Retorna: true si desplazamiento + tamanio > segmento->limite (ESPECIFICADO SDD §5).
 *
 * Efecto: ninguno (función pura de validación).
 */
bool mmu_hay_segfault(uint32_t desplazamiento, uint32_t tamanio, t_segmento *segmento);

/*
 * mmu_notificar_segfault — centraliza la respuesta ante SEG_FAULT (D-21).
 *
 * Recibe:
 *   dir_logica — dirección lógica que causó la violación (para log).
 *   tamanio    — tamaño del acceso que causó la violación (para log).
 *
 * Efecto:
 *   1. log_error con los detalles del fault.
 *   2. actualizar_contexto(pid_actual, contexto_actual) — persiste sin incrementar PC.
 *   3. enviar_proceso_finalizado_segfault(pid_actual) — OP_PROCESO_FINALIZADO + FIN_SEG_FAULT.
 *   4. pc_modificado = true, debe_devolver_control = true.
 *
 * Accede a globals: pid_actual, contexto_actual, pc_modificado, debe_devolver_control.
 */
void mmu_notificar_segfault(uint32_t dir_logica, uint32_t tamanio);

/*
 * mmu_validar_acceso — valida que un acceso a memoria no cause SEG_FAULT.
 *
 * Orquesta la traducción, búsqueda de segmento y verificación de límite.
 * Si detecta SEG_FAULT (segmento inexistente o desplazamiento + tamaño > límite),
 * llama a mmu_notificar_segfault (persiste contexto, notifica Scheduler, setea flags).
 * El caller solo debe verificar el retorno y abortar la operación si es false.
 *
 * Recibe:
 *   dir_logica — dirección lógica del acceso (SI o DI del proceso).
 *   tamanio    — cantidad de bytes a leer/escribir.
 *
 * Retorna: true si el acceso es válido; false si SEG_FAULT (ya notificado).
 *
 * Accede a globals: segment_max_size, contexto_actual (tabla_segmentos),
 *                   pid_actual, pc_modificado, debe_devolver_control.
 */
bool mmu_validar_acceso(uint32_t dir_logica, uint32_t tamanio);

/*
 * mmu_obtener_direccion_fisica — traduce una dirección lógica a dirección física
 *                                 global, validando SEG_FAULT en el proceso.
 *
 * Orquesta: mmu_translate → mmu_buscar_segmento → mmu_hay_segfault.
 * Si todo es válido, calcula dir_fisica = segmento->base + desplazamiento.
 * Si hay SEG_FAULT, llama a mmu_notificar_segfault y retorna false.
 *
 * Recibe:
 *   dir_logica    — dirección lógica a traducir.
 *   tamanio       — cantidad de bytes del acceso (para validación de límite).
 *   dir_fisica_out — puntero donde se escribe la dirección física global resultante.
 *
 * Retorna: true si la traducción fue exitosa; false si SEG_FAULT (ya notificado).
 *
 * Accede a globals: segment_max_size, contexto_actual (tabla_segmentos),
 *                   pid_actual, pc_modificado, debe_devolver_control.
 *
 * DECISIÓN D-06.
 */
bool mmu_obtener_direccion_fisica(uint32_t dir_logica, uint32_t tamanio,
                                  uint32_t *dir_fisica_out);

/*
 * mmu_leer_fisico — lee `tamanio` bytes desde la dirección física global,
 *                   dividiendo la petición entre los Memory Sticks que cubre.
 *
 * Si la operación abarca más de un stick, se emiten sub-peticiones
 * secuenciales (OP_LEER_FISICO) a cada stick involucrado y se consolida
 * el resultado en `datos_out` como una única operación (SDD §5.1 paso 6-7).
 *
 * Recibe:
 *   dir_fisica — dirección física global (base_segmento + desplazamiento).
 *   tamanio    — cantidad de bytes a leer.
 *   datos_out  — buffer pre-alocado de al menos `tamanio` bytes.
 *
 * Retorna: true si la lectura fue exitosa; false si no se encontró stick
 *          para alguna dirección o si hubo fallo de comunicación con un stick.
 *
 * Efecto: envía OP_LEER_FISICO a cada Memory Stick involucrado y espera
 *         la respuesta de cada uno secuencialmente.
 *
 * DECISIÓN D-06.
 */
bool mmu_leer_fisico(uint32_t dir_fisica, uint32_t tamanio, void *datos_out);

/*
 * mmu_escribir_fisico — escribe `tamanio` bytes en la dirección física global,
 *                        dividiendo la petición entre los Memory Sticks que cubre.
 *
 * Si la operación abarca más de un stick, se emiten sub-peticiones
 * secuenciales (OP_ESCRIBIR_FISICO) a cada stick involucrado.
 *
 * Recibe:
 *   dir_fisica — dirección física global.
 *   tamanio    — cantidad de bytes a escribir.
 *   datos      — buffer con los bytes a escribir (al menos `tamanio` bytes).
 *
 * Retorna: true si la escritura fue exitosa; false si no se encontró stick
 *          o hubo fallo de comunicación.
 *
 * Efecto: envía OP_ESCRIBIR_FISICO a cada Memory Stick involucrado y espera
 *         confirmación de cada uno secuencialmente.
 *
 * DECISIÓN D-06.
 */
bool mmu_escribir_fisico(uint32_t dir_fisica, uint32_t tamanio, void *datos);

#endif /* MMU_H_ */
