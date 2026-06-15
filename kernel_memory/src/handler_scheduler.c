
#include "handler_scheduler.h"
#include "globals.h"
#include "conexion.h"
#include "estructuras.h"
#include "configuracion.h"
#include "adm_memoria.h"
#include "traduccion.h"
#include <unistd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Envia al Scheduler el resultado de una operacion de memoria. */
static void enviar_resultado_memoria(int socket, t_resultado_memoria resultado) {
    t_buffer* resp_buf = buffer_crear(sizeof(uint32_t));
    buffer_agregar_uint32(resp_buf, (uint32_t) resultado);
    t_paquete* resp_paq = paquete_crear(OP_RESULTADO_OPERACION_MEMORIA, resp_buf);
    enviar_paquete(resp_paq, socket);
    paquete_destruir(resp_paq);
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

                char path_absoluto[512];
                snprintf(path_absoluto, sizeof(path_absoluto), "%s/%s", memoria_config.SCRIPTS_BASEPATH, script_path_rel);
                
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
                sprintf(str_pid, "%u", pid);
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
                sprintf(str_pid, "%u", pid);

                administracion_memoria_liberar_segmentos_proceso(pid);
                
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
                    enviar_paquete(resp_paq, socket);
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

                enviar_resultado_memoria(socket, resultado);
                break;
            }
            case OP_ELIMINAR_SEGMENTO: {
                uint32_t pid = buffer_leer_uint32(paquete->buffer);
                uint32_t id_segmento = buffer_leer_uint32(paquete->buffer);

                t_resultado_memoria resultado =
                    administracion_memoria_eliminar_segmento(pid, id_segmento);

                enviar_resultado_memoria(socket, resultado);
                break;
            }
            case OP_SUSPENDER_PROCESO: {
                uint32_t pid = buffer_leer_uint32(paquete->buffer);
                log_info(logger, "## PID: %u - Proceso suspendido", pid);
                enviar_resultado_memoria(socket, MEM_OK);
                break;
            }
            case OP_DESUSPENDER_PROCESO: {
                uint32_t pid = buffer_leer_uint32(paquete->buffer);
                log_info(logger, "## PID: %u - Proceso des-suspendido", pid);
                enviar_resultado_memoria(socket, MEM_OK);
                break;
            }
            case OP_MEMORIA_DISPONIBLE: {
                uint32_t libre = administracion_memoria_espacio_libre();
                t_buffer* resp_buf = buffer_crear(sizeof(uint32_t));
                buffer_agregar_uint32(resp_buf, libre);
                t_paquete* resp_paq = paquete_crear(OP_MEMORIA_DISPONIBLE, resp_buf);
                enviar_paquete(resp_paq, socket);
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
