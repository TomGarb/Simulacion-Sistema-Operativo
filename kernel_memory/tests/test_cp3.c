#include "adm_memoria.h"
#include "configuracion.h"
#include "globals.h"
#include "traduccion.h"

#include <assert.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

static void configurar_memoria(const char* estrategia, uint32_t segment_max_size) {
    memoria_config.LOG_LEVEL = strdup("ERROR");
    memoria_config.PUERTO_ESCUCHA = strdup("0");
    memoria_config.SEGMENT_MAX_SIZE = segment_max_size;
    memoria_config.ALLOCATION_STRATEGY = strdup(estrategia);
    memoria_config.INSTRUCTION_DELAY = 0;
    memoria_config.COMPACTION_DELAY = 0;
    memoria_config.SCRIPTS_BASEPATH = strdup("/tmp");
    inicializar_globals();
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
    uint8_t memoria[8];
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
            t_paquete* respuesta = paquete_crear(OP_ESCRIBIR_FISICO, buffer);
            enviar_paquete(respuesta, fake->fd);
            paquete_destruir(respuesta);
        } else if (paquete->codigo_operacion == OP_LEER_FISICO) {
            uint32_t direccion = buffer_leer_uint32(paquete->buffer);
            uint32_t tamanio = buffer_leer_uint32(paquete->buffer);
            assert(direccion + tamanio <= sizeof(fake->memoria));

            t_buffer* buffer = buffer_crear(tamanio);
            buffer_agregar(buffer, fake->memoria + direccion, tamanio);
            t_paquete* respuesta = paquete_crear(OP_LEER_FISICO, buffer);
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

int main(void) {
    test_best_fit();
    test_worst_fit();
    test_fragmentacion_requiere_compactacion();
    test_liberar_segmentos_de_proceso();
    test_lectura_escritura_cruzando_sticks();
    return 0;
}
