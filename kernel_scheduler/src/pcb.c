#include "pcb.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>

static char *formatear(const char *fmt, ...)
{
    va_list args;
    va_list args_copy;

    va_start(args, fmt);
    va_copy(args_copy, args);
    int needed = vsnprintf(NULL, 0, fmt, args_copy);
    va_end(args_copy);

    if (needed < 0)
    {
        va_end(args);
        return NULL;
    }

    char *resultado = malloc((size_t) needed + 1u);
    if (resultado != NULL)
    {
        vsnprintf(resultado, (size_t) needed + 1u, fmt, args);
    }

    va_end(args);
    return resultado;
}

const char *estado_proceso_to_string(t_estado_proceso estado)
{
    switch (estado)
    {
        case ESTADO_NEW: return "NEW";
        case ESTADO_READY: return "READY";
        case ESTADO_EXEC: return "EXEC";
        case ESTADO_BLOCK: return "BLOCK";
        case ESTADO_SUSP_READY: return "SUSP. READY";
        case ESTADO_SUSP_BLOCK: return "SUSP. BLOCK";
        case ESTADO_EXIT: return "EXIT";
        default: return "UNKNOWN";
    }
}

t_pcb *pcb_crear(uint32_t pid, const char *path, int prioridad)
{
    t_pcb *pcb = calloc(1, sizeof(*pcb));
    if (pcb == NULL)
    {
        return NULL;
    }

    pcb->path = strdup(path != NULL ? path : "");
    pcb->mutexes_tomados = list_create();
    if (pcb->path == NULL || pcb->mutexes_tomados == NULL)
    {
        pcb_destruir(pcb);
        return NULL;
    }

    pcb->pid = pid;
    pcb->prioridad_base = prioridad;
    pcb->prioridad_efectiva = prioridad;
    pcb->estado = ESTADO_NEW;
    pcb->cpu_id = -1;
    pcb->dispatch_generation = 0;
    pcb->bloqueo_generation = 0;
    pcb->suspendido_desde_ms = 0;
    pcb->desalojo_prioridad_pendiente = false;
    pcb->mem_alloc_pendiente = false;
    pcb->mem_alloc_segmento = 0;
    pcb->mem_alloc_tamanio = 0;

    return pcb;
}

void pcb_destruir(t_pcb *pcb)
{
    if (pcb == NULL)
    {
        return;
    }

    free(pcb->path);
    if (pcb->mutexes_tomados != NULL)
    {
        list_destroy_and_destroy_elements(pcb->mutexes_tomados, free);
    }
    free(pcb);
}

bool pcb_transicionar(t_pcb *pcb, t_estado_proceso nuevo_estado)
{
    if (pcb == NULL)
    {
        return false;
    }

    pcb->estado = nuevo_estado;
    return true;
}

void pcb_asignar_cpu(t_pcb *pcb, int cpu_id)
{
    if (pcb == NULL)
    {
        return;
    }

    pcb->cpu_id = cpu_id;
    pcb->dispatch_generation++;
}

void pcb_liberar_cpu(t_pcb *pcb)
{
    if (pcb != NULL)
    {
        pcb->cpu_id = -1;
    }
}

char *pcb_formatear_log_creacion(const t_pcb *pcb)
{
    return formatear("## (%u) Se crea el proceso - Estado: NEW", pcb->pid);
}

char *pcb_formatear_log_cambio_estado(const t_pcb *pcb, t_estado_proceso anterior, t_estado_proceso actual)
{
    return formatear("## (%u) Pasa del estado %s al estado %s",
                     pcb->pid,
                     estado_proceso_to_string(anterior),
                     estado_proceso_to_string(actual));
}

char *pcb_formatear_log_fin(const t_pcb *pcb, const char *motivo)
{
    return formatear("## (%u) finalizó su ejecución con motivo de %s",
                     pcb->pid,
                     motivo != NULL ? motivo : "UNKNOWN");
}

t_cola_pcb *cola_pcb_crear(const char *nombre)
{
    t_cola_pcb *cola = calloc(1, sizeof(*cola));
    if (cola == NULL)
    {
        return NULL;
    }

    cola->nombre = strdup(nombre != NULL ? nombre : "");
    cola->elementos = list_create();
    if (cola->nombre == NULL || cola->elementos == NULL)
    {
        cola_pcb_destruir(cola, false);
        return NULL;
    }

    return cola;
}

void cola_pcb_destruir(t_cola_pcb *cola, bool destruir_pcbs)
{
    if (cola == NULL)
    {
        return;
    }

    free(cola->nombre);
    if (cola->elementos != NULL)
    {
        if (destruir_pcbs)
        {
            list_destroy_and_destroy_elements(cola->elementos, (void (*)(void *)) pcb_destruir);
        }
        else
        {
            list_destroy(cola->elementos);
        }
    }
    free(cola);
}

bool cola_pcb_contiene(const t_cola_pcb *cola, uint32_t pid)
{
    if (cola == NULL || cola->elementos == NULL)
    {
        return false;
    }

    for (int i = 0; i < list_size(cola->elementos); i++)
    {
        t_pcb *actual = list_get(cola->elementos, i);
        if (actual != NULL && actual->pid == pid)
        {
            return true;
        }
    }

    return false;
}

bool cola_pcb_encolar(t_cola_pcb *cola, t_pcb *pcb)
{
    if (cola == NULL || pcb == NULL || cola_pcb_contiene(cola, pcb->pid))
    {
        return false;
    }

    list_add(cola->elementos, pcb);
    return true;
}

bool cola_pcb_encolar_frente(t_cola_pcb *cola, t_pcb *pcb)
{
    if (cola == NULL || pcb == NULL || cola_pcb_contiene(cola, pcb->pid))
    {
        return false;
    }

    list_add_in_index(cola->elementos, 0, pcb);
    return true;
}

t_pcb *cola_pcb_desencolar(t_cola_pcb *cola)
{
    if (cola == NULL || cola->elementos == NULL || list_is_empty(cola->elementos))
    {
        return NULL;
    }

    return list_remove(cola->elementos, 0);
}

t_pcb *cola_pcb_quitar(t_cola_pcb *cola, uint32_t pid)
{
    if (cola == NULL || cola->elementos == NULL)
    {
        return NULL;
    }

    for (int i = 0; i < list_size(cola->elementos); i++)
    {
        t_pcb *actual = list_get(cola->elementos, i);
        if (actual != NULL && actual->pid == pid)
        {
            return list_remove(cola->elementos, i);
        }
    }

    return NULL;
}

size_t cola_pcb_cantidad(const t_cola_pcb *cola)
{
    if (cola == NULL || cola->elementos == NULL)
    {
        return 0u;
    }

    return (size_t) list_size(cola->elementos);
}
