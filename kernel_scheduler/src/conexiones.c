#include "conexiones.h"

#include "configuracion.h"
#include "globals.h"
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>

#define IO_IDENTIFICACION_TIMEOUT_MS 150
#define PEER_DESCONEXION_POLL_TIMEOUT_MS 100

typedef enum
{
    PEER_NO_REGISTRADO = 0,
    PEER_CPU_REGISTRADO,
    PEER_IO_REGISTRADO,
} t_peer_registrado_tipo;

typedef struct
{
    int fd_cliente;
} t_peer_thread_args;

typedef struct
{
    t_peer_registrado_tipo tipo;
    uint32_t cpu_runtime_id;
    t_tipo_io_sched io_tipo;
} t_peer_registrado;

static bool recibir_paquete_con_timeout(int fd, int timeout_ms, t_paquete **paquete)
{
    fd_set readfds;
    struct timeval timeout;

    FD_ZERO(&readfds);
    FD_SET(fd, &readfds);

    timeout.tv_sec = timeout_ms / 1000;
    timeout.tv_usec = (timeout_ms % 1000) * 1000;

    int ready = select(fd + 1, &readfds, NULL, NULL, &timeout);
    if (ready <= 0)
    {
        *paquete = NULL;
        return false;
    }

    *paquete = recibir_paquete(fd);
    return *paquete != NULL;
}

static bool peer_esperar_desconexion(int fd)
{
    while (servidor_scheduler_activo)
    {
        fd_set readfds;
        struct timeval timeout;
        char probe = '\0';

        FD_ZERO(&readfds);
        FD_SET(fd, &readfds);

        timeout.tv_sec = PEER_DESCONEXION_POLL_TIMEOUT_MS / 1000;
        timeout.tv_usec = (PEER_DESCONEXION_POLL_TIMEOUT_MS % 1000) * 1000;

        int ready = select(fd + 1, &readfds, NULL, NULL, &timeout);
        if (ready == -1)
        {
            if (errno == EINTR)
            {
                continue;
            }

            return true;
        }

        if (ready == 0)
        {
            continue;
        }

        ssize_t received = recv(fd, &probe, sizeof(probe), MSG_PEEK);
        if (received == 0)
        {
            return true;
        }

        if (received == -1 && errno != EAGAIN && errno != EWOULDBLOCK)
        {
            return true;
        }
    }

    return false;
}

t_tipo_io_sched conexiones_clasificar_io_desde_paquete(t_paquete *paquete, char **nombre)
{
    if (nombre != NULL)
    {
        *nombre = NULL;
    }

    if (paquete == NULL || paquete->buffer == NULL || paquete->buffer->size < sizeof(uint32_t))
    {
        return IO_UNKNOWN;
    }

    uint32_t largo = 0;
    char *tipo = buffer_leer_string(paquete->buffer, &largo);
    if (tipo == NULL)
    {
        return IO_UNKNOWN;
    }

    t_tipo_io_sched io_tipo = IO_UNKNOWN;
    if (!peer_registry_parse_io_type_name(tipo, &io_tipo))
    {
        io_tipo = IO_UNKNOWN;
    }

    if (nombre != NULL)
    {
        *nombre = tipo;
    }
    else
    {
        free(tipo);
    }

    return io_tipo;
}

static t_peer_registrado manejar_cpu(int fd_cliente)
{
    t_cpu_peer *peer = peer_registry_add_cpu(peer_registry, fd_cliente);
    if (peer == NULL)
    {
        log_error(logger, "No se pudo registrar la CPU fd=%d", fd_cliente);
        close(fd_cliente);
        return (t_peer_registrado) {0};
    }

    log_info(logger, "## CPU %u Conectada", peer->cpu_runtime_id);
    return (t_peer_registrado) {
        .tipo = PEER_CPU_REGISTRADO,
        .cpu_runtime_id = peer->cpu_runtime_id,
    };
}

static t_peer_registrado manejar_io(int fd_cliente)
{
    char *nombre = NULL;
    t_paquete *identificacion = NULL;
    t_tipo_io_sched tipo = IO_UNKNOWN;

    if (recibir_paquete_con_timeout(fd_cliente, IO_IDENTIFICACION_TIMEOUT_MS, &identificacion))
    {
        tipo = conexiones_clasificar_io_desde_paquete(identificacion, &nombre);
    }

    if (tipo == IO_UNKNOWN)
    {
        log_warning(logger, "IO fd=%d sin identificacion de tipo; registrada como IO_UNKNOWN", fd_cliente);
    }

    const char *nombre_tipo = nombre != NULL ? nombre : peer_registry_io_type_name(tipo);

    if (peer_registry_add_io(peer_registry, fd_cliente, tipo, nombre_tipo) == NULL)
    {
        log_error(logger, "No se pudo registrar la IO fd=%d", fd_cliente);
        if (identificacion != NULL)
        {
            paquete_destruir(identificacion);
        }
        free(nombre);
        close(fd_cliente);
        return (t_peer_registrado) {0};
    }

    log_info(logger, "## IO %s Conectada", nombre_tipo);

    if (identificacion != NULL)
    {
        paquete_destruir(identificacion);
    }
    free(nombre);

    return (t_peer_registrado) {
        .tipo = PEER_IO_REGISTRADO,
        .io_tipo = tipo,
    };
}

static void remover_peer_si_se_desconecta(int fd_cliente, t_peer_registrado peer)
{
    if (peer.tipo == PEER_NO_REGISTRADO)
    {
        return;
    }

    if (!peer_esperar_desconexion(fd_cliente))
    {
        return;
    }

    switch (peer.tipo)
    {
        case PEER_CPU_REGISTRADO:
            if (peer_registry != NULL && peer_registry_remove_cpu_by_fd(peer_registry, fd_cliente))
            {
                log_info(logger, "## CPU %u Desconectada", peer.cpu_runtime_id);
            }
            break;
        case PEER_IO_REGISTRADO:
            if (peer_registry != NULL && peer_registry_remove_io_by_fd(peer_registry, fd_cliente))
            {
                log_info(logger,
                         "## IO %s Desconectada",
                         peer_registry_io_type_name(peer.io_tipo));
            }
            break;
        case PEER_NO_REGISTRADO:
        default:
            break;
    }
}

static void *atender_peer(void *raw_arg)
{
    t_peer_thread_args *args = raw_arg;
    int fd_cliente = args->fd_cliente;
    t_peer_registrado peer = {0};
    free(args);

    int id_modulo = handshake_recibir(fd_cliente);
    if (id_modulo == -1)
    {
        log_warning(logger, "Handshake fallido, cerrando conexion fd=%d", fd_cliente);
        close(fd_cliente);
        return NULL;
    }

    switch ((t_modulo) id_modulo)
    {
        case MODULO_CPU:
            peer = manejar_cpu(fd_cliente);
            break;
        case MODULO_IO:
            peer = manejar_io(fd_cliente);
            break;
        default:
            log_warning(logger, "Modulo no soportado conectado al scheduler: %d", id_modulo);
            close(fd_cliente);
            break;
    }

    remover_peer_si_se_desconecta(fd_cliente, peer);

    return NULL;
}

static void *aceptar_peers(void *unused)
{
    (void) unused;

    while (servidor_scheduler_activo)
    {
        int fd_cliente = aceptar_cliente(fd_escucha_scheduler);
        if (fd_cliente == -1)
        {
            if (servidor_scheduler_activo)
            {
                if (errno == EINTR)
                {
                    continue;
                }
            }
            break;
        }

        pthread_t thread_cliente;
        t_peer_thread_args *args = malloc(sizeof(t_peer_thread_args));
        if (args == NULL)
        {
            close(fd_cliente);
            continue;
        }

        args->fd_cliente = fd_cliente;
        pthread_create(&thread_cliente, NULL, atender_peer, args);
        pthread_detach(thread_cliente);
    }

    return NULL;
}

bool conectar_kernel_memory(void)
{
    log_debug(logger,
              "Conectando a Kernel Memory en %s:%s...",
              scheduler_config.IP_KERNEL_MEMORY,
              scheduler_config.PUERTO_KERNEL_MEMORY);

    fd_kernel_memory = conectar_a_servidor(scheduler_config.IP_KERNEL_MEMORY,
                                           scheduler_config.PUERTO_KERNEL_MEMORY);
    if (fd_kernel_memory == -1)
    {
        log_error(logger,
                  "No se pudo conectar a Kernel Memory en %s:%s",
                  scheduler_config.IP_KERNEL_MEMORY,
                  scheduler_config.PUERTO_KERNEL_MEMORY);
        return false;
    }

    if (handshake_enviar(fd_kernel_memory, MODULO_KERNEL_SCHEDULER) == -1)
    {
        log_error(logger, "Handshake con Kernel Memory fallido");
        close(fd_kernel_memory);
        fd_kernel_memory = -1;
        return false;
    }

    peer_registry_set_kernel_memory_fd(peer_registry, fd_kernel_memory);
    log_info(logger, "## Conectado a Kernel Memory");
    return true;
}

bool iniciar_servidor_scheduler(void)
{
    fd_escucha_scheduler = crear_servidor(scheduler_config.PUERTO_ESCUCHA);
    if (fd_escucha_scheduler == -1)
    {
        log_error(logger,
                  "No se pudo iniciar el servidor del scheduler en el puerto %s",
                  scheduler_config.PUERTO_ESCUCHA);
        return false;
    }

    servidor_scheduler_activo = true;
    if (pthread_create(&hilo_aceptacion_scheduler, NULL, aceptar_peers, NULL) != 0)
    {
        servidor_scheduler_activo = false;
        close(fd_escucha_scheduler);
        fd_escucha_scheduler = -1;
        log_error(logger, "No se pudo lanzar el hilo de aceptacion del scheduler");
        return false;
    }

    hilo_aceptacion_iniciado = true;
    log_info(logger, "Kernel Scheduler escuchando en puerto %s", scheduler_config.PUERTO_ESCUCHA);
    return true;
}

void esperar_servidor_scheduler(void)
{
    if (hilo_aceptacion_iniciado)
    {
        pthread_join(hilo_aceptacion_scheduler, NULL);
        hilo_aceptacion_iniciado = false;
    }
}

void detener_servidor_scheduler(void)
{
    servidor_scheduler_activo = false;

    if (fd_escucha_scheduler != -1)
    {
        shutdown(fd_escucha_scheduler, SHUT_RDWR);
        close(fd_escucha_scheduler);
        fd_escucha_scheduler = -1;
    }

    if (hilo_aceptacion_iniciado)
    {
        pthread_join(hilo_aceptacion_scheduler, NULL);
        hilo_aceptacion_iniciado = false;
    }
}
