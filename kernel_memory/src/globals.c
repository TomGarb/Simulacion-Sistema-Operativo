#include "globals.h"
#include "configuracion.h"
#include "config_utils.h"
#include <stdlib.h>
#include <stdio.h>
#include <unistd.h>

t_log* logger = NULL;
uint32_t next_stick_id = 0;

int fd_kernel_scheduler = -1;
int fd_swap = -1;
uint32_t swap_block_size = 0;
uint32_t swap_total_size = 0;

t_dictionary* dic_archivos_scripts;
t_dictionary* dic_contextos;
t_dictionary* dic_tablas_segmentos;
t_list* list_huecos_libres;
t_list* list_sticks_conectados;
t_dictionary* dic_segmentos_suspendidos;
t_list* list_bloques_swap_libres;

pthread_mutex_t mutex_envio_scheduler;
pthread_mutex_t mutex_dic_archivos_scripts;
pthread_mutex_t mutex_dic_contextos;
pthread_mutex_t mutex_dic_tablas_segmentos;
pthread_mutex_t mutex_list_huecos_libres;
pthread_mutex_t mutex_list_sticks;
pthread_mutex_t mutex_swap;

/* Inicializa estructuras compartidas del modulo. */
void inicializar_globals(void) {
    logger = logger_crear("KERNEL_MEMORY", memoria_config.LOG_LEVEL);
    if (logger == NULL) {
        fprintf(stderr, "Error fatal: no se pudo crear el logger de KERNEL_MEMORY\n");
        exit(EXIT_FAILURE);
    }
    
    dic_archivos_scripts = dictionary_create();
    dic_contextos = dictionary_create();
    dic_tablas_segmentos = dictionary_create();
    list_huecos_libres = list_create();
    list_sticks_conectados = list_create();
    dic_segmentos_suspendidos = dictionary_create();
    list_bloques_swap_libres = list_create();

    pthread_mutex_init(&mutex_envio_scheduler, NULL);
    pthread_mutex_init(&mutex_dic_archivos_scripts, NULL);
    pthread_mutex_init(&mutex_dic_contextos, NULL);
    pthread_mutex_init(&mutex_dic_tablas_segmentos, NULL);
    pthread_mutex_init(&mutex_list_huecos_libres, NULL);
    pthread_mutex_init(&mutex_list_sticks, NULL);
    pthread_mutex_init(&mutex_swap, NULL);
}

static void liberar_stick_info(t_stick_km_info* info) {
    free(info->ip);
    free(info->puerto);
    if (info->fd_control != -1) {
        close(info->fd_control);
    }
    if (info->fd_operaciones != -1) {
        close(info->fd_operaciones);
    }
    free(info);
}

static void free_lista_str(void* elem) {
    t_list* ls = (t_list*)elem;
    list_destroy_and_destroy_elements(ls, free);
}

static void liberar_lista_segmentos(void* elem) {
    t_list* segmentos = (t_list*) elem;
    list_destroy_and_destroy_elements(segmentos, free);
}

static void liberar_segmento_swap_info(t_segmento_swap_info* info) {
    if (info == NULL) {
        return;
    }
    list_destroy_and_destroy_elements(info->bloques, free);
    free(info);
}

static void liberar_lista_segmentos_swap(void* elem) {
    t_list* segmentos = (t_list*) elem;
    list_destroy_and_destroy_elements(segmentos, (void(*)(void*)) liberar_segmento_swap_info);
}

/* Libera estructuras compartidas antes de cerrar. */
void liberar_globals(void) {
    if (fd_swap != -1) {
        close(fd_swap);
        fd_swap = -1;
    }

    if (dic_archivos_scripts != NULL) {
        dictionary_destroy_and_destroy_elements(dic_archivos_scripts, free_lista_str);
        dic_archivos_scripts = NULL;
    }
    if (dic_contextos != NULL) {
        dictionary_destroy_and_destroy_elements(dic_contextos, (void*)contexto_destruir);
        dic_contextos = NULL;
    }
    if (dic_tablas_segmentos != NULL) {
        dictionary_destroy_and_destroy_elements(dic_tablas_segmentos, liberar_lista_segmentos);
        dic_tablas_segmentos = NULL;
    }
    if (list_huecos_libres != NULL) {
        list_destroy_and_destroy_elements(list_huecos_libres, free);
        list_huecos_libres = NULL;
    }
    if (list_sticks_conectados != NULL) {
        list_destroy_and_destroy_elements(list_sticks_conectados, (void(*)(void*))liberar_stick_info);
        list_sticks_conectados = NULL;
    }
    if (dic_segmentos_suspendidos != NULL) {
        dictionary_destroy_and_destroy_elements(dic_segmentos_suspendidos, liberar_lista_segmentos_swap);
        dic_segmentos_suspendidos = NULL;
    }
    if (list_bloques_swap_libres != NULL) {
        list_destroy_and_destroy_elements(list_bloques_swap_libres, free);
        list_bloques_swap_libres = NULL;
    }

    pthread_mutex_destroy(&mutex_envio_scheduler);
    pthread_mutex_destroy(&mutex_dic_archivos_scripts);
    pthread_mutex_destroy(&mutex_dic_contextos);
    pthread_mutex_destroy(&mutex_dic_tablas_segmentos);
    pthread_mutex_destroy(&mutex_list_huecos_libres);
    pthread_mutex_destroy(&mutex_list_sticks);
    pthread_mutex_destroy(&mutex_swap);

    logger_destruir(logger);
    logger = NULL;
}
