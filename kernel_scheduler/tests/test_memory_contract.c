#include "memory_contract.h"

#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <pthread.h>
#include <unistd.h>

static t_paquete *recibir_con_offset_cero(int fd)
{
    t_paquete *paquete = recibir_paquete(fd);
    assert(paquete != NULL);
    paquete->buffer->offset = 0;
    return paquete;
}

static void responder_mem_ok(int fd)
{
    t_buffer *buffer = buffer_crear(sizeof(uint32_t));
    assert(buffer != NULL);
    buffer_agregar_uint32(buffer, 0u);
    t_paquete *respuesta = paquete_crear(OP_RESULTADO_OPERACION_MEMORIA, buffer);
    assert(respuesta != NULL);
    enviar_paquete(respuesta, fd);
    paquete_destruir(respuesta);
}

static void *responder_dos_ok_a_alloc_free(void *arg)
{
    int fd = *(int *) arg;

    t_paquete *alloc = recibir_con_offset_cero(fd);
    assert(alloc->codigo_operacion == OP_CREAR_SEGMENTO);
    assert(buffer_leer_uint32(alloc->buffer) == 21u);
    assert(buffer_leer_uint32(alloc->buffer) == 4u);
    assert(buffer_leer_uint32(alloc->buffer) == 128u);
    paquete_destruir(alloc);
    responder_mem_ok(fd);

    t_paquete *free_paq = recibir_con_offset_cero(fd);
    assert(free_paq->codigo_operacion == OP_ELIMINAR_SEGMENTO);
    assert(buffer_leer_uint32(free_paq->buffer) == 22u);
    assert(buffer_leer_uint32(free_paq->buffer) == 6u);
    paquete_destruir(free_paq);
    responder_mem_ok(fd);

    return NULL;
}

int run_test_memory_contract(void)
{
    int sockets[2];
    assert(socketpair(AF_UNIX, SOCK_STREAM, 0, sockets) == 0);

    assert(memory_contract_enviar_operacion(sockets[0], SCHED_MEM_ALLOC, 7u, 3u, 64u, NULL, 0u));
    t_paquete *alloc = recibir_con_offset_cero(sockets[1]);
    assert(alloc->codigo_operacion == OP_CREAR_SEGMENTO);
    assert(buffer_leer_uint32(alloc->buffer) == 7u);
    assert(buffer_leer_uint32(alloc->buffer) == 3u);
    assert(buffer_leer_uint32(alloc->buffer) == 64u);
    paquete_destruir(alloc);

    assert(memory_contract_enviar_operacion(sockets[0], SCHED_MEM_FREE, 8u, 5u, 0u, NULL, 0u));
    t_paquete *free_paq = recibir_con_offset_cero(sockets[1]);
    assert(free_paq->codigo_operacion == OP_ELIMINAR_SEGMENTO);
    assert(buffer_leer_uint32(free_paq->buffer) == 8u);
    assert(buffer_leer_uint32(free_paq->buffer) == 5u);
    paquete_destruir(free_paq);

    assert(memory_contract_enviar_operacion(sockets[0], SCHED_MEM_WRITE, 9u, 4096u, 4u, "test", 4u));
    t_paquete *write_paq = recibir_con_offset_cero(sockets[1]);
    assert(write_paq->codigo_operacion == OP_ESCRIBIR_MEMORIA);
    assert(buffer_leer_uint32(write_paq->buffer) == 9u);
    assert(buffer_leer_uint32(write_paq->buffer) == 4096u);
    assert(buffer_leer_uint32(write_paq->buffer) == 4u);
    char datos[5] = {0};
    buffer_leer(write_paq->buffer, datos, 4u);
    assert(strcmp(datos, "test") == 0);
    paquete_destruir(write_paq);

    assert(memory_contract_enviar_operacion(sockets[0], SCHED_MEM_READ, 10u, 8192u, 6u, NULL, 0u));
    t_paquete *read_paq = recibir_con_offset_cero(sockets[1]);
    assert(read_paq->codigo_operacion == OP_LEER_MEMORIA);
    assert(buffer_leer_uint32(read_paq->buffer) == 10u);
    assert(buffer_leer_uint32(read_paq->buffer) == 8192u);
    assert(buffer_leer_uint32(read_paq->buffer) == 6u);
    paquete_destruir(read_paq);

    assert(memory_contract_enviar_operacion(sockets[0], SCHED_MEM_SUSPENDER_PROCESO, 11u, 0u, 0u, NULL, 0u));
    t_paquete *susp_paq = recibir_con_offset_cero(sockets[1]);
    assert(susp_paq->codigo_operacion == OP_SUSPENDER_PROCESO);
    assert(buffer_leer_uint32(susp_paq->buffer) == 11u);
    assert(susp_paq->buffer->offset == susp_paq->buffer->size);
    paquete_destruir(susp_paq);

    assert(memory_contract_enviar_operacion(sockets[0], SCHED_MEM_DESUSPENDER_PROCESO, 12u, 0u, 0u, NULL, 0u));
    t_paquete *desusp_paq = recibir_con_offset_cero(sockets[1]);
    assert(desusp_paq->codigo_operacion == OP_DESUSPENDER_PROCESO);
    assert(buffer_leer_uint32(desusp_paq->buffer) == 12u);
    assert(desusp_paq->buffer->offset == desusp_paq->buffer->size);
    paquete_destruir(desusp_paq);

    int sockets_ok[2];
    assert(socketpair(AF_UNIX, SOCK_STREAM, 0, sockets_ok) == 0);
    pthread_t responder;
    assert(pthread_create(&responder, NULL, responder_dos_ok_a_alloc_free, &sockets_ok[1]) == 0);
    assert(memory_contract_ejecutar_operacion(sockets_ok[0], SCHED_MEM_ALLOC, 21u, 4u, 128u, NULL, 0u));
    assert(memory_contract_ejecutar_operacion(sockets_ok[0], SCHED_MEM_FREE, 22u, 6u, 0u, NULL, 0u));
    assert(pthread_join(responder, NULL) == 0);
    close(sockets_ok[0]);
    close(sockets_ok[1]);

    close(sockets[0]);
    close(sockets[1]);
    return 0;
}
