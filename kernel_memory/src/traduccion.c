#include "traduccion.h"
#include "globals.h"
#include "configuracion.h"
#include "conexion.h"
#include "notificaciones_scheduler.h"
#include "swap_admin.h"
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
static t_resultado_memoria traducir_direccion(uint32_t pid,
                                              uint32_t dir_logica,
                                              uint32_t tamanio,
                                              uint32_t* dir_fisica) {
    uint32_t num_segmento   = dir_logica / memoria_config.SEGMENT_MAX_SIZE;
    uint32_t desplazamiento = dir_logica % memoria_config.SEGMENT_MAX_SIZE;

    char str_pid[16];
    snprintf(str_pid, sizeof(str_pid), "%u", pid);

    pthread_mutex_lock(&mutex_dic_tablas_segmentos);
    t_list* tabla = (t_list*) dictionary_get(dic_tablas_segmentos, str_pid);
    if (tabla == NULL) {
        pthread_mutex_unlock(&mutex_dic_tablas_segmentos);
        log_error(logger, "No existe tabla de segmentos para el PID %u", pid);
        return MEM_SEG_FAULT;
    }

    t_segmento* seg = buscar_segmento(tabla, num_segmento);
    if (seg == NULL) {
        pthread_mutex_unlock(&mutex_dic_tablas_segmentos);
        log_error(logger, "PID %u: segmento %u inexistente (SEG_FAULT)", pid, num_segmento);
        return MEM_SEG_FAULT;
    }

    /* El acceso no puede exceder el limite del segmento. */
    if (desplazamiento + tamanio > seg->tamanio) {
        pthread_mutex_unlock(&mutex_dic_tablas_segmentos);
        log_error(logger, "PID %u: acceso fuera de limite en segmento %u (SEG_FAULT)",
                  pid, num_segmento);
        return MEM_SEG_FAULT;
    }

    *dir_fisica = seg->base + desplazamiento;
    pthread_mutex_unlock(&mutex_dic_tablas_segmentos);
    return MEM_OK;
}

/* Localiza, para una direccion fisica global, el Memory Stick que la contiene.
 * Completa *fd, *base_local (offset dentro del stick) y *restante (bytes que
 * quedan hasta el final de ese stick). Retorna false si la direccion cae
 * fuera del espacio fisico conectado. */
static void marcar_stick_operaciones_fallido(uint32_t stick_id, int fd) {
    pthread_mutex_lock(&mutex_list_sticks);
    for (int i = 0; i < list_size(list_sticks_conectados); i++) {
        t_stick_km_info* s = list_get(list_sticks_conectados, i);
        if (s->stick_id == stick_id) {
            if (s->fd_operaciones == fd) {
                s->fd_operaciones = -1;
            }
            break;
        }
    }
    pthread_mutex_unlock(&mutex_list_sticks);

    if (fd != -1) {
        close(fd);
    }
    scheduler_notificar_corrupcion_memoria();
}

static bool localizar_stick(uint32_t dir_global, int* fd, uint32_t* stick_id, uint32_t* base_local,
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
                    scheduler_notificar_corrupcion_memoria();
                    return false;
                }
                s->fd_operaciones = nuevo_fd;
            }
            *fd         = s->fd_operaciones;
            *stick_id   = s->stick_id;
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
static t_resultado_memoria escribir_en_stick(int fd, uint32_t stick_id, uint32_t dir_local,
                                             void* datos, uint32_t tamanio) {
    t_buffer* buf = buffer_crear(sizeof(uint32_t) * 2 + tamanio);
    buffer_agregar_uint32(buf, dir_local);
    buffer_agregar_uint32(buf, tamanio);
    buffer_agregar(buf, datos, tamanio);

    t_paquete* paq = paquete_crear(OP_ESCRIBIR_FISICO, buf);
    enviar_paquete(paq, fd);
    paquete_destruir(paq);

    t_paquete* resp = recibir_paquete(fd);
    if (resp == NULL ||
        resp->codigo_operacion != OP_ESCRIBIR_FISICO_OK ||
        resp->buffer == NULL ||
        resp->buffer->size < sizeof(uint32_t)) {
        log_error(logger, "Memory Stick no respondio a la escritura");
        if (resp != NULL) paquete_destruir(resp);
        marcar_stick_operaciones_fallido(stick_id, fd);
        return MEM_ERROR;
    }
    uint32_t res = buffer_leer_uint32(resp->buffer);
    paquete_destruir(resp);

    return (t_resultado_memoria) res;
}

/* Lee un tramo (que cabe entero en un unico stick) del Memory Stick hacia
 * 'destino'. Retorna MEM_OK o MEM_ERROR. */
static t_resultado_memoria leer_de_stick(int fd, uint32_t stick_id, uint32_t dir_local,
                                         void* destino, uint32_t tamanio) {
    t_buffer* buf = buffer_crear(sizeof(uint32_t) * 2);
    buffer_agregar_uint32(buf, dir_local);
    buffer_agregar_uint32(buf, tamanio);

    t_paquete* paq = paquete_crear(OP_LEER_FISICO, buf);
    enviar_paquete(paq, fd);
    paquete_destruir(paq);

    t_paquete* resp = recibir_paquete(fd);
    if (resp == NULL ||
        resp->codigo_operacion != OP_LEER_FISICO_OK ||
        resp->buffer == NULL ||
        resp->buffer->size < tamanio) {
        log_error(logger, "Memory Stick no respondio correctamente a la lectura");
        if (resp != NULL) paquete_destruir(resp);
        marcar_stick_operaciones_fallido(stick_id, fd);
        return MEM_ERROR;
    }
    memcpy(destino, resp->buffer->stream, tamanio);
    paquete_destruir(resp);

    return MEM_OK;
}

t_resultado_memoria traduccion_escribir(uint32_t pid, uint32_t dir_logica,
                                        uint32_t tamanio, void* datos) {
    if (swap_admin_proceso_suspendido(pid)) {
        return swap_admin_escribir_memoria_suspendida(pid, dir_logica, tamanio, datos);
    }

    uint32_t dir_fisica;
    t_resultado_memoria resultado_traduccion =
        traducir_direccion(pid, dir_logica, tamanio, &dir_fisica);
    if (resultado_traduccion != MEM_OK) {
        return resultado_traduccion;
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
        uint32_t stick_id, base_local, restante;
        if (!localizar_stick(dir_fisica + escritos, &fd, &stick_id, &base_local, &restante)) {
            log_error(logger, "Direccion fisica %u fuera de rango", dir_fisica + escritos);
            return MEM_ERROR;
        }

        uint32_t tramo = (tamanio - escritos < restante) ? (tamanio - escritos) : restante;
        t_resultado_memoria r = escribir_en_stick(fd, stick_id, base_local,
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

    if (swap_admin_proceso_suspendido(pid)) {
        void* datos = malloc(tamanio > 0 ? tamanio : 1);
        if (datos == NULL) {
            return salida;
        }
        t_resultado_memoria res = swap_admin_leer_memoria_suspendida(pid, dir_logica, tamanio, datos);
        if (res == MEM_OK) {
            salida.resultado = MEM_OK;
            salida.datos     = datos;
            salida.tamanio   = tamanio;
        } else {
            salida.resultado = res;
            free(datos);
        }
        return salida;
    }

    uint32_t dir_fisica;
    t_resultado_memoria resultado_traduccion =
        traducir_direccion(pid, dir_logica, tamanio, &dir_fisica);
    if (resultado_traduccion != MEM_OK) {
        salida.resultado = resultado_traduccion;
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
        uint32_t stick_id, base_local, restante;
        if (!localizar_stick(dir_fisica + leidos, &fd, &stick_id, &base_local, &restante)) {
            log_error(logger, "Direccion fisica %u fuera de rango", dir_fisica + leidos);
            return MEM_ERROR;
        }

        uint32_t tramo = (tamanio - leidos < restante) ? (tamanio - leidos) : restante;
        if (leer_de_stick(fd, stick_id, base_local, (char*)destino + leidos, tramo) != MEM_OK) {
            return MEM_ERROR;
        }
        leidos += tramo;
    }

    return MEM_OK;
}
