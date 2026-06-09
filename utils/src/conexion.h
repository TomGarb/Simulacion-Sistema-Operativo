#ifndef CONEXION_H_
#define CONEXION_H_

#include <stdint.h>
#include <stddef.h>

/* Codigos de operacion para la comunicacion entre modulos. */
typedef enum {
    OP_HANDSHAKE        = 0,
    OP_HANDSHAKE_OK     = 1,
    OP_HANDSHAKE_ERROR  = 2,

    /* Kernel Scheduler <-> Kernel Memory */
    OP_CREAR_PROCESO                   = 10,
    OP_CREAR_SEGMENTO                  = 11,
    OP_ELIMINAR_SEGMENTO               = 12,
    OP_SUSPENDER_PROCESO               = 13,
    OP_DESUSPENDER_PROCESO             = 14,
    OP_FINALIZAR_PROCESO               = 15,
    OP_LEER_MEMORIA                    = 16,
    OP_ESCRIBIR_MEMORIA                = 17,
    OP_CONFIRMAR_DESALOJO_COMPACTACION = 18,

    OP_MEMORIA_DISPONIBLE              = 20,
    OP_PEDIDO_COMPACTACION             = 21,
    OP_FIN_COMPACTACION                = 22,
    OP_CORRUPCION_MEMORIA              = 23,
    OP_RESULTADO_OPERACION_MEMORIA     = 24,

    /* Kernel Scheduler <-> CPU */
    OP_DISPATCH           = 30,
    OP_INTERRUMPIR        = 31,
    OP_SYSCALL            = 40,
    OP_PROCESO_DESALOJADO = 41,
    OP_PROCESO_FINALIZADO = 42,
    OP_SEG_FAULT          = 43,

    /* CPU <-> Kernel Memory */
    OP_OBTENER_CONTEXTO    = 50,
    OP_ACTUALIZAR_CONTEXTO = 51,
    OP_OBTENER_INSTRUCCION = 52,
    OP_OBTENER_STICKS      = 53,
    OP_LISTA_STICKS        = 54,
    OP_NUEVO_STICK         = 55,

    /* CPU <-> Memory Stick */
    OP_LEER_FISICO     = 60,
    OP_ESCRIBIR_FISICO = 61,
    OP_LEER_FISICO_OK     = 62,
    OP_ESCRIBIR_FISICO_OK = 63,

    /* Kernel Memory <-> SWAP */
    OP_ESCRIBIR_BLOQUE = 70,
    OP_LEER_BLOQUE     = 71,
    OP_LEER_BLOQUE_OK  = 72,   
    OP_ESCRIBIR_BLOQUE_OK = 73,


    /* Kernel Scheduler <-> IO */
    OP_EJECUTAR_IO   = 80,
    OP_IO_FINALIZADA = 81,

    /* Presentacion post-handshake (cada modulo envia sus datos identificatorios). */
    OP_IDENTIFICACION = 90
} t_op_code;

/* Identificadores de modulo utilizados durante el handshake. */
typedef enum {
    MODULO_KERNEL_SCHEDULER = 1,
    MODULO_KERNEL_MEMORY    = 2,
    MODULO_CPU              = 3,
    MODULO_IO               = 4,
    MODULO_MEMORY_STICK     = 5,
    MODULO_SWAP             = 6
} t_modulo;

/* Estructura de buffer para serializacion. */
typedef struct {
    uint32_t size;
    uint32_t offset;
    void*    stream;
} t_buffer;

/* Estructura de paquete que contiene el codigo de operacion y el buffer. */
typedef struct {
    t_op_code codigo_operacion;
    t_buffer* buffer;
} t_paquete;

/* Funciones de creacion de socket y conexion. */
int crear_servidor(const char* puerto);
int aceptar_cliente(int fd_escucha);
int conectar_a_servidor(const char* ip, const char* puerto);

/* Funciones de envio y recepcion de paquetes. */
void       enviar_paquete(t_paquete* paquete, int socket_fd);
t_paquete* recibir_paquete(int socket_fd);

/* Funciones auxiliares de buffer. */
t_buffer* buffer_crear(uint32_t size);
void      buffer_destruir(t_buffer* buffer);
void      buffer_agregar(t_buffer* buffer, void* data, uint32_t size);
void      buffer_leer(t_buffer* buffer, void* data, uint32_t size);
void      buffer_agregar_uint8(t_buffer* buffer, uint8_t data);
uint8_t   buffer_leer_uint8(t_buffer* buffer);
void      buffer_agregar_uint32(t_buffer* buffer, uint32_t data);
uint32_t  buffer_leer_uint32(t_buffer* buffer);
void      buffer_agregar_string(t_buffer* buffer, uint32_t length, char* string);
char*     buffer_leer_string(t_buffer* buffer, uint32_t* length);

/* Funciones auxiliares de paquete. */
t_paquete* paquete_crear(t_op_code codigo, t_buffer* buffer);
void       paquete_destruir(t_paquete* paquete);

/* Funciones de handshake. */
int handshake_enviar(int socket_fd, t_modulo modulo);
int handshake_recibir(int socket_fd);

#endif
