#include "operaciones_io.h"
#include "globals.h"
#include "conexion.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* ------------------------------------------------------------------ */
/* Funciones auxiliares internas: una por cada tipo de IO.            */
/* ------------------------------------------------------------------ */

static char* bytes_a_texto_logueable(const char* contenido, uint32_t len) {
    char* texto = malloc((size_t) len * 4u + 1u);
    if (!texto) {
        return NULL;
    }

    size_t offset = 0;
    for (uint32_t i = 0; i < len; i++) {
        unsigned char c = (unsigned char) contenido[i];
        if (c == '\0') {
            memcpy(texto + offset, "\\0", 2);
            offset += 2;
        } else if (c < 32 || c > 126) {
            offset += (size_t) snprintf(texto + offset, 5, "\\x%02X", c);
        } else {
            texto[offset++] = (char) c;
        }
    }
    texto[offset] = '\0';
    return texto;
}

/* STDIN: lee bytes por teclado y devuelve al Scheduler un buffer de
 * exactamente 'cantidad' bytes. Si el input fue mayor, se corta; si
 * fue menor, se rellena con '\0' (segun pide el enunciado). */
static void ejecutar_stdin(int fd_scheduler, uint32_t pid, uint32_t cantidad) {
    log_info(logger, "## PID: %u - Ingrese %u caracteres:", pid, cantidad);

    /* Reservamos 'cantidad' bytes ya inicializados en cero, asi si el
     * usuario ingresa menos caracteres el relleno con '\0' queda hecho. */
    char* entrada = calloc(cantidad, sizeof(char));
    if (!entrada) {
        log_error(logger, "## PID: %u - No se pudo reservar buffer de %u bytes", pid, cantidad);
        return;
    }

    /* Leemos caracter a caracter hasta ENTER o EOF. Si se supera la cantidad
     * solicitada, seguimos consumiendo stdin pero sin guardar para no
     * ensuciar la proxima lectura. */
    uint32_t leidos = 0;
    int c;
    while ((c = getchar()) != '\n' && c != EOF) {
        if (leidos < cantidad) {
            entrada[leidos++] = (char) c;
        }
    }

    /* Respuesta al Scheduler: pid + 'cantidad' bytes (siempre el total pedido). */
    t_buffer* resp_buf = buffer_crear(sizeof(uint32_t) + cantidad);
    buffer_agregar_uint32(resp_buf, pid);
    buffer_agregar(resp_buf, entrada, cantidad);

    t_paquete* resp_paq = paquete_crear(OP_IO_FINALIZADA, resp_buf);
    enviar_paquete(resp_paq, fd_scheduler);
    paquete_destruir(resp_paq);

    free(entrada);
}

/* STDOUT: imprime el contenido recibido por pantalla y en el log, y luego
 * informa al Scheduler que la IO finalizo. */
static void ejecutar_stdout(int fd_scheduler, uint32_t pid, const char* contenido, uint32_t len) {
    /* Imprimimos por pantalla respetando la longitud declarada, porque el
     * string viene desde buffer_leer_string y ya tiene '\0' final. */
    printf("## PID: %u - %.*s\n", pid, (int) len, contenido);
    fflush(stdout);

    char* contenido_log = bytes_a_texto_logueable(contenido, len);
    log_info(logger, "## PID: %u - %s", pid, contenido_log != NULL ? contenido_log : "");
    free(contenido_log);

    /* Respuesta al Scheduler: solo pid. */
    t_buffer* resp_buf = buffer_crear(sizeof(uint32_t));
    buffer_agregar_uint32(resp_buf, pid);

    t_paquete* resp_paq = paquete_crear(OP_IO_FINALIZADA, resp_buf);
    enviar_paquete(resp_paq, fd_scheduler);
    paquete_destruir(resp_paq);
}

/* SLEEP: ejecuta usleep() convirtiendo de ms a us e informa el fin. */
static void ejecutar_sleep(int fd_scheduler, uint32_t pid, uint32_t milisegundos) {
    log_info(logger, "## PID: %u - Haciendo sleep por %u milisegundos.", pid, milisegundos);

    /* usleep() espera microsegundos (nota del enunciado). */
    usleep((useconds_t) milisegundos * 1000);

    /* Respuesta al Scheduler: solo pid. */
    t_buffer* resp_buf = buffer_crear(sizeof(uint32_t));
    buffer_agregar_uint32(resp_buf, pid);

    t_paquete* resp_paq = paquete_crear(OP_IO_FINALIZADA, resp_buf);
    enviar_paquete(resp_paq, fd_scheduler);
    paquete_destruir(resp_paq);
}

/* ------------------------------------------------------------------ */
/* Funcion publica de despacho                                         */
/* ------------------------------------------------------------------ */

void ejecutar_operacion_io(int fd_scheduler, t_paquete* paquete) {
    /* Todo pedido arranca leyendo el PID. */
    uint32_t pid = buffer_leer_uint32(paquete->buffer);

    /* Log obligatorio de inicio (comun a los tres tipos). */
    log_info(logger, "## PID: %u - Inicio de IO", pid);

    switch (tipo_io_enum) {
        case IO_STDIN: {
            uint32_t cantidad = buffer_leer_uint32(paquete->buffer);
            ejecutar_stdin(fd_scheduler, pid, cantidad);
            break;
        }
        case IO_STDOUT: {
            uint32_t len = 0;
            char* contenido = buffer_leer_string(paquete->buffer, &len);
            ejecutar_stdout(fd_scheduler, pid, contenido, len);
            free(contenido);
            break;
        }
        case IO_SLEEP: {
            uint32_t milisegundos = buffer_leer_uint32(paquete->buffer);
            ejecutar_sleep(fd_scheduler, pid, milisegundos);
            break;
        }
    }

    /* Log obligatorio de fin (comun a los tres tipos). */
    log_info(logger, "## PID: %u - Fin de IO", pid);
}
