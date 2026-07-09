#include "adm_memoria.h"
#include "configuracion.h"
#include "globals.h"
#include "handler_cpu.h"
#include "handler_scheduler.h"
#include "swap_admin.h"
#include "traduccion.h"

#include <assert.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>

static void configurar_memoria_con_base(const char* estrategia,
                                        uint32_t segment_max_size,
                                        const char* scripts_basepath) {
    memoria_config.LOG_LEVEL = strdup("ERROR");
    memoria_config.PUERTO_ESCUCHA = strdup("0");
    memoria_config.SEGMENT_MAX_SIZE = segment_max_size;
    memoria_config.ALLOCATION_STRATEGY = strdup(estrategia);
    memoria_config.INSTRUCTION_DELAY = 0;
    memoria_config.COMPACTION_DELAY = 0;
    memoria_config.SCRIPTS_BASEPATH = strdup(scripts_basepath);
    inicializar_globals();
}

static void configurar_memoria(const char* estrategia, uint32_t segment_max_size) {
    configurar_memoria_con_base(estrategia, segment_max_size, "/tmp");
}

static void liberar_memoria_configurada(void) {
    liberar_globals();
    free(memoria_config.LOG_LEVEL);
    free(memoria_config.PUERTO_ESCUCHA);
    free(memoria_config.ALLOCATION_STRATEGY);
    free(memoria_config.SCRIPTS_BASEPATH);
    memset(&memoria_config, 0, sizeof(memoria_config));
}

static void agregar_stick(uint32_t tamanio, int fd_operaciones) {
    t_stick_km_info* stick = calloc(1, sizeof(*stick));
    assert(stick != NULL);
    stick->stick_id = next_stick_id++;
    stick->tamanio = tamanio;
    stick->ip = strdup("127.0.0.1");
    stick->puerto = strdup("0");
    stick->fd_control = -1;
    stick->fd_operaciones = fd_operaciones;
    list_add(list_sticks_conectados, stick);
    administracion_memoria_ampliar(tamanio);
}

static void crear_tabla_pid(uint32_t pid) {
    char key[16];
    snprintf(key, sizeof(key), "%u", pid);
    dictionary_put(dic_tablas_segmentos, key, list_create());
}

static t_segmento* buscar_segmento(uint32_t pid, uint32_t id) {
    char key[16];
    snprintf(key, sizeof(key), "%u", pid);
    t_list* tabla = dictionary_get(dic_tablas_segmentos, key);
    assert(tabla != NULL);
    for (int i = 0; i < list_size(tabla); i++) {
        t_segmento* seg = list_get(tabla, i);
        if (seg->id == id) {
            return seg;
        }
    }
    return NULL;
}

static void test_best_fit(void) {
    configurar_memoria("BEST", 64);
    agregar_stick(200, -1);
    crear_tabla_pid(1);

    assert(administracion_memoria_crear_segmento(1, 0, 40) == MEM_OK);
    assert(administracion_memoria_crear_segmento(1, 1, 30) == MEM_OK);
    assert(administracion_memoria_crear_segmento(1, 2, 50) == MEM_OK);
    assert(administracion_memoria_crear_segmento(1, 3, 20) == MEM_OK);
    assert(administracion_memoria_eliminar_segmento(1, 1) == MEM_OK);
    assert(administracion_memoria_crear_segmento(1, 4, 25) == MEM_OK);

    t_segmento* seg = buscar_segmento(1, 4);
    assert(seg != NULL);
    assert(seg->base == 40);
    assert(administracion_memoria_espacio_libre() == 65);

    liberar_memoria_configurada();
}

static void test_worst_fit(void) {
    configurar_memoria("WORST", 64);
    agregar_stick(200, -1);
    crear_tabla_pid(1);

    assert(administracion_memoria_crear_segmento(1, 0, 40) == MEM_OK);
    assert(administracion_memoria_crear_segmento(1, 1, 30) == MEM_OK);
    assert(administracion_memoria_crear_segmento(1, 2, 50) == MEM_OK);
    assert(administracion_memoria_crear_segmento(1, 3, 20) == MEM_OK);
    assert(administracion_memoria_eliminar_segmento(1, 1) == MEM_OK);
    assert(administracion_memoria_crear_segmento(1, 4, 25) == MEM_OK);

    t_segmento* seg = buscar_segmento(1, 4);
    assert(seg != NULL);
    assert(seg->base == 140);
    assert(administracion_memoria_espacio_libre() == 65);

    liberar_memoria_configurada();
}

static void test_fragmentacion_requiere_compactacion(void) {
    configurar_memoria("BEST", 64);
    agregar_stick(120, -1);
    crear_tabla_pid(1);

    assert(administracion_memoria_crear_segmento(1, 0, 40) == MEM_OK);
    assert(administracion_memoria_crear_segmento(1, 1, 30) == MEM_OK);
    assert(administracion_memoria_crear_segmento(1, 2, 30) == MEM_OK);
    assert(administracion_memoria_eliminar_segmento(1, 1) == MEM_OK);
    assert(administracion_memoria_crear_segmento(1, 3, 45) == MEM_REQUIERE_COMPACTACION);
    assert(administracion_memoria_crear_segmento(1, 4, 60) == MEM_OUT_OF_MEMORY);

    liberar_memoria_configurada();
}

static void test_rechaza_segmento_duplicado(void) {
    configurar_memoria("BEST", 64);
    agregar_stick(120, -1);
    crear_tabla_pid(1);

    assert(administracion_memoria_crear_segmento(1, 0, 40) == MEM_OK);
    assert(administracion_memoria_crear_segmento(1, 0, 10) == MEM_ERROR);
    assert(administracion_memoria_espacio_libre() == 80);

    liberar_memoria_configurada();
}

static void test_traduccion_reporta_seg_fault(void) {
    configurar_memoria("BEST", 64);
    agregar_stick(120, -1);
    crear_tabla_pid(1);

    assert(administracion_memoria_crear_segmento(1, 0, 4) == MEM_OK);
    t_lectura_usuario lectura = traduccion_leer(1, 5, 1);
    assert(lectura.resultado == MEM_SEG_FAULT);
    assert(lectura.datos == NULL);

    liberar_memoria_configurada();
}

static void test_liberar_segmentos_de_proceso(void) {
    configurar_memoria("BEST", 64);
    agregar_stick(120, -1);
    crear_tabla_pid(1);

    assert(administracion_memoria_crear_segmento(1, 0, 40) == MEM_OK);
    assert(administracion_memoria_crear_segmento(1, 1, 30) == MEM_OK);
    assert(administracion_memoria_espacio_libre() == 50);
    assert(administracion_memoria_liberar_segmentos_proceso(1) == MEM_OK);
    assert(administracion_memoria_espacio_libre() == 120);

    liberar_memoria_configurada();
}

typedef struct {
    int fd;
    uint8_t memoria[32];
} t_fake_stick;

static void* fake_stick_loop(void* arg) {
    t_fake_stick* fake = arg;
    t_paquete* paquete = NULL;
    while ((paquete = recibir_paquete(fake->fd)) != NULL) {
        if (paquete->codigo_operacion == OP_ESCRIBIR_FISICO) {
            uint32_t direccion = buffer_leer_uint32(paquete->buffer);
            uint32_t tamanio = buffer_leer_uint32(paquete->buffer);
            assert(direccion + tamanio <= sizeof(fake->memoria));
            buffer_leer(paquete->buffer, fake->memoria + direccion, tamanio);

            t_buffer* buffer = buffer_crear(sizeof(uint32_t));
            buffer_agregar_uint32(buffer, MEM_OK);
            t_paquete* respuesta = paquete_crear(OP_ESCRIBIR_FISICO_OK, buffer);
            enviar_paquete(respuesta, fake->fd);
            paquete_destruir(respuesta);
        } else if (paquete->codigo_operacion == OP_LEER_FISICO) {
            uint32_t direccion = buffer_leer_uint32(paquete->buffer);
            uint32_t tamanio = buffer_leer_uint32(paquete->buffer);
            assert(direccion + tamanio <= sizeof(fake->memoria));

            t_buffer* buffer = buffer_crear(tamanio);
            buffer_agregar(buffer, fake->memoria + direccion, tamanio);
            t_paquete* respuesta = paquete_crear(OP_LEER_FISICO_OK, buffer);
            enviar_paquete(respuesta, fake->fd);
            paquete_destruir(respuesta);
        }
        paquete_destruir(paquete);
    }
    return NULL;
}

static void enviar_paquete_simple(int fd, t_op_code op, t_buffer* buffer) {
    t_paquete* paquete = paquete_crear(op, buffer);
    assert(paquete != NULL);
    enviar_paquete(paquete, fd);
    paquete_destruir(paquete);
}

static t_paquete* recibir_paquete_ignorar_notificacion_memoria(int fd) {
    while (true) {
        t_paquete* respuesta = recibir_paquete(fd);
        assert(respuesta != NULL);
        if (respuesta->codigo_operacion == OP_MEMORIA_DISPONIBLE &&
            (respuesta->buffer == NULL || respuesta->buffer->size == 0)) {
            paquete_destruir(respuesta);
            continue;
        }
        return respuesta;
    }
}

static t_resultado_memoria recibir_resultado_memoria(int fd) {
    t_paquete* respuesta = recibir_paquete_ignorar_notificacion_memoria(fd);
    assert(respuesta->codigo_operacion == OP_RESULTADO_OPERACION_MEMORIA);
    assert(respuesta->buffer != NULL);
    assert(respuesta->buffer->size >= sizeof(uint32_t));
    t_resultado_memoria resultado = (t_resultado_memoria) buffer_leer_uint32(respuesta->buffer);
    paquete_destruir(respuesta);
    return resultado;
}

static void scheduler_crear_proceso(int fd, uint32_t pid, const char* path) {
    uint32_t len = (uint32_t) strlen(path);
    t_buffer* buffer = buffer_crear(sizeof(uint32_t) * 2 + len);
    buffer_agregar_uint32(buffer, pid);
    buffer_agregar_string(buffer, len, (char*) path);
    enviar_paquete_simple(fd, OP_CREAR_PROCESO, buffer);
}

static t_resultado_memoria scheduler_resultado_crear_proceso(int fd,
                                                             uint32_t pid,
                                                             const char* path) {
    scheduler_crear_proceso(fd, pid, path);
    return recibir_resultado_memoria(fd);
}

static t_resultado_memoria scheduler_crear_segmento(int fd,
                                                    uint32_t pid,
                                                    uint32_t id,
                                                    uint32_t tamanio) {
    t_buffer* buffer = buffer_crear(sizeof(uint32_t) * 3);
    buffer_agregar_uint32(buffer, pid);
    buffer_agregar_uint32(buffer, id);
    buffer_agregar_uint32(buffer, tamanio);
    enviar_paquete_simple(fd, OP_CREAR_SEGMENTO, buffer);
    return recibir_resultado_memoria(fd);
}

static t_resultado_memoria scheduler_crear_segmento_con_confirmacion_compactacion(int fd,
                                                                                  uint32_t pid,
                                                                                  uint32_t id,
                                                                                  uint32_t tamanio) {
    t_buffer* buffer = buffer_crear(sizeof(uint32_t) * 3);
    buffer_agregar_uint32(buffer, pid);
    buffer_agregar_uint32(buffer, id);
    buffer_agregar_uint32(buffer, tamanio);
    enviar_paquete_simple(fd, OP_CREAR_SEGMENTO, buffer);
    enviar_paquete_simple(fd, OP_CONFIRMAR_DESALOJO_COMPACTACION, buffer_crear(0));
    return recibir_resultado_memoria(fd);
}

static t_resultado_memoria scheduler_eliminar_segmento(int fd, uint32_t pid, uint32_t id) {
    t_buffer* buffer = buffer_crear(sizeof(uint32_t) * 2);
    buffer_agregar_uint32(buffer, pid);
    buffer_agregar_uint32(buffer, id);
    enviar_paquete_simple(fd, OP_ELIMINAR_SEGMENTO, buffer);
    return recibir_resultado_memoria(fd);
}

static t_resultado_memoria scheduler_escribir_memoria(int fd,
                                                      uint32_t pid,
                                                      uint32_t direccion,
                                                      const void* datos,
                                                      uint32_t tamanio) {
    t_buffer* buffer = buffer_crear(sizeof(uint32_t) * 3 + tamanio);
    buffer_agregar_uint32(buffer, pid);
    buffer_agregar_uint32(buffer, direccion);
    buffer_agregar_uint32(buffer, tamanio);
    buffer_agregar(buffer, (void*) datos, tamanio);
    enviar_paquete_simple(fd, OP_ESCRIBIR_MEMORIA, buffer);
    return recibir_resultado_memoria(fd);
}

static char* scheduler_leer_memoria_ok(int fd,
                                       uint32_t pid,
                                       uint32_t direccion,
                                       uint32_t tamanio) {
    t_buffer* buffer = buffer_crear(sizeof(uint32_t) * 3);
    buffer_agregar_uint32(buffer, pid);
    buffer_agregar_uint32(buffer, direccion);
    buffer_agregar_uint32(buffer, tamanio);
    enviar_paquete_simple(fd, OP_LEER_MEMORIA, buffer);

    t_paquete* respuesta = recibir_paquete_ignorar_notificacion_memoria(fd);
    assert(respuesta->codigo_operacion == OP_LEER_MEMORIA);
    uint32_t len = 0;
    char* datos = buffer_leer_string(respuesta->buffer, &len);
    assert(len == tamanio);
    paquete_destruir(respuesta);
    return datos;
}

static t_resultado_memoria scheduler_leer_memoria_resultado(int fd,
                                                            uint32_t pid,
                                                            uint32_t direccion,
                                                            uint32_t tamanio) {
    t_buffer* buffer = buffer_crear(sizeof(uint32_t) * 3);
    buffer_agregar_uint32(buffer, pid);
    buffer_agregar_uint32(buffer, direccion);
    buffer_agregar_uint32(buffer, tamanio);
    enviar_paquete_simple(fd, OP_LEER_MEMORIA, buffer);
    return recibir_resultado_memoria(fd);
}

static t_resultado_memoria scheduler_operacion_pid(int fd, t_op_code op, uint32_t pid) {
    t_buffer* buffer = buffer_crear(sizeof(uint32_t));
    buffer_agregar_uint32(buffer, pid);
    enviar_paquete_simple(fd, op, buffer);
    return recibir_resultado_memoria(fd);
}

static uint32_t scheduler_memoria_disponible(int fd) {
    enviar_paquete_simple(fd, OP_MEMORIA_DISPONIBLE, buffer_crear(0));
    t_paquete* respuesta = recibir_paquete_ignorar_notificacion_memoria(fd);
    assert(respuesta->codigo_operacion == OP_MEMORIA_DISPONIBLE);
    uint32_t libre = buffer_leer_uint32(respuesta->buffer);
    paquete_destruir(respuesta);
    return libre;
}

static t_contexto* cpu_obtener_contexto(int fd, uint32_t pid) {
    t_buffer* buffer = buffer_crear(sizeof(uint32_t));
    buffer_agregar_uint32(buffer, pid);
    enviar_paquete_simple(fd, OP_OBTENER_CONTEXTO, buffer);

    t_paquete* respuesta = recibir_paquete_ignorar_notificacion_memoria(fd);
    assert(respuesta->codigo_operacion == OP_OBTENER_CONTEXTO);
    t_contexto* contexto = buffer_leer_contexto(respuesta->buffer);
    paquete_destruir(respuesta);
    return contexto;
}

static char* cpu_obtener_instruccion(int fd, uint32_t pid, uint32_t pc) {
    t_buffer* buffer = buffer_crear(sizeof(uint32_t) * 2);
    buffer_agregar_uint32(buffer, pid);
    buffer_agregar_uint32(buffer, pc);
    enviar_paquete_simple(fd, OP_OBTENER_INSTRUCCION, buffer);

    t_paquete* respuesta = recibir_paquete_ignorar_notificacion_memoria(fd);
    assert(respuesta->codigo_operacion == OP_OBTENER_INSTRUCCION);
    uint32_t len = 0;
    char* instruccion = buffer_leer_string(respuesta->buffer, &len);
    assert(len == strlen(instruccion));
    paquete_destruir(respuesta);
    return instruccion;
}

static void cpu_actualizar_contexto(int fd, t_contexto* contexto) {
    t_buffer* buffer = buffer_crear(40 + (uint32_t) list_size(contexto->tabla_segmentos) * 12);
    buffer_agregar_contexto(buffer, contexto);
    enviar_paquete_simple(fd, OP_ACTUALIZAR_CONTEXTO, buffer);

    t_paquete* respuesta = recibir_paquete_ignorar_notificacion_memoria(fd);
    assert(respuesta->codigo_operacion == OP_ACTUALIZAR_CONTEXTO);
    assert(buffer_leer_uint32(respuesta->buffer) == contexto->pid);
    paquete_destruir(respuesta);
}

static void* handler_scheduler_test_loop(void* arg) {
    int fd = *(int*) arg;
    free(arg);
    handler_scheduler(fd);
    return NULL;
}

static void* handler_cpu_test_loop(void* arg) {
    int fd = *(int*) arg;
    free(arg);
    handler_cpu(fd);
    return NULL;
}

static void escribir_archivo(const char* path, const char* contenido) {
    FILE* file = fopen(path, "w");
    assert(file != NULL);
    assert(fputs(contenido, file) >= 0);
    fclose(file);
}

static pthread_t iniciar_handler_scheduler_test(int fd) {
    int* arg = malloc(sizeof(int));
    assert(arg != NULL);
    *arg = fd;
    pthread_t thread;
    assert(pthread_create(&thread, NULL, handler_scheduler_test_loop, arg) == 0);
    return thread;
}

static pthread_t iniciar_handler_cpu_test(int fd) {
    int* arg = malloc(sizeof(int));
    assert(arg != NULL);
    *arg = fd;
    pthread_t thread;
    assert(pthread_create(&thread, NULL, handler_cpu_test_loop, arg) == 0);
    return thread;
}

typedef struct {
    int fd;
    uint32_t block_size;
    uint8_t datos[32];
} t_fake_swap;

static void* fake_swap_loop(void* arg) {
    t_fake_swap* fake = arg;
    t_paquete* paquete = NULL;
    while ((paquete = recibir_paquete(fake->fd)) != NULL) {
        if (paquete->codigo_operacion == OP_ESCRIBIR_BLOQUE) {
            uint32_t bloque = buffer_leer_uint32(paquete->buffer);
            assert((bloque + 1) * fake->block_size <= sizeof(fake->datos));
            buffer_leer(paquete->buffer, fake->datos + bloque * fake->block_size, fake->block_size);

            t_buffer* buffer = buffer_crear(0);
            t_paquete* respuesta = paquete_crear(OP_ESCRIBIR_BLOQUE_OK, buffer);
            enviar_paquete(respuesta, fake->fd);
            paquete_destruir(respuesta);
        } else if (paquete->codigo_operacion == OP_LEER_BLOQUE) {
            uint32_t bloque = buffer_leer_uint32(paquete->buffer);
            assert((bloque + 1) * fake->block_size <= sizeof(fake->datos));

            t_buffer* buffer = buffer_crear(fake->block_size);
            buffer_agregar(buffer, fake->datos + bloque * fake->block_size, fake->block_size);
            t_paquete* respuesta = paquete_crear(OP_LEER_BLOQUE_OK, buffer);
            enviar_paquete(respuesta, fake->fd);
            paquete_destruir(respuesta);
        }
        paquete_destruir(paquete);
    }
    return NULL;
}

static void test_lectura_escritura_cruzando_sticks(void) {
    configurar_memoria("BEST", 64);

    int stick_a[2];
    int stick_b[2];
    assert(socketpair(AF_UNIX, SOCK_STREAM, 0, stick_a) == 0);
    assert(socketpair(AF_UNIX, SOCK_STREAM, 0, stick_b) == 0);

    t_fake_stick fake_a = {.fd = stick_a[1]};
    t_fake_stick fake_b = {.fd = stick_b[1]};
    pthread_t thread_a;
    pthread_t thread_b;
    assert(pthread_create(&thread_a, NULL, fake_stick_loop, &fake_a) == 0);
    assert(pthread_create(&thread_b, NULL, fake_stick_loop, &fake_b) == 0);

    agregar_stick(8, stick_a[0]);
    agregar_stick(8, stick_b[0]);
    crear_tabla_pid(7);

    assert(administracion_memoria_crear_segmento(7, 0, 12) == MEM_OK);
    char datos[] = "abcdefghijkl";
    assert(traduccion_escribir(7, 0, 12, datos) == MEM_OK);

    t_lectura_usuario lectura = traduccion_leer(7, 0, 12);
    assert(lectura.resultado == MEM_OK);
    assert(lectura.tamanio == 12);
    assert(memcmp(lectura.datos, datos, 12) == 0);
    free(lectura.datos);

    assert(memcmp(fake_a.memoria, "abcdefgh", 8) == 0);
    assert(memcmp(fake_b.memoria, "ijkl", 4) == 0);

    shutdown(stick_a[0], SHUT_RDWR);
    shutdown(stick_b[0], SHUT_RDWR);
    liberar_memoria_configurada();
    pthread_join(thread_a, NULL);
    pthread_join(thread_b, NULL);
    close(stick_a[1]);
    close(stick_b[1]);
}

static void test_compactacion_preserva_datos(void) {
    configurar_memoria("BEST", 64);

    int stick_fd[2];
    assert(socketpair(AF_UNIX, SOCK_STREAM, 0, stick_fd) == 0);

    t_fake_stick fake_stick = {.fd = stick_fd[1]};
    pthread_t thread_stick;
    assert(pthread_create(&thread_stick, NULL, fake_stick_loop, &fake_stick) == 0);

    agregar_stick(16, stick_fd[0]);
    crear_tabla_pid(11);

    assert(administracion_memoria_crear_segmento(11, 0, 4) == MEM_OK);
    assert(administracion_memoria_crear_segmento(11, 1, 4) == MEM_OK);
    assert(administracion_memoria_crear_segmento(11, 2, 4) == MEM_OK);

    char datos_0[] = "ABCD";
    char datos_2[] = "WXYZ";
    assert(traduccion_escribir(11, 0, 4, datos_0) == MEM_OK);
    assert(traduccion_escribir(11, 128, 4, datos_2) == MEM_OK);

    assert(administracion_memoria_eliminar_segmento(11, 1) == MEM_OK);
    assert(administracion_memoria_crear_segmento(11, 3, 6) == MEM_REQUIERE_COMPACTACION);
    assert(administracion_memoria_compactar() == MEM_OK);
    assert(administracion_memoria_crear_segmento(11, 3, 6) == MEM_OK);

    t_segmento* seg_2 = buscar_segmento(11, 2);
    t_segmento* seg_3 = buscar_segmento(11, 3);
    assert(seg_2 != NULL && seg_2->base == 4);
    assert(seg_3 != NULL && seg_3->base == 8);

    t_lectura_usuario lectura_0 = traduccion_leer(11, 0, 4);
    t_lectura_usuario lectura_2 = traduccion_leer(11, 128, 4);
    assert(lectura_0.resultado == MEM_OK);
    assert(lectura_2.resultado == MEM_OK);
    assert(memcmp(lectura_0.datos, datos_0, 4) == 0);
    assert(memcmp(lectura_2.datos, datos_2, 4) == 0);
    free(lectura_0.datos);
    free(lectura_2.datos);

    shutdown(stick_fd[0], SHUT_RDWR);
    liberar_memoria_configurada();
    pthread_join(thread_stick, NULL);
    close(stick_fd[1]);
}

static void test_suspender_y_desuspender_con_swap(void) {
    configurar_memoria("BEST", 64);

    int stick_fd[2];
    int swap_fd[2];
    assert(socketpair(AF_UNIX, SOCK_STREAM, 0, stick_fd) == 0);
    assert(socketpair(AF_UNIX, SOCK_STREAM, 0, swap_fd) == 0);

    t_fake_stick fake_stick = {.fd = stick_fd[1]};
    t_fake_swap fake_swap = {.fd = swap_fd[1], .block_size = 4};
    pthread_t thread_stick;
    pthread_t thread_swap;
    assert(pthread_create(&thread_stick, NULL, fake_stick_loop, &fake_stick) == 0);
    assert(pthread_create(&thread_swap, NULL, fake_swap_loop, &fake_swap) == 0);

    fd_swap = swap_fd[0];
    swap_block_size = 4;
    swap_total_size = 16;
    swap_admin_configurar(swap_block_size, swap_total_size);

    agregar_stick(16, stick_fd[0]);
    crear_tabla_pid(9);

    assert(administracion_memoria_crear_segmento(9, 0, 8) == MEM_OK);
    assert(administracion_memoria_crear_segmento(9, 1, 4) == MEM_OK);
    char datos[] = "ABCDEFGH";
    assert(traduccion_escribir(9, 0, 8, datos) == MEM_OK);

    assert(swap_admin_suspender_proceso(9) == MEM_OK);
    assert(buscar_segmento(9, 0) == NULL);
    assert(buscar_segmento(9, 1) == NULL);
    assert(administracion_memoria_espacio_libre() == 16);

    char datos_actualizados[] = "WXYZ";
    char esperados[] = "ABWXYZGH";
    assert(traduccion_escribir(9, 2, 4, datos_actualizados) == MEM_OK);
    t_lectura_usuario lectura_suspendida = traduccion_leer(9, 0, 8);
    assert(lectura_suspendida.resultado == MEM_OK);
    assert(memcmp(lectura_suspendida.datos, esperados, 8) == 0);
    free(lectura_suspendida.datos);

    memset(fake_stick.memoria, 0, sizeof(fake_stick.memoria));

    crear_tabla_pid(10);
    assert(administracion_memoria_crear_segmento(10, 0, 8) == MEM_OK);
    assert(swap_admin_desuspender_proceso(9) == MEM_OUT_OF_MEMORY);
    assert(buscar_segmento(9, 0) == NULL);
    assert(buscar_segmento(9, 1) == NULL);
    assert(administracion_memoria_eliminar_segmento(10, 0) == MEM_OK);

    assert(swap_admin_desuspender_proceso(9) == MEM_OK);
    t_lectura_usuario lectura = traduccion_leer(9, 0, 8);
    assert(lectura.resultado == MEM_OK);
    assert(memcmp(lectura.datos, esperados, 8) == 0);
    free(lectura.datos);

    shutdown(stick_fd[0], SHUT_RDWR);
    shutdown(swap_fd[0], SHUT_RDWR);
    liberar_memoria_configurada();
    pthread_join(thread_stick, NULL);
    pthread_join(thread_swap, NULL);
    close(stick_fd[1]);
    close(swap_fd[1]);
}

static void test_kernel_memory_integral_por_handlers(void) {
    char scripts_dir_template[] = "/tmp/km_integral_scripts_XXXXXX";
    char* scripts_dir = mkdtemp(scripts_dir_template);
    assert(scripts_dir != NULL);

    char script_path[512];
    char outside_path[512];
    char escape_relativo[512];
    const char* base_name = strrchr(scripts_dir, '/');
    base_name = base_name != NULL ? base_name + 1 : scripts_dir;

    snprintf(script_path, sizeof(script_path), "%s/integral.pseudo", scripts_dir);
    snprintf(outside_path, sizeof(outside_path), "%s_outside.pseudo", scripts_dir);
    snprintf(escape_relativo, sizeof(escape_relativo), "../%s_outside.pseudo", base_name);

    escribir_archivo(script_path, "SET AX 7\nEXIT\n");
    escribir_archivo(outside_path, "NOOP\n");

    configurar_memoria_con_base("BEST", 8, scripts_dir);

    int sched_fd[2];
    int cpu_fd[2];
    int stick_a[2];
    int stick_b[2];
    int swap_fd[2];
    assert(socketpair(AF_UNIX, SOCK_STREAM, 0, sched_fd) == 0);
    assert(socketpair(AF_UNIX, SOCK_STREAM, 0, cpu_fd) == 0);
    assert(socketpair(AF_UNIX, SOCK_STREAM, 0, stick_a) == 0);
    assert(socketpair(AF_UNIX, SOCK_STREAM, 0, stick_b) == 0);
    assert(socketpair(AF_UNIX, SOCK_STREAM, 0, swap_fd) == 0);

    t_fake_stick fake_a = {.fd = stick_a[1]};
    t_fake_stick fake_b = {.fd = stick_b[1]};
    t_fake_swap fake_swap = {.fd = swap_fd[1], .block_size = 4};
    pthread_t thread_stick_a;
    pthread_t thread_stick_b;
    pthread_t thread_swap;
    assert(pthread_create(&thread_stick_a, NULL, fake_stick_loop, &fake_a) == 0);
    assert(pthread_create(&thread_stick_b, NULL, fake_stick_loop, &fake_b) == 0);
    assert(pthread_create(&thread_swap, NULL, fake_swap_loop, &fake_swap) == 0);

    fd_swap = swap_fd[0];
    swap_block_size = 4;
    swap_total_size = 32;
    swap_admin_configurar(swap_block_size, swap_total_size);

    agregar_stick(8, stick_a[0]);
    agregar_stick(8, stick_b[0]);

    pthread_t scheduler_thread = iniciar_handler_scheduler_test(sched_fd[1]);

    assert(scheduler_resultado_crear_proceso(sched_fd[0],
                                             30,
                                             escape_relativo) == MEM_ERROR);
    assert(scheduler_resultado_crear_proceso(sched_fd[0],
                                             31,
                                             "integral.pseudo") == MEM_OK);

    pthread_t cpu_thread = iniciar_handler_cpu_test(cpu_fd[1]);

    t_contexto* contexto = cpu_obtener_contexto(cpu_fd[0], 31);
    assert(contexto != NULL);
    assert(contexto->pid == 31);
    assert(contexto->registros.PC == 0);
    assert(contexto->registros.AX == 0);
    assert(list_size(contexto->tabla_segmentos) == 0);
    contexto_destruir(contexto);

    char* instruccion = cpu_obtener_instruccion(cpu_fd[0], 31, 0);
    assert(strcmp(instruccion, "SET AX 7") == 0);
    free(instruccion);

    instruccion = cpu_obtener_instruccion(cpu_fd[0], 31, 99);
    assert(strcmp(instruccion, "EXIT") == 0);
    free(instruccion);

    t_contexto* contexto_actualizado = contexto_crear(31);
    assert(contexto_actualizado != NULL);
    contexto_actualizado->registros.PC = 1;
    contexto_actualizado->registros.AX = 42;
    cpu_actualizar_contexto(cpu_fd[0], contexto_actualizado);
    contexto_destruir(contexto_actualizado);

    contexto = cpu_obtener_contexto(cpu_fd[0], 31);
    assert(contexto->registros.PC == 1);
    assert(contexto->registros.AX == 42);
    contexto_destruir(contexto);

    assert(scheduler_crear_segmento(sched_fd[0], 31, 0, 6) == MEM_OK);
    assert(scheduler_crear_segmento(sched_fd[0], 31, 1, 6) == MEM_OK);

    contexto = cpu_obtener_contexto(cpu_fd[0], 31);
    assert(list_size(contexto->tabla_segmentos) == 2);
    contexto_destruir(contexto);

    char datos_segmento_1[] = "MNOPQR";
    assert(scheduler_escribir_memoria(sched_fd[0],
                                      31,
                                      8,
                                      datos_segmento_1,
                                      6) == MEM_OK);

    char* lectura = scheduler_leer_memoria_ok(sched_fd[0], 31, 8, 6);
    assert(memcmp(lectura, datos_segmento_1, 6) == 0);
    free(lectura);

    assert(scheduler_leer_memoria_resultado(sched_fd[0], 31, 13, 2) == MEM_SEG_FAULT);

    assert(scheduler_eliminar_segmento(sched_fd[0], 31, 0) == MEM_OK);
    assert(scheduler_crear_segmento_con_confirmacion_compactacion(sched_fd[0],
                                                                  31,
                                                                  2,
                                                                  8) == MEM_OK);

    t_segmento* seg_1 = buscar_segmento(31, 1);
    t_segmento* seg_2 = buscar_segmento(31, 2);
    assert(seg_1 != NULL && seg_1->base == 0);
    assert(seg_2 != NULL && seg_2->base == 6);

    lectura = scheduler_leer_memoria_ok(sched_fd[0], 31, 8, 6);
    assert(memcmp(lectura, datos_segmento_1, 6) == 0);
    free(lectura);

    assert(scheduler_operacion_pid(sched_fd[0], OP_SUSPENDER_PROCESO, 31) == MEM_OK);
    assert(buscar_segmento(31, 1) == NULL);
    assert(buscar_segmento(31, 2) == NULL);
    assert(scheduler_memoria_disponible(sched_fd[0]) == 16);

    memset(fake_a.memoria, 0, sizeof(fake_a.memoria));
    memset(fake_b.memoria, 0, sizeof(fake_b.memoria));

    assert(scheduler_operacion_pid(sched_fd[0], OP_DESUSPENDER_PROCESO, 31) == MEM_OK);
    lectura = scheduler_leer_memoria_ok(sched_fd[0], 31, 8, 6);
    assert(memcmp(lectura, datos_segmento_1, 6) == 0);
    free(lectura);

    t_buffer* finalizar = buffer_crear(sizeof(uint32_t));
    buffer_agregar_uint32(finalizar, 31);
    enviar_paquete_simple(sched_fd[0], OP_FINALIZAR_PROCESO, finalizar);
    assert(scheduler_memoria_disponible(sched_fd[0]) == 16);

    assert(dictionary_get(dic_contextos, "31") == NULL);
    assert(dictionary_get(dic_archivos_scripts, "31") == NULL);
    assert(dictionary_get(dic_tablas_segmentos, "31") == NULL);
    assert(dictionary_get(dic_segmentos_suspendidos, "31") == NULL);

    shutdown(cpu_fd[0], SHUT_RDWR);
    shutdown(sched_fd[0], SHUT_RDWR);
    close(cpu_fd[0]);
    close(sched_fd[0]);
    shutdown(stick_a[0], SHUT_RDWR);
    shutdown(stick_b[0], SHUT_RDWR);
    shutdown(swap_fd[0], SHUT_RDWR);

    pthread_join(cpu_thread, NULL);
    pthread_join(scheduler_thread, NULL);
    liberar_memoria_configurada();
    pthread_join(thread_stick_a, NULL);
    pthread_join(thread_stick_b, NULL);
    pthread_join(thread_swap, NULL);

    close(stick_a[1]);
    close(stick_b[1]);
    close(swap_fd[1]);

    unlink(script_path);
    unlink(outside_path);
    rmdir(scripts_dir);
}

int main(void) {
    test_best_fit();
    test_worst_fit();
    test_fragmentacion_requiere_compactacion();
    test_rechaza_segmento_duplicado();
    test_traduccion_reporta_seg_fault();
    test_liberar_segmentos_de_proceso();
    test_lectura_escritura_cruzando_sticks();
    test_compactacion_preserva_datos();
    test_suspender_y_desuspender_con_swap();
    test_kernel_memory_integral_por_handlers();
    return 0;
}
