#ifndef KERNEL_SCHEDULER_PCB_H_
#define KERNEL_SCHEDULER_PCB_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <commons/collections/list.h>

typedef enum
{
    ESTADO_NEW = 0,
    ESTADO_READY,
    ESTADO_EXEC,
    ESTADO_BLOCK,
    ESTADO_SUSP_READY,
    ESTADO_SUSP_BLOCK,
    ESTADO_EXIT
} t_estado_proceso;

typedef struct
{
    uint32_t pid;
    char *path;
    int prioridad_base;
    int prioridad_efectiva;
    t_estado_proceso estado;
    int cpu_id;
    uint32_t dispatch_generation;
    uint32_t bloqueo_generation;
    uint64_t suspendido_desde_ms;
    bool desalojo_prioridad_pendiente;
    bool mem_alloc_pendiente;
    uint32_t mem_alloc_segmento;
    uint32_t mem_alloc_tamanio;
    t_list *mutexes_tomados;
} t_pcb;

typedef struct
{
    char *nombre;
    t_list *elementos;
} t_cola_pcb;

const char *estado_proceso_to_string(t_estado_proceso estado);

t_pcb *pcb_crear(uint32_t pid, const char *path, int prioridad);
void pcb_destruir(t_pcb *pcb);
bool pcb_transicionar(t_pcb *pcb, t_estado_proceso nuevo_estado);
void pcb_asignar_cpu(t_pcb *pcb, int cpu_id);
void pcb_liberar_cpu(t_pcb *pcb);

char *pcb_formatear_log_creacion(const t_pcb *pcb);
char *pcb_formatear_log_cambio_estado(const t_pcb *pcb, t_estado_proceso anterior, t_estado_proceso actual);
char *pcb_formatear_log_fin(const t_pcb *pcb, const char *motivo);

t_cola_pcb *cola_pcb_crear(const char *nombre);
void cola_pcb_destruir(t_cola_pcb *cola, bool destruir_pcbs);
bool cola_pcb_encolar(t_cola_pcb *cola, t_pcb *pcb);
bool cola_pcb_encolar_frente(t_cola_pcb *cola, t_pcb *pcb);
t_pcb *cola_pcb_desencolar(t_cola_pcb *cola);
t_pcb *cola_pcb_quitar(t_cola_pcb *cola, uint32_t pid);
bool cola_pcb_contiene(const t_cola_pcb *cola, uint32_t pid);
size_t cola_pcb_cantidad(const t_cola_pcb *cola);

#endif
