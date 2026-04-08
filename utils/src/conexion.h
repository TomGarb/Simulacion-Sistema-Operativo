#ifndef CONEXION_H_
#define CONEXION_H_
 
#include <stdint.h>
#include <stddef.h>


/* Info: Códigos de operación para la comunicación entre módulos. */
typedef enum
{
    OP_HANDSHAKE        = 0,
    OP_HANDSHAKE_OK     = 1,
    OP_HANDSHAKE_ERROR  = 2,
    OP_CREACION_PROCESO = 10,
    OP_CONTEXTO_GET     = 11,
    OP_CONTEXTO_SET     = 12,
    OP_FETCH            = 13,
    OP_MEMORIA_LEER     = 20,
    OP_MEMORIA_ESCRIBIR = 21,
    OP_SEGMENTO_CREAR   = 22,
    OP_SEGMENTO_LIBERAR = 23,
    OP_COMPACTAR        = 24,
    OP_SUSPENDER        = 25,
    OP_DESSUSPENDER     = 26,
    OP_FINALIZAR_PROC   = 27,
    OP_IO_SLEEP         = 30,
    OP_IO_STDIN         = 31,
    OP_IO_STDOUT        = 32,
    OP_IO_FIN           = 33,
    OP_SWAP_LEER        = 40,
    OP_SWAP_ESCRIBIR    = 41,
    OP_DESALOJAR        = 50,
    OP_COMPACTACION_FIN = 51,
    OP_MEMORIA_NUEVA    = 52,
    OP_MEMORIA_CORRUPTA = 53,
    OP_EXIT             = 99
} t_op_code;

/* Info: Identificadores de módulo utilizados durante el handshake. */
typedef enum
{
    MODULO_KERNEL_SCHEDULER = 1,
    MODULO_KERNEL_MEMORY    = 2,
    MODULO_CPU              = 3,
    MODULO_IO               = 4,
    MODULO_MEMORY_STICK     = 5,
    MODULO_SWAP             = 6
} t_modulo;
 
/* Info: Estructura de buffer para serialización. */
typedef struct
{
    uint32_t  size;
    uint32_t  offset;
    void     *stream;
} t_buffer;
 
/* Info: Estructura de paquete que contiene el código de operación y el buffer. */
typedef struct
{
    t_op_code  codigo_operacion;
    t_buffer  *buffer;
} t_paquete;
 
/* Info: Funciones de creación de socket y conexión. */
int    crear_servidor(const char *puerto);
int    aceptar_cliente(int fd_escucha);
int    conectar_a_servidor(const char *ip, const char *puerto);
 
/* Info: Funciones de envío y recepción de paquetes. */
void   enviar_paquete(t_paquete *paquete, int socket_fd);
t_paquete *recibir_paquete(int socket_fd);
 
/* Info: Funciones auxiliares de buffer. */
t_buffer  *buffer_crear(uint32_t size);
void       buffer_destruir(t_buffer *buffer);
void       buffer_agregar(t_buffer *buffer, void *data, uint32_t size);
void       buffer_leer(t_buffer *buffer, void *data, uint32_t size);
void       buffer_agregar_uint8(t_buffer *buffer, uint8_t data);
uint8_t    buffer_leer_uint8(t_buffer *buffer);
void       buffer_agregar_uint32(t_buffer *buffer, uint32_t data);
uint32_t   buffer_leer_uint32(t_buffer *buffer);
void       buffer_agregar_string(t_buffer *buffer, uint32_t length, char *string);
char      *buffer_leer_string(t_buffer *buffer, uint32_t *length);
 
/* Info: Funciones auxiliares de paquete. */
t_paquete *paquete_crear(t_op_code codigo, t_buffer *buffer);
void       paquete_destruir(t_paquete *paquete);
 
/* Info: Funciones de handshake para cada tipo de módulo. */
int    handshake_enviar(int socket_fd, t_modulo modulo);
int    handshake_recibir(int socket_fd);
 
#endif 
