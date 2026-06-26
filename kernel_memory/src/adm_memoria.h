#ifndef ADMINISTRACION_MEMORIA_H_
#define ADMINISTRACION_MEMORIA_H_

#include <stdint.h>
#include "estructuras.h"

/* Representa un espacio libre y contiguo dentro de la memoria fisica global.
 * La base es una direccion fisica global (sobre la concatenacion de todos
 * los Memory Sticks conectados), no relativa a un stick en particular. */
typedef struct {
    uint32_t base;
    uint32_t tamanio;
} t_hueco;

/* Inicializa la administracion de memoria: deja un unico hueco que abarca
 * toda la memoria fisica disponible al momento del llamado. Debe invocarse
 * recien cuando ya hay al menos un Memory Stick conectado. */
void administracion_memoria_inicializar(void);

/* Recalcula el tamanio total de la memoria fisica como la suma de los
 * tamanios de todos los Memory Sticks conectados. */
uint32_t administracion_memoria_tamanio_total(void);

/* Devuelve la cantidad total de bytes libres (suma de todos los huecos). */
uint32_t administracion_memoria_espacio_libre(void);

/* Amplia la memoria al conectarse un nuevo Memory Stick de 'tamanio' bytes.
 * Agrega un hueco al final del espacio fisico global y lo consolida con el
 * hueco final previo si resultara contiguo. */
void administracion_memoria_ampliar(uint32_t tamanio);

/* Intenta reservar un segmento de 'tamanio' bytes para el PID dado,
 * seleccionando el hueco segun ALLOCATION_STRATEGY (BEST o WORST).
 *
 * Crea la entrada en la tabla de segmentos del Proceso (en el contexto y en
 * la tabla global) con la base fisica global asignada.
 *
 * Retorna:
 *   MEM_OK                   -> segmento creado correctamente.
 *   MEM_REQUIERE_COMPACTACION-> hay espacio libre total suficiente pero no
 *                               contiguo en un unico hueco.
 *   MEM_OUT_OF_MEMORY        -> no hay espacio libre total suficiente.
 *   MEM_ERROR                -> el tamanio excede SEGMENT_MAX_SIZE u otro error. */
t_resultado_memoria administracion_memoria_crear_segmento(uint32_t pid,
                                                          uint32_t id_segmento,
                                                          uint32_t tamanio);

/* Elimina el segmento 'id_segmento' del PID dado: quita la entrada de la
 * tabla de segmentos y marca su espacio como libre, consolidando huecos
 * adyacentes. Retorna MEM_OK si lo elimino, MEM_ERROR si no existia. */
t_resultado_memoria administracion_memoria_eliminar_segmento(uint32_t pid,
                                                             uint32_t id_segmento);

/* Libera todos los segmentos de un Proceso, manteniendo su tabla vacia. */
t_resultado_memoria administracion_memoria_liberar_segmentos_proceso(uint32_t pid);

/* Compacta memoria principal moviendo todos los segmentos al principio del
 * espacio fisico global y deja un unico hueco libre al final. */
t_resultado_memoria administracion_memoria_compactar(void);

#endif
