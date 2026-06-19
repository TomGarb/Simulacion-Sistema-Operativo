#include "io_scheduler.h"
#include "scheduler.h"
#include "syscalls.h"

#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct
{
    int fd[8];
    t_tipo_io_sched tipo[8];
    uint32_t pid[8];
    uint32_t numero[8];
    char contenido[8][64];
    size_t cantidad;
} t_io_fake;

static bool io_registrar_sleep(int fd_io, uint32_t pid, uint32_t milisegundos, void *ctx)
{
    t_io_fake *fake = ctx;
    assert(fake->cantidad < 8u);
    fake->fd[fake->cantidad] = fd_io;
    fake->tipo[fake->cantidad] = IO_SLEEP;
    fake->pid[fake->cantidad] = pid;
    fake->numero[fake->cantidad] = milisegundos;
    fake->contenido[fake->cantidad][0] = '\0';
    fake->cantidad++;
    return true;
}

static bool io_registrar_stdin(int fd_io, uint32_t pid, uint32_t cantidad, void *ctx)
{
    t_io_fake *fake = ctx;
    assert(fake->cantidad < 8u);
    fake->fd[fake->cantidad] = fd_io;
    fake->tipo[fake->cantidad] = IO_STDIN;
    fake->pid[fake->cantidad] = pid;
    fake->numero[fake->cantidad] = cantidad;
    fake->contenido[fake->cantidad][0] = '\0';
    fake->cantidad++;
    return true;
}

static bool io_registrar_stdout(int fd_io, uint32_t pid, const char *contenido, uint32_t cantidad, void *ctx)
{
    t_io_fake *fake = ctx;
    assert(fake->cantidad < 8u);
    fake->fd[fake->cantidad] = fd_io;
    fake->tipo[fake->cantidad] = IO_STDOUT;
    fake->pid[fake->cantidad] = pid;
    fake->numero[fake->cantidad] = cantidad;
    snprintf(fake->contenido[fake->cantidad], sizeof(fake->contenido[fake->cantidad]), "%.*s", (int) cantidad, contenido);
    fake->cantidad++;
    return true;
}

typedef struct
{
    uint32_t write_pid;
    uint32_t write_dir;
    uint32_t write_cantidad;
    char write_data[64];
    uint32_t read_pid;
    uint32_t read_dir;
    uint32_t read_cantidad;
    const char *read_respuesta;
    bool fail_read;
    bool fail_write;
    size_t lecturas;
    size_t escrituras;
} t_mem_io_fake;

static t_scheduler_mem_result memoria_escribir(uint32_t pid,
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
    if (fake->fail_write)
    {
        return SCHED_MEM_RESULT_ERROR;
    }
    snprintf(fake->write_data, sizeof(fake->write_data), "%.*s", (int) cantidad, (const char *) datos);
    return SCHED_MEM_RESULT_OK;
}

static t_scheduler_mem_result memoria_leer(uint32_t pid,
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
    if (fake->fail_read)
    {
        *contenido_out = NULL;
        return SCHED_MEM_RESULT_ERROR;
    }
    *contenido_out = strdup(fake->read_respuesta != NULL ? fake->read_respuesta : "");
    return *contenido_out != NULL ? SCHED_MEM_RESULT_OK : SCHED_MEM_RESULT_ERROR;
}

typedef struct
{
    uint32_t pids[8];
    size_t cantidad;
} t_dispatch_fake;

static bool dispatch_registrar(int cpu_fd, t_op_code op, uint32_t pid, uint32_t dispatch_generation, void *ctx)
{
    (void) cpu_fd;
    (void) dispatch_generation;
    assert(op == OP_DISPATCH);
    t_dispatch_fake *fake = ctx;
    fake->pids[fake->cantidad++] = pid;
    return true;
}

static t_pcb *crear_exec(t_scheduler_state *scheduler, t_peer_registry *registry, int cpu_fd)
{
    t_pcb *pcb = scheduler_iniciar_proceso(scheduler, "/programas/io.ansisop", 1);
    assert(pcb != NULL);
    assert(scheduler_admitir_siguiente_new(scheduler) == pcb);
    assert(peer_registry_add_cpu(registry, cpu_fd) != NULL);
    t_dispatch_fake dispatch = {0};
    assert(scheduler_dispatch_fifo(scheduler, registry, dispatch_registrar, &dispatch) >= 1u);
    bool despacho_pid = false;
    for (size_t i = 0; i < dispatch.cantidad; i++)
    {
        if (dispatch.pids[i] == pcb->pid)
        {
            despacho_pid = true;
        }
    }
    assert(despacho_pid);
    assert(pcb->estado == ESTADO_EXEC);
    return pcb;
}

int run_test_io_scheduler(void)
{
    t_scheduler_state *scheduler = scheduler_crear(NULL, NULL);
    t_peer_registry *registry = peer_registry_create();
    assert(scheduler != NULL);
    assert(registry != NULL);

    t_io_fake io = {0};
    t_mem_io_fake memoria = {.read_respuesta = "hola"};
    t_io_scheduler *io_scheduler = io_scheduler_crear(scheduler, registry,
                                                       io_registrar_sleep,
                                                       io_registrar_stdin,
                                                       io_registrar_stdout,
                                                       &io,
                                                       memoria_leer,
                                                       memoria_escribir,
                                                       &memoria);
    assert(io_scheduler != NULL);

    assert(peer_registry_add_io(registry, 91, IO_SLEEP, "sleep-1") != NULL);
    assert(peer_registry_add_io(registry, 92, IO_STDIN, "stdin-1") != NULL);
    assert(peer_registry_add_io(registry, 93, IO_STDOUT, "stdout-1") != NULL);

    t_pcb *sleep_a = crear_exec(scheduler, registry, 41);
    const char *sleep_a_args[] = {"250"};
    t_scheduler_syscall_request sleep_a_req = {.pid = sleep_a->pid, .tipo = SCHED_SYSCALL_SLEEP, .cantidad_parametros = 1, .parametros = sleep_a_args};
    assert(scheduler_atender_syscall_io(scheduler, registry, io_scheduler, &sleep_a_req) == SCHED_SYSCALL_BLOQUEA);
    assert(io_scheduler_pendientes(io_scheduler, IO_SLEEP) == 1u);

    t_pcb *sleep_b = crear_exec(scheduler, registry, 42);
    const char *sleep_b_args[] = {"900"};
    t_scheduler_syscall_request sleep_b_req = {.pid = sleep_b->pid, .tipo = SCHED_SYSCALL_SLEEP, .cantidad_parametros = 1, .parametros = sleep_b_args};
    assert(scheduler_atender_syscall_io(scheduler, registry, io_scheduler, &sleep_b_req) == SCHED_SYSCALL_BLOQUEA);
    assert(io_scheduler_pendientes(io_scheduler, IO_SLEEP) == 2u);

    assert(io_scheduler_despachar_disponibles(io_scheduler, IO_SLEEP) == 1u);
    assert(io.cantidad == 1u);
    assert(io.fd[0] == 91);
    assert(io.pid[0] == sleep_a->pid);
    assert(io.numero[0] == 250u);
    assert(io_scheduler_pendientes(io_scheduler, IO_SLEEP) == 1u);
    assert(io_scheduler_despachar_disponibles(io_scheduler, IO_SLEEP) == 0u);

    char *log_fin = NULL;
    assert(io_scheduler_completar(io_scheduler, 91, sleep_a->pid, NULL, 0u, &log_fin));
    assert(log_fin != NULL);
    assert(strcmp(log_fin, "## (0) finalizó IO y pasa a READY / SUSP. READY") == 0);
    free(log_fin);
    assert(sleep_a->estado == ESTADO_READY);
    assert(scheduler_cantidad_ready(scheduler) == 1u);
    assert(io_scheduler_despachar_disponibles(io_scheduler, IO_SLEEP) == 1u);
    assert(io.cantidad == 2u);
    assert(io.pid[1] == sleep_b->pid);
    assert(io.numero[1] == 900u);

    io_scheduler_destruir(io_scheduler);
    peer_registry_destroy(registry);
    scheduler_destruir(scheduler);

    scheduler = scheduler_crear(NULL, NULL);
    registry = peer_registry_create();
    assert(scheduler != NULL);
    assert(registry != NULL);
    assert(peer_registry_add_io(registry, 92, IO_STDIN, "stdin-1") != NULL);
    assert(peer_registry_add_io(registry, 93, IO_STDOUT, "stdout-1") != NULL);
    memset(&io, 0, sizeof(io));
    memset(&memoria, 0, sizeof(memoria));
    memoria.read_respuesta = "hola";
    io_scheduler = io_scheduler_crear(scheduler, registry,
                                      io_registrar_sleep,
                                      io_registrar_stdin,
                                      io_registrar_stdout,
                                      &io,
                                      memoria_leer,
                                      memoria_escribir,
                                      &memoria);
    assert(io_scheduler != NULL);

    t_pcb *stdin_pcb = crear_exec(scheduler, registry, 43);
    const char *stdin_args[] = {"4096", "5"};
    t_scheduler_syscall_request stdin_req = {.pid = stdin_pcb->pid, .tipo = SCHED_SYSCALL_STDIN, .cantidad_parametros = 2, .parametros = stdin_args};
    assert(scheduler_atender_syscall_io(scheduler, registry, io_scheduler, &stdin_req) == SCHED_SYSCALL_BLOQUEA);
    assert(io_scheduler_despachar_disponibles(io_scheduler, IO_STDIN) == 1u);
    assert(io.tipo[0] == IO_STDIN);
    assert(io.pid[0] == stdin_pcb->pid);
    assert(io.numero[0] == 5u);
    assert(io_scheduler_completar(io_scheduler, 92, stdin_pcb->pid, "abcde", 5u, NULL));
    assert(memoria.write_pid == stdin_pcb->pid);
    assert(memoria.write_dir == 4096u);
    assert(memoria.write_cantidad == 5u);
    assert(memoria.escrituras == 1u);
    assert(strcmp(memoria.write_data, "abcde") == 0);
    assert(stdin_pcb->estado == ESTADO_READY);

    t_pcb *stdout_pcb = crear_exec(scheduler, registry, 44);
    const char *stdout_args[] = {"8192", "4"};
    t_scheduler_syscall_request stdout_req = {.pid = stdout_pcb->pid, .tipo = SCHED_SYSCALL_STDOUT, .cantidad_parametros = 2, .parametros = stdout_args};
    assert(scheduler_atender_syscall_io(scheduler, registry, io_scheduler, &stdout_req) == SCHED_SYSCALL_BLOQUEA);
    assert(io_scheduler_despachar_disponibles(io_scheduler, IO_STDOUT) == 1u);
    assert(memoria.read_pid == stdout_pcb->pid);
    assert(memoria.read_dir == 8192u);
    assert(memoria.read_cantidad == 4u);
    assert(memoria.lecturas == 1u);
    assert(io.tipo[1] == IO_STDOUT);
    assert(strcmp(io.contenido[1], "hola") == 0);
    assert(io_scheduler_completar(io_scheduler, 93, stdout_pcb->pid, NULL, 0u, NULL));
    assert(stdout_pcb->estado == ESTADO_READY);

    t_pcb *stdout_fail = crear_exec(scheduler, registry, 45);
    memoria.fail_read = true;
    t_scheduler_syscall_request stdout_fail_req = {.pid = stdout_fail->pid, .tipo = SCHED_SYSCALL_STDOUT, .cantidad_parametros = 2, .parametros = stdout_args};
    assert(scheduler_atender_syscall_io(scheduler, registry, io_scheduler, &stdout_fail_req) == SCHED_SYSCALL_BLOQUEA);
    assert(io_scheduler_despachar_disponibles(io_scheduler, IO_STDOUT) == 0u);
    assert(stdout_fail->estado == ESTADO_EXIT);
    assert(peer_registry_io_disponibles_count(registry, IO_STDOUT) == 1u);
    memoria.fail_read = false;

    t_pcb *stdin_fail = crear_exec(scheduler, registry, 46);
    memoria.fail_write = true;
    t_scheduler_syscall_request stdin_fail_req = {.pid = stdin_fail->pid, .tipo = SCHED_SYSCALL_STDIN, .cantidad_parametros = 2, .parametros = stdin_args};
    assert(scheduler_atender_syscall_io(scheduler, registry, io_scheduler, &stdin_fail_req) == SCHED_SYSCALL_BLOQUEA);
    assert(io_scheduler_despachar_disponibles(io_scheduler, IO_STDIN) == 1u);
    assert(!io_scheduler_completar(io_scheduler, 92, stdin_fail->pid, "zzzzz", 5u, NULL));
    assert(stdin_fail->estado == ESTADO_EXIT);
    assert(peer_registry_io_disponibles_count(registry, IO_STDIN) == 1u);

    io_scheduler_destruir(io_scheduler);
    peer_registry_destroy(registry);
    scheduler_destruir(scheduler);
    return 0;
}
