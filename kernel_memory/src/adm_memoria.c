#include "adm_memoria.h"
#include "globals.h"
#include "configuracion.h"
#include "traduccion.h"
#include <commons/collections/list.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

/* Comparador para mantener la lista de huecos ordenada por base ascendente. */
static bool hueco_menor_base(void* a, void* b) {
    return ((t_hueco*)a)->base < ((t_hueco*)b)->base;
}

/* Obtiene la tabla de segmentos global de un PID (fuente de verdad de la
 * asignacion fisica). El caller debe tener tomado mutex_dic_tablas_segmentos. */
static t_list* obtener_tabla_segmentos(uint32_t pid) {
    char str_pid[16];
    snprintf(str_pid, sizeof(str_pid), "%u", pid);
    return (t_list*) dictionary_get(dic_tablas_segmentos, str_pid);
}

static bool tabla_tiene_segmento(t_list* tabla, uint32_t id_segmento) {
    for (int i = 0; i < list_size(tabla); i++) {
        t_segmento* segmento = list_get(tabla, i);
        if (segmento->id == id_segmento) {
            return true;
        }
    }
    return false;
}

typedef struct {
    t_segmento* segmento;
    uint32_t    base_original;
    uint32_t    base_nueva;
    void*       datos;
} t_movimiento_segmento;

static t_list* movimientos_compactacion_actual = NULL;

static bool movimiento_menor_base(void* a, void* b) {
    return ((t_movimiento_segmento*) a)->base_original <
           ((t_movimiento_segmento*) b)->base_original;
}

static void destruir_movimiento_segmento(t_movimiento_segmento* movimiento) {
    if (movimiento == NULL) {
        return;
    }
    free(movimiento->datos);
    free(movimiento);
}

static void agregar_segmentos_a_compactacion(char* key, void* value) {
    (void) key;
    t_list* tabla = (t_list*) value;
    for (int i = 0; i < list_size(tabla); i++) {
        t_segmento* segmento = list_get(tabla, i);
        t_movimiento_segmento* movimiento = calloc(1, sizeof(t_movimiento_segmento));
        if (movimiento == NULL) {
            continue;
        }
        movimiento->segmento = segmento;
        movimiento->base_original = segmento->base;
        list_add(movimientos_compactacion_actual, movimiento);
    }
}

uint32_t administracion_memoria_tamanio_total(void) {
    uint32_t total = 0;
    pthread_mutex_lock(&mutex_list_sticks);
    for (int i = 0; i < list_size(list_sticks_conectados); i++) {
        t_stick_km_info* s = list_get(list_sticks_conectados, i);
        total += s->tamanio;
    }
    pthread_mutex_unlock(&mutex_list_sticks);
    return total;
}

void administracion_memoria_inicializar(void) {
    uint32_t total = administracion_memoria_tamanio_total();

    pthread_mutex_lock(&mutex_list_huecos_libres);
    if (list_is_empty(list_huecos_libres) && total > 0) {
        t_hueco* hueco = malloc(sizeof(t_hueco));
        hueco->base    = 0;
        hueco->tamanio = total;
        list_add(list_huecos_libres, hueco);
    }
    pthread_mutex_unlock(&mutex_list_huecos_libres);
}

uint32_t administracion_memoria_espacio_libre(void) {
    uint32_t libre = 0;
    pthread_mutex_lock(&mutex_list_huecos_libres);
    for (int i = 0; i < list_size(list_huecos_libres); i++) {
        t_hueco* h = list_get(list_huecos_libres, i);
        libre += h->tamanio;
    }
    pthread_mutex_unlock(&mutex_list_huecos_libres);
    return libre;
}

void administracion_memoria_ampliar(uint32_t tamanio) {
    uint32_t base_nueva = administracion_memoria_tamanio_total();
    /* tamanio_total ya incluye el stick recien agregado, por lo que la base
     * del nuevo espacio libre es el total previo a este nuevo stick. */
    base_nueva -= tamanio;

    pthread_mutex_lock(&mutex_list_huecos_libres);

    /* Si el ultimo hueco termina justo donde empieza el nuevo espacio, los
     * fusionamos para no fragmentar de entrada. */
    bool fusionado = false;
    int cantidad = list_size(list_huecos_libres);
    if (cantidad > 0) {
        t_hueco* ultimo = list_get(list_huecos_libres, cantidad - 1);
        if (ultimo->base + ultimo->tamanio == base_nueva) {
            ultimo->tamanio += tamanio;
            fusionado = true;
        }
    }

    if (!fusionado) {
        t_hueco* hueco = malloc(sizeof(t_hueco));
        hueco->base    = base_nueva;
        hueco->tamanio = tamanio;
        list_add(list_huecos_libres, hueco);
        list_sort(list_huecos_libres, hueco_menor_base);
    }

    pthread_mutex_unlock(&mutex_list_huecos_libres);
}

/* Selecciona el indice del hueco candidato segun la estrategia configurada.
 * Retorna -1 si ningun hueco tiene capacidad suficiente.
 * El caller debe tener tomado mutex_list_huecos_libres. */
static int seleccionar_hueco(uint32_t tamanio) {
    bool es_best = strcmp(memoria_config.ALLOCATION_STRATEGY, "BEST") == 0;
    int  indice_elegido = -1;
    uint32_t mejor = es_best ? UINT32_MAX : 0;

    for (int i = 0; i < list_size(list_huecos_libres); i++) {
        t_hueco* h = list_get(list_huecos_libres, i);
        if (h->tamanio < tamanio) {
            continue;
        }
        if (es_best) {
            if (h->tamanio < mejor) {
                mejor = h->tamanio;
                indice_elegido = i;
            }
        } else {
            if (h->tamanio > mejor) {
                mejor = h->tamanio;
                indice_elegido = i;
            }
        }
    }
    return indice_elegido;
}

t_resultado_memoria administracion_memoria_crear_segmento(uint32_t pid,
                                                          uint32_t id_segmento,
                                                          uint32_t tamanio) {
    if (tamanio > memoria_config.SEGMENT_MAX_SIZE) {
        log_error(logger, "El segmento %u del PID %u excede SEGMENT_MAX_SIZE (%u > %u)",
                  id_segmento, pid, tamanio, memoria_config.SEGMENT_MAX_SIZE);
        return MEM_ERROR;
    }

    pthread_mutex_lock(&mutex_dic_tablas_segmentos);
    t_list* tabla = obtener_tabla_segmentos(pid);
    if (tabla == NULL) {
        pthread_mutex_unlock(&mutex_dic_tablas_segmentos);
        log_error(logger, "No existe tabla de segmentos para el PID %u", pid);
        return MEM_ERROR;
    }
    if (tabla_tiene_segmento(tabla, id_segmento)) {
        pthread_mutex_unlock(&mutex_dic_tablas_segmentos);
        log_error(logger, "El segmento %u del PID %u ya existe", id_segmento, pid);
        return MEM_ERROR;
    }

    /* Reserva del hueco. */
    pthread_mutex_lock(&mutex_list_huecos_libres);

    int indice = seleccionar_hueco(tamanio);
    if (indice == -1) {
        /* No hay un unico hueco contiguo: distinguimos falta total de espacio
         * de fragmentacion (que requeriria compactacion). */
        uint32_t libre = 0;
        for (int i = 0; i < list_size(list_huecos_libres); i++) {
            libre += ((t_hueco*) list_get(list_huecos_libres, i))->tamanio;
        }
        pthread_mutex_unlock(&mutex_list_huecos_libres);
        pthread_mutex_unlock(&mutex_dic_tablas_segmentos);

        if (libre < tamanio) {
            log_error(logger,
                      "OUT_OF_MEMORY: PID %u pidio %u bytes (segmento %u) pero solo hay %u libres en total (ni compactando alcanza)",
                      pid, tamanio, id_segmento, libre);
        }
        return (libre >= tamanio) ? MEM_REQUIERE_COMPACTACION : MEM_OUT_OF_MEMORY;
    }

    t_hueco* hueco = list_get(list_huecos_libres, indice);
    uint32_t base_asignada = hueco->base;

    if (hueco->tamanio == tamanio) {
        list_remove(list_huecos_libres, indice);
        free(hueco);
    } else {
        hueco->base    += tamanio;
        hueco->tamanio -= tamanio;
    }

    pthread_mutex_unlock(&mutex_list_huecos_libres);

    /* Alta en la tabla de segmentos global del Proceso. */
    t_segmento* seg = malloc(sizeof(t_segmento));
    if (seg == NULL) {
        pthread_mutex_lock(&mutex_list_huecos_libres);
        t_hueco* devuelto = malloc(sizeof(t_hueco));
        if (devuelto != NULL) {
            devuelto->base    = base_asignada;
            devuelto->tamanio = tamanio;
            list_add(list_huecos_libres, devuelto);
            list_sort(list_huecos_libres, hueco_menor_base);
        }
        pthread_mutex_unlock(&mutex_list_huecos_libres);
        pthread_mutex_unlock(&mutex_dic_tablas_segmentos);
        return MEM_ERROR;
    }
    seg->id      = id_segmento;
    seg->base    = base_asignada;
    seg->tamanio = tamanio;
    list_add(tabla, seg);
    pthread_mutex_unlock(&mutex_dic_tablas_segmentos);

    log_info(logger, "## PID: %u - Segmento Creado %u - Tamaño: %u",
             pid, id_segmento, tamanio);

    return MEM_OK;
}

/* Inserta un hueco liberado y consolida con vecinos contiguos.
 * El caller debe tener tomado mutex_list_huecos_libres. */
static void liberar_espacio(uint32_t base, uint32_t tamanio) {
    t_hueco* nuevo = malloc(sizeof(t_hueco));
    nuevo->base    = base;
    nuevo->tamanio = tamanio;
    list_add(list_huecos_libres, nuevo);
    list_sort(list_huecos_libres, hueco_menor_base);

    /* Fusion de huecos adyacentes en una sola pasada. */
    int i = 0;
    while (i < list_size(list_huecos_libres) - 1) {
        t_hueco* actual    = list_get(list_huecos_libres, i);
        t_hueco* siguiente = list_get(list_huecos_libres, i + 1);
        if (actual->base + actual->tamanio == siguiente->base) {
            actual->tamanio += siguiente->tamanio;
            list_remove(list_huecos_libres, i + 1);
            free(siguiente);
        } else {
            i++;
        }
    }
}

t_resultado_memoria administracion_memoria_eliminar_segmento(uint32_t pid,
                                                             uint32_t id_segmento) {
    pthread_mutex_lock(&mutex_dic_tablas_segmentos);
    t_list* tabla = obtener_tabla_segmentos(pid);
    if (tabla == NULL) {
        pthread_mutex_unlock(&mutex_dic_tablas_segmentos);
        return MEM_ERROR;
    }

    int indice = -1;
    for (int i = 0; i < list_size(tabla); i++) {
        t_segmento* s = list_get(tabla, i);
        if (s->id == id_segmento) {
            indice = i;
            break;
        }
    }

    if (indice == -1) {
        pthread_mutex_unlock(&mutex_dic_tablas_segmentos);
        return MEM_ERROR;
    }

    t_segmento* seg = list_remove(tabla, indice);
    uint32_t base    = seg->base;
    uint32_t tamanio = seg->tamanio;
    free(seg);
    pthread_mutex_unlock(&mutex_dic_tablas_segmentos);

    pthread_mutex_lock(&mutex_list_huecos_libres);
    liberar_espacio(base, tamanio);
    pthread_mutex_unlock(&mutex_list_huecos_libres);

    return MEM_OK;
}

t_resultado_memoria administracion_memoria_liberar_segmentos_proceso(uint32_t pid) {
    pthread_mutex_lock(&mutex_dic_tablas_segmentos);
    t_list* tabla = obtener_tabla_segmentos(pid);
    if (tabla == NULL) {
        pthread_mutex_unlock(&mutex_dic_tablas_segmentos);
        return MEM_ERROR;
    }

    t_list* liberados = list_create();
    while (!list_is_empty(tabla)) {
        t_segmento* seg = list_remove(tabla, 0);
        if (liberados != NULL) {
            list_add(liberados, seg);
        } else {
            free(seg);
        }
    }
    pthread_mutex_unlock(&mutex_dic_tablas_segmentos);

    if (liberados != NULL) {
        pthread_mutex_lock(&mutex_list_huecos_libres);
        for (int i = 0; i < list_size(liberados); i++) {
            t_segmento* seg = list_get(liberados, i);
            liberar_espacio(seg->base, seg->tamanio);
        }
        pthread_mutex_unlock(&mutex_list_huecos_libres);
        list_destroy_and_destroy_elements(liberados, free);
    }

    return MEM_OK;
}

static void limpiar_huecos_libres_sin_lock(void) {
    list_clean_and_destroy_elements(list_huecos_libres, free);
}

t_resultado_memoria administracion_memoria_compactar(void) {
    t_list* movimientos = list_create();
    if (movimientos == NULL) {
        return MEM_ERROR;
    }

    pthread_mutex_lock(&mutex_dic_tablas_segmentos);
    movimientos_compactacion_actual = movimientos;
    dictionary_iterator(dic_tablas_segmentos, agregar_segmentos_a_compactacion);
    movimientos_compactacion_actual = NULL;
    list_sort(movimientos, movimiento_menor_base);

    uint32_t proxima_base = 0;
    for (int i = 0; i < list_size(movimientos); i++) {
        t_movimiento_segmento* movimiento = list_get(movimientos, i);
        movimiento->base_nueva = proxima_base;
        proxima_base += movimiento->segmento->tamanio;

        movimiento->datos = malloc(movimiento->segmento->tamanio > 0 ?
                                   movimiento->segmento->tamanio : 1);
        if (movimiento->datos == NULL ||
            traduccion_leer_fisico(movimiento->base_original,
                                   movimiento->segmento->tamanio,
                                   movimiento->datos) != MEM_OK) {
            pthread_mutex_unlock(&mutex_dic_tablas_segmentos);
            list_destroy_and_destroy_elements(movimientos, (void(*)(void*)) destruir_movimiento_segmento);
            return MEM_ERROR;
        }
    }

    usleep(memoria_config.COMPACTION_DELAY * 1000);

    for (int i = 0; i < list_size(movimientos); i++) {
        t_movimiento_segmento* movimiento = list_get(movimientos, i);
        if (traduccion_escribir_fisico(movimiento->base_nueva,
                                       movimiento->segmento->tamanio,
                                       movimiento->datos) != MEM_OK) {
            pthread_mutex_unlock(&mutex_dic_tablas_segmentos);
            list_destroy_and_destroy_elements(movimientos, (void(*)(void*)) destruir_movimiento_segmento);
            return MEM_ERROR;
        }
    }

    for (int i = 0; i < list_size(movimientos); i++) {
        t_movimiento_segmento* movimiento = list_get(movimientos, i);
        movimiento->segmento->base = movimiento->base_nueva;
    }
    pthread_mutex_unlock(&mutex_dic_tablas_segmentos);

    pthread_mutex_lock(&mutex_list_huecos_libres);
    limpiar_huecos_libres_sin_lock();
    uint32_t total = administracion_memoria_tamanio_total();
    if (proxima_base < total) {
        t_hueco* hueco = malloc(sizeof(t_hueco));
        if (hueco != NULL) {
            hueco->base = proxima_base;
            hueco->tamanio = total - proxima_base;
            list_add(list_huecos_libres, hueco);
        }
    }
    pthread_mutex_unlock(&mutex_list_huecos_libres);

    list_destroy_and_destroy_elements(movimientos, (void(*)(void*)) destruir_movimiento_segmento);
    return MEM_OK;
}
