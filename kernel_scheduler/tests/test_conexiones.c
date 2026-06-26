#include "configuracion.h"
#include "conexiones.h"
#include "globals.h"

#include <assert.h>
#include <errno.h>
#include <commons/log.h>
#include <config_utils.h>
#include <netinet/in.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/types.h>
#include <unistd.h>

typedef struct
{
    char puerto[16];
    bool rechazar_handshake;
    bool observar_inactividad;
    bool recibio_payload_extra;
} t_mock_memory_args;

static bool socket_tiene_datos(int fd, int timeout_ms)
{
    fd_set readfds;
    struct timeval timeout;

    FD_ZERO(&readfds);
    FD_SET(fd, &readfds);

    timeout.tv_sec = timeout_ms / 1000;
    timeout.tv_usec = (timeout_ms % 1000) * 1000;

    int ready = select(fd + 1, &readfds, NULL, NULL, &timeout);
    return ready > 0;
}

static void assert_socket_cerrado_por_peer(int fd, int timeout_ms)
{
    char byte = '\0';
    assert(socket_tiene_datos(fd, timeout_ms));

    ssize_t received = recv(fd, &byte, sizeof(byte), 0);
    assert(received == 0 || (received == -1 && errno != EAGAIN && errno != EWOULDBLOCK));
}

static void esperar_hasta_que(bool (*condicion)(void *), void *contexto, int timeout_ms)
{
    const int espera_us = 10 * 1000;
    int transcurrido_ms = 0;

    while (transcurrido_ms < timeout_ms)
    {
        if (condicion(contexto))
        {
            return;
        }

        usleep(espera_us);
        transcurrido_ms += 10;
    }

    assert(condicion(contexto));
}

typedef struct
{
    size_t cpus;
    size_t ios_stdout;
    size_t ios_unknown;
} t_registry_counts_esperados;

static bool registry_counts_coinciden(void *raw_context)
{
    t_registry_counts_esperados *esperados = raw_context;

    return peer_registry_cpu_count(peer_registry) == esperados->cpus
        && peer_registry_io_count(peer_registry, IO_STDOUT) == esperados->ios_stdout
        && peer_registry_io_count(peer_registry, IO_UNKNOWN) == esperados->ios_unknown;
}

static char *leer_archivo_completo(const char *ruta)
{
    FILE *file = fopen(ruta, "r");
    assert(file != NULL);

    assert(fseek(file, 0, SEEK_END) == 0);
    long length = ftell(file);
    assert(length >= 0);
    rewind(file);

    char *contenido = calloc((size_t) length + 1, sizeof(char));
    assert(contenido != NULL);
    assert(fread(contenido, 1, (size_t) length, file) == (size_t) length);

    fclose(file);
    return contenido;
}

static void assert_log_contiene(const char *mensaje)
{
    char *contenido = leer_archivo_completo("logs/KERNEL_SCHEDULER.log");
    assert(strstr(contenido, mensaje) != NULL);
    free(contenido);
}

static void reset_scheduler_config(const char *memory_port, const char *listen_port)
{
    liberar_configuracion();
    scheduler_config.LOG_LEVEL = strdup("TRACE");
    scheduler_config.PLANIFICATION_ALGORITHM = strdup("FIFO");
    scheduler_config.QUEUES_ALGORITHMS = strdup("FIFO");
    scheduler_config.RR_QUANTUM = 1;
    scheduler_config.QUEUE_PREEMPTION = false;
    scheduler_config.SUSPENSION_TIMEOUT = 100;
    scheduler_config.IP_KERNEL_MEMORY = strdup("127.0.0.1");
    scheduler_config.PUERTO_KERNEL_MEMORY = strdup(memory_port);
    scheduler_config.PUERTO_ESCUCHA = strdup(listen_port);
}

static int reservar_puerto_libre(char out[16])
{
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in addr;
    socklen_t addr_len = sizeof(addr);

    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port = 0;

    assert(bind(fd, (struct sockaddr *) &addr, sizeof(addr)) == 0);
    assert(getsockname(fd, (struct sockaddr *) &addr, &addr_len) == 0);
    snprintf(out, 16, "%u", ntohs(addr.sin_port));
    close(fd);
    return 0;
}

static void esperar_servidor_listo(void)
{
    usleep(100 * 1000);
}

static void *mock_memory_server(void *raw_arg)
{
    t_mock_memory_args *args = raw_arg;
    int fd_server = crear_servidor(args->puerto);
    int fd_client = aceptar_cliente(fd_server);
    t_paquete *handshake = recibir_paquete(fd_client);

    assert(handshake != NULL);
    assert(handshake->codigo_operacion == OP_HANDSHAKE);

    uint32_t modulo = buffer_leer_uint32(handshake->buffer);
    assert(modulo == MODULO_KERNEL_SCHEDULER);
    paquete_destruir(handshake);

    t_buffer *buffer = buffer_crear(0);
    t_paquete *respuesta = NULL;
    buffer->size = 0;
    respuesta = paquete_crear(args->rechazar_handshake ? OP_HANDSHAKE_ERROR : OP_HANDSHAKE_OK, buffer);
    enviar_paquete(respuesta, fd_client);
    paquete_destruir(respuesta);

    if (args->observar_inactividad)
    {
        args->recibio_payload_extra = socket_tiene_datos(fd_client, 250);
    }

    close(fd_client);
    close(fd_server);
    return NULL;
}

static int conectar_peer(const char *port, t_modulo modulo)
{
    int fd = conectar_a_servidor("127.0.0.1", port);
    assert(fd != -1);
    assert(handshake_enviar(fd, modulo) == 0);
    return fd;
}

static void enviar_tipo_io(int fd, const char *tipo)
{
    t_buffer *buffer = buffer_crear(sizeof(uint32_t) + (uint32_t) strlen(tipo));
    buffer_agregar_string(buffer, (uint32_t) strlen(tipo), (char *) tipo);
    t_paquete *paquete = paquete_crear(OP_IO_FINALIZADA, buffer);
    enviar_paquete(paquete, fd);
    paquete_destruir(paquete);
}

static void enviar_cpu_id(int fd, const char *cpu_id)
{
    t_buffer *buffer = buffer_crear(sizeof(uint32_t) + (uint32_t) strlen(cpu_id));
    buffer_agregar_string(buffer, (uint32_t) strlen(cpu_id), (char *) cpu_id);
    t_paquete *paquete = paquete_crear(OP_IDENTIFICACION, buffer);
    enviar_paquete(paquete, fd);
    paquete_destruir(paquete);
}

int run_test_conexiones(void)
{
    char memory_ok_port[16];
    char memory_reject_port[16];
    char listen_port[16];
    char unreachable_port[16];
    pthread_t mock_thread;
    t_mock_memory_args memory_args;

    reservar_puerto_libre(memory_ok_port);
    reservar_puerto_libre(memory_reject_port);
    reservar_puerto_libre(listen_port);
    reservar_puerto_libre(unreachable_port);

    unlink("KERNEL_SCHEDULER.log");

    reset_scheduler_config(unreachable_port, listen_port);
    assert(inicializar_globals("/tmp/init.ansisop"));
    assert(!conectar_kernel_memory());
    assert(fd_escucha_scheduler == -1);
    liberar_globals();

    strcpy(memory_args.puerto, memory_reject_port);
    memory_args.rechazar_handshake = true;
    memory_args.observar_inactividad = false;
    memory_args.recibio_payload_extra = false;
    pthread_create(&mock_thread, NULL, mock_memory_server, &memory_args);
    esperar_servidor_listo();

    reset_scheduler_config(memory_reject_port, listen_port);
    assert(inicializar_globals("/tmp/init.ansisop"));
    assert(!conectar_kernel_memory());
    pthread_join(mock_thread, NULL);
    liberar_globals();

    strcpy(memory_args.puerto, memory_ok_port);
    memory_args.rechazar_handshake = false;
    memory_args.observar_inactividad = true;
    memory_args.recibio_payload_extra = false;
    pthread_create(&mock_thread, NULL, mock_memory_server, &memory_args);
    esperar_servidor_listo();

    reset_scheduler_config(memory_ok_port, listen_port);
    assert(inicializar_globals("/tmp/init.ansisop"));
    assert(conectar_kernel_memory());
    pthread_join(mock_thread, NULL);
    assert(!memory_args.recibio_payload_extra);
    assert_log_contiene("## Conectado a Kernel Memory");

    assert(iniciar_servidor_scheduler());
    esperar_servidor_listo();

    int cpu_fd = conectar_peer(listen_port, MODULO_CPU);
    enviar_cpu_id(cpu_fd, "0");
    int io_fd = conectar_peer(listen_port, MODULO_IO);
    enviar_tipo_io(io_fd, "STDOUT");
    int io_invalid_fd = conectar_peer(listen_port, MODULO_IO);
    enviar_tipo_io(io_invalid_fd, "BOGUS");

    int unknown_fd = conectar_peer(listen_port, MODULO_SWAP);

    t_registry_counts_esperados peers_validos = {
        .cpus = 1u,
        .ios_stdout = 1u,
        .ios_unknown = 0u,
    };
    esperar_hasta_que(registry_counts_coinciden, &peers_validos, 1000);
    assert_log_contiene("## CPU ");
    assert_log_contiene(" Conectada");
    assert_socket_cerrado_por_peer(io_invalid_fd, 1000);
    assert_socket_cerrado_por_peer(unknown_fd, 250);

    close(cpu_fd);
    close(io_fd);
    close(io_invalid_fd);

    t_registry_counts_esperados sin_peers = {
        .cpus = 0u,
        .ios_stdout = 0u,
        .ios_unknown = 0u,
    };
    esperar_hasta_que(registry_counts_coinciden, &sin_peers, 1000);

    close(unknown_fd);

    detener_servidor_scheduler();
    liberar_globals();
    liberar_configuracion();
    return 0;
}
