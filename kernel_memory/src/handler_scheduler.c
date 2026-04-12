#include "handler_scheduler.h"
#include "globals.h"
#include "conexion.h"
#include "estructuras.h"
#include "configuracion.h"
#include <unistd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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
                
                log_info(logger, "Proceso creado (PID: %d)", pid); // Log obligatorio

                t_list* lineas_script = list_create();
                FILE* file = fopen(path_absoluto, "r");
                if (file) {
                    char buffer[256];
                    while (fgets(buffer, sizeof(buffer), file)) {
                        buffer[strcspn(buffer, "\r\n")] = 0; // Strip newline
                        list_add(lineas_script, strdup(buffer));
                    }
                    fclose(file);
                } else {
                    log_error(logger, "Script inexistente o fuera de SCRIPTS_BASEPATH: %s", path_absoluto);
                }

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
                break;
            }
            case OP_FINALIZAR_PROCESO: {
                uint32_t pid = buffer_leer_uint32(paquete->buffer);
                char str_pid[16];
                sprintf(str_pid, "%u", pid);
                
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
            default:
                log_warning(logger, "Operacion desconocida del Scheduler: %d", paquete->codigo_operacion);
                break;
        }

        paquete_destruir(paquete);
    }
}
