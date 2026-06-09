#include "fetch.h"
#include "globals.h"
#include "conexiones.h"

#include <conexion.h>
#include <stdlib.h>

/* DECISIÓN D-12: protocolo de obtener_instruccion.
 *   Request : OP_OBTENER_INSTRUCCION + {uint32_t pid, uint32_t pc}.
 *   Response: OP_OBTENER_INSTRUCCION + {string instruccion} (length-prefixed).
 */

char * fetch_instruccion(uint32_t pid, uint32_t pc){
    log_info(logger, "## PID: %u - FETCH - Program Counter: %u", pid, pc);

    t_buffer *req_buf = buffer_crear(sizeof(uint32_t) + sizeof(uint32_t));
    buffer_agregar_uint32(req_buf, pid);
    buffer_agregar_uint32(req_buf, pc);

    t_paquete *req = paquete_crear(OP_OBTENER_INSTRUCCION, req_buf);
    enviar_paquete(req, fd_memory);
    paquete_destruir(req);

    t_paquete *resp = recibir_paquete_memory();
    if (resp == NULL){
        log_error(logger, "Kernel Memory no respondió al Fetch (PID %u, PC %u) — abortando", pid, pc);
        exit(EXIT_FAILURE);
    }

    if (resp->codigo_operacion != OP_OBTENER_INSTRUCCION){
        log_error(logger,
                  "Opcode inesperado en respuesta de Fetch: %d (esperado %d)",
                  resp->codigo_operacion, OP_OBTENER_INSTRUCCION);
        paquete_destruir(resp);
        exit(EXIT_FAILURE);
    }

    uint32_t length;
    char *instruccion = buffer_leer_string(resp->buffer, &length);
    paquete_destruir(resp);

    log_debug(logger, "Fetch OK — PID %u, PC %u, instrucción: \"%s\"", pid, pc, instruccion);

    return instruccion;
}
