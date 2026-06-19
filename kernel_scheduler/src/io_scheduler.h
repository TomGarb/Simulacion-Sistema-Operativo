#ifndef KERNEL_SCHEDULER_IO_SCHEDULER_H_
#define KERNEL_SCHEDULER_IO_SCHEDULER_H_

#include "peer_registry.h"
#include "scheduler.h"
#include "syscalls.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct t_io_scheduler t_io_scheduler;

typedef bool (*t_io_sender_sleep)(int fd_io, uint32_t pid, uint32_t milisegundos, void *ctx);
typedef bool (*t_io_sender_stdin)(int fd_io, uint32_t pid, uint32_t cantidad, void *ctx);
typedef bool (*t_io_sender_stdout)(int fd_io, uint32_t pid, const char *contenido, uint32_t cantidad, void *ctx);
typedef t_scheduler_mem_result (*t_io_memoria_lectura)(uint32_t pid,
                                                       uint32_t direccion,
                                                       uint32_t cantidad,
                                                       char **contenido_out,
                                                       void *ctx);
typedef t_scheduler_mem_result (*t_io_memoria_escritura)(uint32_t pid,
                                                         uint32_t direccion,
                                                         const void *datos,
                                                         uint32_t cantidad,
                                                         void *ctx);

t_io_scheduler *io_scheduler_crear(t_scheduler_state *scheduler,
                                   t_peer_registry *registry,
                                   t_io_sender_sleep enviar_sleep,
                                   t_io_sender_stdin enviar_stdin,
                                   t_io_sender_stdout enviar_stdout,
                                   void *io_ctx,
                                   t_io_memoria_lectura leer_memoria,
                                   t_io_memoria_escritura escribir_memoria,
                                   void *memoria_ctx);
void io_scheduler_destruir(t_io_scheduler *io_scheduler);
void io_scheduler_set_mutex_table(t_io_scheduler *io_scheduler, t_mutex_table *mutex_table);

bool io_scheduler_encolar_syscall(t_io_scheduler *io_scheduler, const t_scheduler_syscall_request *request);
size_t io_scheduler_despachar_disponibles(t_io_scheduler *io_scheduler, t_tipo_io_sched tipo);
bool io_scheduler_completar(t_io_scheduler *io_scheduler,
                             int fd_io,
                             uint32_t pid,
                             const void *datos,
                             uint32_t cantidad,
                             char **log_out);
size_t io_scheduler_remover_pid(t_io_scheduler *io_scheduler, uint32_t pid);
size_t io_scheduler_pendientes(t_io_scheduler *io_scheduler, t_tipo_io_sched tipo);

#endif
