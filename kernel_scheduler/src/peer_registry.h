#ifndef KERNEL_SCHEDULER_PEER_REGISTRY_H_
#define KERNEL_SCHEDULER_PEER_REGISTRY_H_

#include <stdbool.h>
#include <stdint.h>
#include <commons/collections/list.h>
#include <pthread.h>

typedef enum
{
    IO_STDIN = 0,
    IO_STDOUT = 1,
    IO_SLEEP = 2,
    IO_UNKNOWN = 3
} t_tipo_io_sched;

typedef struct
{
    int fd;
    uint32_t cpu_runtime_id;
    bool disponible;
} t_cpu_peer;

typedef struct
{
    int fd;
    t_tipo_io_sched tipo;
    char *nombre;
} t_io_peer;

typedef struct
{
    pthread_mutex_t mutex;
    int kernel_memory_fd;
    uint32_t siguiente_cpu_secuencia;
    t_list *cpus;
    t_list *io_buckets[4];
} t_peer_registry;

t_peer_registry *peer_registry_create(void);
void peer_registry_destroy(t_peer_registry *registry);

uint32_t peer_registry_generar_cpu_runtime_id(uint32_t sequence, int fd);
bool peer_registry_parse_io_type_name(const char *value, t_tipo_io_sched *tipo);
const char *peer_registry_io_type_name(t_tipo_io_sched tipo);

void peer_registry_set_kernel_memory_fd(t_peer_registry *registry, int fd);
int peer_registry_get_kernel_memory_fd(t_peer_registry *registry);

t_cpu_peer *peer_registry_add_cpu(t_peer_registry *registry, int fd);
bool peer_registry_remove_cpu_by_fd(t_peer_registry *registry, int fd);
size_t peer_registry_cpu_count(t_peer_registry *registry);

t_io_peer *peer_registry_add_io(t_peer_registry *registry, int fd, t_tipo_io_sched tipo, const char *nombre);
bool peer_registry_remove_io_by_fd(t_peer_registry *registry, int fd);
size_t peer_registry_io_count(t_peer_registry *registry, t_tipo_io_sched tipo);
size_t peer_registry_total_io_count(t_peer_registry *registry);

#endif
