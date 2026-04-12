#include "operaciones_io.h"
#include "globals.h"
#include "conexion.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* ------------------------------------------------------------------ */
/* Funciones auxiliares internas                                        */
/* ------------------------------------------------------------------ */

static void ejecutar_stdin(int fd_scheduler, uint32_t pid, uint32_t cantidad)
{
    log_info(logger, "## PID: %u - Ingrese %u caracteres:", pid, cantidad);

    /* Buffer con un byte extra para el '\n' de fgets */
    char* entrada = calloc(cantidad + 2, sizeof(char));

    if (fgets(entrada, (int)(cantidad + 2), stdin) != NULL) {
        /* Eliminar el salto de línea si está presente */
        size_t len = strlen(entrada);
        if (len > 0 && entrada[len - 1] == '\n') {
            entrada[len - 1] = '\0';
            len--;
        }

        /* Si la entrada supera la cantidad solicitada, se corta */
        if (len > cantidad) {
            entrada[cantidad] = '\0';
            len = cantidad;
        }

        /* Rellenar con '\0' hasta la cantidad solicitada */
        memset(entrada + len, '\0', cantidad - len);
    } else {
        /* En caso de error de lectura, enviar buffer vacío */
        memset(entrada, '\0', cantidad);
    }

    /* Enviar los bytes leídos al Scheduler para que los escriba en Kernel Memory */
    t_buffer*  resp_buf = buffer_crear(sizeof(uint32_t) + cantidad);
    buffer_agregar_uint32(resp_buf, pid);
    buffer_agregar(resp_buf, entrada, cantidad);

    t_paquete* resp_paq = paquete_crear(OP_IO_FINALIZADA, resp_buf);
    enviar_paquete(resp_paq, fd_scheduler);
    paquete_destruir(resp_paq);

    free(entrada);
}

static void ejecutar_stdout(int fd_scheduler, uint32_t pid, char* contenido)
{
    log_info(logger, "## PID: %u - %s", pid, contenido);

    /* Informar al Scheduler que la IO finalizó */
    t_buffer*  resp_buf = buffer_crear(sizeof(uint32_t));
    buffer_agregar_uint32(resp_buf, pid);

    t_paquete* resp_paq = paquete_crear(OP_IO_FINALIZADA, resp_buf);
    enviar_paquete(resp_paq, fd_scheduler);
    paquete_destruir(resp_paq);
}

static void ejecutar_sleep(int fd_scheduler, uint32_t pid, uint32_t milisegundos)
{
    log_info(logger, "## PID: %u - Haciendo sleep por %u milisegundos.", pid, milisegundos);

    /* usleep recibe microsegundos */
    usleep((useconds_t)milisegundos * 1000);

    /* Informar al Scheduler que la IO finalizó */
    t_buffer*  resp_buf = buffer_crear(sizeof(uint32_t));
    buffer_agregar_uint32(resp_buf, pid);

    t_paquete* resp_paq = paquete_crear(OP_IO_FINALIZADA, resp_buf);
    enviar_paquete(resp_paq, fd_scheduler);
    paquete_destruir(resp_paq);
}

/* ------------------------------------------------------------------ */
/* Función principal de despacho                                        */
/* ------------------------------------------------------------------ */

void ejecutar_operacion_io(int fd_scheduler, t_paquete* paquete)
{
    uint32_t pid = buffer_leer_uint32(paquete->buffer);

    log_info(logger, "## PID: %u - Inicio de IO", pid);

    switch (tipo_io_enum)
    {
        case IO_STDIN:
        {
            uint32_t cantidad = buffer_leer_uint32(paquete->buffer);
            ejecutar_stdin(fd_scheduler, pid, cantidad);
            break;
        }
        case IO_STDOUT:
        {
            uint32_t len;
            char* contenido = buffer_leer_string(paquete->buffer, &len);
            ejecutar_stdout(fd_scheduler, pid, contenido);
            free(contenido);
            break;
        }
        case IO_SLEEP:
        {
            uint32_t milisegundos = buffer_leer_uint32(paquete->buffer);
            ejecutar_sleep(fd_scheduler, pid, milisegundos);
            break;
        }
    }

    log_info(logger, "## PID: %u - Fin de IO", pid);
}