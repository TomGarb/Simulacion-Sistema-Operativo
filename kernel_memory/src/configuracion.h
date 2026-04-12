#ifndef CONFIGURACION_H_
#define CONFIGURACION_H_

#include <stdint.h>
#include <commons/log.h>

typedef struct {
    char* LOG_LEVEL;
    char* PUERTO_ESCUCHA;
    uint32_t SEGMENT_MAX_SIZE;
    char* ALLOCATION_STRATEGY;
    uint32_t INSTRUCTION_DELAY;
    uint32_t COMPACTION_DELAY;
    char* SCRIPTS_BASEPATH;
} t_memoria_config;

extern t_memoria_config memoria_config;

void inicializar_configuracion(const char* config_path);
void liberar_configuracion(void);

#endif
