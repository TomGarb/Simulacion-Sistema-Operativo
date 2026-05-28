#include "traduccion.h"
#include "globals.h"
#include "configuracion.h"
#include "conexion.h"
#include <commons/collections/list.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

/* --- Contrato de payload acordado con el modulo Memory Stick ---
 *
 * OP_ESCRIBIR_FISICO  : [uint32 dir_fisica_local][uint32 tamanio][tamanio bytes]
 *                       respuesta: OP_ESCRIBIR_FISICO con [uint32 resultado]
 * OP_LEER_FISICO      : [uint32 dir_fisica_local][uint32 tamanio]
 *                       respuesta: OP_LEER_FISICO con [tamanio bytes]
 *
 * Las direcciones que recibe el Memory Stick son locales: arrancan en 0
 * para cada stick, tal como indica el enunciado. El reparto entre sticks y
 * la traduccion de la direccion global a local es responsabilidad del
 * Kernel Memory (este archivo). */

/* Busca un segmento por id en la tabla del PID.
 * El caller debe tener tomado mutex_dic_tablas_segmentos. */
static t_segmento* buscar_segmento(t_list* tabla, uint32_t id_segmento) {
    for (int i = 0; i < list_size(tabla); i++) {
        t_segmento* s = list_get(tabla, i);
        if (s->id == id_segmento) {
            return s;
        }
    }
    return NULL;
}

/* Traduce una direccion logica del Proceso a una direccion fisica global.
 * Devuelve true si la traduccion es valida (sin Segmentation Fault).
 * Completa *dir_fisica con la direccion fisica global resultante. */
static bool traducir_direccion(uint32_t pid, uint32_t dir_logica, uint32_t tamanio,
                               uint32_t* dir_fisica) {
    uint32_t num_segmento   = dir_logica / memoria_config.SEGMENT_MAX_SIZE;
    uint32_t desplazamiento = dir_logica % memoria_config.SEGMENT_MAX_SIZE;

    char str_pid[16];
    sprintf(str_pid, "%u", pid);

    pthread_mutex_lock(&mutex_dic_tablas_segmentos);
    t_list* tabla = (t_list*) dictionary_get(dic_tablas_segmentos, str_pid);
    if (tabla == NULL) {
        pthread_mutex_unlock(&mutex_dic_tablas_segmentos);
        log_error(logger, "No existe tabla de segmentos para el PID %u", pid);
        return false;
    }

    t_segmento* seg = buscar_segmento(tabla, num_segmento);
    if (seg == NULL) {
        pthread_mutex_unlock(&mutex_dic_tablas_segmentos);
        log_error(logger, "PID %u: segmento %u inexistente (SEG_FAULT)", pid, num_segmento);
        return false;
    }

    /* El acceso no puede exceder el limite del segmento. */
    if (desplazamiento + tamanio > seg->tamanio) {
        pthread_mutex_unlock(&mutex_dic_tablas_segmentos);
        log_error(logger, "PID %u: acceso fuera de limite en segmento %u (SEG_FAULT)",
                  pid, num_segmento);
        return false;
    }

    *dir_fisica = seg->base + desplazamiento;
    pthread_mutex_unlock(&mutex_dic_tablas_segmentos);
    return true;
}

/* Localiza, para una direccion fisica global, el Memory Stick que la contiene.
 * Completa *fd, *base_local (offset dentro del stick) y *restante (bytes que
 * quedan hasta el final de ese stick). Retorna false si la direccion cae
 * fuera del espacio fisico conectado. */
static bool localizar_stick(uint32_t dir_global, int* fd, uint32_t* base_local,
                            uint32_t* restante) {
    uint32_t acumulado = 0;

    pthread_mutex_lock(&mutex_list_sticks);
    for (int i = 0; i < list_size(list_sticks_conectados); i++) {
        t_stick_km_info* s = list_get(list_sticks_conectados, i);
        if (dir_global < acumulado + s->tamanio) {
            if (s->fd_operaciones == -1) {
                int nuevo_fd = conectar_a_servidor(s->ip, s->puerto);
                if (nuevo_fd == -1 || handshake_enviar(nuevo_fd, MODULO_KERNEL_MEMORY) == -1) {
                    if (nuevo_fd != -1) {
                        close(nuevo_fd);
                    }
                    pthread_mutex_unlock(&mutex_list_sticks);
                    log_error(logger, "No se pudo conectar al Memory Stick %u para operaciones", s->stick_id);
                    return false;
                }
                s->fd_operaciones = nuevo_fd;
            }
            *fd         = s->fd_operaciones;
            *base_local = dir_global - acumulado;
            *restante   = s->tamanio - *base_local;
            pthread_mutex_unlock(&mutex_list_sticks);
            return true;
        }
        acumulado += s->tamanio;
    }
    pthread_mutex_unlock(&mutex_list_sticks);
    return false;
}

/* Escribe un tramo (que cabe entero en un unico stick) en el Memory Stick. */
static t_resultado_memoria escribir_en_stick(int fd, uint32_t dir_local,
                                             void* datos, uint32_t tamanio) {
    t_buffer* buf = buffer_crear(sizeof(uint32_t) * 2 + tamanio);
    buffer_agregar_uint32(buf, dir_local);
    buffer_agregar_uint32(buf, tamanio);
    buffer_agregar(buf, datos, tamanio);

    t_paquete* paq = paquete_crear(OP_ESCRIBIR_FISICO, buf);
    enviar_paquete(paq, fd);
    paquete_destruir(paq);

    t_paquete* resp = recibir_paquete(fd);
    if (resp == NULL) {
        log_error(logger, "Memory Stick no respondio a la escritura");
        return MEM_ERROR;
    }
    uint32_t res = buffer_leer_uint32(resp->buffer);
    paquete_destruir(resp);

    return (t_resultado_memoria) res;
}

/* Lee un tramo (que cabe entero en un unico stick) del Memory Stick hacia
 * 'destino'. Retorna MEM_OK o MEM_ERROR. */
static t_resultado_memoria leer_de_stick(int fd, uint32_t dir_local,
                                         void* destino, uint32_t tamanio) {
    t_buffer* buf = buffer_crear(sizeof(uint32_t) * 2);
    buffer_agregar_uint32(buf, dir_local);
    buffer_agregar_uint32(buf, tamanio);

    t_paquete* paq = paquete_crear(OP_LEER_FISICO, buf);
    enviar_paquete(paq, fd);
    paquete_destruir(paq);

    t_paquete* resp = recibir_paquete(fd);
    if (resp == NULL || resp->buffer->size < tamanio) {
        log_error(logger, "Memory Stick no respondio correctamente a la lectura");
        if (resp != NULL) paquete_destruir(resp);
        return MEM_ERROR;
    }
    memcpy(destino, resp->buffer->stream, tamanio);
    paquete_destruir(resp);

    return MEM_OK;
}

t_resultado_memoria traduccion_escribir(uint32_t pid, uint32_t dir_logica,
                                        uint32_t tamanio, void* datos) {
    uint32_t dir_fisica;
    if (!traducir_direccion(pid, dir_logica, tamanio, &dir_fisica)) {
        return MEM_ERROR;
    }

    log_info(logger, "## PID: %u - Escritura - Dir. Física: %u - Tamaño: %u",
             pid, dir_fisica, tamanio);

    return traduccion_escribir_fisico(dir_fisica, tamanio, datos);
}

t_resultado_memoria traduccion_escribir_fisico(uint32_t dir_fisica,
                                               uint32_t tamanio,
                                               void* datos) {
    uint32_t escritos = 0;
    while (escritos < tamanio) {
        int fd;
        uint32_t base_local, restante;
        if (!localizar_stick(dir_fisica + escritos, &fd, &base_local, &restante)) {
            log_error(logger, "Direccion fisica %u fuera de rango", dir_fisica + escritos);
            return MEM_ERROR;
        }

        uint32_t tramo = (tamanio - escritos < restante) ? (tamanio - escritos) : restante;
        t_resultado_memoria r = escribir_en_stick(fd, base_local,
                                                  (char*)datos + escritos, tramo);
        if (r != MEM_OK) {
            return r;
        }
        escritos += tramo;
    }

    return MEM_OK;
}

t_lectura_usuario traduccion_leer(uint32_t pid, uint32_t dir_logica, uint32_t tamanio) {
    t_lectura_usuario salida = { .resultado = MEM_ERROR, .datos = NULL, .tamanio = 0 };

    uint32_t dir_fisica;
    if (!traducir_direccion(pid, dir_logica, tamanio, &dir_fisica)) {
        return salida;
    }

    log_info(logger, "## PID: %u - Lectura - Dir. Física: %u - Tamaño: %u",
             pid, dir_fisica, tamanio);

    void* datos = malloc(tamanio > 0 ? tamanio : 1);
    if (datos == NULL) {
        return salida;
    }

    if (traduccion_leer_fisico(dir_fisica, tamanio, datos) != MEM_OK) {
        free(datos);
        return salida;
    }

    salida.resultado = MEM_OK;
    salida.datos     = datos;
    salida.tamanio   = tamanio;
    return salida;
}

t_resultado_memoria traduccion_leer_fisico(uint32_t dir_fisica,
                                           uint32_t tamanio,
                                           void* destino) {
    uint32_t leidos = 0;
    while (leidos < tamanio) {
        int fd;
        uint32_t base_local, restante;
        if (!localizar_stick(dir_fisica + leidos, &fd, &base_local, &restante)) {
            log_error(logger, "Direccion fisica %u fuera de rango", dir_fisica + leidos);
            return MEM_ERROR;
        }

        uint32_t tramo = (tamanio - leidos < restante) ? (tamanio - leidos) : restante;
        if (leer_de_stick(fd, base_local, (char*)destino + leidos, tramo) != MEM_OK) {
            return MEM_ERROR;
        }
        leidos += tramo;
    }

    return MEM_OK;
}
