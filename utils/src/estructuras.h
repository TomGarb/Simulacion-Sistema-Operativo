#ifndef ESTRUCTURAS_H_
#define ESTRUCTURAS_H_

#include "./conexion.h" // Para usar t_buffer o t_paquete en estructuras si hiciera falta.
#include <stddef.h>
#include <stdint.h>
#include <commons/collections/list.h>
// Ojo: si hay dependencia circular, se incluye adelante.

typedef enum {
  ESTADO_NEW,
  ESTADO_READY,
  ESTADO_EXEC,
  ESTADO_BLOCK,
  ESTADO_SUSP_BLOCK,
  ESTADO_SUSP_READY,
  ESTADO_EXIT
} t_estado_proceso;

typedef enum {
  INT_FIN_QUANTUM,
  INT_DESALOJO_PRIORIDAD,
  INT_COMPACTACION,
  INT_NO_INTERRUPCION // Usado cuando no hay nada
} t_motivo_interrupcion;

typedef enum {
  FIN_SUCCESS,
  FIN_SEG_FAULT,
  FIN_BSOD,
  FIN_ERROR_RECURSO,
  FIN_EXIT
} t_motivo_finalizacion;

typedef enum {
  BLOQUEO_IO,
  BLOQUEO_MUTEX,
  BLOQUEO_SUSPENSION_EN_CURSO
} t_motivo_bloqueo;

typedef enum {
  MEM_OK,
  MEM_OUT_OF_MEMORY,
  MEM_REQUIERE_COMPACTACION,
  MEM_ERROR
} t_resultado_memoria;

typedef enum { IO_STDIN, IO_STDOUT, IO_SLEEP } t_tipo_io;

/* Info: Estructura de registros de la CPU exigida. */
typedef struct {
  uint32_t PC;
  uint8_t AX;
  uint8_t BX;
  uint8_t CX;
  uint8_t DX;
  uint32_t EAX;
  uint32_t EBX;
  uint32_t ECX;
  uint32_t EDX;
  uint32_t SI;
  uint32_t DI;
} t_registro;

typedef struct {
  uint32_t id;
  uint32_t base;
  uint32_t tamanio;
} t_segmento;

/* Info: Contexto de ejecución mínimo enviado entre módulos. */
typedef struct {
  uint32_t pid;
  t_registro registros;
  t_list* tabla_segmentos;
} t_contexto;

/* Funciones de serializacion / deserializacion de estructuras */
void buffer_agregar_contexto(t_buffer *buffer, t_contexto *contexto);
t_contexto *buffer_leer_contexto(t_buffer *buffer);

t_contexto *contexto_crear(uint32_t pid);
void contexto_destruir(t_contexto *contexto);

#endif
