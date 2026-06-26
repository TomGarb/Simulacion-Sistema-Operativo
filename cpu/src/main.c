#include "configuracion.h"
#include "globals.h"
#include "conexiones.h"
#include "contexto.h"
#include "fetch.h"
#include "decode.h"
#include "interrupt.h"
#include "memoria_contexto.h"
#include <conexion.h>
#include <signal.h>
#include <stdlib.h>
#include <unistd.h>

static volatile sig_atomic_t terminar_solicitado = 0;

static void handler_sigterm(int signum)
{
    (void) signum;
    terminar_solicitado = 1;
}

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

    /* Instalar handler de señales para shutdown limpio (BUG-6). */
    struct sigaction sa;
    sa.sa_handler = handler_sigterm;
    sa.sa_flags   = 0;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGTERM, &sa, NULL);
    sigaction(SIGINT, &sa, NULL);

    /*
     * Bucle principal: bloquea esperando OP_DISPATCH del Kernel Scheduler.
     * recibir_paquete() usa MSG_WAITALL — no consume CPU mientras espera.
     * Devuelve NULL si el Scheduler cierra la conexión → salida limpia.
     *
     * Las interrupciones recibidas fuera de una ventana de ejecución se descartan:
     * el Scheduler valida la generación al recibir el desalojo de CPU.
     */
    t_paquete *paquete;
    while (!terminar_solicitado && (paquete = recibir_paquete(fd_scheduler)) != NULL){
        switch (paquete->codigo_operacion){
            case OP_DISPATCH:{
                pid_actual = buffer_leer_uint32(paquete->buffer);
                uint32_t dispatch_generation = paquete->buffer->size >= sizeof(uint32_t) * 2u ?
                                               buffer_leer_uint32(paquete->buffer) : 0u;
                log_debug(logger, "OP_DISPATCH recibido — PID: %u", pid_actual);

                /* Gestión de contexto: restaurar desde Kernel Memory (D-19). */
                contexto_actual = obtener_contexto(pid_actual);

                /* Ciclo de instrucción: Fetch → Decode → Execute → Check Interrupt.
                 * Termina cuando un ejecutor setea debe_devolver_control (syscall)
                 * o cuando check_interrupt detecta una interrupción para pid_actual. */
                debe_devolver_control = false;
                while (!debe_devolver_control && !terminar_solicitado && fd_scheduler >= 0){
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
                    if (!debe_devolver_control
                         && check_interrupt(fd_scheduler, pid_actual, dispatch_generation, contexto_actual)){
                        debe_devolver_control = true;
                    }
                }

                contexto_destruir(contexto_actual);
                contexto_actual = NULL;
                break;
            }
            case OP_INTERRUMPIR:
                log_debug(logger, "OP_INTERRUMPIR recibido sin proceso en ejecución — ignorado");
                break;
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
