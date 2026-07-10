
#include "handler_scheduler.h"
#include "globals.h"
#include "conexion.h"
#include "estructuras.h"
#include "configuracion.h"
#include "adm_memoria.h"
#include "traduccion.h"
#include "notificaciones_scheduler.h"
#include "swap_admin.h"
#include <limits.h>
#include <stdbool.h>
#include <unistd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void enviar_paquete_scheduler_seguro(int socket, t_paquete* paquete) {
    pthread_mutex_lock(&mutex_envio_scheduler);
    enviar_paquete(paquete, socket);
    pthread_mutex_unlock(&mutex_envio_scheduler);
}

/* Envia al Scheduler el resultado de una operacion de memoria. */
static void enviar_resultado_memoria(int socket, t_resultado_memoria resultado) {
    t_buffer* resp_buf = buffer_crear(sizeof(uint32_t));
    buffer_agregar_uint32(resp_buf, (uint32_t) resultado);
    t_paquete* resp_paq = paquete_crear(OP_RESULTADO_OPERACION_MEMORIA, resp_buf);
    enviar_paquete_scheduler_seguro(socket, resp_paq);
    paquete_destruir(resp_paq);
}

static bool construir_path_script_seguro(const char* script_path_rel,
                                         char* destino,
                                         size_t destino_size) {
    if (script_path_rel == NULL || script_path_rel[0] == '\0' || script_path_rel[0] == '/') {
        return false;
    }

    char path_base_real[PATH_MAX];
    char path_script[PATH_MAX];
    char path_script_real[PATH_MAX];

    if (realpath(memoria_config.SCRIPTS_BASEPATH, path_base_real) == NULL) {
        return false;
    }

    int escritos = snprintf(path_script,
                            sizeof(path_script),
                            "%s/%s",
                            path_base_real,
                            script_path_rel);
    if (escritos < 0 || (size_t) escritos >= sizeof(path_script)) {
        return false;
    }

    if (realpath(path_script, path_script_real) == NULL) {
        return false;
    }

    size_t base_len = strlen(path_base_real);
    bool dentro_base = strncmp(path_script_real, path_base_real, base_len) == 0 &&
                       (path_script_real[base_len] == '/' || path_script_real[base_len] == '\0');
    if (!dentro_base || strlen(path_script_real) + 1 > destino_size) {
        return false;
    }

    snprintf(destino, destino_size, "%s", path_script_real);
    return true;
}

static bool esperar_confirmacion_compactacion(int socket) {
    while (1) {
        t_paquete* paquete = recibir_paquete(socket);
        if (paquete == NULL) {
            return false;
        }

        bool confirmado = paquete->codigo_operacion == OP_CONFIRMAR_DESALOJO_COMPACTACION;
        if (!confirmado) {
            log_warning(logger,
                        "Operacion inesperada durante compactacion: %d",
                        paquete->codigo_operacion);
        }
        paquete_destruir(paquete);

        if (confirmado) {
            return true;
        }
    }
}

static t_resultado_memoria compactar_y_reintentar_segmento(int socket,
                                                           uint32_t pid,
                                                           uint32_t id_segmento,
                                                           uint32_t tamanio) {
    scheduler_notificar_pedido_compactacion();
    if (!esperar_confirmacion_compactacion(socket)) {
        return MEM_ERROR;
    }

    log_info(logger, "## Inicio de compactación");
    t_resultado_memoria resultado = administracion_memoria_compactar();
    log_info(logger, "## Fin de compactación");
    scheduler_notificar_fin_compactacion();

    if (resultado != MEM_OK) {
        return resultado;
    }

    return administracion_memoria_crear_segmento(pid, id_segmento, tamanio);
}

/* Atiende pedidos del Kernel Scheduler. */
void handler_scheduler(int socket) {
    while (1) {
        t_paquete* paquete = recibir_paquete(socket);
        if (paquete == NULL) {
            log_warning(logger, "Kernel Scheduler desconectado");
            close(socket);
            break;
        }

        switch (paquete->codigo_operacion) {
            case OP_CREAR_PROCESO: {
                uint32_t pid = buffer_leer_uint32(paquete->buffer);
                uint32_t len;
                char* script_path_rel = buffer_leer_string(paquete->buffer, &len);

                char path_absoluto[PATH_MAX];
                bool path_valido = construir_path_script_seguro(script_path_rel,
                                                                path_absoluto,
                                                                sizeof(path_absoluto));
                if (!path_valido) {
                    log_error(logger, "Script inexistente o fuera de SCRIPTS_BASEPATH: %s",
                              script_path_rel != NULL ? script_path_rel : "(null)");
                    enviar_resultado_memoria(socket, MEM_ERROR);
                    free(script_path_rel);
                    break;
                }
                
                t_list* lineas_script = list_create();
                FILE* file = fopen(path_absoluto, "r");
                if (file) {
                    char buffer[256];
                    while (fgets(buffer, sizeof(buffer), file)) {
                        buffer[strcspn(buffer, "\r\n")] = 0; // Quitar salto de linea
                        list_add(lineas_script, strdup(buffer));
                    }
                    fclose(file);
                } else {
                    log_error(logger, "Script inexistente o fuera de SCRIPTS_BASEPATH: %s", path_absoluto);
                    list_destroy(lineas_script);
                    enviar_resultado_memoria(socket, MEM_ERROR);
                    free(script_path_rel);
                    break;
                }

                log_info(logger, "## PID: %u - Proceso Creado", pid);

                pthread_mutex_lock(&mutex_dic_archivos_scripts);
                char str_pid[16];
                snprintf(str_pid, sizeof(str_pid), "%u", pid);
                dictionary_put(dic_archivos_scripts, str_pid, lineas_script);
                pthread_mutex_unlock(&mutex_dic_archivos_scripts);

                t_contexto* ctx = contexto_crear(pid);
                pthread_mutex_lock(&mutex_dic_contextos);
                dictionary_put(dic_contextos, str_pid, ctx);
                pthread_mutex_unlock(&mutex_dic_contextos);

                t_list* tabla_segmentos = list_create();
                pthread_mutex_lock(&mutex_dic_tablas_segmentos);
                dictionary_put(dic_tablas_segmentos, str_pid, tabla_segmentos);
                pthread_mutex_unlock(&mutex_dic_tablas_segmentos);

                free(script_path_rel);
                enviar_resultado_memoria(socket, MEM_OK);
                break;
            }
            case OP_FINALIZAR_PROCESO: {
                uint32_t pid = buffer_leer_uint32(paquete->buffer);
                char str_pid[16];
                snprintf(str_pid, sizeof(str_pid), "%u", pid);

                t_resultado_memoria resultado_liberacion =
                    administracion_memoria_liberar_segmentos_proceso(pid);
                swap_admin_liberar_proceso(pid);
                
                pthread_mutex_lock(&mutex_dic_contextos);
                t_contexto* ctx = (t_contexto*) dictionary_remove(dic_contextos, str_pid);
                if (ctx) contexto_destruir(ctx);
                pthread_mutex_unlock(&mutex_dic_contextos);

                pthread_mutex_lock(&mutex_dic_archivos_scripts);
                t_list* lineas = (t_list*) dictionary_remove(dic_archivos_scripts, str_pid);
                if (lineas) list_destroy_and_destroy_elements(lineas, free);
                pthread_mutex_unlock(&mutex_dic_archivos_scripts);

                pthread_mutex_lock(&mutex_dic_tablas_segmentos);
                t_list* segs = (t_list*) dictionary_remove(dic_tablas_segmentos, str_pid);
                if (segs) list_destroy_and_destroy_elements(segs, free);
                pthread_mutex_unlock(&mutex_dic_tablas_segmentos);

                if (resultado_liberacion == MEM_OK) {
                    log_info(logger, "## PID: %u - Proceso Finalizado - Recursos liberados", pid);
                } else {
                    log_warning(logger, "## PID: %u - Proceso Finalizado - Sin tabla de segmentos para liberar", pid);
                }

                scheduler_notificar_memoria_disponible();
                break;
            }
            case OP_LEER_MEMORIA: {
                uint32_t pid = buffer_leer_uint32(paquete->buffer);
                uint32_t direccion = buffer_leer_uint32(paquete->buffer);
                uint32_t tamanio = buffer_leer_uint32(paquete->buffer);

                t_lectura_usuario lectura = traduccion_leer(pid, direccion, tamanio);

                if (lectura.resultado == MEM_OK) {
                    /* Respondemos con los bytes leidos. */
                    t_buffer* resp_buf = buffer_crear(sizeof(uint32_t) + lectura.tamanio);
                    buffer_agregar_string(resp_buf, lectura.tamanio, (char*) lectura.datos);
                    t_paquete* resp_paq = paquete_crear(OP_LEER_MEMORIA, resp_buf);
                    enviar_paquete_scheduler_seguro(socket, resp_paq);
                    paquete_destruir(resp_paq);
                    free(lectura.datos);
                } else {
                    /* Ante error de traduccion (SEG_FAULT u otro), avisamos al
                     * Scheduler con el codigo de resultado correspondiente. */
                    enviar_resultado_memoria(socket, lectura.resultado);
                }
                break;
            }
            case OP_ESCRIBIR_MEMORIA: {
                uint32_t pid = buffer_leer_uint32(paquete->buffer);
                uint32_t direccion = buffer_leer_uint32(paquete->buffer);
                uint32_t tamanio = buffer_leer_uint32(paquete->buffer);
                void* datos = malloc(tamanio > 0 ? tamanio : 1);
                if (datos != NULL && tamanio > 0) {
                    buffer_leer(paquete->buffer, datos, tamanio);
                }

                t_resultado_memoria resultado =
                    datos != NULL ? traduccion_escribir(pid, direccion, tamanio, datos) : MEM_ERROR;

                free(datos);
                enviar_resultado_memoria(socket, resultado);
                break;
            }
            case OP_CREAR_SEGMENTO: {
                uint32_t pid = buffer_leer_uint32(paquete->buffer);
                uint32_t id_segmento = buffer_leer_uint32(paquete->buffer);
                uint32_t tamanio = buffer_leer_uint32(paquete->buffer);

                t_resultado_memoria resultado =
                    administracion_memoria_crear_segmento(pid, id_segmento, tamanio);
                if (resultado == MEM_REQUIERE_COMPACTACION) {
                    resultado = compactar_y_reintentar_segmento(socket,
                                                                pid,
                                                                id_segmento,
                                                                tamanio);
                }

                enviar_resultado_memoria(socket, resultado);
                break;
            }
            case OP_ELIMINAR_SEGMENTO: {
                uint32_t pid = buffer_leer_uint32(paquete->buffer);
                uint32_t id_segmento = buffer_leer_uint32(paquete->buffer);

                t_resultado_memoria resultado =
                    administracion_memoria_eliminar_segmento(pid, id_segmento);

                enviar_resultado_memoria(socket, resultado);
                if (resultado == MEM_OK) {
                    scheduler_notificar_memoria_disponible();
                }
                break;
            }
            case OP_SUSPENDER_PROCESO: {
                uint32_t pid = buffer_leer_uint32(paquete->buffer);
                t_resultado_memoria resultado = swap_admin_suspender_proceso(pid);
                if (resultado == MEM_OK) {
                    log_info(logger, "## PID: %u - Proceso suspendido", pid);
                    scheduler_notificar_memoria_disponible();
                }
                enviar_resultado_memoria(socket, resultado);
                break;
            }
            case OP_DESUSPENDER_PROCESO: {
                uint32_t pid = buffer_leer_uint32(paquete->buffer);
                t_resultado_memoria resultado = swap_admin_desuspender_proceso(pid);
                if (resultado == MEM_OK) {
                    log_info(logger, "## PID: %u - Proceso des-suspendido", pid);
                }
                enviar_resultado_memoria(socket, resultado);
                break;
            }
            case OP_MEMORIA_DISPONIBLE: {
                uint32_t libre = administracion_memoria_espacio_libre();
                t_buffer* resp_buf = buffer_crear(sizeof(uint32_t));
                buffer_agregar_uint32(resp_buf, libre);
                t_paquete* resp_paq = paquete_crear(OP_MEMORIA_DISPONIBLE, resp_buf);
                enviar_paquete_scheduler_seguro(socket, resp_paq);
                paquete_destruir(resp_paq);
                break;
            }
            default:
                log_warning(logger, "Operacion desconocida del Scheduler: %d", paquete->codigo_operacion);
                break;
        }

        paquete_destruir(paquete);
    }
}
