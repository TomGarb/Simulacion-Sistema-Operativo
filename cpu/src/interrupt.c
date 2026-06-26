#include "interrupt.h"
#include "globals.h"
#include "memoria_contexto.h"

#include <conexion.h>
#include <errno.h>
#include <stdint.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>

/*
 * cerrar_scheduler_stream_invalido — ante TCP truncado o opcode parcial,
 *                                    cierra el fd del Scheduler y, si coincide
 *                                    con el global, lo marca -1 para que main
 *                                    no siga leyendo un stream desalineado
 *                                    respecto a recibir_paquete (CI-NOTA-2).
 *
 * Recibe: fd — descriptor leído en check_interrupt; fase — texto para el log.
 * Retorna: void.
 * Efecto: close(fd) si fd >= 0; si fd == fd_scheduler entonces fd_scheduler = -1.
 */
static void cerrar_scheduler_stream_invalido(int fd, const char *fase){
    log_error(logger,
              "check_interrupt: %s — stream inconsistente con el framing "
              "[opcode|size|payload]; cerrando conexión con el Scheduler",
              fase);
    if (fd >= 0){
        close(fd);
    }
    if (fd == fd_scheduler){
        fd_scheduler = -1;
    }
}

/*
 * check_interrupt — ver interrupt.h (D-02, D-16).
 *
 * Recibe: fd del Scheduler, PID en ejecución, puntero al contexto a persistir.
 * Retorna: true si hubo interrupción válida para ese PID y se notificó al Scheduler.
 * Efecto: ante stream inválido puede cerrar fd y poner fd_scheduler = -1;
 *          si atiende interrupción: actualizar_contexto luego OP_PROCESO_DESALOJADO.
 */
bool
check_interrupt(int fd_kernel_scheduler, uint32_t current_pid,
                uint32_t dispatch_generation, t_cpu_context *contexto)
{
    if (fd_kernel_scheduler < 0){
        return false;
    }

    /*
     * Paso 1 — recv no bloqueante del opcode (D-02).
     *
     * MSG_DONTWAIT hace que esta llamada retorne inmediatamente con -1 /
     * errno=EAGAIN si no hay datos en la cola del socket. Esto es
     * equivalente a poner el socket en O_NONBLOCK pero solo para esta
     * llamada, de forma que el resto de las operaciones sobre fd_scheduler
     * (ej. espera de OP_DISPATCH en el bucle externo) sigan siendo bloqueantes.
     */
    uint32_t op;
    ssize_t bytes = recv(fd_kernel_scheduler, &op, sizeof(uint32_t), MSG_DONTWAIT);
    if (bytes == 0){
        log_error(logger,
                  "check_interrupt: recv opcode — el Scheduler cerró la conexión (FIN)");
        cerrar_scheduler_stream_invalido(fd_kernel_scheduler, "recv opcode (FIN)");
        return false;
    }
    if (bytes < 0){
        if (errno == EAGAIN || errno == EWOULDBLOCK){
            /* Sin datos en la cola: no hay interrupción pendiente (CI-NOTA-1). */
            return false;
        }
        log_error(logger,
                  "check_interrupt: recv opcode — error: %s (errno=%d)",
                  strerror(errno), errno);
        cerrar_scheduler_stream_invalido(fd_kernel_scheduler,
                                       "recv opcode (error distinto de would-block)");
        return false;
    }

    if (bytes > 0 && bytes != (ssize_t) sizeof(uint32_t)){
        cerrar_scheduler_stream_invalido(
            fd_kernel_scheduler,
            "recv opcode incompleto (MSG_DONTWAIT puede dejar TCP parcial)");
        return false;
    }

    /*
     * Paso 2 — leer el tamaño del payload (bloqueante).
     *
     * El Scheduler envía el paquete entero en una sola write; los bytes
     * restantes están en la cola TCP y recv con MSG_WAITALL los consume
     * sin latencia adicional.
     */
    uint32_t size;
    bytes = recv(fd_kernel_scheduler, &size, sizeof(uint32_t), MSG_WAITALL);
    if (bytes <= 0){
        log_error(logger,
                  "check_interrupt: recv tamaño — fallo tras consumir opcode "
                  "(bytes=%zd, errno=%d %s)",
                  bytes, errno, bytes < 0 ? strerror(errno) : "FIN");
        cerrar_scheduler_stream_invalido(fd_kernel_scheduler,
                                           "recv tamaño del paquete");
        return false;
    }

    /* Paso 3 — leer el payload completo (bloqueante). */
    t_buffer *buffer = buffer_crear(size > 0 ? size : 1);
    buffer->size     = size;
    buffer->offset   = 0;

    if (size > 0){
        bytes = recv(fd_kernel_scheduler, buffer->stream, size, MSG_WAITALL);
        if (bytes <= 0){
            log_error(logger,
                      "check_interrupt: recv payload — fallo tras opcode y tamaño "
                      "(bytes=%zd, errno=%d %s)",
                      bytes, errno, bytes < 0 ? strerror(errno) : "FIN");
            buffer_destruir(buffer);
            cerrar_scheduler_stream_invalido(fd_kernel_scheduler,
                                             "recv payload del paquete");
            return false;
        }
    }

    /* Paso 4 — validar opcode. */
    if ((t_op_code) op != OP_INTERRUMPIR){
        if ((t_op_code) op == OP_DISPATCH)
        {
            log_debug(logger,
                      "check_interrupt: OP_DISPATCH descartado (re-dispatch post-compactación)");
        }
        else
        {
            log_error(logger,
                      "check_interrupt: opcode inesperado %u (esperado OP_INTERRUMPIR=%d)",
                      op, OP_INTERRUMPIR);
        }
        buffer_destruir(buffer);
        return false;
    }

    /* Paso 5 — leer PID y motivo del payload. */
    uint32_t pid_interrumpido = buffer_leer_uint32(buffer);
    uint32_t motivo           = buffer_leer_uint32(buffer);
    buffer_destruir(buffer);

    /*
     * Paso 6 — descartar si el PID no coincide (SDD §4.4).
     * La interrupción puede haber llegado tarde, referida a un proceso
     * que ya fue devuelto al Scheduler. No se responde.
     */
    if (pid_interrumpido != current_pid){
        log_debug(logger,
                  "Interrupción descartada — pid_interrumpido=%u, pid_actual=%u",
                  pid_interrumpido, current_pid);
        return false;
    }

    /* Log INFO obligatorio (SDD §6). */
    log_info(logger, "## Interrupción recibida");

    /*
     * SDD §4.4 + contratos-integracion: persistir contexto en Kernel Memory
     * antes de OP_PROCESO_DESALOJADO (CI-NOTA-3). El PC refleja la instrucción
     * ya ejecutada en este ciclo (incl. incremento post-Execute si aplica).
     */
    actualizar_contexto(current_pid, contexto);

    /* Paso 7 — devolver PID al Scheduler con el motivo recibido (D-16). */
    t_buffer *resp = buffer_crear(sizeof(uint32_t) * 3);
    buffer_agregar_uint32(resp, current_pid);
    buffer_agregar_uint32(resp, motivo);
    buffer_agregar_uint32(resp, dispatch_generation);

    t_paquete *respuesta = paquete_crear(OP_PROCESO_DESALOJADO, resp);
    enviar_paquete(respuesta, fd_kernel_scheduler);
    paquete_destruir(respuesta);

    log_debug(logger,
              "OP_PROCESO_DESALOJADO enviado — pid=%u, motivo=%u",
              current_pid, motivo);

    return true;
}
