#ifndef KERNEL_SCHEDULER_SYSCALLS_H_
#define KERNEL_SCHEDULER_SYSCALLS_H_

#include "scheduler.h"

typedef struct t_io_scheduler t_io_scheduler;
typedef struct t_mutex_table t_mutex_table;

#include <stdint.h>

typedef enum
{
    SCHED_SYSCALL_MUTEX_CREATE = 0,
    SCHED_SYSCALL_MUTEX_LOCK = 1,
    SCHED_SYSCALL_MUTEX_UNLOCK = 2,
    SCHED_SYSCALL_MEM_ALLOC = 3,
    SCHED_SYSCALL_MEM_FREE = 4,
    SCHED_SYSCALL_SLEEP = 5,
    SCHED_SYSCALL_STDOUT = 6,
    SCHED_SYSCALL_STDIN = 7,
    SCHED_SYSCALL_INIT_PROC = 8,
    SCHED_SYSCALL_EXIT = 9
} t_scheduler_syscall_tipo;

typedef enum
{
    SCHED_SYSCALL_CONTINUA = 0,
    SCHED_SYSCALL_BLOQUEA,
    SCHED_SYSCALL_FINALIZA,
    SCHED_SYSCALL_ERROR
} t_scheduler_syscall_resultado;

typedef struct
{
    uint32_t pid;
    t_scheduler_syscall_tipo tipo;
    uint32_t cantidad_parametros;
    const char **parametros;
} t_scheduler_syscall_request;

const char *scheduler_syscall_nombre(t_scheduler_syscall_tipo tipo);
t_scheduler_syscall_resultado scheduler_atender_syscall(t_scheduler_state *scheduler,
                                                        t_peer_registry *registry,
                                                        const t_scheduler_syscall_request *request);
t_scheduler_syscall_resultado scheduler_atender_syscall_io(t_scheduler_state *scheduler,
                                                           t_peer_registry *registry,
                                                           t_io_scheduler *io_scheduler,
                                                           const t_scheduler_syscall_request *request);
t_scheduler_syscall_resultado scheduler_atender_syscall_mutex(t_scheduler_state *scheduler,
                                                              t_peer_registry *registry,
                                                              t_mutex_table *mutex_table,
                                                              const t_scheduler_syscall_request *request);
t_scheduler_syscall_resultado scheduler_atender_syscall_con_recursos(t_scheduler_state *scheduler,
                                                                     t_peer_registry *registry,
                                                                     t_mutex_table *mutex_table,
                                                                     t_io_scheduler *io_scheduler,
                                                                     const t_scheduler_syscall_request *request,
                                                                     char **log_finalizacion_out);

#endif
