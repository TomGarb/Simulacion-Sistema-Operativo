#include "conexiones.h"
#include "io_scheduler.h"
#include "mutex_table.h"
#include "scheduler.h"

#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

typedef struct
{
    t_scheduler_mem_op ops[8];
    uint32_t pids[8];
    size_t cantidad;
} t_mem_fake;

static bool memoria_registrar(t_scheduler_mem_op op, uint32_t pid, const char *path, void *ctx)
{
    (void) path;
    t_mem_fake *fake = ctx;
    assert(fake->cantidad < 8u);
    fake->ops[fake->cantidad] = op;
    fake->pids[fake->cantidad] = pid;
    fake->cantidad++;
    return true;
}

typedef struct
{
    uint32_t pids[8];
    size_t cantidad;
} t_dispatch_fake;

typedef struct
{
    uint32_t write_pid;
    uint32_t write_dir;
    uint32_t write_cantidad;
    char write_data[32];
    uint32_t read_pid;
    uint32_t read_dir;
    uint32_t read_cantidad;
    size_t escrituras;
    size_t lecturas;
} t_mem_io_fake;

static bool dispatch_registrar(int cpu_fd, t_op_code op, uint32_t pid, uint32_t dispatch_generation, void *ctx)
{
    (void) cpu_fd;
    (void) dispatch_generation;
    assert(op == OP_DISPATCH);
    t_dispatch_fake *fake = ctx;
    fake->pids[fake->cantidad++] = pid;
    return true;
}

static bool io_sleep_ok(int fd_io, uint32_t pid, uint32_t milisegundos, void *ctx)
{
    (void) fd_io;
    (void) pid;
    (void) milisegundos;
    (void) ctx;
    return true;
}

static bool io_stdin_ok(int fd_io, uint32_t pid, uint32_t cantidad, void *ctx)
{
    (void) fd_io;
    (void) pid;
    (void) cantidad;
    (void) ctx;
    return true;
}

static bool io_stdout_ok(int fd_io, uint32_t pid, const char *contenido, uint32_t cantidad, void *ctx)
{
    (void) fd_io;
    (void) pid;
    assert(cantidad == 4u);
    assert(strncmp(contenido, "peer", 4u) == 0);
    (void) ctx;
    return true;
}

static t_scheduler_mem_result memoria_escribir_io(uint32_t pid,
                                                  uint32_t direccion,
                                                  const void *datos,
                                                  uint32_t cantidad,
                                                  void *ctx)
{
    t_mem_io_fake *fake = ctx;
    fake->write_pid = pid;
    fake->write_dir = direccion;
    fake->write_cantidad = cantidad;
    fake->escrituras++;
    snprintf(fake->write_data, sizeof(fake->write_data), "%.*s", (int) cantidad, (const char *) datos);
    return SCHED_MEM_RESULT_OK;
}

static t_scheduler_mem_result memoria_leer_io(uint32_t pid,
                                              uint32_t direccion,
                                              uint32_t cantidad,
                                              char **contenido_out,
                                              void *ctx)
{
    t_mem_io_fake *fake = ctx;
    fake->read_pid = pid;
    fake->read_dir = direccion;
    fake->read_cantidad = cantidad;
    fake->lecturas++;
    *contenido_out = strdup("peer");
    return *contenido_out != NULL ? SCHED_MEM_RESULT_OK : SCHED_MEM_RESULT_ERROR;
}

static t_paquete *paquete_syscall(uint32_t pid, t_scheduler_syscall_tipo tipo, const char **params, uint32_t cantidad)
{
    uint32_t size = sizeof(uint32_t) * 3u;
    for (uint32_t i = 0; i < cantidad; i++)
    {
        size += sizeof(uint32_t) + (uint32_t) strlen(params[i]);
    }

    t_buffer *buffer = buffer_crear(size);
    buffer_agregar_uint32(buffer, pid);
    buffer_agregar_uint32(buffer, (uint32_t) tipo);
    buffer_agregar_uint32(buffer, cantidad);
    for (uint32_t i = 0; i < cantidad; i++)
    {
        buffer_agregar_string(buffer, (uint32_t) strlen(params[i]), (char *) params[i]);
    }
    return paquete_crear(OP_SYSCALL, buffer);
}

static t_paquete *paquete_pid_motivo(t_op_code op, uint32_t pid, uint32_t motivo, uint32_t dispatch_generation)
{
    t_buffer *buffer = buffer_crear(sizeof(uint32_t) * 3u);
    buffer_agregar_uint32(buffer, pid);
    buffer_agregar_uint32(buffer, motivo);
    buffer_agregar_uint32(buffer, dispatch_generation);
    return paquete_crear(op, buffer);
}

static t_paquete *paquete_io_finalizada(uint32_t pid, const char *datos, uint32_t cantidad)
{
    t_buffer *buffer = buffer_crear(sizeof(uint32_t) + cantidad);
    buffer_agregar_uint32(buffer, pid);
    if (cantidad > 0u)
    {
        buffer_agregar(buffer, (void *) datos, cantidad);
    }
    return paquete_crear(OP_IO_FINALIZADA, buffer);
}

static t_pcb *crear_exec(t_scheduler_state *scheduler, t_peer_registry *registry, int cpu_fd, t_dispatch_fake *dispatch)
{
    t_pcb *pcb = scheduler_iniciar_proceso(scheduler, "/programas/peer.ansisop", 1);
    assert(pcb != NULL);
    assert(scheduler_admitir_siguiente_new(scheduler) == pcb);
    assert(peer_registry_add_cpu(registry, cpu_fd) != NULL);
    assert(scheduler_dispatch_fifo(scheduler, registry, dispatch_registrar, dispatch) == 1u);
    assert(pcb->estado == ESTADO_EXEC);
    return pcb;
}

int run_test_peer_loop_routing(void)
{
    t_mem_fake memoria = {0};
    t_mem_io_fake memoria_io = {0};
    t_dispatch_fake dispatch = {0};
    t_scheduler_state *scheduler = scheduler_crear(memoria_registrar, &memoria);
    t_peer_registry *registry = peer_registry_create();
    t_mutex_table *mutex_table = mutex_table_crear();
    assert(scheduler != NULL);
    assert(registry != NULL);
    assert(mutex_table != NULL);

    assert(peer_registry_add_io(registry, 91, IO_SLEEP, "sleep-1") != NULL);
    assert(peer_registry_add_io(registry, 92, IO_STDIN, "stdin-1") != NULL);
    assert(peer_registry_add_io(registry, 93, IO_STDOUT, "stdout-1") != NULL);
    t_io_scheduler *io_scheduler = io_scheduler_crear(scheduler, registry,
                                                       io_sleep_ok, io_stdin_ok, io_stdout_ok, NULL,
                                                       memoria_leer_io, memoria_escribir_io, &memoria_io);
    assert(io_scheduler != NULL);

    t_conexiones_runtime runtime = {
        .scheduler = scheduler,
        .registry = registry,
        .mutex_table = mutex_table,
        .io_scheduler = io_scheduler,
        .algoritmo = CONEXIONES_PLANIFICACION_FIFO,
        .quantum_ms = 0,
        .enviar_dispatch = dispatch_registrar,
        .dispatch_ctx = &dispatch,
    };

    t_pcb *sleep_pcb = crear_exec(scheduler, registry, 41, &dispatch);
    const char *sleep_args[] = {"25"};
    t_paquete *sleep_packet = paquete_syscall(sleep_pcb->pid, SCHED_SYSCALL_SLEEP, sleep_args, 1u);
    assert(conexiones_procesar_paquete_cpu(&runtime, 41, sleep_packet));
    paquete_destruir(sleep_packet);
    assert(sleep_pcb->estado == ESTADO_BLOCK);
    assert(io_scheduler_pendientes(io_scheduler, IO_SLEEP) == 0u);

    t_paquete *fin_sleep = paquete_io_finalizada(sleep_pcb->pid, NULL, 0u);
    assert(conexiones_procesar_paquete_io(&runtime, 91, fin_sleep));
    paquete_destruir(fin_sleep);
    assert(sleep_pcb->estado == ESTADO_EXEC);

    t_pcb *stdin_pcb = crear_exec(scheduler, registry, 44, &dispatch);
    const char *stdin_args[] = {"4096", "4"};
    t_paquete *stdin_packet = paquete_syscall(stdin_pcb->pid, SCHED_SYSCALL_STDIN, stdin_args, 2u);
    assert(conexiones_procesar_paquete_cpu(&runtime, 44, stdin_packet));
    paquete_destruir(stdin_packet);
    t_paquete *fin_stdin = paquete_io_finalizada(stdin_pcb->pid, "data", 4u);
    assert(conexiones_procesar_paquete_io(&runtime, 92, fin_stdin));
    paquete_destruir(fin_stdin);
    assert(memoria_io.escrituras == 1u);
    assert(memoria_io.write_pid == stdin_pcb->pid);
    assert(memoria_io.write_dir == 4096u);
    assert(strcmp(memoria_io.write_data, "data") == 0);

    t_pcb *stdout_pcb = crear_exec(scheduler, registry, 45, &dispatch);
    const char *stdout_args[] = {"8192", "4"};
    t_paquete *stdout_packet = paquete_syscall(stdout_pcb->pid, SCHED_SYSCALL_STDOUT, stdout_args, 2u);
    assert(conexiones_procesar_paquete_cpu(&runtime, 45, stdout_packet));
    paquete_destruir(stdout_packet);
    assert(memoria_io.lecturas == 1u);
    assert(memoria_io.read_pid == stdout_pcb->pid);
    assert(memoria_io.read_dir == 8192u);

    t_pcb *rr_pcb = crear_exec(scheduler, registry, 42, &dispatch);
    runtime.algoritmo = CONEXIONES_PLANIFICACION_RR;
    t_paquete *desalojo = paquete_pid_motivo(OP_PROCESO_DESALOJADO, rr_pcb->pid, SCHED_INT_FIN_QUANTUM, rr_pcb->dispatch_generation);
    assert(conexiones_procesar_paquete_cpu(&runtime, 42, desalojo));
    paquete_destruir(desalojo);
    assert(rr_pcb->estado == ESTADO_EXEC);

    t_pcb *exit_pcb = crear_exec(scheduler, registry, 43, &dispatch);
    t_paquete *finalizado = paquete_pid_motivo(OP_PROCESO_FINALIZADO, exit_pcb->pid, 0u, exit_pcb->dispatch_generation);
    assert(conexiones_procesar_paquete_cpu(&runtime, 43, finalizado));
    paquete_destruir(finalizado);
    assert(exit_pcb->estado == ESTADO_EXIT);
    assert(memoria.ops[memoria.cantidad - 1u] == SCHED_MEM_FINALIZAR_PROCESO);
    assert(memoria.pids[memoria.cantidad - 1u] == exit_pcb->pid);

    io_scheduler_destruir(io_scheduler);
    mutex_table_destruir(mutex_table);
    peer_registry_destroy(registry);
    scheduler_destruir(scheduler);
    return 0;
}
