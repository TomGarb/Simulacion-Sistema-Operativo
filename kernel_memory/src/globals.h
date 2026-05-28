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

extern t_log* logger;
extern uint32_t next_stick_id;

extern int fd_swap;
extern uint32_t swap_block_size;
extern uint32_t swap_total_size;

// Estructuras administrativas
extern t_dictionary* dic_archivos_scripts;
extern t_dictionary* dic_contextos;
extern t_dictionary* dic_tablas_segmentos;
extern t_list* list_huecos_libres;
extern t_list* list_sticks_conectados;

// Mutexes para concurrencia
extern pthread_mutex_t mutex_dic_archivos_scripts;
extern pthread_mutex_t mutex_dic_contextos;
extern pthread_mutex_t mutex_dic_tablas_segmentos;
extern pthread_mutex_t mutex_list_huecos_libres;
extern pthread_mutex_t mutex_list_sticks;

void inicializar_globals(void);
void liberar_globals(void);

#endif
