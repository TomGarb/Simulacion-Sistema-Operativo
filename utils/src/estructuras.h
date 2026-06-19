#ifndef ESTRUCTURAS_H_
#define ESTRUCTURAS_H_

#include "conexion.h"
#include <stddef.h>
#include <stdint.h>
#include <commons/collections/list.h>

/* Estado del Proceso dentro del modelo de 7 estados del Kernel Scheduler. */
typedef enum {
    ESTADO_NEW,
    ESTADO_READY,
    ESTADO_EXEC,
    ESTADO_BLOCK,
    ESTADO_SUSP_BLOCK,
    ESTADO_SUSP_READY,
    ESTADO_EXIT
} t_estado_proceso;

/* Motivo por el cual el Kernel Scheduler interrumpe a una CPU. */
typedef enum {
    INT_FIN_QUANTUM,
    INT_DESALOJO_PRIORIDAD,
    INT_COMPACTACION,
    INT_NO_INTERRUPCION
} t_motivo_interrupcion;

/* Motivo por el cual un Proceso finalizo su ejecucion. */
typedef enum {
    FIN_SUCCESS,
    FIN_SEG_FAULT,
    FIN_BSOD,
    FIN_ERROR_RECURSO,
    FIN_EXIT
} t_motivo_finalizacion;

/* Motivo por el cual un Proceso paso al estado BLOCK. */
typedef enum {
    BLOQUEO_IO,
    BLOQUEO_MUTEX,
    BLOQUEO_SUSPENSION_EN_CURSO
} t_motivo_bloqueo;

/* Resultado de una operacion de lectura/escritura de memoria. */
typedef enum {
    MEM_OK,
    MEM_OUT_OF_MEMORY,
    MEM_REQUIERE_COMPACTACION,
    MEM_ERROR,
    MEM_SEG_FAULT
} t_resultado_memoria;

/* Tipo de IO soportada por el modulo IO. */
typedef enum {
    IO_STDIN,
    IO_STDOUT,
    IO_SLEEP
} t_tipo_io;

/* Conjunto de registros de la CPU exigidos por el enunciado. */
typedef struct {
    uint32_t PC;
    uint8_t  AX;
    uint8_t  BX;
    uint8_t  CX;
    uint8_t  DX;
    uint32_t EAX;
    uint32_t EBX;
    uint32_t ECX;
    uint32_t EDX;
    uint32_t SI;
    uint32_t DI;
} t_registro;

/* Entrada de la tabla de segmentos de un Proceso. */
typedef struct {
    uint32_t id;
    uint32_t base;
    uint32_t tamanio;
} t_segmento;

/* Contexto de ejecucion: registros + tabla de segmentos, asociado a un PID. */
typedef struct {
    uint32_t   pid;
    t_registro registros;
    t_list*    tabla_segmentos;
} t_contexto;

/* Serializacion del contexto en un t_buffer.
 * Escribe: pid + todos los registros + cantidad de segmentos + cada segmento. */
void buffer_agregar_contexto(t_buffer* buffer, t_contexto* contexto);

/* Deserializacion del contexto desde un t_buffer.
 * Reserva memoria nueva; el caller debe liberar con contexto_destruir(). */
t_contexto* buffer_leer_contexto(t_buffer* buffer);

/* Crea un contexto nuevo con todos los registros en cero y tabla vacia. */
t_contexto* contexto_crear(uint32_t pid);

/* Libera el contexto y todos sus segmentos. Tolera NULL. */
void contexto_destruir(t_contexto* contexto);

#endif
