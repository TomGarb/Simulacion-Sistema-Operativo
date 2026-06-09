#include "globals.h"
#include "configuracion.h"
#include <config_utils.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

t_log         *logger                = NULL;
char          *cpu_id                = NULL;
int            fd_scheduler          = -1;
int            fd_memory             = -1;
t_list        *lista_sticks          = NULL;

uint32_t       segment_max_size      = 0;
uint32_t       espacio_fisico_total  = 0;

t_cpu_context *contexto_actual       = NULL;
uint32_t       pid_actual            = 0;
bool           pc_modificado         = false;
bool           debe_devolver_control = false;

/*
 * destruir_stick_info — libera todos los recursos de un t_stick_info:
 *                       cierra el socket, libera las strings ip y puerto.
 *                       Usada como callback en list_destroy_and_destroy_elements.
 */
static void destruir_stick_info(void *elemento){
    t_stick_info *stick = (t_stick_info *)elemento;
    if (stick->fd != -1){
        close(stick->fd);
    }
    free(stick->ip);
    free(stick->puerto);
    free(stick);
}

void inicializar_globals(const char *id){
    cpu_id = strdup(id);

    /* Nombre del módulo: "cpu_<ID>" → archivo de log: "cpu_<ID>.log" */
    char nombre_modulo[64];
    snprintf(nombre_modulo, sizeof(nombre_modulo), "cpu_%s", id);

    logger = logger_crear(nombre_modulo, cpu_config.LOG_LEVEL);
    if (logger == NULL){
        fprintf(stderr, "Error: no se pudo crear el logger '%s.log'\n", nombre_modulo);
        free(cpu_id);
        exit(EXIT_FAILURE);
    }

    lista_sticks = list_create();
    if (lista_sticks == NULL){
        fprintf(stderr, "Error: no se pudo crear lista_sticks\n");
        logger_destruir(logger);
        free(cpu_id);
        exit(EXIT_FAILURE);
    }
}

void liberar_globals(void){
    if (lista_sticks != NULL){
        list_destroy_and_destroy_elements(lista_sticks, destruir_stick_info);
        lista_sticks = NULL;
    }
    free(cpu_id);
    logger_destruir(logger);
}   
