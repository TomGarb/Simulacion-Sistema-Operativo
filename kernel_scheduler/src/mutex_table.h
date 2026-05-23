#ifndef KERNEL_SCHEDULER_MUTEX_TABLE_H_
#define KERNEL_SCHEDULER_MUTEX_TABLE_H_

#include "pcb.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define MUTEX_TABLE_SIN_OWNER UINT32_MAX

typedef struct t_mutex_table t_mutex_table;

typedef struct
{
    char *nombre;
    uint32_t pid_desbloqueado;
} t_mutex_desbloqueado;

typedef struct
{
    uint32_t pid;
    int prioridad_anterior;
    int prioridad_nueva;
} t_cambio_prioridad_mutex;

t_mutex_table *mutex_table_crear(void);
void mutex_table_destruir(t_mutex_table *tabla);

bool mutex_table_crear_mutex(t_mutex_table *tabla, const char *nombre);
bool mutex_table_existe(t_mutex_table *tabla, const char *nombre);
uint32_t mutex_table_owner(t_mutex_table *tabla, const char *nombre);
size_t mutex_table_esperando(t_mutex_table *tabla, const char *nombre);

bool mutex_table_lock(t_mutex_table *tabla, t_pcb *pcb, const char *nombre, bool *bloqueado_out);
bool mutex_table_unlock(t_mutex_table *tabla, t_pcb *pcb, const char *nombre, uint32_t *pid_desbloqueado_out);
bool mutex_table_asignar_a_pcb_desbloqueado(t_mutex_table *tabla, t_pcb *pcb, const char *nombre);
bool mutex_table_pcb_tiene_mutex(const t_pcb *pcb, const char *nombre);
size_t mutex_table_liberar_tomados_por_pcb(t_mutex_table *tabla,
                                           t_pcb *pcb,
                                           t_mutex_desbloqueado *desbloqueados,
                                           size_t max_desbloqueados);
size_t mutex_table_remover_esperas_de_pcb(t_mutex_table *tabla, uint32_t pid);
size_t mutex_table_recalcular_herencias(t_mutex_table *tabla,
                                        t_list *pcbs,
                                        t_cambio_prioridad_mutex *cambios,
                                        size_t max_cambios);

#endif
