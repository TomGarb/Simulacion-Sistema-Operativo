#include "configuracion.h"
#include "globals.h"
#include "conexiones.h"
#include <conexion.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

void atender_kernel_memory(void) {
    int conexion_activa = 1;
    
    while (conexion_activa) {
        t_paquete* paquete = recibir_paquete(fd_kernel_memory);

        // Si recibir_paquete devuelve NULL, el socket se cerró o hubo un error
        if (paquete == NULL) {
            log_error(logger, "Kernel Memory se desconectó. Terminando escucha...");
            conexion_activa = 0;
            continue;
        }

        switch (paquete->codigo_operacion) {
            case OP_LEER_BLOQUE: {
                // 1. Extraer el número de bloque solicitado
                uint32_t num_bloque = buffer_leer_uint32(paquete->buffer);

                // 2. Log obligatorio EXACTO
                llog_info(logger, "## Lectura del bloque: %u", num_bloque);

                // 3. Calcular el offset donde leer
                off_t offset = (off_t)num_bloque * block_size;
                
                // 4. Leer del archivo de SWAP
                void* contenido_leido = malloc(block_size);
                pread(swap_file_fd, contenido_leido, block_size, offset);

                // 5. Empaquetar y enviar la respuesta al Kernel Memory
                t_buffer* resp_buf = buffer_crear(block_size);
                buffer_agregar(resp_buf, contenido_leido, block_size);
                
                t_paquete* resp_paq = paquete_crear(OP_LEER_BLOQUE_OK, resp_buf);
                enviar_paquete(resp_paq, fd_kernel_memory);

                // 6. Limpieza de memoria temporal
                paquete_destruir(resp_paq);
                free(contenido_leido);
                break;
            }

            case OP_ESCRIBIR_BLOQUE: {
                // 1. Extraer el número de bloque
                uint32_t num_bloque = buffer_leer_uint32(paquete->buffer);

                // 2. Extraer el contenido a escribir
                void* contenido_a_escribir = malloc(block_size);
                buffer_leer(paquete->buffer, contenido_a_escribir, block_size);

                // 3. Log obligatorio EXACTO
                log_info(logger, "## Escritura del bloque: %u", num_bloque);

                // 4. Calcular el offset y escribir en el archivo de SWAP
                off_t offset = (off_t)num_bloque * block_size;
                pwrite(swap_file_fd, contenido_a_escribir, block_size, offset);

                // 5. Enviar confirmación a Kernel Memory
                // Un buffer vacío es suficiente porque el OP_CODE ya confirma el éxito
                t_buffer* resp_buf = buffer_crear(0); 
                t_paquete* resp_paq = paquete_crear(OP_ESCRIBIR_BLOQUE_OK, resp_buf);
                enviar_paquete(resp_paq, fd_kernel_memory);

                // 6. Limpieza de memoria temporal
                paquete_destruir(resp_paq);
                free(contenido_a_escribir);
                break;
            }
            
            default:
                log_warning(logger, "Operación desconocida recibida: %d", paquete->codigo_operacion);
                break;
        }

        paquete_destruir(paquete);
    }
}


int main(int argc, char* argv[]) {
    if (argc < 2) {
        fprintf(stderr, "Uso: %s [Archivo Config]\n", argv[0]);
        return EXIT_FAILURE;
    }

    /* 1. Leer archivo de configuracion. */
    inicializar_configuracion(argv[1]);

    /* 2. Inicializar logger del modulo. */
    if (inicializar_logger_modulo("SWAP", swap_config.LOG_LEVEL) == NULL) {
        liberar_configuracion();
        return EXIT_FAILURE;
    }

    /* 3. Inicializar fd a Kernel Memory. */
    inicializar_fd_kernel_memory();

    /* 4. Inicializar globals especificos (archivo de swap). */
    inicializar_globals();

    log_info(logger, "SWAP iniciando (tamano: %u bytes, bloque: %u bytes)",
             swap_config.SWAP_FILE_SIZE, swap_config.BLOCK_SIZE);

    /* 5. Conectarse a Kernel Memory. */
    conectar_kernel_memory();

    /*
     * TODO (Checkpoint 2+): Bucle principal que atienda peticiones de
     * lectura/escritura de bloques desde Kernel Memory.
     * Por ahora solo hacemos handshake y nos mantenemos conectado.
     */
    log_info(logger, "SWAP esperando peticiones de Kernel Memory...");

    /* Mantener la conexion activa. */
    atender_kernel_memory();

    /* Limpieza (no se llega aqui normalmente). */
    cerrar_fd_kernel_memory();
    liberar_globals();
    liberar_logger_modulo(logger);
    liberar_configuracion();

    return EXIT_SUCCESS;
}
