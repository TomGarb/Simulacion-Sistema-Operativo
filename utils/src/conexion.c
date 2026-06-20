#include "conexion.h"
#include <conexion.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <netdb.h>

/* Crea un socket servidor enlazado al puerto dado y comienza a escuchar.
 * Retorna el file descriptor de escucha o -1 en caso de error. */
int crear_servidor(const char* puerto) {
    struct addrinfo hints;
    struct addrinfo* server_info;

    memset(&hints, 0, sizeof(hints));
    hints.ai_family   = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_flags    = AI_PASSIVE;

    if (getaddrinfo(NULL, puerto, &hints, &server_info) != 0) {
        return -1;
    }

    int fd_escucha = socket(server_info->ai_family,
                            server_info->ai_socktype,
                            server_info->ai_protocol);
    if (fd_escucha == -1) {
        freeaddrinfo(server_info);
        return -1;
    }

    setsockopt(fd_escucha, SOL_SOCKET, SO_REUSEADDR, &(int){1}, sizeof(int));

    if (bind(fd_escucha, server_info->ai_addr, server_info->ai_addrlen) == -1) {
        close(fd_escucha);
        freeaddrinfo(server_info);
        return -1;
    }

    listen(fd_escucha, SOMAXCONN);

    freeaddrinfo(server_info);
    return fd_escucha;
}

/* Acepta una nueva conexion entrante en el socket de escucha. */
int aceptar_cliente(int fd_escucha) {
    return accept(fd_escucha, NULL, NULL);
}

/* Se conecta a un servidor en la IP y puerto especificados.
 * Retorna el file descriptor de la conexion o -1 si fallo. */
int conectar_a_servidor(const char* ip, const char* puerto) {
    struct addrinfo hints;
    struct addrinfo* server_info;

    memset(&hints, 0, sizeof(hints));
    hints.ai_family   = AF_INET;
    hints.ai_socktype = SOCK_STREAM;

    if (getaddrinfo(ip, puerto, &hints, &server_info) != 0) {
        return -1;
    }

    int fd_conexion = socket(server_info->ai_family,
                             server_info->ai_socktype,
                             server_info->ai_protocol);
    if (fd_conexion == -1) {
        freeaddrinfo(server_info);
        return -1;
    }

    int err = connect(fd_conexion, server_info->ai_addr, server_info->ai_addrlen);
    freeaddrinfo(server_info);

    if (err == -1) {
        close(fd_conexion);
        return -1;
    }

    return fd_conexion;
}

/* Crea un buffer con el tamano dado y offset en cero.
 * El stream interno tiene al menos 1 byte reservado para evitar malloc(0). */
t_buffer* buffer_crear(uint32_t size) {
    t_buffer* buffer = malloc(sizeof(t_buffer));
    buffer->size     = size;
    buffer->offset   = 0;
    buffer->stream   = malloc(size > 0 ? size : 1);
    return buffer;
}

/* Libera el buffer y su stream interno. */
void buffer_destruir(t_buffer* buffer) {
    free(buffer->stream);
    free(buffer);
}

/* Copia 'size' bytes desde 'data' al buffer en el offset actual. */
void buffer_agregar(t_buffer* buffer, void* data, uint32_t size) {
    memcpy((char*)buffer->stream + buffer->offset, data, size);
    buffer->offset += size;
}

/* Lee 'size' bytes del buffer desde el offset actual hacia 'data'. */
void buffer_leer(t_buffer* buffer, void* data, uint32_t size) {
    memcpy(data, (char*)buffer->stream + buffer->offset, size);
    buffer->offset += size;
}

/* Agrega un valor uint8_t al buffer. */
void buffer_agregar_uint8(t_buffer* buffer, uint8_t data) {
    buffer_agregar(buffer, &data, sizeof(uint8_t));
}

/* Lee un valor uint8_t del buffer. */
uint8_t buffer_leer_uint8(t_buffer* buffer) {
    uint8_t data;
    buffer_leer(buffer, &data, sizeof(uint8_t));
    return data;
}

/* Agrega un valor uint32_t al buffer. */
void buffer_agregar_uint32(t_buffer* buffer, uint32_t data) {
    buffer_agregar(buffer, &data, sizeof(uint32_t));
}

/* Lee un valor uint32_t del buffer. */
uint32_t buffer_leer_uint32(t_buffer* buffer) {
    uint32_t data;
    buffer_leer(buffer, &data, sizeof(uint32_t));
    return data;
}

/* Agrega un string precedido por su longitud al buffer.
 * El largo se guarda como uint32_t y los bytes NO incluyen el '\0'. */
void buffer_agregar_string(t_buffer* buffer, uint32_t length, char* string) {
    buffer_agregar_uint32(buffer, length);
    buffer_agregar(buffer, string, length);
}

/* Lee un string con prefijo de longitud del buffer y lo reserva en heap.
 * El string retornado queda con '\0' final. El caller debe hacer free(). */
char* buffer_leer_string(t_buffer* buffer, uint32_t* length) {
    *length = buffer_leer_uint32(buffer);
    char* str = malloc(*length + 1);
    buffer_leer(buffer, str, *length);
    str[*length] = '\0';
    return str;
}

/* Crea un paquete con el codigo de operacion y buffer dados. */
t_paquete* paquete_crear(t_op_code codigo, t_buffer* buffer) {
    t_paquete* paquete        = malloc(sizeof(t_paquete));
    paquete->codigo_operacion = codigo;
    paquete->buffer           = buffer;
    return paquete;
}

/* Destruye un paquete liberando tambien su buffer interno. */
void paquete_destruir(t_paquete* paquete) {
    if (paquete->buffer != NULL) {
        buffer_destruir(paquete->buffer);
    }
    free(paquete);
}

/* Serializa y envia un paquete completo por el socket.
 * Formato: [opcode uint32][payload_size uint32][payload_size bytes de stream]. */
void enviar_paquete(t_paquete* paquete, int socket_fd) {
    uint32_t op    = (uint32_t) paquete->codigo_operacion;
    uint32_t size  = (paquete->buffer != NULL) ? paquete->buffer->size : 0;
    size_t   total = sizeof(uint32_t) + sizeof(uint32_t) + size;

    char* a_enviar = malloc(total);
    size_t offset  = 0;

    memcpy(a_enviar + offset, &op, sizeof(uint32_t));
    offset += sizeof(uint32_t);

    memcpy(a_enviar + offset, &size, sizeof(uint32_t));
    offset += sizeof(uint32_t);

    if (size > 0 && paquete->buffer != NULL) {
        memcpy(a_enviar + offset, paquete->buffer->stream, size);
    }

    ssize_t enviados = send(socket_fd, a_enviar, total, MSG_NOSIGNAL);
    size_t offset_envio = enviados > 0 ? (size_t) enviados : 0;
    while (offset_envio < total) {
        ssize_t intento = send(socket_fd,
                               a_enviar + offset_envio,
                               total - offset_envio,
                               0);
        if (intento <= 0) {
            intento = write(socket_fd, a_enviar + offset_envio, total - offset_envio);
        }
        if (intento <= 0) {
            break;
        }
        offset_envio += (size_t) intento;
    }
    free(a_enviar);
}

/* Recibe y deserializa un paquete completo del socket.
 * Retorna NULL si la conexion se cerro o hubo un error de lectura. */
t_paquete* recibir_paquete(int socket_fd) {
    uint32_t op;
    uint32_t size;

    ssize_t bytes = recv(socket_fd, &op, sizeof(uint32_t), MSG_WAITALL);
    if (bytes <= 0) {
        return NULL;
    }

    bytes = recv(socket_fd, &size, sizeof(uint32_t), MSG_WAITALL);
    if (bytes <= 0) {
        return NULL;
    }

    t_paquete* paquete        = malloc(sizeof(t_paquete));
    paquete->codigo_operacion = (t_op_code) op;
    paquete->buffer           = buffer_crear(size > 0 ? size : 1);
    paquete->buffer->size     = size;
    paquete->buffer->offset   = 0;

    if (size > 0) {
        bytes = recv(socket_fd, paquete->buffer->stream, size, MSG_WAITALL);
        if (bytes <= 0) {
            paquete_destruir(paquete);
            return NULL;
        }
    }

    return paquete;
}

/* Envia un handshake identificando este modulo al receptor.
 * Retorna 0 si la contraparte respondio OP_HANDSHAKE_OK, -1 en caso contrario. */
int handshake_enviar(int socket_fd, t_modulo modulo) {
    t_buffer* buffer = buffer_crear(sizeof(uint32_t));
    buffer_agregar_uint32(buffer, (uint32_t) modulo);

    t_paquete* paquete = paquete_crear(OP_HANDSHAKE, buffer);
    enviar_paquete(paquete, socket_fd);
    paquete_destruir(paquete);

    t_paquete* respuesta = recibir_paquete(socket_fd);
    if (respuesta == NULL) {
        return -1;
    }

    int resultado = (respuesta->codigo_operacion == OP_HANDSHAKE_OK) ? 0 : -1;
    paquete_destruir(respuesta);

    return resultado;
}

/* Recibe un handshake de un cliente y responde con OK.
 * Retorna el id del modulo recibido, o -1 ante fallo de protocolo. */
int handshake_recibir(int socket_fd) {
    t_paquete* paquete = recibir_paquete(socket_fd);
    if (paquete == NULL || paquete->codigo_operacion != OP_HANDSHAKE) {
        if (paquete != NULL) {
            paquete_destruir(paquete);
        }
        return -1;
    }

    uint32_t modulo = buffer_leer_uint32(paquete->buffer);
    paquete_destruir(paquete);

    /* Respuesta OK con buffer vacio. */
    t_buffer* resp_buf   = buffer_crear(1);
    resp_buf->size       = 0;
    t_paquete* respuesta = paquete_crear(OP_HANDSHAKE_OK, resp_buf);
    enviar_paquete(respuesta, socket_fd);
    paquete_destruir(respuesta);

    return (int) modulo;
}
