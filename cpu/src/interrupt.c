#include "interrupt.h"
#include "globals.h"

#include <conexion.h>
#include <errno.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <stdint.h>

bool
check_interrupt(int fd_kernel_scheduler, uint32_t current_pid)
{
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
    if (bytes <= 0){
        /* EAGAIN/EWOULDBLOCK → no hay interrupción pendiente. */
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
                  "check_interrupt: error leyendo tamaño del paquete (conexión cerrada)");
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
                      "check_interrupt: error leyendo payload (conexión cerrada)");
            buffer_destruir(buffer);
            return false;
        }
    }

    /* Paso 4 — validar opcode. */
    if ((t_op_code) op != OP_INTERRUMPIR){
        log_error(logger,
                  "check_interrupt: opcode inesperado %u (esperado OP_INTERRUMPIR=%d)",
                  op, OP_INTERRUMPIR);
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
     * TODO (hito Gestión de contexto): invocar actualizar_contexto(current_pid,
     * contexto_actual) aquí, antes de devolver el control, para que Kernel
     * Memory persista el estado de los registros.
     * Coherente con el TODO equivalente del case OP_DISPATCH en main.c.
     */

    /* Paso 7 — devolver PID al Scheduler con el motivo recibido (D-16). */
    t_buffer *resp = buffer_crear(sizeof(uint32_t) * 2);
    buffer_agregar_uint32(resp, current_pid);
    buffer_agregar_uint32(resp, motivo);

    t_paquete *respuesta = paquete_crear(OP_PROCESO_DESALOJADO, resp);
    enviar_paquete(respuesta, fd_kernel_scheduler);
    paquete_destruir(respuesta);

    log_debug(logger,
              "OP_PROCESO_DESALOJADO enviado — pid=%u, motivo=%u",
              current_pid, motivo);

    return true;
}
