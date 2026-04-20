#ifndef DECODE_H_
#define DECODE_H_

/*
 * decode.h — Etapa de Decode del ciclo de instrucción.
 *
 * Convierte el texto plano que devuelve el Fetch en una representación
 * estructurada (t_instruccion) y expone una dispatch table indexada por
 * t_opcode para resolver el ejecutor correspondiente en O(1).
 *
 * Decisiones aplicadas:
 *   D-13 — Parser con string_split; parámetros se guardan como strings;
 *          dispatch table estática indexada por t_opcode; stubs en Check 2.
 */

#include <stdint.h>

/* -------------------------------------------------------------------------
 * t_opcode — enum de opcodes del pseudocódigo del TP (no confundir con
 *            t_op_code de utils/conexion.h, que identifica opcodes de red).
 *
 * OPCODE_COUNT marca el tamaño de la dispatch table (sentinel).
 * OPCODE_INVALIDO se usa cuando el parser no reconoce el nombre.
 * ------------------------------------------------------------------------- */
typedef enum {
    OPCODE_NOOP = 0,
    OPCODE_SET,
    OPCODE_MOV_IN,
    OPCODE_MOV_OUT,
    OPCODE_SUM,
    OPCODE_SUB,
    OPCODE_JNZ,
    OPCODE_COPY_MEM,
    OPCODE_MUTEX_CREATE,
    OPCODE_MUTEX_LOCK,
    OPCODE_MUTEX_UNLOCK,
    OPCODE_MEM_ALLOC,
    OPCODE_MEM_FREE,
    OPCODE_SLEEP,
    OPCODE_STDOUT,
    OPCODE_STDIN,
    OPCODE_INIT_PROC,
    OPCODE_EXIT,

    OPCODE_COUNT,
    OPCODE_INVALIDO = -1
} t_opcode;

/* -------------------------------------------------------------------------
 * t_instruccion — instrucción decodificada lista para ejecutar.
 *
 * opcode              — valor del enum t_opcode (o OPCODE_INVALIDO).
 * parametros          — array de strings terminado en NULL (estilo argv).
 *                       Cada elemento es el parámetro sin interpretar
 *                       (registro por nombre, literal numérico, path, etc.).
 *                       Propiedad del struct: se libera con
 *                       `string_array_destroy` en instruccion_destruir.
 * cantidad_parametros — número de parámetros efectivos (tamaño lógico
 *                       de `parametros`, sin contar el NULL final).
 * ------------------------------------------------------------------------- */
typedef struct {
    t_opcode  opcode;
    char    **parametros;
    uint32_t  cantidad_parametros;
} t_instruccion;

/* -------------------------------------------------------------------------
 * ejecutor_t — firma de las funciones que implementan cada instrucción
 *              dentro de la etapa Execute.
 *
 * Recibe: instr — instrucción decodificada (no debe liberarla).
 * Retorna: void (el control de flujo post-ejecución se maneja vía globals
 *          y side-effects; en hitos futuros puede convertirse en un status
 *          tipado si se necesita distinguir syscall / exit / seg_fault).
 * ------------------------------------------------------------------------- */
typedef void (*ejecutor_t)(t_instruccion *instr);

/* -------------------------------------------------------------------------
 * decode_instruccion — parsea `texto` y arma un t_instruccion en heap.
 *
 * Recibe: texto — string con la instrucción completa (ej: "SET AX 6").
 *                 Puede tener whitespace inicial/final; se trimmea.
 *                 No se modifica el buffer original.
 *
 * Retorna: t_instruccion* en heap (ownership del caller). Nunca retorna NULL
 *          para entradas no vacías: si el opcode no se reconoce, devuelve
 *          un struct con `opcode == OPCODE_INVALIDO` y los tokens igualmente
 *          parseados, para facilitar el logging del error.
 *
 * Efecto: reserva memoria para el struct y los strings; liberar con
 *         instruccion_destruir.
 * ------------------------------------------------------------------------- */
t_instruccion *decode_instruccion(const char *texto);

/* -------------------------------------------------------------------------
 * instruccion_destruir — libera una t_instruccion creada por decode.
 *                        Acepta NULL (no-op).
 * ------------------------------------------------------------------------- */
void instruccion_destruir(t_instruccion *instr);

/* -------------------------------------------------------------------------
 * obtener_ejecutor — resuelve la función ejecutora asociada a un opcode
 *                    mediante la dispatch table (lookup O(1)).
 *
 * Recibe: op — opcode de la instrucción.
 * Retorna: puntero a la función ejecutora correspondiente. Si `op` es
 *          inválido o no tiene implementación registrada, devuelve un
 *          stub interno que logea warning y no-op (nunca retorna NULL).
 * ------------------------------------------------------------------------- */
ejecutor_t obtener_ejecutor(t_opcode op);

/* -------------------------------------------------------------------------
 * opcode_to_string — retorna el nombre canónico del opcode (ej: "SET").
 *                    Útil para logging. Retorna "INVALIDO" si el opcode
 *                    no pertenece al rango válido.
 * ------------------------------------------------------------------------- */
const char *opcode_to_string(t_opcode op);

#endif /* DECODE_H_ */
