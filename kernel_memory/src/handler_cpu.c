#include "handler_cpu.h"
#include "globals.h"
#include "conexion.h"
#include "estructuras.h"
#include "configuracion.h"
#include <unistd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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
                t_buffer* resp_buf = buffer_crear(sizeof(t_contexto));
                if (ctx) {
                    buffer_agregar_contexto(resp_buf, ctx);
                } else {
                    t_contexto* empty_ctx = contexto_crear(pid);
                    buffer_agregar_contexto(resp_buf, empty_ctx);
                    contexto_destruir(empty_ctx);
                }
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
                
                // Usually an empty response for synchronization is nice but docs may just send an OK if needed. 
                // We'll leave it as a one-way update unless issues arise.
                break;
            }
            case OP_OBTENER_INSTRUCCION: {
                uint32_t pid = buffer_leer_uint32(paquete->buffer);
                uint32_t pc = buffer_leer_uint32(paquete->buffer);

                usleep(memoria_config.INSTRUCTION_DELAY * 1000); // INSTRUCTION_DELAY is in ms

                char str_pid[16];
                sprintf(str_pid, "%u", pid);

                char* instruccion = "EXIT"; // Default to EXIT if invalid

                pthread_mutex_lock(&mutex_dic_archivos_scripts);
                t_list* lineas = (t_list*) dictionary_get(dic_archivos_scripts, str_pid);
                if (lineas && pc < list_size(lineas)) {
                    instruccion = (char*) list_get(lineas, pc);
                } else {
                    log_error(logger, "pc %u fuera del rango de instrucciones para PID %u", pc, pid);
                }
                pthread_mutex_unlock(&mutex_dic_archivos_scripts);

                log_info(logger, "Instruccion obtenida (PID %u): %s", pid, instruccion); // Log obligatorio

                t_buffer* resp_buf = buffer_crear(sizeof(uint32_t) + strlen(instruccion));
                buffer_agregar_string(resp_buf, strlen(instruccion), (char*)instruccion);
                
                t_paquete* resp_paq = paquete_crear(OP_OBTENER_INSTRUCCION, resp_buf);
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
