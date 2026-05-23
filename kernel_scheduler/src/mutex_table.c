#include "mutex_table.h"

#include <commons/collections/list.h>

#include <pthread.h>
#include <stdlib.h>
#include <string.h>

typedef struct
{
    char *nombre;
    uint32_t owner_pid;
    t_list *esperando;
} t_mutex_entry;

struct t_mutex_table
{
    pthread_mutex_t mutex;
    t_list *mutexes;
};

static void destruir_entry(t_mutex_entry *entry)
{
    if (entry == NULL)
    {
        return;
    }
    free(entry->nombre);
    if (entry->esperando != NULL)
    {
        list_destroy_and_destroy_elements(entry->esperando, free);
    }
    free(entry);
}

static t_mutex_entry *buscar_entry_sin_lock(t_mutex_table *tabla, const char *nombre)
{
    if (tabla == NULL || tabla->mutexes == NULL || nombre == NULL)
    {
        return NULL;
    }

    for (int i = 0; i < list_size(tabla->mutexes); i++)
    {
        t_mutex_entry *entry = list_get(tabla->mutexes, i);
        if (entry != NULL && strcmp(entry->nombre, nombre) == 0)
        {
            return entry;
        }
    }
    return NULL;
}

static bool lista_strings_contiene(t_list *lista, const char *nombre)
{
    if (lista == NULL || nombre == NULL)
    {
        return false;
    }

    for (int i = 0; i < list_size(lista); i++)
    {
        const char *actual = list_get(lista, i);
        if (actual != NULL && strcmp(actual, nombre) == 0)
        {
            return true;
        }
    }
    return false;
}

static bool pcb_agregar_mutex(t_pcb *pcb, const char *nombre)
{
    if (pcb == NULL || pcb->mutexes_tomados == NULL || nombre == NULL)
    {
        return false;
    }
    if (lista_strings_contiene(pcb->mutexes_tomados, nombre))
    {
        return true;
    }
    char *copia = strdup(nombre);
    if (copia == NULL)
    {
        return false;
    }
    list_add(pcb->mutexes_tomados, copia);
    return true;
}

static bool pcb_quitar_mutex(t_pcb *pcb, const char *nombre)
{
    if (pcb == NULL || pcb->mutexes_tomados == NULL || nombre == NULL)
    {
        return false;
    }

    for (int i = 0; i < list_size(pcb->mutexes_tomados); i++)
    {
        char *actual = list_get(pcb->mutexes_tomados, i);
        if (actual != NULL && strcmp(actual, nombre) == 0)
        {
            list_remove(pcb->mutexes_tomados, i);
            free(actual);
            return true;
        }
    }
    return false;
}

static bool cola_espera_contiene(t_mutex_entry *entry, uint32_t pid)
{
    if (entry == NULL || entry->esperando == NULL)
    {
        return false;
    }

    for (int i = 0; i < list_size(entry->esperando); i++)
    {
        uint32_t *actual = list_get(entry->esperando, i);
        if (actual != NULL && *actual == pid)
        {
            return true;
        }
    }
    return false;
}

t_mutex_table *mutex_table_crear(void)
{
    t_mutex_table *tabla = calloc(1, sizeof(*tabla));
    if (tabla == NULL)
    {
        return NULL;
    }
    pthread_mutex_init(&tabla->mutex, NULL);
    tabla->mutexes = list_create();
    if (tabla->mutexes == NULL)
    {
        mutex_table_destruir(tabla);
        return NULL;
    }
    return tabla;
}

void mutex_table_destruir(t_mutex_table *tabla)
{
    if (tabla == NULL)
    {
        return;
    }
    if (tabla->mutexes != NULL)
    {
        list_destroy_and_destroy_elements(tabla->mutexes, (void (*)(void *)) destruir_entry);
    }
    pthread_mutex_destroy(&tabla->mutex);
    free(tabla);
}

bool mutex_table_crear_mutex(t_mutex_table *tabla, const char *nombre)
{
    if (tabla == NULL || nombre == NULL || nombre[0] == '\0')
    {
        return false;
    }

    pthread_mutex_lock(&tabla->mutex);
    if (buscar_entry_sin_lock(tabla, nombre) != NULL)
    {
        pthread_mutex_unlock(&tabla->mutex);
        return false;
    }

    t_mutex_entry *entry = calloc(1, sizeof(*entry));
    if (entry != NULL)
    {
        entry->nombre = strdup(nombre);
        entry->owner_pid = MUTEX_TABLE_SIN_OWNER;
        entry->esperando = list_create();
    }
    bool ok = entry != NULL && entry->nombre != NULL && entry->esperando != NULL;
    if (ok)
    {
        list_add(tabla->mutexes, entry);
    }
    else
    {
        destruir_entry(entry);
    }
    pthread_mutex_unlock(&tabla->mutex);
    return ok;
}

bool mutex_table_existe(t_mutex_table *tabla, const char *nombre)
{
    if (tabla == NULL)
    {
        return false;
    }
    pthread_mutex_lock(&tabla->mutex);
    bool existe = buscar_entry_sin_lock(tabla, nombre) != NULL;
    pthread_mutex_unlock(&tabla->mutex);
    return existe;
}

uint32_t mutex_table_owner(t_mutex_table *tabla, const char *nombre)
{
    if (tabla == NULL)
    {
        return MUTEX_TABLE_SIN_OWNER;
    }
    pthread_mutex_lock(&tabla->mutex);
    t_mutex_entry *entry = buscar_entry_sin_lock(tabla, nombre);
    uint32_t owner = entry != NULL ? entry->owner_pid : MUTEX_TABLE_SIN_OWNER;
    pthread_mutex_unlock(&tabla->mutex);
    return owner;
}

size_t mutex_table_esperando(t_mutex_table *tabla, const char *nombre)
{
    if (tabla == NULL)
    {
        return 0u;
    }
    pthread_mutex_lock(&tabla->mutex);
    t_mutex_entry *entry = buscar_entry_sin_lock(tabla, nombre);
    size_t cantidad = entry != NULL && entry->esperando != NULL ? (size_t) list_size(entry->esperando) : 0u;
    pthread_mutex_unlock(&tabla->mutex);
    return cantidad;
}

bool mutex_table_lock(t_mutex_table *tabla, t_pcb *pcb, const char *nombre, bool *bloqueado_out)
{
    if (bloqueado_out != NULL)
    {
        *bloqueado_out = false;
    }
    if (tabla == NULL || pcb == NULL || nombre == NULL)
    {
        return false;
    }

    pthread_mutex_lock(&tabla->mutex);
    t_mutex_entry *entry = buscar_entry_sin_lock(tabla, nombre);
    if (entry == NULL)
    {
        pthread_mutex_unlock(&tabla->mutex);
        return false;
    }

    bool ok = true;
    if (entry->owner_pid == MUTEX_TABLE_SIN_OWNER || entry->owner_pid == pcb->pid)
    {
        entry->owner_pid = pcb->pid;
        ok = pcb_agregar_mutex(pcb, nombre);
    }
    else
    {
        if (!cola_espera_contiene(entry, pcb->pid))
        {
            uint32_t *pid = malloc(sizeof(*pid));
            ok = pid != NULL;
            if (ok)
            {
                *pid = pcb->pid;
                list_add(entry->esperando, pid);
            }
        }
        if (bloqueado_out != NULL)
        {
            *bloqueado_out = true;
        }
    }
    pthread_mutex_unlock(&tabla->mutex);
    return ok;
}

bool mutex_table_unlock(t_mutex_table *tabla, t_pcb *pcb, const char *nombre, uint32_t *pid_desbloqueado_out)
{
    if (pid_desbloqueado_out != NULL)
    {
        *pid_desbloqueado_out = MUTEX_TABLE_SIN_OWNER;
    }
    if (tabla == NULL || pcb == NULL || nombre == NULL)
    {
        return false;
    }

    pthread_mutex_lock(&tabla->mutex);
    t_mutex_entry *entry = buscar_entry_sin_lock(tabla, nombre);
    bool ok = entry != NULL && entry->owner_pid == pcb->pid && mutex_table_pcb_tiene_mutex(pcb, nombre);
    if (ok)
    {
        pcb_quitar_mutex(pcb, nombre);
        if (entry->esperando != NULL && !list_is_empty(entry->esperando))
        {
            uint32_t *siguiente = list_remove(entry->esperando, 0);
            entry->owner_pid = siguiente != NULL ? *siguiente : MUTEX_TABLE_SIN_OWNER;
            if (pid_desbloqueado_out != NULL)
            {
                *pid_desbloqueado_out = entry->owner_pid;
            }
            free(siguiente);
        }
        else
        {
            entry->owner_pid = MUTEX_TABLE_SIN_OWNER;
        }
    }
    pthread_mutex_unlock(&tabla->mutex);
    return ok;
}

bool mutex_table_asignar_a_pcb_desbloqueado(t_mutex_table *tabla, t_pcb *pcb, const char *nombre)
{
    if (tabla == NULL || pcb == NULL || nombre == NULL)
    {
        return false;
    }
    pthread_mutex_lock(&tabla->mutex);
    t_mutex_entry *entry = buscar_entry_sin_lock(tabla, nombre);
    bool ok = entry != NULL && entry->owner_pid == pcb->pid && pcb_agregar_mutex(pcb, nombre);
    pthread_mutex_unlock(&tabla->mutex);
    return ok;
}

bool mutex_table_pcb_tiene_mutex(const t_pcb *pcb, const char *nombre)
{
    return pcb != NULL && lista_strings_contiene(pcb->mutexes_tomados, nombre);
}

size_t mutex_table_liberar_tomados_por_pcb(t_mutex_table *tabla,
                                           t_pcb *pcb,
                                           t_mutex_desbloqueado *desbloqueados,
                                           size_t max_desbloqueados)
{
    if (tabla == NULL || pcb == NULL || pcb->mutexes_tomados == NULL)
    {
        return 0u;
    }

    size_t cantidad_desbloqueados = 0u;
    pthread_mutex_lock(&tabla->mutex);
    while (!list_is_empty(pcb->mutexes_tomados))
    {
        char *nombre_tomado = list_remove(pcb->mutexes_tomados, 0);
        t_mutex_entry *entry = buscar_entry_sin_lock(tabla, nombre_tomado);
        if (entry != NULL && entry->owner_pid == pcb->pid)
        {
            if (entry->esperando != NULL && !list_is_empty(entry->esperando))
            {
                uint32_t *siguiente = list_remove(entry->esperando, 0);
                entry->owner_pid = siguiente != NULL ? *siguiente : MUTEX_TABLE_SIN_OWNER;
                if (siguiente != NULL && cantidad_desbloqueados < max_desbloqueados && desbloqueados != NULL)
                {
                    desbloqueados[cantidad_desbloqueados].nombre = strdup(nombre_tomado);
                    desbloqueados[cantidad_desbloqueados].pid_desbloqueado = *siguiente;
                    if (desbloqueados[cantidad_desbloqueados].nombre != NULL)
                    {
                        cantidad_desbloqueados++;
                    }
                }
                free(siguiente);
            }
            else
            {
                entry->owner_pid = MUTEX_TABLE_SIN_OWNER;
            }
        }
        free(nombre_tomado);
    }
    pthread_mutex_unlock(&tabla->mutex);
    return cantidad_desbloqueados;
}

size_t mutex_table_remover_esperas_de_pcb(t_mutex_table *tabla, uint32_t pid)
{
    if (tabla == NULL)
    {
        return 0u;
    }

    size_t removidos = 0u;
    pthread_mutex_lock(&tabla->mutex);
    for (int i = 0; i < list_size(tabla->mutexes); i++)
    {
        t_mutex_entry *entry = list_get(tabla->mutexes, i);
        if (entry == NULL || entry->esperando == NULL)
        {
            continue;
        }

        for (int j = 0; j < list_size(entry->esperando); j++)
        {
            uint32_t *pid_esperando = list_get(entry->esperando, j);
            if (pid_esperando != NULL && *pid_esperando == pid)
            {
                uint32_t *removido = list_remove(entry->esperando, j);
                free(removido);
                removidos++;
                j--;
            }
        }
    }
    pthread_mutex_unlock(&tabla->mutex);
    return removidos;
}

static t_pcb *buscar_pcb_en_lista(t_list *pcbs, uint32_t pid)
{
    if (pcbs == NULL)
    {
        return NULL;
    }

    for (int i = 0; i < list_size(pcbs); i++)
    {
        t_pcb *pcb = list_get(pcbs, i);
        if (pcb != NULL && pcb->pid == pid)
        {
            return pcb;
        }
    }

    return NULL;
}

size_t mutex_table_recalcular_herencias(t_mutex_table *tabla,
                                        t_list *pcbs,
                                        t_cambio_prioridad_mutex *cambios,
                                        size_t max_cambios)
{
    if (tabla == NULL || pcbs == NULL)
    {
        return 0u;
    }

    size_t cantidad_pcbs = (size_t) list_size(pcbs);
    if (cantidad_pcbs == 0u)
    {
        return 0u;
    }

    int *prioridades_anteriores = calloc(cantidad_pcbs, sizeof(*prioridades_anteriores));
    if (prioridades_anteriores == NULL)
    {
        return 0u;
    }

    for (size_t i = 0; i < cantidad_pcbs; i++)
    {
        t_pcb *pcb = list_get(pcbs, (int) i);
        prioridades_anteriores[i] = pcb != NULL ? pcb->prioridad_efectiva : 0;
        if (pcb != NULL)
        {
            pcb->prioridad_efectiva = pcb->prioridad_base;
        }
    }

    pthread_mutex_lock(&tabla->mutex);
    bool cambio = true;
    for (size_t iteracion = 0; cambio && iteracion < cantidad_pcbs; iteracion++)
    {
        cambio = false;
        for (int i = 0; i < list_size(tabla->mutexes); i++)
        {
            t_mutex_entry *entry = list_get(tabla->mutexes, i);
            if (entry == NULL || entry->owner_pid == MUTEX_TABLE_SIN_OWNER)
            {
                continue;
            }

            t_pcb *owner = buscar_pcb_en_lista(pcbs, entry->owner_pid);
            if (owner == NULL)
            {
                continue;
            }

            for (int j = 0; j < list_size(entry->esperando); j++)
            {
                uint32_t *pid_waiter = list_get(entry->esperando, j);
                t_pcb *waiter = pid_waiter != NULL ? buscar_pcb_en_lista(pcbs, *pid_waiter) : NULL;
                if (waiter != NULL && waiter->prioridad_efectiva < owner->prioridad_efectiva)
                {
                    owner->prioridad_efectiva = waiter->prioridad_efectiva;
                    cambio = true;
                }
            }
        }
    }
    pthread_mutex_unlock(&tabla->mutex);

    size_t cantidad_cambios = 0u;
    for (size_t i = 0; i < cantidad_pcbs; i++)
    {
        t_pcb *pcb = list_get(pcbs, (int) i);
        if (pcb == NULL || prioridades_anteriores[i] == pcb->prioridad_efectiva)
        {
            continue;
        }
        if (cambios != NULL && cantidad_cambios < max_cambios)
        {
            cambios[cantidad_cambios].pid = pcb->pid;
            cambios[cantidad_cambios].prioridad_anterior = prioridades_anteriores[i];
            cambios[cantidad_cambios].prioridad_nueva = pcb->prioridad_efectiva;
        }
        cantidad_cambios++;
    }

    free(prioridades_anteriores);
    return cantidad_cambios;
}
