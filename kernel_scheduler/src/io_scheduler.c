#include "io_scheduler.h"
#include "mutex_table.h"
#include "scheduler_log.h"

#include <commons/collections/list.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>

typedef struct
{
    uint32_t pid;
    t_tipo_io_sched tipo;
    uint32_t direccion;
    uint32_t cantidad;
    uint32_t milisegundos;
    int fd_io;
} t_io_request;

struct t_io_scheduler
{
    pthread_mutex_t mutex;
    t_scheduler_state *scheduler;
    t_peer_registry *registry;
    t_mutex_table *mutex_table;
    t_list *pendientes[3];
    t_list *en_ejecucion;
    t_io_sender_sleep enviar_sleep;
    t_io_sender_stdin enviar_stdin;
    t_io_sender_stdout enviar_stdout;
    void *io_ctx;
    t_io_memoria_lectura leer_memoria;
    t_io_memoria_escritura escribir_memoria;
    void *memoria_ctx;
};

static bool noop_sleep(int fd_io, uint32_t pid, uint32_t milisegundos, void *ctx)
{
    (void) fd_io;
    (void) pid;
    (void) milisegundos;
    (void) ctx;
    return true;
}

static bool noop_stdin(int fd_io, uint32_t pid, uint32_t cantidad, void *ctx)
{
    (void) fd_io;
    (void) pid;
    (void) cantidad;
    (void) ctx;
    return true;
}

static bool noop_stdout(int fd_io, uint32_t pid, const char *contenido, uint32_t cantidad, void *ctx)
{
    (void) fd_io;
    (void) pid;
    (void) contenido;
    (void) cantidad;
    (void) ctx;
    return true;
}

static t_scheduler_mem_result noop_leer(uint32_t pid,
                                        uint32_t direccion,
                                        uint32_t cantidad,
                                        char **contenido_out,
                                        void *ctx)
{
    (void) pid;
    (void) direccion;
    (void) ctx;
    char *contenido = calloc((size_t) cantidad + 1u, sizeof(char));
    if (contenido_out != NULL)
    {
        *contenido_out = contenido;
    }
    return contenido != NULL ? SCHED_MEM_RESULT_OK : SCHED_MEM_RESULT_ERROR;
}

static t_scheduler_mem_result noop_escribir(uint32_t pid,
                                            uint32_t direccion,
                                            const void *datos,
                                            uint32_t cantidad,
                                            void *ctx)
{
    (void) pid;
    (void) direccion;
    (void) datos;
    (void) cantidad;
    (void) ctx;
    return SCHED_MEM_RESULT_OK;
}

static int indice_tipo(t_tipo_io_sched tipo)
{
    switch (tipo)
    {
        case IO_STDIN: return 0;
        case IO_STDOUT: return 1;
        case IO_SLEEP: return 2;
        case IO_UNKNOWN:
        default: return -1;
    }
}

static uint32_t parametro_uint(const char *valor)
{
    return (uint32_t) strtoul(valor != NULL ? valor : "0", NULL, 10);
}

static t_io_request *request_crear(const t_scheduler_syscall_request *syscall)
{
    if (syscall == NULL)
    {
        return NULL;
    }

    t_io_request *request = calloc(1, sizeof(*request));
    if (request == NULL)
    {
        return NULL;
    }

    request->pid = syscall->pid;
    request->fd_io = -1;
    switch (syscall->tipo)
    {
        case SCHED_SYSCALL_SLEEP:
            if (syscall->cantidad_parametros != 1u || syscall->parametros == NULL)
            {
                free(request);
                return NULL;
            }
            request->tipo = IO_SLEEP;
            request->milisegundos = parametro_uint(syscall->parametros[0]);
            request->cantidad = request->milisegundos;
            return request;

        case SCHED_SYSCALL_STDIN:
        case SCHED_SYSCALL_STDOUT:
            if (syscall->cantidad_parametros != 2u || syscall->parametros == NULL)
            {
                free(request);
                return NULL;
            }
            request->tipo = syscall->tipo == SCHED_SYSCALL_STDIN ? IO_STDIN : IO_STDOUT;
            request->direccion = parametro_uint(syscall->parametros[0]);
            request->cantidad = parametro_uint(syscall->parametros[1]);
            return request;

        default:
            free(request);
            return NULL;
    }
}

t_io_scheduler *io_scheduler_crear(t_scheduler_state *scheduler,
                                   t_peer_registry *registry,
                                   t_io_sender_sleep enviar_sleep,
                                   t_io_sender_stdin enviar_stdin,
                                   t_io_sender_stdout enviar_stdout,
                                   void *io_ctx,
                                   t_io_memoria_lectura leer_memoria,
                                   t_io_memoria_escritura escribir_memoria,
                                   void *memoria_ctx)
{
    if (scheduler == NULL || registry == NULL)
    {
        return NULL;
    }

    t_io_scheduler *io_scheduler = calloc(1, sizeof(*io_scheduler));
    if (io_scheduler == NULL)
    {
        return NULL;
    }

    pthread_mutex_init(&io_scheduler->mutex, NULL);
    io_scheduler->scheduler = scheduler;
    io_scheduler->registry = registry;
    io_scheduler->enviar_sleep = enviar_sleep != NULL ? enviar_sleep : noop_sleep;
    io_scheduler->enviar_stdin = enviar_stdin != NULL ? enviar_stdin : noop_stdin;
    io_scheduler->enviar_stdout = enviar_stdout != NULL ? enviar_stdout : noop_stdout;
    io_scheduler->io_ctx = io_ctx;
    io_scheduler->leer_memoria = leer_memoria != NULL ? leer_memoria : noop_leer;
    io_scheduler->escribir_memoria = escribir_memoria != NULL ? escribir_memoria : noop_escribir;
    io_scheduler->memoria_ctx = memoria_ctx;
    io_scheduler->en_ejecucion = list_create();

    for (int i = 0; i < 3; i++)
    {
        io_scheduler->pendientes[i] = list_create();
    }

    if (io_scheduler->en_ejecucion == NULL || io_scheduler->pendientes[0] == NULL ||
        io_scheduler->pendientes[1] == NULL || io_scheduler->pendientes[2] == NULL)
    {
        io_scheduler_destruir(io_scheduler);
        return NULL;
    }

    return io_scheduler;
}

void io_scheduler_destruir(t_io_scheduler *io_scheduler)
{
    if (io_scheduler == NULL)
    {
        return;
    }

    for (int i = 0; i < 3; i++)
    {
        if (io_scheduler->pendientes[i] != NULL)
        {
            list_destroy_and_destroy_elements(io_scheduler->pendientes[i], free);
        }
    }
    if (io_scheduler->en_ejecucion != NULL)
    {
        list_destroy_and_destroy_elements(io_scheduler->en_ejecucion, free);
    }
    pthread_mutex_destroy(&io_scheduler->mutex);
    free(io_scheduler);
}

void io_scheduler_set_mutex_table(t_io_scheduler *io_scheduler, t_mutex_table *mutex_table)
{
    if (io_scheduler == NULL)
    {
        return;
    }

    pthread_mutex_lock(&io_scheduler->mutex);
    io_scheduler->mutex_table = mutex_table;
    pthread_mutex_unlock(&io_scheduler->mutex);
}

static const char *motivo_error_memoria(t_scheduler_mem_result resultado)
{
    return resultado == SCHED_MEM_RESULT_SEG_FAULT ? "SEG_FAULT" : "ERROR_MEMORIA";
}

static bool finalizar_por_error_memoria(t_io_scheduler *io_scheduler,
                                        uint32_t pid,
                                        t_scheduler_mem_result resultado)
{
    if (io_scheduler == NULL)
    {
        return false;
    }

    const char *motivo = motivo_error_memoria(resultado);
    if (io_scheduler->mutex_table != NULL)
    {
        return scheduler_finalizar_proceso_con_recursos(io_scheduler->scheduler,
                                                        io_scheduler->registry,
                                                        io_scheduler->mutex_table,
                                                        io_scheduler,
                                                        pid,
                                                        motivo,
                                                        NULL);
    }

    return scheduler_finalizar_proceso(io_scheduler->scheduler, pid, motivo);
}

bool io_scheduler_encolar_syscall(t_io_scheduler *io_scheduler, const t_scheduler_syscall_request *syscall)
{
    if (io_scheduler == NULL)
    {
        return false;
    }

    t_io_request *request = request_crear(syscall);
    int indice = request != NULL ? indice_tipo(request->tipo) : -1;
    if (request == NULL || indice == -1)
    {
        free(request);
        return false;
    }

    pthread_mutex_lock(&io_scheduler->mutex);
    list_add(io_scheduler->pendientes[indice], request);
    pthread_mutex_unlock(&io_scheduler->mutex);
    return true;
}

static t_scheduler_mem_result enviar_request(t_io_scheduler *io_scheduler, t_io_request *request)
{
    switch (request->tipo)
    {
        case IO_SLEEP:
            return io_scheduler->enviar_sleep(request->fd_io, request->pid, request->milisegundos, io_scheduler->io_ctx) ?
                   SCHED_MEM_RESULT_OK : SCHED_MEM_RESULT_ERROR;
        case IO_STDIN:
            return io_scheduler->enviar_stdin(request->fd_io, request->pid, request->cantidad, io_scheduler->io_ctx) ?
                   SCHED_MEM_RESULT_OK : SCHED_MEM_RESULT_ERROR;
        case IO_STDOUT:
        {
            char *contenido = NULL;
            t_scheduler_mem_result resultado = io_scheduler->leer_memoria(request->pid,
                                                                         request->direccion,
                                                                         request->cantidad,
                                                                         &contenido,
                                                                         io_scheduler->memoria_ctx);
            if (resultado == SCHED_MEM_RESULT_OK)
            {
                resultado = io_scheduler->enviar_stdout(request->fd_io,
                                                       request->pid,
                                                       contenido != NULL ? contenido : "",
                                                       request->cantidad,
                                                       io_scheduler->io_ctx) ?
                            SCHED_MEM_RESULT_OK : SCHED_MEM_RESULT_ERROR;
            }
            free(contenido);
            return resultado;
        }
        case IO_UNKNOWN:
        default:
            return SCHED_MEM_RESULT_ERROR;
    }
}

size_t io_scheduler_despachar_disponibles(t_io_scheduler *io_scheduler, t_tipo_io_sched tipo)
{
    if (io_scheduler == NULL)
    {
        return 0u;
    }

    int indice = indice_tipo(tipo);
    if (indice == -1)
    {
        return 0u;
    }

    size_t despachados = 0;
    bool continuar = true;
    while (continuar)
    {
        t_io_request *request = NULL;
        t_io_reserva reserva = {0};

        pthread_mutex_lock(&io_scheduler->mutex);
        if (list_size(io_scheduler->pendientes[indice]) > 0)
        {
            request = list_remove(io_scheduler->pendientes[indice], 0);
        }
        pthread_mutex_unlock(&io_scheduler->mutex);

        if (request == NULL)
        {
            break;
        }

        if (!peer_registry_reservar_io_disponible(io_scheduler->registry, tipo, request->pid, &reserva))
        {
            pthread_mutex_lock(&io_scheduler->mutex);
            list_add_in_index(io_scheduler->pendientes[indice], 0, request);
            pthread_mutex_unlock(&io_scheduler->mutex);
            break;
        }

        request->fd_io = reserva.fd;
        t_scheduler_mem_result resultado_envio = enviar_request(io_scheduler, request);
        if (resultado_envio != SCHED_MEM_RESULT_OK)
        {
            peer_registry_liberar_io_por_fd(io_scheduler->registry, reserva.fd);
            finalizar_por_error_memoria(io_scheduler, request->pid, resultado_envio);
            free(request);
            break;
        }

        pthread_mutex_lock(&io_scheduler->mutex);
        list_add(io_scheduler->en_ejecucion, request);
        pthread_mutex_unlock(&io_scheduler->mutex);
        despachados++;
    }

    return despachados;
}

static t_io_request *quitar_en_ejecucion(t_io_scheduler *io_scheduler, int fd_io, uint32_t pid)
{
    for (int i = 0; i < list_size(io_scheduler->en_ejecucion); i++)
    {
        t_io_request *request = list_get(io_scheduler->en_ejecucion, i);
        if (request != NULL && request->fd_io == fd_io && request->pid == pid)
        {
            return list_remove(io_scheduler->en_ejecucion, i);
        }
    }
    return NULL;
}

bool io_scheduler_completar(t_io_scheduler *io_scheduler,
                            int fd_io,
                            uint32_t pid,
                            const void *datos,
                            uint32_t cantidad,
                            char **log_out)
{
    if (io_scheduler == NULL)
    {
        return false;
    }

    pthread_mutex_lock(&io_scheduler->mutex);
    t_io_request *request = quitar_en_ejecucion(io_scheduler, fd_io, pid);
    pthread_mutex_unlock(&io_scheduler->mutex);

    if (request == NULL)
    {
        return false;
    }

    t_scheduler_mem_result resultado_memoria = SCHED_MEM_RESULT_OK;
    if (request->tipo == IO_STDIN)
    {
        resultado_memoria = io_scheduler->escribir_memoria(pid,
                                                           request->direccion,
                                                           datos != NULL ? datos : "",
                                                           cantidad,
                                                           io_scheduler->memoria_ctx);
    }

    bool ok = resultado_memoria == SCHED_MEM_RESULT_OK;
    if (ok)
    {
        ok = scheduler_desbloquear_proceso(io_scheduler->scheduler, pid);
    }
    else
    {
        finalizar_por_error_memoria(io_scheduler, pid, resultado_memoria);
    }

    peer_registry_liberar_io_por_fd(io_scheduler->registry, fd_io);
    if (ok && log_out != NULL)
    {
        *log_out = scheduler_log_formatear_fin_io(pid);
    }
    free(request);
    return ok;
}

size_t io_scheduler_remover_pid(t_io_scheduler *io_scheduler, uint32_t pid)
{
    if (io_scheduler == NULL)
    {
        return 0u;
    }

    size_t removidos = 0u;
    pthread_mutex_lock(&io_scheduler->mutex);
    for (int indice = 0; indice < 3; indice++)
    {
        for (int i = 0; i < list_size(io_scheduler->pendientes[indice]);)
        {
            t_io_request *request = list_get(io_scheduler->pendientes[indice], i);
            if (request != NULL && request->pid == pid)
            {
                free(list_remove(io_scheduler->pendientes[indice], i));
                removidos++;
            }
            else
            {
                i++;
            }
        }
    }

    for (int i = 0; i < list_size(io_scheduler->en_ejecucion);)
    {
        t_io_request *request = list_get(io_scheduler->en_ejecucion, i);
        if (request != NULL && request->pid == pid)
        {
            t_io_request *removido = list_remove(io_scheduler->en_ejecucion, i);
            int fd_io = removido->fd_io;
            free(removido);
            pthread_mutex_unlock(&io_scheduler->mutex);
            peer_registry_liberar_io_por_fd(io_scheduler->registry, fd_io);
            removidos++;
            pthread_mutex_lock(&io_scheduler->mutex);
        }
        else
        {
            i++;
        }
    }
    pthread_mutex_unlock(&io_scheduler->mutex);
    return removidos;
}

size_t io_scheduler_pendientes(t_io_scheduler *io_scheduler, t_tipo_io_sched tipo)
{
    if (io_scheduler == NULL)
    {
        return 0u;
    }

    int indice = indice_tipo(tipo);
    if (indice == -1)
    {
        return 0u;
    }

    pthread_mutex_lock(&io_scheduler->mutex);
    size_t cantidad = (size_t) list_size(io_scheduler->pendientes[indice]);
    pthread_mutex_unlock(&io_scheduler->mutex);
    return cantidad;
}
