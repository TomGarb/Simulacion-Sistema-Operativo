#ifndef GLOBALS_H_
#define GLOBALS_H_

#include <commons/log.h>
#include <commons/collections/dictionary.h>
#include <commons/collections/list.h>
#include <pthread.h>
#include "estructuras.h"
#include <stdint.h>

typedef struct {
    uint32_t stick_id;
    uint32_t tamanio;
    char*    ip;
    char*    puerto;
    int      fd_control;
    int      fd_operaciones;
} t_stick_km_info;

typedef struct {
    uint32_t id_segmento;
    uint32_t tamanio;
    t_list*  bloques;
} t_segmento_swap_info;

extern t_log* logger;
extern uint32_t next_stick_id;

extern int fd_kernel_scheduler;
extern int fd_swap;
extern uint32_t swap_block_size;
extern uint32_t swap_total_size;

// Estructuras administrativas
extern t_dictionary* dic_archivos_scripts;
extern t_dictionary* dic_contextos;
extern t_dictionary* dic_tablas_segmentos;
extern t_list* list_huecos_libres;
extern t_list* list_sticks_conectados;
extern t_dictionary* dic_segmentos_suspendidos;
extern t_list* list_bloques_swap_libres;

// Mutexes para concurrencia
extern pthread_mutex_t mutex_envio_scheduler;
extern pthread_mutex_t mutex_dic_archivos_scripts;
extern pthread_mutex_t mutex_dic_contextos;
extern pthread_mutex_t mutex_dic_tablas_segmentos;
extern pthread_mutex_t mutex_list_huecos_libres;
extern pthread_mutex_t mutex_list_sticks;
extern pthread_mutex_t mutex_swap;

void inicializar_globals(void);
void liberar_globals(void);

#endif
