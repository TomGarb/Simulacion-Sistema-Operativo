#include "swap_admin.h"
#include "adm_memoria.h"
#include "globals.h"
#include "traduccion.h"
#include "conexion.h"
#include "configuracion.h"

#include <commons/collections/list.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static char* key_pid(uint32_t pid) {
    char buffer[16];
    snprintf(buffer, sizeof(buffer), "%u", pid);
    return strdup(buffer);
}

static uint32_t* uint32_heap(uint32_t valor) {
    uint32_t* ptr = malloc(sizeof(uint32_t));
    if (ptr != NULL) {
        *ptr = valor;
    }
    return ptr;
}

static void destruir_segmento_swap_info(t_segmento_swap_info* info) {
    if (info == NULL) {
        return;
    }
    list_destroy_and_destroy_elements(info->bloques, free);
    free(info);
}

static void destruir_lista_segmentos_swap(t_list* segmentos) {
    list_destroy_and_destroy_elements(segmentos, (void(*)(void*)) destruir_segmento_swap_info);
}

static t_list* copiar_tabla_segmentos(uint32_t pid) {
    char* key = key_pid(pid);
    if (key == NULL) {
        return NULL;
    }

    pthread_mutex_lock(&mutex_dic_tablas_segmentos);
    t_list* tabla = dictionary_get(dic_tablas_segmentos, key);
    t_list* copia = tabla != NULL ? list_create() : NULL;
    if (copia != NULL) {
        for (int i = 0; i < list_size(tabla); i++) {
            t_segmento* original = list_get(tabla, i);
            t_segmento* duplicado = malloc(sizeof(t_segmento));
            if (duplicado == NULL) {
                list_destroy_and_destroy_elements(copia, free);
                copia = NULL;
                break;
            }
            *duplicado = *original;
            list_add(copia, duplicado);
        }
    }
    pthread_mutex_unlock(&mutex_dic_tablas_segmentos);

    free(key);
    return copia;
}

static t_segmento* buscar_segmento_actual(uint32_t pid, uint32_t id_segmento) {
    char* key = key_pid(pid);
    if (key == NULL) {
        return NULL;
    }

    pthread_mutex_lock(&mutex_dic_tablas_segmentos);
    t_list* tabla = dictionary_get(dic_tablas_segmentos, key);
    t_segmento* copia = NULL;
    if (tabla != NULL) {
        for (int i = 0; i < list_size(tabla); i++) {
            t_segmento* seg = list_get(tabla, i);
            if (seg->id == id_segmento) {
                copia = malloc(sizeof(t_segmento));
                if (copia != NULL) {
                    *copia = *seg;
                }
                break;
            }
        }
    }
    pthread_mutex_unlock(&mutex_dic_tablas_segmentos);

    free(key);
    return copia;
}

static uint32_t bloques_necesarios(uint32_t tamanio) {
    if (tamanio == 0) {
        return 0;
    }
    return (tamanio + swap_block_size - 1u) / swap_block_size;
}

static void devolver_bloques(t_list* bloques) {
    for (int i = 0; i < list_size(bloques); i++) {
        uint32_t* bloque = list_get(bloques, i);
        uint32_t* devuelto = uint32_heap(*bloque);
        if (devuelto != NULL) {
            list_add(list_bloques_swap_libres, devuelto);
        }
    }
}

static t_segmento_swap_info* reservar_bloques_para_segmento(t_segmento* segmento) {
    uint32_t cantidad = bloques_necesarios(segmento->tamanio);
    if ((uint32_t) list_size(list_bloques_swap_libres) < cantidad) {
        return NULL;
    }

    t_segmento_swap_info* info = calloc(1, sizeof(t_segmento_swap_info));
    if (info == NULL) {
        return NULL;
    }
    info->id_segmento = segmento->id;
    info->tamanio = segmento->tamanio;
    info->bloques = list_create();
    if (info->bloques == NULL) {
        free(info);
        return NULL;
    }

    for (uint32_t i = 0; i < cantidad; i++) {
        uint32_t* bloque = list_remove(list_bloques_swap_libres, 0);
        list_add(info->bloques, bloque);
    }

    return info;
}

static void invalidar_swap_sin_lock(void) {
    if (fd_swap != -1) {
        close(fd_swap);
        fd_swap = -1;
    }
}

static t_resultado_memoria swap_escribir_bloque(uint32_t bloque, void* datos) {
    t_buffer* buffer = buffer_crear(sizeof(uint32_t) + swap_block_size);
    if (buffer == NULL) {
        return MEM_ERROR;
    }
    buffer_agregar_uint32(buffer, bloque);
    buffer_agregar(buffer, datos, swap_block_size);

    t_paquete* paquete = paquete_crear(OP_ESCRIBIR_BLOQUE, buffer);
    if (paquete == NULL) {
        buffer_destruir(buffer);
        return MEM_ERROR;
    }
    enviar_paquete(paquete, fd_swap);
    paquete_destruir(paquete);

    t_paquete* respuesta = recibir_paquete(fd_swap);
    if (respuesta == NULL || respuesta->codigo_operacion != OP_ESCRIBIR_BLOQUE_OK) {
        if (respuesta != NULL) {
            paquete_destruir(respuesta);
        }
        invalidar_swap_sin_lock();
        return MEM_ERROR;
    }
    paquete_destruir(respuesta);
    return MEM_OK;
}

static t_resultado_memoria swap_leer_bloque(uint32_t bloque, void* destino) {
    t_buffer* buffer = buffer_crear(sizeof(uint32_t));
    if (buffer == NULL) {
        return MEM_ERROR;
    }
    buffer_agregar_uint32(buffer, bloque);

    t_paquete* paquete = paquete_crear(OP_LEER_BLOQUE, buffer);
    if (paquete == NULL) {
        buffer_destruir(buffer);
        return MEM_ERROR;
    }
    enviar_paquete(paquete, fd_swap);
    paquete_destruir(paquete);

    t_paquete* respuesta = recibir_paquete(fd_swap);
    if (respuesta == NULL || respuesta->codigo_operacion != OP_LEER_BLOQUE_OK ||
        respuesta->buffer == NULL || respuesta->buffer->size < swap_block_size) {
        if (respuesta != NULL) {
            paquete_destruir(respuesta);
        }
        invalidar_swap_sin_lock();
        return MEM_ERROR;
    }

    memcpy(destino, respuesta->buffer->stream, swap_block_size);
    paquete_destruir(respuesta);
    return MEM_OK;
}

static t_resultado_memoria guardar_segmento_en_swap(t_segmento* segmento,
                                                    t_segmento_swap_info* info) {
    void* datos_segmento = malloc(segmento->tamanio > 0 ? segmento->tamanio : 1);
    void* bloque_buffer = calloc(1, swap_block_size > 0 ? swap_block_size : 1);
    if (datos_segmento == NULL || bloque_buffer == NULL) {
        free(datos_segmento);
        free(bloque_buffer);
        return MEM_ERROR;
    }

    if (traduccion_leer_fisico(segmento->base, segmento->tamanio, datos_segmento) != MEM_OK) {
        free(datos_segmento);
        free(bloque_buffer);
        return MEM_ERROR;
    }

    uint32_t copiados = 0;
    for (int i = 0; i < list_size(info->bloques); i++) {
        uint32_t* bloque = list_get(info->bloques, i);
        memset(bloque_buffer, 0, swap_block_size);
        uint32_t tramo = segmento->tamanio - copiados < swap_block_size ?
                         segmento->tamanio - copiados : swap_block_size;
        if (tramo > 0) {
            memcpy(bloque_buffer, (char*) datos_segmento + copiados, tramo);
        }
        if (swap_escribir_bloque(*bloque, bloque_buffer) != MEM_OK) {
            free(datos_segmento);
            free(bloque_buffer);
            return MEM_ERROR;
        }
        copiados += tramo;
    }

    free(datos_segmento);
    free(bloque_buffer);
    return MEM_OK;
}

static t_resultado_memoria restaurar_segmento_desde_swap(uint32_t pid,
                                                         t_segmento_swap_info* info) {
    t_segmento* segmento = buscar_segmento_actual(pid, info->id_segmento);
    if (segmento == NULL) {
        return MEM_ERROR;
    }

    void* datos_segmento = malloc(info->tamanio > 0 ? info->tamanio : 1);
    void* bloque_buffer = malloc(swap_block_size > 0 ? swap_block_size : 1);
    if (datos_segmento == NULL || bloque_buffer == NULL) {
        free(segmento);
        free(datos_segmento);
        free(bloque_buffer);
        return MEM_ERROR;
    }

    uint32_t copiados = 0;
    for (int i = 0; i < list_size(info->bloques); i++) {
        uint32_t* bloque = list_get(info->bloques, i);
        if (swap_leer_bloque(*bloque, bloque_buffer) != MEM_OK) {
            free(segmento);
            free(datos_segmento);
            free(bloque_buffer);
            return MEM_ERROR;
        }

        uint32_t tramo = info->tamanio - copiados < swap_block_size ?
                         info->tamanio - copiados : swap_block_size;
        if (tramo > 0) {
            memcpy((char*) datos_segmento + copiados, bloque_buffer, tramo);
        }
        copiados += tramo;
    }

    t_resultado_memoria resultado = traduccion_escribir_fisico(segmento->base,
                                                               info->tamanio,
                                                               datos_segmento);
    free(segmento);
    free(datos_segmento);
    free(bloque_buffer);
    return resultado;
}

static void restaurar_segmentos_copiados(uint32_t pid, t_list* segmentos_swap, int cantidad) {
    for (int i = 0; i < cantidad; i++) {
        t_segmento_swap_info* info = list_get(segmentos_swap, i);
        if (info == NULL) {
            continue;
        }

        if (administracion_memoria_crear_segmento(pid,
                                                  info->id_segmento,
                                                  info->tamanio) == MEM_OK) {
            (void) restaurar_segmento_desde_swap(pid, info);
        }
    }
}

static uint32_t tamanio_total_segmentos_swap(t_list* segmentos_swap) {
    uint32_t total = 0;
    for (int i = 0; segmentos_swap != NULL && i < list_size(segmentos_swap); i++) {
        t_segmento_swap_info* info = list_get(segmentos_swap, i);
        if (info != NULL) {
            total += info->tamanio;
        }
    }
    return total;
}

void swap_admin_configurar(uint32_t block_size, uint32_t total_size) {
    pthread_mutex_lock(&mutex_swap);
    list_clean_and_destroy_elements(list_bloques_swap_libres, free);
    if (block_size > 0) {
        uint32_t cantidad_bloques = total_size / block_size;
        for (uint32_t i = 0; i < cantidad_bloques; i++) {
            uint32_t* bloque = uint32_heap(i);
            if (bloque != NULL) {
                list_add(list_bloques_swap_libres, bloque);
            }
        }
    }
    pthread_mutex_unlock(&mutex_swap);
}

t_resultado_memoria swap_admin_suspender_proceso(uint32_t pid) {
    pthread_mutex_lock(&mutex_swap);
    if (fd_swap == -1 || swap_block_size == 0) {
        pthread_mutex_unlock(&mutex_swap);
        return MEM_ERROR;
    }

    char* key = key_pid(pid);
    if (key == NULL || dictionary_get(dic_segmentos_suspendidos, key) != NULL) {
        free(key);
        pthread_mutex_unlock(&mutex_swap);
        return MEM_ERROR;
    }

    t_list* segmentos = copiar_tabla_segmentos(pid);
    if (segmentos == NULL) {
        free(key);
        pthread_mutex_unlock(&mutex_swap);
        return MEM_ERROR;
    }

    t_list* segmentos_swap = list_create();
    if (segmentos_swap == NULL) {
        list_destroy_and_destroy_elements(segmentos, free);
        free(key);
        pthread_mutex_unlock(&mutex_swap);
        return MEM_ERROR;
    }

    for (int i = 0; i < list_size(segmentos); i++) {
        t_segmento* segmento = list_get(segmentos, i);
        t_segmento_swap_info* info = reservar_bloques_para_segmento(segmento);
        if (info == NULL) {
            for (int j = 0; j < list_size(segmentos_swap); j++) {
                t_segmento_swap_info* reservado = list_get(segmentos_swap, j);
                devolver_bloques(reservado->bloques);
            }
            destruir_lista_segmentos_swap(segmentos_swap);
            list_destroy_and_destroy_elements(segmentos, free);
            free(key);
            pthread_mutex_unlock(&mutex_swap);
            return MEM_OUT_OF_MEMORY;
        }
        list_add(segmentos_swap, info);
    }

    int segmentos_copiados_y_liberados = 0;
    for (int i = 0; i < list_size(segmentos); i++) {
        t_segmento* segmento = list_get(segmentos, i);
        t_segmento_swap_info* info = list_get(segmentos_swap, i);
        if (guardar_segmento_en_swap(segmento, info) != MEM_OK) {
            restaurar_segmentos_copiados(pid,
                                         segmentos_swap,
                                         segmentos_copiados_y_liberados);
            for (int j = 0; j < list_size(segmentos_swap); j++) {
                t_segmento_swap_info* reservado = list_get(segmentos_swap, j);
                devolver_bloques(reservado->bloques);
            }
            destruir_lista_segmentos_swap(segmentos_swap);
            list_destroy_and_destroy_elements(segmentos, free);
            free(key);
            pthread_mutex_unlock(&mutex_swap);
            return MEM_ERROR;
        }

        if (administracion_memoria_eliminar_segmento(pid, segmento->id) != MEM_OK) {
            restaurar_segmentos_copiados(pid,
                                         segmentos_swap,
                                         segmentos_copiados_y_liberados);
            for (int j = 0; j < list_size(segmentos_swap); j++) {
                t_segmento_swap_info* reservado = list_get(segmentos_swap, j);
                devolver_bloques(reservado->bloques);
            }
            destruir_lista_segmentos_swap(segmentos_swap);
            list_destroy_and_destroy_elements(segmentos, free);
            free(key);
            pthread_mutex_unlock(&mutex_swap);
            return MEM_ERROR;
        }

        segmentos_copiados_y_liberados++;
    }

    dictionary_put(dic_segmentos_suspendidos, key, segmentos_swap);
    list_destroy_and_destroy_elements(segmentos, free);
    free(key);
    pthread_mutex_unlock(&mutex_swap);
    return MEM_OK;
}

t_resultado_memoria swap_admin_desuspender_proceso(uint32_t pid) {
    pthread_mutex_lock(&mutex_swap);
    if (fd_swap == -1 || swap_block_size == 0) {
        pthread_mutex_unlock(&mutex_swap);
        return MEM_ERROR;
    }

    char* key = key_pid(pid);
    if (key == NULL) {
        pthread_mutex_unlock(&mutex_swap);
        return MEM_ERROR;
    }

    t_list* segmentos_swap = dictionary_get(dic_segmentos_suspendidos, key);
    if (segmentos_swap == NULL) {
        free(key);
        pthread_mutex_unlock(&mutex_swap);
        return MEM_ERROR;
    }

    uint32_t necesario = tamanio_total_segmentos_swap(segmentos_swap);
    if (administracion_memoria_espacio_libre() < necesario) {
        free(key);
        pthread_mutex_unlock(&mutex_swap);
        return MEM_OUT_OF_MEMORY;
    }

    t_list* creados = list_create();
    if (creados == NULL) {
        free(key);
        pthread_mutex_unlock(&mutex_swap);
        return MEM_ERROR;
    }

    for (int i = 0; i < list_size(segmentos_swap); i++) {
        t_segmento_swap_info* info = list_get(segmentos_swap, i);
        t_resultado_memoria resultado = administracion_memoria_crear_segmento(pid,
                                                                              info->id_segmento,
                                                                              info->tamanio);
        if (resultado != MEM_OK) {
            for (int j = 0; j < list_size(creados); j++) {
                uint32_t* id_creado = list_get(creados, j);
                administracion_memoria_eliminar_segmento(pid, *id_creado);
            }
            list_destroy_and_destroy_elements(creados, free);
            free(key);
            pthread_mutex_unlock(&mutex_swap);
            return resultado;
        }

        uint32_t* id_creado = uint32_heap(info->id_segmento);
        if (id_creado != NULL) {
            list_add(creados, id_creado);
        }
    }

    for (int i = 0; i < list_size(segmentos_swap); i++) {
        t_segmento_swap_info* info = list_get(segmentos_swap, i);
        if (restaurar_segmento_desde_swap(pid, info) != MEM_OK) {
            for (int j = 0; j < list_size(creados); j++) {
                uint32_t* id_creado = list_get(creados, j);
                administracion_memoria_eliminar_segmento(pid, *id_creado);
            }
            list_destroy_and_destroy_elements(creados, free);
            free(key);
            pthread_mutex_unlock(&mutex_swap);
            return MEM_ERROR;
        }
    }

    dictionary_remove(dic_segmentos_suspendidos, key);
    for (int i = 0; i < list_size(segmentos_swap); i++) {
        t_segmento_swap_info* info = list_get(segmentos_swap, i);
        devolver_bloques(info->bloques);
    }
    destruir_lista_segmentos_swap(segmentos_swap);
    list_destroy_and_destroy_elements(creados, free);
    free(key);
    pthread_mutex_unlock(&mutex_swap);
    return MEM_OK;
}

void swap_admin_liberar_proceso(uint32_t pid) {
    pthread_mutex_lock(&mutex_swap);
    char* key = key_pid(pid);
    if (key == NULL) {
        pthread_mutex_unlock(&mutex_swap);
        return;
    }

    t_list* segmentos_swap = dictionary_remove(dic_segmentos_suspendidos, key);
    if (segmentos_swap != NULL) {
        for (int i = 0; i < list_size(segmentos_swap); i++) {
            t_segmento_swap_info* info = list_get(segmentos_swap, i);
            devolver_bloques(info->bloques);
        }
        destruir_lista_segmentos_swap(segmentos_swap);
    }

    free(key);
    pthread_mutex_unlock(&mutex_swap);
}

bool swap_admin_proceso_suspendido(uint32_t pid) {
    pthread_mutex_lock(&mutex_swap);
    char* key = key_pid(pid);
    if (key == NULL) {
        pthread_mutex_unlock(&mutex_swap);
        return false;
    }
    bool suspendido = dictionary_get(dic_segmentos_suspendidos, key) != NULL;
    free(key);
    pthread_mutex_unlock(&mutex_swap);
    return suspendido;
}

t_resultado_memoria swap_admin_escribir_memoria_suspendida(uint32_t pid, uint32_t dir_logica, uint32_t tamanio, void* datos) {
    uint32_t num_segmento   = dir_logica / memoria_config.SEGMENT_MAX_SIZE;
    uint32_t desplazamiento = dir_logica % memoria_config.SEGMENT_MAX_SIZE;

    pthread_mutex_lock(&mutex_swap);
    if (fd_swap == -1 || swap_block_size == 0) {
        pthread_mutex_unlock(&mutex_swap);
        return MEM_ERROR;
    }

    char* key = key_pid(pid);
    if (key == NULL) {
        pthread_mutex_unlock(&mutex_swap);
        return MEM_ERROR;
    }

    t_list* segmentos_swap = dictionary_get(dic_segmentos_suspendidos, key);
    if (segmentos_swap == NULL) {
        free(key);
        pthread_mutex_unlock(&mutex_swap);
        return MEM_ERROR;
    }

    t_segmento_swap_info* info = NULL;
    for (int i = 0; i < list_size(segmentos_swap); i++) {
        t_segmento_swap_info* s = list_get(segmentos_swap, i);
        if (s->id_segmento == num_segmento) {
            info = s;
            break;
        }
    }

    if (info == NULL) {
        free(key);
        pthread_mutex_unlock(&mutex_swap);
        log_error(logger, "PID %u (suspendido): segmento %u inexistente", pid, num_segmento);
        return MEM_SEG_FAULT;
    }

    if (tamanio > UINT32_MAX - desplazamiento || desplazamiento + tamanio > info->tamanio) {
        free(key);
        pthread_mutex_unlock(&mutex_swap);
        log_error(logger, "PID %u (suspendido): acceso fuera de limite en segmento %u", pid, num_segmento);
        return MEM_SEG_FAULT;
    }

    void* bloque_buffer = malloc(swap_block_size > 0 ? swap_block_size : 1);
    if (bloque_buffer == NULL) {
        free(key);
        pthread_mutex_unlock(&mutex_swap);
        return MEM_ERROR;
    }

    uint32_t escritos = 0;
    while (escritos < tamanio) {
        uint32_t pos = desplazamiento + escritos;
        uint32_t block_idx = pos / swap_block_size;
        uint32_t block_offset = pos % swap_block_size;
        uint32_t tramo = swap_block_size - block_offset;
        if (tramo > (tamanio - escritos)) {
            tramo = tamanio - escritos;
        }

        if (block_idx >= (uint32_t) list_size(info->bloques)) {
            free(bloque_buffer);
            free(key);
            pthread_mutex_unlock(&mutex_swap);
            return MEM_SEG_FAULT;
        }

        uint32_t* bloque = list_get(info->bloques, block_idx);
        if (bloque == NULL) {
            free(bloque_buffer);
            free(key);
            pthread_mutex_unlock(&mutex_swap);
            return MEM_ERROR;
        }

        if (tramo < swap_block_size) {
            if (swap_leer_bloque(*bloque, bloque_buffer) != MEM_OK) {
                free(bloque_buffer);
                free(key);
                pthread_mutex_unlock(&mutex_swap);
                return MEM_ERROR;
            }
        }

        memcpy((char*)bloque_buffer + block_offset, (char*)datos + escritos, tramo);

        if (swap_escribir_bloque(*bloque, bloque_buffer) != MEM_OK) {
            free(bloque_buffer);
            free(key);
            pthread_mutex_unlock(&mutex_swap);
            return MEM_ERROR;
        }

        escritos += tramo;
    }

    log_info(logger, "## PID: %u - Escritura Swap - Dir. Fisica (bloque): %u - Tamaño: %u", pid, num_segmento, tamanio);

    free(bloque_buffer);
    free(key);
    pthread_mutex_unlock(&mutex_swap);
    return MEM_OK;
}

t_resultado_memoria swap_admin_leer_memoria_suspendida(uint32_t pid, uint32_t dir_logica, uint32_t tamanio, void* destino) {
    uint32_t num_segmento   = dir_logica / memoria_config.SEGMENT_MAX_SIZE;
    uint32_t desplazamiento = dir_logica % memoria_config.SEGMENT_MAX_SIZE;

    pthread_mutex_lock(&mutex_swap);
    if (fd_swap == -1 || swap_block_size == 0) {
        pthread_mutex_unlock(&mutex_swap);
        return MEM_ERROR;
    }

    char* key = key_pid(pid);
    if (key == NULL) {
        pthread_mutex_unlock(&mutex_swap);
        return MEM_ERROR;
    }

    t_list* segmentos_swap = dictionary_get(dic_segmentos_suspendidos, key);
    if (segmentos_swap == NULL) {
        free(key);
        pthread_mutex_unlock(&mutex_swap);
        return MEM_ERROR;
    }

    t_segmento_swap_info* info = NULL;
    for (int i = 0; i < list_size(segmentos_swap); i++) {
        t_segmento_swap_info* s = list_get(segmentos_swap, i);
        if (s->id_segmento == num_segmento) {
            info = s;
            break;
        }
    }

    if (info == NULL) {
        free(key);
        pthread_mutex_unlock(&mutex_swap);
        log_error(logger, "PID %u (suspendido): segmento %u inexistente", pid, num_segmento);
        return MEM_SEG_FAULT;
    }

    if (tamanio > UINT32_MAX - desplazamiento || desplazamiento + tamanio > info->tamanio) {
        free(key);
        pthread_mutex_unlock(&mutex_swap);
        log_error(logger, "PID %u (suspendido): acceso fuera de limite en segmento %u", pid, num_segmento);
        return MEM_SEG_FAULT;
    }

    void* bloque_buffer = malloc(swap_block_size > 0 ? swap_block_size : 1);
    if (bloque_buffer == NULL) {
        free(key);
        pthread_mutex_unlock(&mutex_swap);
        return MEM_ERROR;
    }

    uint32_t leidos = 0;
    while (leidos < tamanio) {
        uint32_t pos = desplazamiento + leidos;
        uint32_t block_idx = pos / swap_block_size;
        uint32_t block_offset = pos % swap_block_size;
        uint32_t tramo = swap_block_size - block_offset;
        if (tramo > (tamanio - leidos)) {
            tramo = tamanio - leidos;
        }

        if (block_idx >= (uint32_t) list_size(info->bloques)) {
            free(bloque_buffer);
            free(key);
            pthread_mutex_unlock(&mutex_swap);
            return MEM_SEG_FAULT;
        }

        uint32_t* bloque = list_get(info->bloques, block_idx);
        if (bloque == NULL) {
            free(bloque_buffer);
            free(key);
            pthread_mutex_unlock(&mutex_swap);
            return MEM_ERROR;
        }

        if (swap_leer_bloque(*bloque, bloque_buffer) != MEM_OK) {
            free(bloque_buffer);
            free(key);
            pthread_mutex_unlock(&mutex_swap);
            return MEM_ERROR;
        }

        memcpy((char*)destino + leidos, (char*)bloque_buffer + block_offset, tramo);
        leidos += tramo;
    }

    log_info(logger, "## PID: %u - Lectura Swap - Dir. Fisica (bloque): %u - Tamaño: %u", pid, num_segmento, tamanio);

    free(bloque_buffer);
    free(key);
    pthread_mutex_unlock(&mutex_swap);
    return MEM_OK;
}
