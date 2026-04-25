#include "configuracion.h"
#include "conexiones.h"
#include "globals.h"
#include "io_scheduler.h"
#include "memory_contract.h"
#include "mutex_table.h"
#include "scheduler.h"

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static pthread_mutex_t mutex_kernel_memory = PTHREAD_MUTEX_INITIALIZER;

static void log_scheduler_runtime(const char *mensaje, void *ctx)
{
    (void) ctx;
    if (logger != NULL && mensaje != NULL)
    {
        log_info(logger, "%s", mensaje);
    }
}

static uint32_t parse_uint_default(const char *texto, uint32_t valor_default)
{
    return texto != NULL && texto[0] != '\0' ? (uint32_t) strtoul(texto, NULL, 10) : valor_default;
}

static bool enviar_memoria_kernel(t_scheduler_mem_op op, uint32_t pid, const char *path, void *ctx)
{
    (void) ctx;
    if (op == SCHED_MEM_ALLOC || op == SCHED_MEM_FREE)
    {
        char *separador = path != NULL ? strchr(path, ':') : NULL;
        uint32_t segmento = parse_uint_default(path, 0u);
        uint32_t tamanio = separador != NULL ? parse_uint_default(separador + 1, 0u) : 0u;
        pthread_mutex_lock(&mutex_kernel_memory);
        bool ok = memory_contract_ejecutar_operacion(fd_kernel_memory,
                                                     op,
                                                     pid,
                                                     segmento,
                                                     tamanio,
                                                     NULL,
                                                     0u);
        pthread_mutex_unlock(&mutex_kernel_memory);
        return ok;
    }

    t_op_code codigo = op == SCHED_MEM_CREAR_PROCESO ? OP_CREAR_PROCESO : OP_FINALIZAR_PROCESO;
    uint32_t len_path = path != NULL ? (uint32_t) strlen(path) : 0u;
    uint32_t size = sizeof(uint32_t) + (op == SCHED_MEM_CREAR_PROCESO ? sizeof(uint32_t) + len_path : 0u);
    t_buffer *buffer = buffer_crear(size);
    if (buffer == NULL)
    {
        return false;
    }
    buffer_agregar_uint32(buffer, pid);
    if (op == SCHED_MEM_CREAR_PROCESO)
    {
        buffer_agregar_string(buffer, len_path, (char *) path);
    }
    t_paquete *paquete = paquete_crear(codigo, buffer);
    if (paquete == NULL)
    {
        buffer_destruir(buffer);
        return false;
    }
    pthread_mutex_lock(&mutex_kernel_memory);
    enviar_paquete(paquete, fd_kernel_memory);
    paquete_destruir(paquete);
    bool ok = op != SCHED_MEM_CREAR_PROCESO || memory_contract_esperar_ok(fd_kernel_memory);
    pthread_mutex_unlock(&mutex_kernel_memory);
    return ok;
}

static bool leer_memoria_kernel(uint32_t pid, uint32_t direccion, uint32_t cantidad, char **contenido_out, void *ctx)
{
    (void) ctx;
    pthread_mutex_lock(&mutex_kernel_memory);
    bool ok = memory_contract_leer(fd_kernel_memory, pid, direccion, cantidad, contenido_out);
    pthread_mutex_unlock(&mutex_kernel_memory);
    return ok;
}

static bool escribir_memoria_kernel(uint32_t pid, uint32_t direccion, const void *datos, uint32_t cantidad, void *ctx)
{
    (void) ctx;
    pthread_mutex_lock(&mutex_kernel_memory);
    bool ok = memory_contract_escribir(fd_kernel_memory, pid, direccion, datos, cantidad);
    pthread_mutex_unlock(&mutex_kernel_memory);
    return ok;
}

static bool enviar_io_sleep(int fd_io, uint32_t pid, uint32_t milisegundos, void *ctx)
{
    (void) ctx;
    t_buffer *buffer = buffer_crear(sizeof(uint32_t) * 2u);
    buffer_agregar_uint32(buffer, pid);
    buffer_agregar_uint32(buffer, milisegundos);
    t_paquete *paquete = paquete_crear(OP_EJECUTAR_IO, buffer);
    enviar_paquete(paquete, fd_io);
    paquete_destruir(paquete);
    return true;
}

static bool enviar_io_stdin(int fd_io, uint32_t pid, uint32_t cantidad, void *ctx)
{
    (void) ctx;
    t_buffer *buffer = buffer_crear(sizeof(uint32_t) * 2u);
    buffer_agregar_uint32(buffer, pid);
    buffer_agregar_uint32(buffer, cantidad);
    t_paquete *paquete = paquete_crear(OP_EJECUTAR_IO, buffer);
    enviar_paquete(paquete, fd_io);
    paquete_destruir(paquete);
    return true;
}

static bool enviar_io_stdout(int fd_io, uint32_t pid, const char *contenido, uint32_t cantidad, void *ctx)
{
    (void) ctx;
    t_buffer *buffer = buffer_crear(sizeof(uint32_t) + sizeof(uint32_t) + cantidad);
    buffer_agregar_uint32(buffer, pid);
    buffer_agregar_string(buffer, cantidad, (char *) (contenido != NULL ? contenido : ""));
    t_paquete *paquete = paquete_crear(OP_EJECUTAR_IO, buffer);
    enviar_paquete(paquete, fd_io);
    paquete_destruir(paquete);
    return true;
}

static bool validar_argumentos(int argc, char *argv[])
{
    if (argc != 3)
    {
        fprintf(stderr, "Uso: %s [config_path] [initial_process_path]\n", argv[0]);
        return false;
    }

    if (argv[1][0] == '\0' || argv[2][0] == '\0')
    {
        fprintf(stderr, "Error: config_path e initial_process_path son obligatorios\n");
        return false;
    }

    return true;
}

int main(int argc, char *argv[])
{
    if (!validar_argumentos(argc, argv))
    {
        return EXIT_FAILURE;
    }

    if (!inicializar_configuracion(argv[1]))
    {
        return EXIT_FAILURE;
    }

    if (!inicializar_globals(argv[2]))
    {
        liberar_configuracion();
        return EXIT_FAILURE;
    }

    log_info(logger, "Kernel Scheduler CP2 inicializando...");

    if (!conectar_kernel_memory())
    {
        liberar_globals();
        liberar_configuracion();
        return EXIT_FAILURE;
    }

    scheduler_core = scheduler_crear(enviar_memoria_kernel, NULL);
    scheduler_set_log_sink(scheduler_core, log_scheduler_runtime, NULL);
    mutex_table_global = mutex_table_crear();
    io_scheduler_global = io_scheduler_crear(scheduler_core,
                                             peer_registry,
                                             enviar_io_sleep,
                                             enviar_io_stdin,
                                             enviar_io_stdout,
                                             NULL,
                                             leer_memoria_kernel,
                                             escribir_memoria_kernel,
                                             NULL);
    if (scheduler_core == NULL || mutex_table_global == NULL || io_scheduler_global == NULL)
    {
        liberar_globals();
        liberar_configuracion();
        return EXIT_FAILURE;
    }

    t_pcb *pid0 = scheduler_crear_proceso_inicial(scheduler_core, ruta_proceso_inicial, 0);
    if (pid0 == NULL || scheduler_admitir_siguiente_new(scheduler_core) == NULL)
    {
        liberar_globals();
        liberar_configuracion();
        return EXIT_FAILURE;
    }

    if (!iniciar_servidor_scheduler())
    {
        liberar_globals();
        liberar_configuracion();
        return EXIT_FAILURE;
    }

    esperar_servidor_scheduler();

    liberar_globals();
    liberar_configuracion();
    return EXIT_SUCCESS;
}
