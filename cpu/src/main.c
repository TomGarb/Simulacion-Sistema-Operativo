#include "configuracion.h"
#include "globals.h"
#include "conexiones.h"
#include "fetch.h"
#include "decode.h"
#include <conexion.h>
#include <stdlib.h>
#include <unistd.h>

int
main(int argc, char *argv[]){
    if (argc < 3){
        fprintf(stderr, "Uso: %s [Archivo Config] [Identificador]\n", argv[0]);
        return EXIT_FAILURE;
    }

    /* 1. Leer archivo de configuración */
    inicializar_configuracion(argv[1]);

    /* 2. Inicializar logger y globals usando el identificador de instancia */
    inicializar_globals(argv[2]);

    log_info(logger, "CPU '%s' iniciando", cpu_id);

    /* 3. Conectarse al Kernel Scheduler (D-10: primero Scheduler, luego Memory) */
    conectar_scheduler();

    /* 4. Conectarse al Kernel Memory */
    conectar_memory();

    /* 5. Conectarse a los Memory Sticks disponibles al arranque (D-11) */
    conectar_sticks();

    log_info(logger, "## CPU %s Conectada", cpu_id);

    /*
     * Bucle principal: bloquea esperando OP_DISPATCH del Kernel Scheduler.
     * recibir_paquete() usa MSG_WAITALL — no consume CPU mientras espera.
     * Devuelve NULL si el Scheduler cierra la conexión → salida limpia.
     *
     * TODO (Check 2): implementar ciclo de instrucción dentro del case OP_DISPATCH.
     * TODO (Check 2): implementar manejo de OP_INTERRUMPIR.
     */
    t_paquete *paquete;
    while ((paquete = recibir_paquete(fd_scheduler)) != NULL){
        switch (paquete->codigo_operacion){
            case OP_DISPATCH:{
                uint32_t pid = buffer_leer_uint32(paquete->buffer);
                log_debug(logger, "OP_DISPATCH recibido — PID: %u", pid);

                /* TODO (Check 2): obtener_contexto(pid) → recuperar PC real.
                 * Hasta entonces, la primera instrucción de todo proceso
                 * se solicita con PC=0 (valor inicial del registro). */
                uint32_t pc = 0;
                char *texto = fetch_instruccion(pid, pc);

                t_instruccion *instr = decode_instruccion(texto);
                log_debug(logger, "Decode OK — opcode: %s (%d params)",
                          opcode_to_string(instr->opcode),
                          instr->cantidad_parametros);

                ejecutor_t ejecutar = obtener_ejecutor(instr->opcode);
                ejecutar(instr);

                /* TODO (Check 2): check interrupt + incremento de PC */
                instruccion_destruir(instr);
                free(texto);
                break;
            }
            default:
                log_debug(logger, "Opcode inesperado: %d — ignorado", paquete->codigo_operacion);
                break;
        }
        paquete_destruir(paquete);
    }

    log_info(logger, "Conexión con Kernel Scheduler cerrada — CPU terminando");

    close(fd_scheduler);
    close(fd_memory);

    liberar_globals();
    liberar_configuracion();

    return EXIT_SUCCESS;
}
