#include "configuracion.h"
#include "globals.h"
#include "conexiones.h"
#include "contexto.h"
#include "fetch.h"
#include "decode.h"
#include "interrupt.h"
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
                pid_actual = buffer_leer_uint32(paquete->buffer);
                log_debug(logger, "OP_DISPATCH recibido — PID: %u", pid_actual);

                /* TODO (Check 2): obtener_contexto(pid) → recuperar contexto real.
                 * Mock: contexto nuevo con todos los registros en 0 y PC=0
                 * (DECISIÓN D-15). Se liberará cuando se devuelva el control
                 * por syscall, interrupción o finalización. */
                contexto_actual = contexto_crear();

                /* Ciclo de instrucción: Fetch → Decode → Execute → Check Interrupt.
                 * Termina cuando un ejecutor setea debe_devolver_control (syscall)
                 * o cuando check_interrupt detecta una interrupción para pid_actual. */
                debe_devolver_control = false;
                while (!debe_devolver_control && fd_scheduler >= 0){
                    pc_modificado = false;

                    char *texto = fetch_instruccion(pid_actual, contexto_actual->pc);

                    t_instruccion *instr = decode_instruccion(texto);
                    log_debug(logger, "Decode OK — opcode: %s (%d params)",
                              opcode_to_string(instr->opcode),
                              instr->cantidad_parametros);

                    ejecutor_t ejecutar = obtener_ejecutor(instr->opcode);
                    ejecutar(instr);

                    /* SDD §3 y §4: si el ejecutor no modificó PC, incrementar en 1. */
                    if (!pc_modificado){
                        contexto_actual->pc += 1;
                    }

                    instruccion_destruir(instr);
                    free(texto);

                    /*
                     * SDD §4.4: Check Interrupt — recv no bloqueante (MSG_DONTWAIT)
                     * sobre fd_scheduler (D-02). Si detecta una interrupción válida
                     * para pid_actual, envía OP_PROCESO_DESALOJADO y retorna true.
                     * Si el ejecutor ya pidió devolver el control (syscall), el
                     * socket del Scheduler no tiene interrupción pendiente para este
                     * PID, así que omitimos el check para evitar lecturas innecesarias.
                     */
                    if (!debe_devolver_control && check_interrupt(fd_scheduler, pid_actual)){
                        debe_devolver_control = true;
                    }
                }

                /* TODO (Check 2): actualizar_contexto(pid, contexto_actual) antes de
                 * liberarlo, como parte del hito "Gestión de contexto". */
                contexto_destruir(contexto_actual);
                contexto_actual = NULL;
                break;
            }
            default:
                log_debug(logger, "Opcode inesperado: %d — ignorado", paquete->codigo_operacion);
                break;
        }
        paquete_destruir(paquete);
    }

    log_info(logger, "Conexión con Kernel Scheduler cerrada — CPU terminando");

    if (fd_scheduler >= 0){
        close(fd_scheduler);
        fd_scheduler = -1;
    }
    close(fd_memory);

    liberar_globals();
    liberar_configuracion();

    return EXIT_SUCCESS;
}
