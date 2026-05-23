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
    char *cpu_id;
    bool disponible;
    uint32_t pid_asignado;
} t_cpu_peer;

typedef struct
{
    int fd;
    uint32_t cpu_runtime_id;
    uint32_t pid;
} t_cpu_reserva;

typedef struct
{
    int fd;
    t_tipo_io_sched tipo;
    char *nombre;
    bool disponible;
    uint32_t pid_asignado;
} t_io_peer;

typedef struct
{
    int fd;
    t_tipo_io_sched tipo;
    uint32_t pid;
} t_io_reserva;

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
t_cpu_peer *peer_registry_add_cpu_con_id(t_peer_registry *registry, int fd, const char *cpu_id);
bool peer_registry_remove_cpu_by_fd(t_peer_registry *registry, int fd);
size_t peer_registry_cpu_count(t_peer_registry *registry);
size_t peer_registry_cpu_disponibles_count(t_peer_registry *registry);
bool peer_registry_reservar_cpu_disponible(t_peer_registry *registry, uint32_t pid, t_cpu_reserva *reserva);
bool peer_registry_liberar_cpu_por_pid(t_peer_registry *registry, uint32_t pid);
bool peer_registry_liberar_cpu_por_id(t_peer_registry *registry, uint32_t cpu_runtime_id);
bool peer_registry_cpu_pid_por_fd(t_peer_registry *registry, int fd, uint32_t *pid_out);
bool peer_registry_cpu_reserva_por_pid(t_peer_registry *registry, uint32_t pid, t_cpu_reserva *reserva_out);

t_io_peer *peer_registry_add_io(t_peer_registry *registry, int fd, t_tipo_io_sched tipo, const char *nombre);
bool peer_registry_remove_io_by_fd(t_peer_registry *registry, int fd);
size_t peer_registry_io_count(t_peer_registry *registry, t_tipo_io_sched tipo);
size_t peer_registry_total_io_count(t_peer_registry *registry);
size_t peer_registry_io_disponibles_count(t_peer_registry *registry, t_tipo_io_sched tipo);
bool peer_registry_reservar_io_disponible(t_peer_registry *registry, t_tipo_io_sched tipo, uint32_t pid, t_io_reserva *reserva);
bool peer_registry_liberar_io_por_fd(t_peer_registry *registry, int fd);

#endif
