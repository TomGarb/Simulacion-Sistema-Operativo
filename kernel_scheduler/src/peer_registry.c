#include "peer_registry.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static void cpu_peer_destroy(void *element)
{
    t_cpu_peer *peer = element;
    if (peer == NULL)
    {
        return;
    }

    if (peer->fd != -1)
    {
        close(peer->fd);
    }

    free(peer->cpu_id);
    free(peer);
}

static void io_peer_destroy(void *element)
{
    t_io_peer *peer = element;
    if (peer == NULL)
    {
        return;
    }

    if (peer->fd != -1)
    {
        close(peer->fd);
    }

    free(peer->nombre);
    free(peer);
}

static t_list *bucket_for_type(t_peer_registry *registry, t_tipo_io_sched tipo)
{
    return registry->io_buckets[(int) tipo];
}

static char *string_upper_dup(const char *value)
{
    size_t length = strlen(value);
    char *copy = malloc(length + 1);

    for (size_t i = 0; i < length; i++)
    {
        copy[i] = (char) toupper((unsigned char) value[i]);
    }

    copy[length] = '\0';
    return copy;
}

t_peer_registry *peer_registry_create(void)
{
    t_peer_registry *registry = calloc(1, sizeof(t_peer_registry));
    if (registry == NULL)
    {
        return NULL;
    }

    registry->kernel_memory_fd = -1;
    registry->siguiente_cpu_secuencia = 1;
    registry->cpus = list_create();

    for (int i = 0; i < 4; i++)
    {
        registry->io_buckets[i] = list_create();
    }

    pthread_mutex_init(&registry->mutex, NULL);
    return registry;
}

void peer_registry_destroy(t_peer_registry *registry)
{
    if (registry == NULL)
    {
        return;
    }

    if (registry->kernel_memory_fd != -1)
    {
        close(registry->kernel_memory_fd);
    }

    list_destroy_and_destroy_elements(registry->cpus, cpu_peer_destroy);

    for (int i = 0; i < 4; i++)
    {
        list_destroy_and_destroy_elements(registry->io_buckets[i], io_peer_destroy);
    }

    pthread_mutex_destroy(&registry->mutex);
    free(registry);
}

uint32_t peer_registry_generar_cpu_runtime_id(uint32_t sequence, int fd)
{
    return (sequence << 16) | ((uint32_t) fd & 0xFFFFu);
}

bool peer_registry_parse_io_type_name(const char *value, t_tipo_io_sched *tipo)
{
    if (value == NULL || tipo == NULL)
    {
        return false;
    }

    char *normalized = string_upper_dup(value);
    bool result = true;

    if (strcmp(normalized, "STDIN") == 0)
    {
        *tipo = IO_STDIN;
    }
    else if (strcmp(normalized, "STDOUT") == 0)
    {
        *tipo = IO_STDOUT;
    }
    else if (strcmp(normalized, "SLEEP") == 0)
    {
        *tipo = IO_SLEEP;
    }
    else
    {
        *tipo = IO_UNKNOWN;
        result = false;
    }

    free(normalized);
    return result;
}

const char *peer_registry_io_type_name(t_tipo_io_sched tipo)
{
    switch (tipo)
    {
        case IO_STDIN: return "STDIN";
        case IO_STDOUT: return "STDOUT";
        case IO_SLEEP: return "SLEEP";
        case IO_UNKNOWN:
        default: return "IO_UNKNOWN";
    }
}

void peer_registry_set_kernel_memory_fd(t_peer_registry *registry, int fd)
{
    pthread_mutex_lock(&registry->mutex);
    registry->kernel_memory_fd = fd;
    pthread_mutex_unlock(&registry->mutex);
}

int peer_registry_get_kernel_memory_fd(t_peer_registry *registry)
{
    pthread_mutex_lock(&registry->mutex);
    int fd = registry->kernel_memory_fd;
    pthread_mutex_unlock(&registry->mutex);
    return fd;
}

t_cpu_peer *peer_registry_add_cpu_con_id(t_peer_registry *registry, int fd, const char *cpu_id)
{
    pthread_mutex_lock(&registry->mutex);

    uint32_t sequence = registry->siguiente_cpu_secuencia++;
    t_cpu_peer *peer = calloc(1, sizeof(t_cpu_peer));

    if (peer != NULL)
    {
        peer->fd = fd;
        peer->cpu_runtime_id = peer_registry_generar_cpu_runtime_id(sequence, fd);
        peer->cpu_id = strdup(cpu_id != NULL && cpu_id[0] != '\0' ? cpu_id : "CPU_UNKNOWN");
        peer->disponible = true;
        peer->pid_asignado = UINT32_MAX;
        list_add(registry->cpus, peer);
    }

    pthread_mutex_unlock(&registry->mutex);
    return peer;
}

t_cpu_peer *peer_registry_add_cpu(t_peer_registry *registry, int fd)
{
    return peer_registry_add_cpu_con_id(registry, fd, NULL);
}

bool peer_registry_remove_cpu_by_fd(t_peer_registry *registry, int fd)
{
    bool removed = false;

    pthread_mutex_lock(&registry->mutex);
    for (int i = 0; i < list_size(registry->cpus); i++)
    {
        t_cpu_peer *peer = list_get(registry->cpus, i);
        if (peer->fd == fd)
        {
            t_cpu_peer *removed_peer = list_remove(registry->cpus, i);
            cpu_peer_destroy(removed_peer);
            removed = true;
            break;
        }
    }
    pthread_mutex_unlock(&registry->mutex);

    return removed;
}

size_t peer_registry_cpu_count(t_peer_registry *registry)
{
    pthread_mutex_lock(&registry->mutex);
    size_t count = (size_t) list_size(registry->cpus);
    pthread_mutex_unlock(&registry->mutex);
    return count;
}

size_t peer_registry_cpu_disponibles_count(t_peer_registry *registry)
{
    size_t count = 0;

    pthread_mutex_lock(&registry->mutex);
    for (int i = 0; i < list_size(registry->cpus); i++)
    {
        t_cpu_peer *peer = list_get(registry->cpus, i);
        if (peer != NULL && peer->disponible)
        {
            count++;
        }
    }
    pthread_mutex_unlock(&registry->mutex);

    return count;
}

bool peer_registry_reservar_cpu_disponible(t_peer_registry *registry, uint32_t pid, t_cpu_reserva *reserva)
{
    bool reservada = false;

    pthread_mutex_lock(&registry->mutex);
    for (int i = 0; i < list_size(registry->cpus); i++)
    {
        t_cpu_peer *peer = list_get(registry->cpus, i);
        if (peer != NULL && peer->disponible)
        {
            peer->disponible = false;
            peer->pid_asignado = pid;
            if (reserva != NULL)
            {
                reserva->fd = peer->fd;
                reserva->cpu_runtime_id = peer->cpu_runtime_id;
                reserva->pid = pid;
            }
            reservada = true;
            break;
        }
    }
    pthread_mutex_unlock(&registry->mutex);

    return reservada;
}

static bool liberar_cpu_si(t_peer_registry *registry, bool (*predicado)(t_cpu_peer *, void *), void *ctx)
{
    bool liberada = false;

    pthread_mutex_lock(&registry->mutex);
    for (int i = 0; i < list_size(registry->cpus); i++)
    {
        t_cpu_peer *peer = list_get(registry->cpus, i);
        if (peer != NULL && !peer->disponible && predicado(peer, ctx))
        {
            peer->disponible = true;
            peer->pid_asignado = UINT32_MAX;
            liberada = true;
            break;
        }
    }
    pthread_mutex_unlock(&registry->mutex);

    return liberada;
}

static bool cpu_tiene_pid(t_cpu_peer *peer, void *ctx)
{
    uint32_t pid = *(uint32_t *) ctx;
    return peer->pid_asignado == pid;
}

static bool cpu_tiene_id(t_cpu_peer *peer, void *ctx)
{
    uint32_t cpu_runtime_id = *(uint32_t *) ctx;
    return peer->cpu_runtime_id == cpu_runtime_id;
}

bool peer_registry_liberar_cpu_por_pid(t_peer_registry *registry, uint32_t pid)
{
    return liberar_cpu_si(registry, cpu_tiene_pid, &pid);
}

bool peer_registry_liberar_cpu_por_id(t_peer_registry *registry, uint32_t cpu_runtime_id)
{
    return liberar_cpu_si(registry, cpu_tiene_id, &cpu_runtime_id);
}

bool peer_registry_cpu_pid_por_fd(t_peer_registry *registry, int fd, uint32_t *pid_out)
{
    bool encontrado = false;
    if (registry == NULL || pid_out == NULL)
    {
        return false;
    }

    pthread_mutex_lock(&registry->mutex);
    for (int i = 0; i < list_size(registry->cpus); i++)
    {
        t_cpu_peer *peer = list_get(registry->cpus, i);
        if (peer != NULL && peer->fd == fd && !peer->disponible && peer->pid_asignado != UINT32_MAX)
        {
            *pid_out = peer->pid_asignado;
            encontrado = true;
            break;
        }
    }
    pthread_mutex_unlock(&registry->mutex);
    return encontrado;
}

bool peer_registry_cpu_reserva_por_pid(t_peer_registry *registry, uint32_t pid, t_cpu_reserva *reserva_out)
{
    if (registry == NULL || reserva_out == NULL)
    {
        return false;
    }

    bool encontrada = false;
    pthread_mutex_lock(&registry->mutex);
    for (int i = 0; i < list_size(registry->cpus); i++)
    {
        t_cpu_peer *peer = list_get(registry->cpus, i);
        if (peer != NULL && !peer->disponible && peer->pid_asignado == pid)
        {
            reserva_out->fd = peer->fd;
            reserva_out->cpu_runtime_id = peer->cpu_runtime_id;
            reserva_out->pid = pid;
            encontrada = true;
            break;
        }
    }
    pthread_mutex_unlock(&registry->mutex);
    return encontrada;
}

t_io_peer *peer_registry_add_io(t_peer_registry *registry, int fd, t_tipo_io_sched tipo, const char *nombre)
{
    pthread_mutex_lock(&registry->mutex);

    t_io_peer *peer = calloc(1, sizeof(t_io_peer));
    if (peer != NULL)
    {
        peer->fd = fd;
        peer->tipo = tipo;
        peer->nombre = strdup(nombre != NULL ? nombre : peer_registry_io_type_name(tipo));
        peer->disponible = true;
        peer->pid_asignado = UINT32_MAX;
        list_add(bucket_for_type(registry, tipo), peer);
    }

    pthread_mutex_unlock(&registry->mutex);
    return peer;
}

bool peer_registry_remove_io_by_fd(t_peer_registry *registry, int fd)
{
    bool removed = false;

    pthread_mutex_lock(&registry->mutex);
    for (int bucket = 0; bucket < 4 && !removed; bucket++)
    {
        t_list *current = registry->io_buckets[bucket];
        for (int i = 0; i < list_size(current); i++)
        {
            t_io_peer *peer = list_get(current, i);
            if (peer->fd == fd)
            {
                t_io_peer *removed_peer = list_remove(current, i);
                io_peer_destroy(removed_peer);
                removed = true;
                break;
            }
        }
    }
    pthread_mutex_unlock(&registry->mutex);

    return removed;
}

size_t peer_registry_io_count(t_peer_registry *registry, t_tipo_io_sched tipo)
{
    pthread_mutex_lock(&registry->mutex);
    size_t count = (size_t) list_size(bucket_for_type(registry, tipo));
    pthread_mutex_unlock(&registry->mutex);
    return count;
}

size_t peer_registry_total_io_count(t_peer_registry *registry)
{
    size_t total = 0;

    pthread_mutex_lock(&registry->mutex);
    for (int bucket = 0; bucket < 4; bucket++)
    {
        total += (size_t) list_size(registry->io_buckets[bucket]);
    }
    pthread_mutex_unlock(&registry->mutex);

    return total;
}

size_t peer_registry_io_disponibles_count(t_peer_registry *registry, t_tipo_io_sched tipo)
{
    size_t count = 0;

    pthread_mutex_lock(&registry->mutex);
    t_list *bucket = bucket_for_type(registry, tipo);
    for (int i = 0; i < list_size(bucket); i++)
    {
        t_io_peer *peer = list_get(bucket, i);
        if (peer != NULL && peer->disponible)
        {
            count++;
        }
    }
    pthread_mutex_unlock(&registry->mutex);

    return count;
}

bool peer_registry_reservar_io_disponible(t_peer_registry *registry, t_tipo_io_sched tipo, uint32_t pid, t_io_reserva *reserva)
{
    bool reservada = false;

    pthread_mutex_lock(&registry->mutex);
    t_list *bucket = bucket_for_type(registry, tipo);
    for (int i = 0; i < list_size(bucket); i++)
    {
        t_io_peer *peer = list_get(bucket, i);
        if (peer != NULL && peer->disponible)
        {
            peer->disponible = false;
            peer->pid_asignado = pid;
            if (reserva != NULL)
            {
                reserva->fd = peer->fd;
                reserva->tipo = peer->tipo;
                reserva->pid = pid;
            }
            reservada = true;
            break;
        }
    }
    pthread_mutex_unlock(&registry->mutex);

    return reservada;
}

bool peer_registry_liberar_io_por_fd(t_peer_registry *registry, int fd)
{
    bool liberada = false;

    pthread_mutex_lock(&registry->mutex);
    for (int bucket_index = 0; bucket_index < 4 && !liberada; bucket_index++)
    {
        t_list *bucket = registry->io_buckets[bucket_index];
        for (int i = 0; i < list_size(bucket); i++)
        {
            t_io_peer *peer = list_get(bucket, i);
            if (peer != NULL && peer->fd == fd && !peer->disponible)
            {
                peer->disponible = true;
                peer->pid_asignado = UINT32_MAX;
                liberada = true;
                break;
            }
        }
    }
    pthread_mutex_unlock(&registry->mutex);

    return liberada;
}
