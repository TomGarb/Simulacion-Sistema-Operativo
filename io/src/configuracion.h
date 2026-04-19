#ifndef CONFIGURACION_H_
#define CONFIGURACION_H_
 
#include <commons/log.h>
 
/* Estructura con los campos del archivo de configuracion del modulo IO.
 * Segun el enunciado, IO solo se comunica con el Kernel Scheduler, por
 * lo que unicamente necesita su IP y su puerto, ademas del nivel de log. */
typedef struct {
    char* LOG_LEVEL;
    char* IP_KERNEL_SCHEDULER;
    char* PUERTO_KERNEL_SCHEDULER;
} t_io_config;
 
/* Configuracion global del modulo (leida una vez al arranque). */
extern t_io_config io_config;
 
/* Carga el archivo de configuracion en memoria. Aborta si no puede abrirlo. */
void inicializar_configuracion(const char* config_path);
 
/* Libera la memoria reservada por los strings de configuracion. */
void liberar_configuracion(void);
 
#endif