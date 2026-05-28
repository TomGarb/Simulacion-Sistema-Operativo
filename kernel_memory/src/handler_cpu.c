#include "handler_cpu.h"
#include "globals.h"
#include "conexion.h"
#include "estructuras.h"
#include "configuracion.h"
#include <unistd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Atiende pedidos de una CPU conectada. */
void handler_cpu(int socket) {
    while (1) {
        t_paquete* paquete = recibir_paquete(socket);
        if (paquete == NULL) {
            log_warning(logger, "CPU desconectada");
            close(socket);
            break;
        }

        switch (paquete->codigo_operacion) {
            case OP_OBTENER_CONTEXTO: {
                uint32_t pid = buffer_leer_uint32(paquete->buffer);
                char str_pid[16];
                sprintf(str_pid, "%u", pid);

                pthread_mutex_lock(&mutex_dic_contextos);
                t_contexto* ctx = (t_contexto*) dictionary_get(dic_contextos, str_pid);
                
                pthread_mutex_lock(&mutex_dic_tablas_segmentos);
                t_list* global_segs = (t_list*) dictionary_get(dic_tablas_segmentos, str_pid);
                
                if (ctx && global_segs) {
                    list_clean_and_destroy_elements(ctx->tabla_segmentos, free);
                    for (int i = 0; i < list_size(global_segs); i++) {
                        t_segmento* original = list_get(global_segs, i);
                        t_segmento* copy = malloc(sizeof(t_segmento));
                        *copy = *original;
                        list_add(ctx->tabla_segmentos, copy);
                    }
                }

                uint32_t buf_size = 40; /* 36 bytes de registros + pid + 4 bytes de cantidad de segmentos */
                if (ctx) {
                    buf_size += list_size(ctx->tabla_segmentos) * 12;
                }
                t_buffer* resp_buf = buffer_crear(buf_size);

                if (ctx) {
                    buffer_agregar_contexto(resp_buf, ctx);
                } else {
                    t_contexto* empty_ctx = contexto_crear(pid);
                    buffer_agregar_contexto(resp_buf, empty_ctx);
                    contexto_destruir(empty_ctx);
                }
                
                pthread_mutex_unlock(&mutex_dic_tablas_segmentos);
                pthread_mutex_unlock(&mutex_dic_contextos);

                t_paquete* resp_paq = paquete_crear(OP_OBTENER_CONTEXTO, resp_buf);
                enviar_paquete(resp_paq, socket);
                paquete_destruir(resp_paq);
                break;
            }
            case OP_ACTUALIZAR_CONTEXTO: {
                t_contexto* new_ctx = buffer_leer_contexto(paquete->buffer);
                char str_pid[16];
                sprintf(str_pid, "%u", new_ctx->pid);

                pthread_mutex_lock(&mutex_dic_contextos);
                t_contexto* current_ctx = (t_contexto*) dictionary_get(dic_contextos, str_pid);
                if (current_ctx) {
                    current_ctx->registros = new_ctx->registros;
                }
                pthread_mutex_unlock(&mutex_dic_contextos);

                contexto_destruir(new_ctx);

                /* Por ahora no le contestamos nada a la CPU.
                 * Si en algun momento la CPU se queda esperando respuesta
                 * cuando manda esta operacion, hay que agregar un envio
                 * aca para desbloquearla. */
                break;
            }
            case OP_OBTENER_INSTRUCCION: {
                uint32_t pid = buffer_leer_uint32(paquete->buffer);
                uint32_t pc = buffer_leer_uint32(paquete->buffer);

                usleep(memoria_config.INSTRUCTION_DELAY * 1000); /* el delay viene en milisegundos, usleep espera microsegundos */

                char str_pid[16];
                sprintf(str_pid, "%u", pid);

                char* instruccion = "EXIT"; /* si el PC esta fuera de rango devolvemos EXIT por defecto */

                pthread_mutex_lock(&mutex_dic_archivos_scripts);
                t_list* lineas = (t_list*) dictionary_get(dic_archivos_scripts, str_pid);
                if (lineas && pc < list_size(lineas)) {
                    instruccion = (char*) list_get(lineas, pc);
                } else {
                    log_error(logger, "pc %u fuera del rango de instrucciones para PID %u", pc, pid);
                }
                pthread_mutex_unlock(&mutex_dic_archivos_scripts);

                log_info(logger, "## PID: %u - Obtener instrucción: %u - Instrucción: %s", pid, pc, instruccion);

                t_buffer* resp_buf = buffer_crear(sizeof(uint32_t) + strlen(instruccion));
                buffer_agregar_string(resp_buf, strlen(instruccion), (char*)instruccion);
                
                t_paquete* resp_paq = paquete_crear(OP_OBTENER_INSTRUCCION, resp_buf);
                enviar_paquete(resp_paq, socket);
                paquete_destruir(resp_paq);
                break;
            }
            case OP_OBTENER_STICKS: {
                pthread_mutex_lock(&mutex_list_sticks);
                uint32_t cantidad = (uint32_t)list_size(list_sticks_conectados);

                uint32_t buf_size = sizeof(uint32_t) * 2;
                for (int i = 0; i < (int)cantidad; i++) {
                    t_stick_km_info *s = list_get(list_sticks_conectados, i);
                    buf_size += sizeof(uint32_t) * 2
                              + sizeof(uint32_t) + strlen(s->ip)
                              + sizeof(uint32_t) + strlen(s->puerto);
                }

                t_buffer *resp_buf = buffer_crear(buf_size);
                buffer_agregar_uint32(resp_buf, memoria_config.SEGMENT_MAX_SIZE);
                buffer_agregar_uint32(resp_buf, cantidad);
                for (int i = 0; i < (int)cantidad; i++) {
                    t_stick_km_info *s = list_get(list_sticks_conectados, i);
                    buffer_agregar_uint32(resp_buf, s->stick_id);
                    buffer_agregar_uint32(resp_buf, s->tamanio);
                    buffer_agregar_string(resp_buf, strlen(s->ip), s->ip);
                    buffer_agregar_string(resp_buf, strlen(s->puerto), s->puerto);
                }
                pthread_mutex_unlock(&mutex_list_sticks);

                t_paquete *resp_paq = paquete_crear(OP_LISTA_STICKS, resp_buf);
                enviar_paquete(resp_paq, socket);
                paquete_destruir(resp_paq);
                break;
            }
            default:
                log_warning(logger, "Operacion desconocida de la CPU: %d", paquete->codigo_operacion);
                break;
        }

        paquete_destruir(paquete);
    }
}
