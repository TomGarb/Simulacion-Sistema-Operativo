#ifndef CONTEXTO_H_
#define CONTEXTO_H_

/*
 * contexto.h — Definición del contexto de ejecución de la CPU.
 *
 * Decisiones aplicadas:
 *   D-04 — t_cpu_context agrupa registros + tabla de segmentos (lista dinámica).
 *   D-05 — tabla de segmentos como t_list* de t_segmento*.
 *
 * Tanto t_segmento como t_cpu_context son ESPECIFICADOS por el enunciado en
 * cuanto a qué campos deben existir y sus tipos. La representación interna
 * (A DEFINIR) está documentada en docs/cpu/decisiones.md §D-04 y §D-05.
 */

#include <stdint.h>
#include <commons/collections/list.h>

/* -------------------------------------------------------------------------
 * t_segmento — entrada de la tabla de segmentos (ESPECIFICADO: base + límite).
 *
 * id     — identificador del segmento dentro del proceso (asignado por
 *           el proceso vía MEM_ALLOC; único por PID).
 * base   — dirección física global donde comienza el segmento en los
 *           Memory Sticks (calculada y asignada por Kernel Memory).
 * limite — tamaño del segmento en bytes (tamaño solicitado en MEM_ALLOC).
 *           SEG_FAULT si desplazamiento + tamaño_acceso > limite.
 * ------------------------------------------------------------------------- */
typedef struct {
    uint32_t id;
    uint32_t base;
    uint32_t limite;
} t_segmento;

/* -------------------------------------------------------------------------
 * t_cpu_context — contexto de ejecución completo de un proceso.
 *
 * Registros (ESPECIFICADO — enunciado §CPU, tabla de registros):
 *   pc  — Program Counter: número de la próxima instrucción a ejecutar.
 *   ax, bx, cx, dx    — registros de 1 byte de propósito general.
 *   eax, ebx, ecx, edx — registros de 4 bytes de propósito general (extendidos).
 *   si  — dirección lógica de origen para operaciones de memoria.
 *   di  — dirección lógica de destino para operaciones de memoria.
 *
 * tabla_segmentos — lista dinámica de t_segmento* (D-05).
 *   Propiedad: los elementos son heap-allocated; contexto_destruir los libera.
 * ------------------------------------------------------------------------- */
typedef struct {
    uint32_t pc;

    uint8_t  ax;
    uint8_t  bx;
    uint8_t  cx;
    uint8_t  dx;

    uint32_t eax;
    uint32_t ebx;
    uint32_t ecx;
    uint32_t edx;

    uint32_t si;
    uint32_t di;

    t_list  *tabla_segmentos;
} t_cpu_context;

/* -------------------------------------------------------------------------
 * contexto_crear — reserva e inicializa un t_cpu_context con todos los
 *                  registros en 0 y una tabla_segmentos vacía.
 *
 * Retorna: puntero al contexto creado; NULL si falla malloc o list_create.
 * Efecto:  asigna memoria en heap; el llamador es responsable de liberar con
 *          contexto_destruir.
 * ------------------------------------------------------------------------- */
t_cpu_context *contexto_crear(void);

/* -------------------------------------------------------------------------
 * contexto_destruir — libera todos los recursos de un t_cpu_context:
 *                     destruye la lista de segmentos (y cada t_segmento*),
 *                     luego libera el struct.
 *
 * Recibe: ctx — puntero al contexto a destruir (puede ser NULL; no-op).
 * Efecto: libera toda la memoria asociada; el puntero queda inválido.
 * ------------------------------------------------------------------------- */
void contexto_destruir(t_cpu_context *ctx);

#endif /* CONTEXTO_H_ */
