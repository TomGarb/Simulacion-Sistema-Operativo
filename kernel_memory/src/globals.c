#include "globals.h"
#include "configuracion.h"
#include "config_utils.h"
#include <stdlib.h>
#include <unistd.h>

t_log* logger;
uint32_t next_stick_id = 0;

int fd_swap = -1;
uint32_t swap_block_size = 0;
uint32_t swap_total_size = 0;

t_dictionary* dic_archivos_scripts;
t_dictionary* dic_contextos;
t_dictionary* dic_tablas_segmentos;
t_list* list_huecos_libres;
t_list* list_sticks_conectados;

pthread_mutex_t mutex_dic_archivos_scripts;
pthread_mutex_t mutex_dic_contextos;
pthread_mutex_t mutex_dic_tablas_segmentos;
pthread_mutex_t mutex_list_huecos_libres;
pthread_mutex_t mutex_list_sticks;

/* Inicializa estructuras compartidas del modulo. */
void inicializar_globals(void) {
    logger = logger_crear("KERNEL_MEMORY", memoria_config.LOG_LEVEL);
    
    dic_archivos_scripts = dictionary_create();
    dic_contextos = dictionary_create();
    dic_tablas_segmentos = dictionary_create();
    list_huecos_libres = list_create();
    list_sticks_conectados = list_create();

    pthread_mutex_init(&mutex_dic_archivos_scripts, NULL);
    pthread_mutex_init(&mutex_dic_contextos, NULL);
    pthread_mutex_init(&mutex_dic_tablas_segmentos, NULL);
    pthread_mutex_init(&mutex_list_huecos_libres, NULL);
    pthread_mutex_init(&mutex_list_sticks, NULL);
}

static void liberar_stick_info(t_stick_km_info* info) {
    free(info->ip);
    free(info->puerto);
    if (info->fd_operaciones != -1) {
        close(info->fd_operaciones);
    }
    free(info);
}

static void free_lista_str(void* elem) {
    t_list* ls = (t_list*)elem;
    list_destroy_and_destroy_elements(ls, free);
}

/* Libera estructuras compartidas antes de cerrar. */
void liberar_globals(void) {
    dictionary_destroy_and_destroy_elements(dic_archivos_scripts, free_lista_str);
    dictionary_destroy_and_destroy_elements(dic_contextos, (void*)contexto_destruir);
    dictionary_destroy_and_destroy_elements(dic_tablas_segmentos, (void*)list_destroy);
    list_destroy_and_destroy_elements(list_huecos_libres, free);
    list_destroy_and_destroy_elements(list_sticks_conectados, (void(*)(void*))liberar_stick_info);

    pthread_mutex_destroy(&mutex_dic_archivos_scripts);
    pthread_mutex_destroy(&mutex_dic_contextos);
    pthread_mutex_destroy(&mutex_dic_tablas_segmentos);
    pthread_mutex_destroy(&mutex_list_huecos_libres);
    pthread_mutex_destroy(&mutex_list_sticks);

    logger_destruir(logger);
}
