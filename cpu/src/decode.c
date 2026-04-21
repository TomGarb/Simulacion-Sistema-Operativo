#include "decode.h"
#include "execute.h"
#include "globals.h"

#include <commons/string.h>
#include <stdlib.h>
#include <string.h>

/* DECISIÓN D-13: parser con string_split + dispatch table estática indexada
 *                por t_opcode. Los slots apuntan a stubs hasta los hitos
 *                "Execute: instrucciones locales" y "Execute: syscalls". */

/* -------------------------------------------------------------------------
 * Tabla de mapeo nombre → opcode. El orden no es relevante: la búsqueda
 * es O(n) pero n=18. Agregar entradas nuevas acá si el enunciado suma
 * instrucciones en entregas posteriores.
 * ------------------------------------------------------------------------- */
typedef struct {
    const char *nombre;
    t_opcode    opcode;
} t_nombre_opcode;

static const t_nombre_opcode tabla_opcodes[] = {
    { "NOOP",         OPCODE_NOOP         },
    { "SET",          OPCODE_SET          },
    { "MOV_IN",       OPCODE_MOV_IN       },
    { "MOV_OUT",      OPCODE_MOV_OUT      },
    { "SUM",          OPCODE_SUM          },
    { "SUB",          OPCODE_SUB          },
    { "JNZ",          OPCODE_JNZ          },
    { "COPY_MEM",     OPCODE_COPY_MEM     },
    { "MUTEX_CREATE", OPCODE_MUTEX_CREATE },
    { "MUTEX_LOCK",   OPCODE_MUTEX_LOCK   },
    { "MUTEX_UNLOCK", OPCODE_MUTEX_UNLOCK },
    { "MEM_ALLOC",    OPCODE_MEM_ALLOC    },
    { "MEM_FREE",     OPCODE_MEM_FREE     },
    { "SLEEP",        OPCODE_SLEEP        },
    { "STDOUT",       OPCODE_STDOUT       },
    { "STDIN",        OPCODE_STDIN        },
    { "INIT_PROC",    OPCODE_INIT_PROC    },
    { "EXIT",         OPCODE_EXIT         }
};

static const uint32_t cantidad_opcodes =
    sizeof(tabla_opcodes) / sizeof(tabla_opcodes[0]);

/* -------------------------------------------------------------------------
 * nombre_a_opcode — busca en tabla_opcodes. Devuelve OPCODE_INVALIDO si
 *                   el nombre no coincide con ninguna entrada.
 * ------------------------------------------------------------------------- */
static t_opcode nombre_a_opcode(const char *nombre){
    for (uint32_t i = 0; i < cantidad_opcodes; i++){
        if (strcmp(tabla_opcodes[i].nombre, nombre) == 0){
            return tabla_opcodes[i].opcode;
        }
    }
    return OPCODE_INVALIDO;
}

const char * opcode_to_string(t_opcode op){
    if (op < 0 || op >= OPCODE_COUNT){
        return "INVALIDO";
    }
    for (uint32_t i = 0; i < cantidad_opcodes; i++){
        if (tabla_opcodes[i].opcode == op){
            return tabla_opcodes[i].nombre;
        }
    }
    return "INVALIDO";
}

/* -------------------------------------------------------------------------
 * Stubs para la dispatch table. Cada uno se reemplazará en los hitos
 * "Execute: instrucciones locales" (NOOP, SET, SUM, SUB, JNZ, MOV_IN,
 * MOV_OUT, COPY_MEM) y "Execute: syscalls" (el resto).
 *
 * Los stubs logean a nivel DEBUG únicamente. El log INFO obligatorio
 * "## PID: <PID> - Ejecutando: <INSTRUCCION> - <PARAMETROS>" se emitirá
 * dentro de la implementación real de cada ejecutor (SDD §6).
 * ------------------------------------------------------------------------- */
static void stub_pendiente(t_instruccion *instr){
    log_warning(logger,
                "Ejecutor pendiente de implementación: %s (parámetros: %u)",
                opcode_to_string(instr->opcode),
                instr->cantidad_parametros);
}

static void stub_opcode_invalido(t_instruccion *instr){
    log_error(logger,
              "Opcode inválido — instrucción no reconocida (parámetros: %u)",
              instr->cantidad_parametros);
}

/* -------------------------------------------------------------------------
 * Dispatch table: indexada por t_opcode. Inicializada con designated
 * initializers para que el orden declarativo sea independiente del valor
 * numérico del enum y se detecte en compilación cualquier entrada faltante
 * por inspección (el compilador rellena con NULL los índices no asignados;
 * obtener_ejecutor maneja ese caso devolviendo stub_pendiente).
 * ------------------------------------------------------------------------- */
static ejecutor_t ejecutores[OPCODE_COUNT] = {
    [OPCODE_NOOP]         = ejecutar_noop,
    [OPCODE_SET]          = ejecutar_set,
    [OPCODE_MOV_IN]       = stub_pendiente,        /* Check 3 (MMU) */
    [OPCODE_MOV_OUT]      = stub_pendiente,        /* Check 3 (MMU) */
    [OPCODE_SUM]          = ejecutar_sum,
    [OPCODE_SUB]          = ejecutar_sub,
    [OPCODE_JNZ]          = ejecutar_jnz,
    [OPCODE_COPY_MEM]     = stub_pendiente,        /* Check 3 (MMU) */
    [OPCODE_MUTEX_CREATE] = ejecutar_mutex_create,
    [OPCODE_MUTEX_LOCK]   = ejecutar_mutex_lock,
    [OPCODE_MUTEX_UNLOCK] = ejecutar_mutex_unlock,
    [OPCODE_MEM_ALLOC]    = ejecutar_mem_alloc,
    [OPCODE_MEM_FREE]     = ejecutar_mem_free,
    [OPCODE_SLEEP]        = ejecutar_sleep,
    [OPCODE_STDOUT]       = ejecutar_stdout,
    [OPCODE_STDIN]        = ejecutar_stdin,
    [OPCODE_INIT_PROC]    = ejecutar_init_proc,
    [OPCODE_EXIT]         = ejecutar_exit
};

ejecutor_t obtener_ejecutor(t_opcode op){
    if (op < 0 || op >= OPCODE_COUNT){
        return stub_opcode_invalido;
    }
    if (ejecutores[op] == NULL){
        return stub_pendiente;
    }
    return ejecutores[op];
}

/* -------------------------------------------------------------------------
 * contar_tokens — helper: cantidad de strings en un array NULL-terminado
 *                 (estilo argv) devuelto por string_split.
 * ------------------------------------------------------------------------- */
static uint32_t contar_tokens(char **tokens){
    uint32_t n = 0;
    while (tokens[n] != NULL){
        n++;
    }
    return n;
}

t_instruccion * decode_instruccion(const char *texto){
    t_instruccion *instr = malloc(sizeof(t_instruccion));
    instr->opcode              = OPCODE_INVALIDO;
    instr->parametros          = NULL;
    instr->cantidad_parametros = 0;

    /* Copiar y trimmear para tolerar '\n' o espacios sobrantes. */
    char *copia = string_duplicate((char *) texto);
    string_trim(&copia);

    if (string_is_empty(copia)){
        log_error(logger, "Decode: instrucción vacía");
        free(copia);
        instr->parametros = string_split("", " ");
        return instr;
    }

    char **tokens = string_split(copia, " ");
    free(copia);

    uint32_t cantidad_tokens = contar_tokens(tokens);
    instr->opcode = nombre_a_opcode(tokens[0]);

    /* Los parámetros son el resto de tokens: construimos un nuevo array
     * NULL-terminado con copias en heap, para poder liberar `tokens`
     * (que incluye el opcode como primer elemento). */
    uint32_t cantidad_params   = (cantidad_tokens > 0) ? cantidad_tokens - 1 : 0;
    instr->parametros          = malloc(sizeof(char *) * (cantidad_params + 1));
    instr->cantidad_parametros = cantidad_params;

    for (uint32_t i = 0; i < cantidad_params; i++){
        instr->parametros[i] = string_duplicate(tokens[i + 1]);
    }
    instr->parametros[cantidad_params] = NULL;

    string_array_destroy(tokens);

    if (instr->opcode == OPCODE_INVALIDO){
        log_error(logger, "Decode: opcode desconocido en instrucción \"%s\"", texto);
    }

    return instr;
}

void instruccion_destruir(t_instruccion *instr){
    if (instr == NULL){
        return;
    }
    if (instr->parametros != NULL){
        string_array_destroy(instr->parametros);
    }
    free(instr);
}
