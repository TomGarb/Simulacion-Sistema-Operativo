/*
 * test_pipeline.c — pruebas del Checkpoint 2: decode, execute, fetch,
 *                   interrupt, registros, contexto y pipeline integrado.
 *
 * Ejecutar desde el directorio cpu/: `make test-run` (usa tests/cpu_test.config).
 */

#include "../src/configuracion.h"
#include "../src/conexiones.h"
#include "../src/contexto.h"
#include "../src/decode.h"
#include "../src/execute.h"
#include "../src/fetch.h"
#include "../src/globals.h"
#include "../src/interrupt.h"
#include "../src/memoria_contexto.h"
#include "../src/mmu.h"

#include <conexion.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>

#define CONFIG_PATH "tests/cpu_test.config"

static int failures;
static int passed;

static void fail(const char *msg){
    fprintf(stderr, "  FAIL: %s\n", msg);
    failures++;
}

static void test_ok(const char *name){
    passed++;
    (void) name;
}

static int test_decode_set(void){
    t_instruccion *instr = decode_instruccion("SET AX 42");
    if (instr == NULL){
        fail("decode SET devolvió NULL");
        return 1;
    }
    if (instr->opcode != OPCODE_SET || instr->cantidad_parametros != 2
        || strcmp(instr->parametros[0], "AX") != 0
        || strcmp(instr->parametros[1], "42") != 0){
        fail("decode SET — opcode o parámetros incorrectos");
        instruccion_destruir(instr);
        return 1;
    }
    instruccion_destruir(instr);
    return 0;
}

static int test_decode_noop(void){
    t_instruccion *instr = decode_instruccion("  NOOP  ");
    if (instr == NULL || instr->opcode != OPCODE_NOOP
        || instr->cantidad_parametros != 0){
        fail("decode NOOP");
        if (instr){
            instruccion_destruir(instr);
        }
        return 1;
    }
    instruccion_destruir(instr);
    return 0;
}

static int test_decode_invalid(void){
    t_instruccion *instr = decode_instruccion("INSTRUCCION_INEXISTENTE");
    if (instr == NULL){
        fail("decode inválido devolvió NULL");
        return 1;
    }
    if (instr->opcode != OPCODE_INVALIDO){
        fail("decode inválido debería dar OPCODE_INVALIDO");
        instruccion_destruir(instr);
        return 1;
    }
    instruccion_destruir(instr);
    return 0;
}

/*
 * test_execute_set — SET vía dispatch table + registro_escribir (globals).
 */
static int test_execute_set(void){
    t_cpu_context *ctx = contexto_crear();
    if (ctx == NULL){
        fail("contexto_crear");
        return 1;
    }
    contexto_actual = ctx;
    pid_actual      = 7u;
    pc_modificado   = false;

    t_instruccion *instr = decode_instruccion("SET EAX 100");
    ejecutor_t     ej    = obtener_ejecutor(instr->opcode);
    ej(instr);

    if (ctx->eax != 100u){
        fail("SET EAX 100 — eax distinto de 100");
        instruccion_destruir(instr);
        contexto_destruir(ctx);
        contexto_actual = NULL;
        return 1;
    }
    instruccion_destruir(instr);
    contexto_destruir(ctx);
    contexto_actual = NULL;
    return 0;
}

/*
 * memory_stub_fetch — proceso hijo: recibe OP_OBTENER_INSTRUCCION y responde
 *                     con la misma opcode y un string fijo (D-12).
 */
static void memory_stub_fetch(int peer){
    t_paquete *req = recibir_paquete(peer);
    if (req == NULL){
        _exit(20);
    }
    if (req->codigo_operacion != OP_OBTENER_INSTRUCCION){
        paquete_destruir(req);
        _exit(21);
    }
    (void) buffer_leer_uint32(req->buffer);
    (void) buffer_leer_uint32(req->buffer);
    paquete_destruir(req);

    const char *texto = "SUM EAX EBX";
    uint32_t    len   = (uint32_t) strlen(texto);
    t_buffer   *buf   = buffer_crear(len + sizeof(uint32_t));
    buffer_agregar_string(buf, len, (char *) texto);

    t_paquete *resp = paquete_crear(OP_OBTENER_INSTRUCCION, buf);
    enviar_paquete(resp, peer);
    paquete_destruir(resp);
    _exit(0);
}

static int test_fetch_instruccion(void){
    int fds[2];
    if (socketpair(AF_UNIX, SOCK_STREAM, 0, fds) != 0){
        perror("socketpair");
        return 1;
    }

    pid_t child = fork();
    if (child < 0){
        perror("fork");
        close(fds[0]);
        close(fds[1]);
        return 1;
    }
    if (child == 0){
        close(fds[0]);
        memory_stub_fetch(fds[1]);
    }

    close(fds[1]);
    fd_memory = fds[0];

    char *texto = fetch_instruccion(3u, 0u);
    if (texto == NULL || strcmp(texto, "SUM EAX EBX") != 0){
        fail("fetch_instruccion — texto inesperado");
        free(texto);
        close(fd_memory);
        fd_memory = -1;
        waitpid(child, NULL, 0);
        return 1;
    }
    free(texto);

    int st = 0;
    waitpid(child, &st, 0);
    if (!WIFEXITED(st) || WEXITSTATUS(st) != 0){
        fail("stub de memoria terminó con error");
    }

    close(fd_memory);
    fd_memory = -1;
    return 0;
}

/*
 * memory_stub_obtener_contexto — hijo: OP_OBTENER_CONTEXTO → respuesta con
 *                                  payload alineado a buffer_agregar_contexto.
 */
static void memory_stub_obtener_contexto(int peer){
    t_paquete *req = recibir_paquete(peer);
    if (req == NULL){
        _exit(30);
    }
    if (req->codigo_operacion != OP_OBTENER_CONTEXTO){
        paquete_destruir(req);
        _exit(31);
    }
    uint32_t pid_req = buffer_leer_uint32(req->buffer);
    paquete_destruir(req);
    if (pid_req != 8u){
        _exit(32);
    }

    uint32_t    n    = 1u;
    t_buffer   *buf  = buffer_crear(40u + n * 12u);
    buffer_agregar_uint32(buf, 8u);
    buffer_agregar_uint32(buf, 17u);
    buffer_agregar_uint8(buf, 0);
    buffer_agregar_uint8(buf, 0);
    buffer_agregar_uint8(buf, 0);
    buffer_agregar_uint8(buf, 0);
    buffer_agregar_uint32(buf, 99u);
    buffer_agregar_uint32(buf, 0u);
    buffer_agregar_uint32(buf, 0u);
    buffer_agregar_uint32(buf, 0u);
    buffer_agregar_uint32(buf, 0u);
    buffer_agregar_uint32(buf, 0u);
    buffer_agregar_uint32(buf, n);
    buffer_agregar_uint32(buf, 5u);
    buffer_agregar_uint32(buf, 0x1000u);
    buffer_agregar_uint32(buf, 64u);

    t_paquete *resp = paquete_crear(OP_OBTENER_CONTEXTO, buf);
    enviar_paquete(resp, peer);
    paquete_destruir(resp);
    _exit(0);
}

static int test_obtener_contexto(void){
    int fds[2];
    if (socketpair(AF_UNIX, SOCK_STREAM, 0, fds) != 0){
        perror("socketpair");
        return 1;
    }

    pid_t child = fork();
    if (child < 0){
        perror("fork");
        close(fds[0]);
        close(fds[1]);
        return 1;
    }
    if (child == 0){
        close(fds[0]);
        memory_stub_obtener_contexto(fds[1]);
    }

    close(fds[1]);
    fd_memory = fds[0];

    t_cpu_context *ctx = obtener_contexto(8u);
    if (ctx->pc != 17u || ctx->eax != 99u){
        fail("obtener_contexto — registros inesperados");
        contexto_destruir(ctx);
        close(fd_memory);
        fd_memory = -1;
        waitpid(child, NULL, 0);
        return 1;
    }
    if (list_size(ctx->tabla_segmentos) != 1){
        fail("obtener_contexto — cantidad de segmentos");
        contexto_destruir(ctx);
        close(fd_memory);
        fd_memory = -1;
        waitpid(child, NULL, 0);
        return 1;
    }
    t_segmento *seg = (t_segmento *) list_get(ctx->tabla_segmentos, 0);
    if (seg->id != 5u || seg->base != 0x1000u || seg->limite != 64u){
        fail("obtener_contexto — segmento incorrecto");
        contexto_destruir(ctx);
        close(fd_memory);
        fd_memory = -1;
        waitpid(child, NULL, 0);
        return 1;
    }
    contexto_destruir(ctx);

    int st = 0;
    waitpid(child, &st, 0);
    if (!WIFEXITED(st) || WEXITSTATUS(st) != 0){
        fail("stub obtener_contexto terminó con error");
    }

    close(fd_memory);
    fd_memory = -1;
    return 0;
}

/*
 * test_check_interrupt — cola OP_INTERRUMPIR en el par; verifica
 * actualizar_contexto hacia mem[0] y OP_PROCESO_DESALOJADO hacia sched[1].
 */
static int test_check_interrupt(void){
    int sched[2];
    int mem[2];
    if (socketpair(AF_UNIX, SOCK_STREAM, 0, sched) != 0
        || socketpair(AF_UNIX, SOCK_STREAM, 0, mem) != 0){
        perror("socketpair");
        return 1;
    }

    fd_scheduler = sched[0];
    fd_memory    = mem[0];

    t_buffer *intbuf = buffer_crear(sizeof(uint32_t) * 2);
    buffer_agregar_uint32(intbuf, 99u);
    buffer_agregar_uint32(intbuf, (uint32_t) MOTIVO_FIN_QUANTUM);
    t_paquete *intr = paquete_crear(OP_INTERRUMPIR, intbuf);
    enviar_paquete(intr, sched[1]);
    paquete_destruir(intr);

    t_cpu_context *ctx = contexto_crear();
    if (ctx == NULL){
        fail("contexto_crear (interrupt)");
        close(sched[0]);
        close(sched[1]);
        close(mem[0]);
        close(mem[1]);
        fd_scheduler = fd_memory = -1;
        return 1;
    }
    ctx->pc  = 11u;
    ctx->eax = 5u;

    bool r = check_interrupt(sched[0], 99u, 7u, ctx);
    if (!r){
        fail("check_interrupt debería retornar true");
    }

    t_paquete *des = recibir_paquete(sched[1]);
    if (des == NULL || des->codigo_operacion != OP_PROCESO_DESALOJADO){
        fail("no llegó OP_PROCESO_DESALOJADO al peer del Scheduler");
        if (des){
            paquete_destruir(des);
        }
        contexto_destruir(ctx);
        close(sched[0]);
        close(sched[1]);
        close(mem[0]);
        close(mem[1]);
        fd_scheduler = fd_memory = -1;
        return 1;
    }
    uint32_t p = buffer_leer_uint32(des->buffer);
    uint32_t m = buffer_leer_uint32(des->buffer);
    uint32_t g = buffer_leer_uint32(des->buffer);
    paquete_destruir(des);
    if (p != 99u || m != (uint32_t) MOTIVO_FIN_QUANTUM || g != 7u){
        fail("payload OP_PROCESO_DESALOJADO incorrecto");
    }

    t_paquete *act = recibir_paquete(mem[1]);
    if (act == NULL || act->codigo_operacion != OP_ACTUALIZAR_CONTEXTO){
        fail("no llegó OP_ACTUALIZAR_CONTEXTO a Kernel Memory (peer)");
        if (act){
            paquete_destruir(act);
        }
        contexto_destruir(ctx);
        close(sched[0]);
        close(sched[1]);
        close(mem[0]);
        close(mem[1]);
        fd_scheduler = fd_memory = -1;
        return 1;
    }
    uint32_t pid_mem = buffer_leer_uint32(act->buffer);
    uint32_t pc_mem  = buffer_leer_uint32(act->buffer);
    paquete_destruir(act);
    if (pid_mem != 99u || pc_mem != 11u){
        fail("OP_ACTUALIZAR_CONTEXTO — pid/pc no coinciden con el contexto");
    }

    contexto_destruir(ctx);
    close(sched[0]);
    close(sched[1]);
    close(mem[0]);
    close(mem[1]);
    fd_scheduler = fd_memory = -1;
    return 0;
}

static int test_check_interrupt_wrong_pid_discarded(void){
    int sched[2];
    if (socketpair(AF_UNIX, SOCK_STREAM, 0, sched) != 0){
        return 1;
    }
    fd_scheduler = sched[0];
    fd_memory    = -1;

    t_buffer *intbuf = buffer_crear(sizeof(uint32_t) * 2);
    buffer_agregar_uint32(intbuf, 1u);
    buffer_agregar_uint32(intbuf, 0u);
    t_paquete *intr = paquete_crear(OP_INTERRUMPIR, intbuf);
    enviar_paquete(intr, sched[1]);
    paquete_destruir(intr);

    t_cpu_context *ctx = contexto_crear();
    bool           r   = check_interrupt(sched[0], 2u, 3u, ctx);

    if (r){
        fail("interrupción para otro PID no debería retornar true");
    }

    /* La CPU no debe haber enviado nada al peer del Scheduler. */
    fd_set rfds;
    FD_ZERO(&rfds);
    FD_SET(sched[1], &rfds);
    struct timeval tv = {.tv_sec = 0, .tv_usec = 0};
    if (select(sched[1] + 1, &rfds, NULL, NULL, &tv) > 0){
        fail("no debería haber datos en el socket del Scheduler (PID descartado)");
    }

    contexto_destruir(ctx);
    close(sched[0]);
    close(sched[1]);
    fd_scheduler = -1;
    return 0;
}

/* ===================================================================
 *                DECODE — todos los opcodes
 * =================================================================== */

static int test_decode_all_opcodes(void){
    struct { const char *texto; t_opcode esperado; uint32_t params; } casos[] = {
        { "NOOP",                     OPCODE_NOOP,         0 },
        { "SET AX 5",                 OPCODE_SET,          2 },
        { "SUM EAX EBX",             OPCODE_SUM,          2 },
        { "SUB CX DX",               OPCODE_SUB,          2 },
        { "JNZ AX 10",               OPCODE_JNZ,          2 },
        { "MOV_IN EAX",              OPCODE_MOV_IN,       1 },
        { "MOV_OUT EBX",             OPCODE_MOV_OUT,      1 },
        { "COPY_MEM ECX",            OPCODE_COPY_MEM,     1 },
        { "MUTEX_CREATE sem1",       OPCODE_MUTEX_CREATE, 1 },
        { "MUTEX_LOCK sem1",         OPCODE_MUTEX_LOCK,   1 },
        { "MUTEX_UNLOCK sem1",       OPCODE_MUTEX_UNLOCK, 1 },
        { "MEM_ALLOC 0 1024",        OPCODE_MEM_ALLOC,    2 },
        { "MEM_FREE 0",              OPCODE_MEM_FREE,     1 },
        { "SLEEP 500",               OPCODE_SLEEP,        1 },
        { "STDOUT SI AX",            OPCODE_STDOUT,       2 },
        { "STDIN DI BX",             OPCODE_STDIN,        2 },
        { "INIT_PROC /tmp/prog 5",   OPCODE_INIT_PROC,    2 },
        { "EXIT",                     OPCODE_EXIT,         0 }
    };
    uint32_t n = sizeof(casos) / sizeof(casos[0]);
    int err = 0;

    for (uint32_t i = 0; i < n; i++){
        t_instruccion *instr = decode_instruccion(casos[i].texto);
        if (instr == NULL){
            char buf[128];
            snprintf(buf, sizeof(buf), "decode_all: NULL para \"%s\"", casos[i].texto);
            fail(buf);
            err = 1;
            continue;
        }
        if (instr->opcode != casos[i].esperado || instr->cantidad_parametros != casos[i].params){
            char buf[128];
            snprintf(buf, sizeof(buf),
                     "decode_all: \"%s\" → opcode=%d (esp %d), params=%u (esp %u)",
                     casos[i].texto, instr->opcode, casos[i].esperado,
                     instr->cantidad_parametros, casos[i].params);
            fail(buf);
            err = 1;
        }
        instruccion_destruir(instr);
    }
    return err;
}

static int test_decode_empty(void){
    t_instruccion *instr = decode_instruccion("   ");
    if (instr == NULL){
        fail("decode empty devolvió NULL");
        return 1;
    }
    if (instr->opcode != OPCODE_INVALIDO){
        fail("decode empty debería dar OPCODE_INVALIDO");
        instruccion_destruir(instr);
        return 1;
    }
    instruccion_destruir(instr);
    return 0;
}

/* ===================================================================
 *              REGISTROS — lectura, escritura, truncación
 * =================================================================== */

static int test_registro_leer_escribir_todos(void){
    t_cpu_context *ctx = contexto_crear();
    if (ctx == NULL){
        fail("contexto_crear (registros)");
        return 1;
    }
    int err = 0;

    struct { const char *nombre; uint32_t valor; } casos[] = {
        { "PC",  1000 },
        { "AX",  200  },
        { "BX",  100  },
        { "CX",  50   },
        { "DX",  25   },
        { "EAX", 70000 },
        { "EBX", 80000 },
        { "ECX", 90000 },
        { "EDX", 99999 },
        { "SI",  4096 },
        { "DI",  8192 }
    };
    uint32_t n = sizeof(casos) / sizeof(casos[0]);

    /* Desactivar pc_modificado para no arrastrar side effects */
    bool saved = pc_modificado;

    for (uint32_t i = 0; i < n; i++){
        pc_modificado = false;
        if (!registro_escribir(ctx, casos[i].nombre, casos[i].valor)){
            char buf[64];
            snprintf(buf, sizeof(buf), "registro_escribir falló: %s", casos[i].nombre);
            fail(buf);
            err = 1;
            continue;
        }
        uint32_t leido = 0;
        if (!registro_leer(ctx, casos[i].nombre, &leido)){
            char buf[64];
            snprintf(buf, sizeof(buf), "registro_leer falló: %s", casos[i].nombre);
            fail(buf);
            err = 1;
            continue;
        }
        uint32_t esperado = casos[i].valor;
        /* Registros de 1 byte truncan a uint8_t */
        if (strcmp(casos[i].nombre, "AX") == 0 || strcmp(casos[i].nombre, "BX") == 0 ||
            strcmp(casos[i].nombre, "CX") == 0 || strcmp(casos[i].nombre, "DX") == 0){
            esperado = casos[i].valor & 0xFF;
        }
        if (leido != esperado){
            char buf[96];
            snprintf(buf, sizeof(buf), "registro %s: esperado %u, leído %u",
                     casos[i].nombre, esperado, leido);
            fail(buf);
            err = 1;
        }
    }
    pc_modificado = saved;
    contexto_destruir(ctx);
    return err;
}

static int test_registro_truncacion_1byte(void){
    t_cpu_context *ctx = contexto_crear();
    if (ctx == NULL){
        fail("contexto_crear (truncación)");
        return 1;
    }
    int err = 0;
    bool saved = pc_modificado;
    pc_modificado = false;

    registro_escribir(ctx, "AX", 300);
    uint32_t val = 0;
    registro_leer(ctx, "AX", &val);
    if (val != (300 & 0xFF)){
        char buf[64];
        snprintf(buf, sizeof(buf), "truncación AX: esperado %u, obtenido %u", 300 & 0xFF, val);
        fail(buf);
        err = 1;
    }

    registro_escribir(ctx, "DX", 256);
    registro_leer(ctx, "DX", &val);
    if (val != 0){
        fail("truncación DX: 256 debería truncar a 0");
        err = 1;
    }

    pc_modificado = saved;
    contexto_destruir(ctx);
    return err;
}

static int test_registro_invalido(void){
    t_cpu_context *ctx = contexto_crear();
    if (ctx == NULL){
        fail("contexto_crear (reg inválido)");
        return 1;
    }
    int err = 0;

    uint32_t val = 42;
    if (registro_leer(ctx, "ZZ", &val)){
        fail("registro_leer debería retornar false para ZZ");
        err = 1;
    }
    if (val != 42){
        fail("registro_leer no debería modificar val_out ante nombre inválido");
        err = 1;
    }
    if (registro_escribir(ctx, "INVALID", 10)){
        fail("registro_escribir debería retornar false para INVALID");
        err = 1;
    }

    contexto_destruir(ctx);
    return err;
}

static int test_pc_modificado_al_escribir_pc(void){
    t_cpu_context *ctx = contexto_crear();
    if (ctx == NULL){
        fail("contexto_crear (pc_modificado)");
        return 1;
    }
    int err = 0;

    pc_modificado = false;
    registro_escribir(ctx, "EAX", 100);
    if (pc_modificado){
        fail("escribir EAX no debería marcar pc_modificado");
        err = 1;
    }

    pc_modificado = false;
    registro_escribir(ctx, "PC", 42);
    if (!pc_modificado){
        fail("escribir PC debería marcar pc_modificado = true (D-17)");
        err = 1;
    }
    uint32_t val = 0;
    registro_leer(ctx, "PC", &val);
    if (val != 42){
        fail("PC debería valer 42 tras SET PC 42");
        err = 1;
    }

    pc_modificado = false;
    contexto_destruir(ctx);
    return err;
}

/* ===================================================================
 *              EXECUTE — instrucciones locales
 * =================================================================== */

static int test_execute_sum(void){
    t_cpu_context *ctx = contexto_crear();
    contexto_actual = ctx;
    pid_actual = 10;
    pc_modificado = false;

    ctx->eax = 30;
    ctx->ebx = 12;

    t_instruccion *instr = decode_instruccion("SUM EAX EBX");
    ejecutor_t ej = obtener_ejecutor(instr->opcode);
    ej(instr);

    int err = 0;
    if (ctx->eax != 42){
        char buf[64];
        snprintf(buf, sizeof(buf), "SUM EAX EBX: esperado 42, obtenido %u", ctx->eax);
        fail(buf);
        err = 1;
    }
    if (ctx->ebx != 12){
        fail("SUM: registro origen EBX no debería cambiar");
        err = 1;
    }

    instruccion_destruir(instr);
    contexto_destruir(ctx);
    contexto_actual = NULL;
    return err;
}

static int test_execute_sub(void){
    t_cpu_context *ctx = contexto_crear();
    contexto_actual = ctx;
    pid_actual = 11;
    pc_modificado = false;

    ctx->eax = 100;
    ctx->ebx = 37;

    t_instruccion *instr = decode_instruccion("SUB EAX EBX");
    ejecutor_t ej = obtener_ejecutor(instr->opcode);
    ej(instr);

    int err = 0;
    if (ctx->eax != 63){
        char buf[64];
        snprintf(buf, sizeof(buf), "SUB EAX EBX: esperado 63, obtenido %u", ctx->eax);
        fail(buf);
        err = 1;
    }

    instruccion_destruir(instr);
    contexto_destruir(ctx);
    contexto_actual = NULL;
    return err;
}

static int test_execute_sub_underflow_uint8(void){
    t_cpu_context *ctx = contexto_crear();
    contexto_actual = ctx;
    pid_actual = 12;
    pc_modificado = false;

    ctx->ax = 5;
    ctx->bx = 10;

    t_instruccion *instr = decode_instruccion("SUB AX BX");
    ejecutor_t ej = obtener_ejecutor(instr->opcode);
    ej(instr);

    int err = 0;
    /* 5 - 10 en uint32_t = 0xFFFFFFFB; truncado a uint8 = 0xFB = 251 */
    if (ctx->ax != 251){
        char buf[64];
        snprintf(buf, sizeof(buf), "SUB AX BX underflow: esperado 251, obtenido %u", ctx->ax);
        fail(buf);
        err = 1;
    }

    instruccion_destruir(instr);
    contexto_destruir(ctx);
    contexto_actual = NULL;
    return err;
}

static int test_execute_noop(void){
    t_cpu_context *ctx = contexto_crear();
    contexto_actual = ctx;
    pid_actual = 13;
    pc_modificado = false;
    debe_devolver_control = false;

    ctx->eax = 55;
    ctx->pc  = 3;

    t_instruccion *instr = decode_instruccion("NOOP");
    ejecutor_t ej = obtener_ejecutor(instr->opcode);
    ej(instr);

    int err = 0;
    if (ctx->eax != 55 || ctx->pc != 3){
        fail("NOOP modificó registros");
        err = 1;
    }
    if (pc_modificado){
        fail("NOOP no debería marcar pc_modificado");
        err = 1;
    }
    if (debe_devolver_control){
        fail("NOOP no debería marcar debe_devolver_control");
        err = 1;
    }

    instruccion_destruir(instr);
    contexto_destruir(ctx);
    contexto_actual = NULL;
    return err;
}

static int test_execute_jnz_tomado(void){
    t_cpu_context *ctx = contexto_crear();
    contexto_actual = ctx;
    pid_actual = 14;
    pc_modificado = false;

    ctx->eax = 1;
    ctx->pc  = 5;

    t_instruccion *instr = decode_instruccion("JNZ EAX 20");
    ejecutor_t ej = obtener_ejecutor(instr->opcode);
    ej(instr);

    int err = 0;
    if (ctx->pc != 20){
        char buf[64];
        snprintf(buf, sizeof(buf), "JNZ tomado: esperado PC=20, obtenido PC=%u", ctx->pc);
        fail(buf);
        err = 1;
    }
    if (!pc_modificado){
        fail("JNZ tomado debería marcar pc_modificado = true");
        err = 1;
    }

    instruccion_destruir(instr);
    contexto_destruir(ctx);
    contexto_actual = NULL;
    return err;
}

static int test_execute_jnz_no_tomado(void){
    t_cpu_context *ctx = contexto_crear();
    contexto_actual = ctx;
    pid_actual = 15;
    pc_modificado = false;

    ctx->eax = 0;
    ctx->pc  = 5;

    t_instruccion *instr = decode_instruccion("JNZ EAX 20");
    ejecutor_t ej = obtener_ejecutor(instr->opcode);
    ej(instr);

    int err = 0;
    if (ctx->pc != 5){
        fail("JNZ no tomado: PC no debería cambiar");
        err = 1;
    }
    if (pc_modificado){
        fail("JNZ no tomado: pc_modificado debería ser false");
        err = 1;
    }

    instruccion_destruir(instr);
    contexto_destruir(ctx);
    contexto_actual = NULL;
    return err;
}

static int test_execute_set_registro_1byte(void){
    t_cpu_context *ctx = contexto_crear();
    contexto_actual = ctx;
    pid_actual = 16;
    pc_modificado = false;

    t_instruccion *instr = decode_instruccion("SET BX 200");
    ejecutor_t ej = obtener_ejecutor(instr->opcode);
    ej(instr);

    int err = 0;
    if (ctx->bx != 200){
        char buf[64];
        snprintf(buf, sizeof(buf), "SET BX 200: esperado 200, obtenido %u", ctx->bx);
        fail(buf);
        err = 1;
    }

    instruccion_destruir(instr);

    /* SET con valor > 255 trunca a uint8 */
    pc_modificado = false;
    instr = decode_instruccion("SET CX 300");
    ej = obtener_ejecutor(instr->opcode);
    ej(instr);

    if (ctx->cx != (300 & 0xFF)){
        char buf[64];
        snprintf(buf, sizeof(buf), "SET CX 300 truncado: esperado %u, obtenido %u",
                 300 & 0xFF, ctx->cx);
        fail(buf);
        err = 1;
    }

    instruccion_destruir(instr);
    contexto_destruir(ctx);
    contexto_actual = NULL;
    return err;
}

/* ===================================================================
 *              EXECUTE — syscalls (verificar OP_SYSCALL payload)
 * =================================================================== */

static int test_execute_syscall_mutex_create(void){
    int sched[2], mem[2];
    if (socketpair(AF_UNIX, SOCK_STREAM, 0, sched) != 0
        || socketpair(AF_UNIX, SOCK_STREAM, 0, mem) != 0){
        perror("socketpair");
        return 1;
    }

    fd_scheduler = sched[0];
    fd_memory = mem[0];
    pid_actual = 50;

    t_cpu_context *ctx = contexto_crear();
    contexto_actual = ctx;
    ctx->pc = 7;
    pc_modificado = false;
    debe_devolver_control = false;

    t_instruccion *instr = decode_instruccion("MUTEX_CREATE semaforo1");
    ejecutor_t ej = obtener_ejecutor(instr->opcode);
    ej(instr);

    int err = 0;
    if (!debe_devolver_control){
        fail("MUTEX_CREATE debería marcar debe_devolver_control");
        err = 1;
    }

    /* Verificar OP_ACTUALIZAR_CONTEXTO enviado a Memory */
    t_paquete *act = recibir_paquete(mem[1]);
    if (act == NULL || act->codigo_operacion != OP_ACTUALIZAR_CONTEXTO){
        fail("MUTEX_CREATE no envió OP_ACTUALIZAR_CONTEXTO");
        err = 1;
    }
    if (act) paquete_destruir(act);

    /* Verificar OP_SYSCALL enviado al Scheduler */
    t_paquete *sys = recibir_paquete(sched[1]);
    if (sys == NULL || sys->codigo_operacion != OP_SYSCALL){
        fail("MUTEX_CREATE no envió OP_SYSCALL");
        if (sys) paquete_destruir(sys);
    } else {
        uint32_t pid_rx   = buffer_leer_uint32(sys->buffer);
        uint32_t tipo_rx  = buffer_leer_uint32(sys->buffer);
        uint32_t cant     = buffer_leer_uint32(sys->buffer);
        uint32_t len0     = 0;
        char    *param0   = buffer_leer_string(sys->buffer, &len0);

        if (pid_rx != 50 || tipo_rx != (uint32_t) SYSCALL_MUTEX_CREATE
            || cant != 1 || strcmp(param0, "semaforo1") != 0){
            fail("OP_SYSCALL MUTEX_CREATE payload incorrecto");
            err = 1;
        }
        free(param0);
        paquete_destruir(sys);
    }

    instruccion_destruir(instr);
    contexto_destruir(ctx);
    contexto_actual = NULL;
    close(sched[0]); close(sched[1]);
    close(mem[0]); close(mem[1]);
    fd_scheduler = fd_memory = -1;
    return err;
}

static int test_execute_syscall_sleep(void){
    int sched[2], mem[2];
    if (socketpair(AF_UNIX, SOCK_STREAM, 0, sched) != 0
        || socketpair(AF_UNIX, SOCK_STREAM, 0, mem) != 0){
        perror("socketpair");
        return 1;
    }

    fd_scheduler = sched[0];
    fd_memory = mem[0];
    pid_actual = 51;

    t_cpu_context *ctx = contexto_crear();
    contexto_actual = ctx;
    ctx->pc = 3;
    pc_modificado = false;
    debe_devolver_control = false;

    t_instruccion *instr = decode_instruccion("SLEEP 2000");
    ejecutor_t ej = obtener_ejecutor(instr->opcode);
    ej(instr);

    int err = 0;

    /* Drenar OP_ACTUALIZAR_CONTEXTO */
    t_paquete *act = recibir_paquete(mem[1]);
    if (act) paquete_destruir(act);

    t_paquete *sys = recibir_paquete(sched[1]);
    if (sys == NULL || sys->codigo_operacion != OP_SYSCALL){
        fail("SLEEP no envió OP_SYSCALL");
        if (sys) paquete_destruir(sys);
        err = 1;
    } else {
        uint32_t pid_rx   = buffer_leer_uint32(sys->buffer);
        uint32_t tipo_rx  = buffer_leer_uint32(sys->buffer);
        uint32_t cant     = buffer_leer_uint32(sys->buffer);
        uint32_t len0     = 0;
        char    *param0   = buffer_leer_string(sys->buffer, &len0);

        if (pid_rx != 51 || tipo_rx != (uint32_t) SYSCALL_SLEEP
            || cant != 1 || strcmp(param0, "2000") != 0){
            fail("OP_SYSCALL SLEEP payload incorrecto");
            err = 1;
        }
        free(param0);
        paquete_destruir(sys);
    }

    instruccion_destruir(instr);
    contexto_destruir(ctx);
    contexto_actual = NULL;
    close(sched[0]); close(sched[1]);
    close(mem[0]); close(mem[1]);
    fd_scheduler = fd_memory = -1;
    return err;
}

/* ===================================================================
 *              EXECUTE — EXIT (OP_PROCESO_FINALIZADO)
 * =================================================================== */

static int test_execute_exit(void){
    int sched[2], mem[2];
    if (socketpair(AF_UNIX, SOCK_STREAM, 0, sched) != 0
        || socketpair(AF_UNIX, SOCK_STREAM, 0, mem) != 0){
        perror("socketpair");
        return 1;
    }

    fd_scheduler = sched[0];
    fd_memory = mem[0];
    pid_actual = 60;

    t_cpu_context *ctx = contexto_crear();
    contexto_actual = ctx;
    ctx->pc  = 15;
    ctx->eax = 77;
    pc_modificado = false;
    debe_devolver_control = false;

    t_instruccion *instr = decode_instruccion("EXIT");
    ejecutor_t ej = obtener_ejecutor(instr->opcode);
    ej(instr);

    int err = 0;
    if (!debe_devolver_control){
        fail("EXIT debería marcar debe_devolver_control");
        err = 1;
    }
    if (!pc_modificado){
        fail("EXIT debería marcar pc_modificado (D-18)");
        err = 1;
    }

    /* OP_ACTUALIZAR_CONTEXTO enviado a Memory (PC sin incrementar, D-18) */
    t_paquete *act = recibir_paquete(mem[1]);
    if (act == NULL || act->codigo_operacion != OP_ACTUALIZAR_CONTEXTO){
        fail("EXIT no envió OP_ACTUALIZAR_CONTEXTO");
        err = 1;
    } else {
        uint32_t pid_mem = buffer_leer_uint32(act->buffer);
        uint32_t pc_mem  = buffer_leer_uint32(act->buffer);
        if (pid_mem != 60 || pc_mem != 15){
            char buf[96];
            snprintf(buf, sizeof(buf),
                     "EXIT OP_ACTUALIZAR_CONTEXTO: pid=%u (esp 60), pc=%u (esp 15)",
                     pid_mem, pc_mem);
            fail(buf);
            err = 1;
        }
    }
    if (act) paquete_destruir(act);

    /* OP_PROCESO_FINALIZADO enviado al Scheduler (FIN_SUCCESS = 0) */
    t_paquete *fin = recibir_paquete(sched[1]);
    if (fin == NULL || fin->codigo_operacion != OP_PROCESO_FINALIZADO){
        fail("EXIT no envió OP_PROCESO_FINALIZADO");
        err = 1;
    } else {
        uint32_t pid_fin    = buffer_leer_uint32(fin->buffer);
        uint32_t motivo_fin = buffer_leer_uint32(fin->buffer);
        if (pid_fin != 60 || motivo_fin != 0){
            char buf[96];
            snprintf(buf, sizeof(buf),
                     "EXIT OP_PROCESO_FINALIZADO: pid=%u (esp 60), motivo=%u (esp 0)",
                     pid_fin, motivo_fin);
            fail(buf);
            err = 1;
        }
    }
    if (fin) paquete_destruir(fin);

    instruccion_destruir(instr);
    contexto_destruir(ctx);
    contexto_actual = NULL;
    close(sched[0]); close(sched[1]);
    close(mem[0]); close(mem[1]);
    fd_scheduler = fd_memory = -1;
    return err;
}

/* ===================================================================
 *              EXECUTE — INIT_PROC validación de parámetros
 * =================================================================== */

static int test_execute_init_proc_wrong_params(void){
    int sched[2], mem[2];
    if (socketpair(AF_UNIX, SOCK_STREAM, 0, sched) != 0
        || socketpair(AF_UNIX, SOCK_STREAM, 0, mem) != 0){
        perror("socketpair");
        return 1;
    }

    fd_scheduler = sched[0];
    fd_memory = mem[0];
    pid_actual = 70;

    t_cpu_context *ctx = contexto_crear();
    contexto_actual = ctx;
    ctx->pc = 0;
    pc_modificado = false;
    debe_devolver_control = false;

    /* INIT_PROC con 1 solo parámetro: no debería enviar syscall */
    t_instruccion *instr = decode_instruccion("INIT_PROC /tmp/prog");
    ejecutor_t ej = obtener_ejecutor(instr->opcode);
    ej(instr);

    int err = 0;
    if (debe_devolver_control){
        fail("INIT_PROC con 1 param no debería marcar debe_devolver_control");
        err = 1;
    }

    /* No debería haber datos en el socket del Scheduler */
    fd_set rfds;
    FD_ZERO(&rfds);
    FD_SET(sched[1], &rfds);
    struct timeval tv = {.tv_sec = 0, .tv_usec = 0};
    if (select(sched[1] + 1, &rfds, NULL, NULL, &tv) > 0){
        fail("INIT_PROC con params erróneos envió datos al Scheduler");
        err = 1;
    }

    instruccion_destruir(instr);
    contexto_destruir(ctx);
    contexto_actual = NULL;
    close(sched[0]); close(sched[1]);
    close(mem[0]); close(mem[1]);
    fd_scheduler = fd_memory = -1;
    return err;
}

/* ===================================================================
 *              ACTUALIZAR_CONTEXTO — formato de serialización
 * =================================================================== */

static int test_actualizar_contexto_formato(void){
    int mem[2];
    if (socketpair(AF_UNIX, SOCK_STREAM, 0, mem) != 0){
        perror("socketpair");
        return 1;
    }
    fd_memory = mem[0];

    t_cpu_context *ctx = contexto_crear();
    ctx->pc  = 42;
    ctx->ax  = 1;
    ctx->bx  = 2;
    ctx->cx  = 3;
    ctx->dx  = 4;
    ctx->eax = 1000;
    ctx->ebx = 2000;
    ctx->ecx = 3000;
    ctx->edx = 4000;
    ctx->si  = 8192;
    ctx->di  = 16384;

    t_segmento *s1 = malloc(sizeof(t_segmento));
    s1->id = 0; s1->base = 0x100; s1->limite = 128;
    t_segmento *s2 = malloc(sizeof(t_segmento));
    s2->id = 1; s2->base = 0x200; s2->limite = 256;
    list_add(ctx->tabla_segmentos, s1);
    list_add(ctx->tabla_segmentos, s2);

    actualizar_contexto(99, ctx);

    t_paquete *pkt = recibir_paquete(mem[1]);
    int err = 0;
    if (pkt == NULL || pkt->codigo_operacion != OP_ACTUALIZAR_CONTEXTO){
        fail("actualizar_contexto: opcode incorrecto");
        if (pkt) paquete_destruir(pkt);
        contexto_destruir(ctx);
        close(mem[0]); close(mem[1]);
        fd_memory = -1;
        return 1;
    }

    t_buffer *b = pkt->buffer;
    uint32_t pid_w  = buffer_leer_uint32(b);
    uint32_t pc_w   = buffer_leer_uint32(b);
    uint8_t  ax_w   = buffer_leer_uint8(b);
    uint8_t  bx_w   = buffer_leer_uint8(b);
    uint8_t  cx_w   = buffer_leer_uint8(b);
    uint8_t  dx_w   = buffer_leer_uint8(b);
    uint32_t eax_w  = buffer_leer_uint32(b);
    uint32_t ebx_w  = buffer_leer_uint32(b);
    uint32_t ecx_w  = buffer_leer_uint32(b);
    uint32_t edx_w  = buffer_leer_uint32(b);
    uint32_t si_w   = buffer_leer_uint32(b);
    uint32_t di_w   = buffer_leer_uint32(b);
    uint32_t n_w    = buffer_leer_uint32(b);

    if (pid_w != 99 || pc_w != 42 || ax_w != 1 || bx_w != 2 || cx_w != 3
        || dx_w != 4 || eax_w != 1000 || ebx_w != 2000 || ecx_w != 3000
        || edx_w != 4000 || si_w != 8192 || di_w != 16384 || n_w != 2){
        fail("actualizar_contexto: registros/cantidad_segmentos no coinciden");
        err = 1;
    }

    if (n_w == 2){
        uint32_t id0   = buffer_leer_uint32(b);
        uint32_t base0 = buffer_leer_uint32(b);
        uint32_t lim0  = buffer_leer_uint32(b);
        uint32_t id1   = buffer_leer_uint32(b);
        uint32_t base1 = buffer_leer_uint32(b);
        uint32_t lim1  = buffer_leer_uint32(b);

        if (id0 != 0 || base0 != 0x100 || lim0 != 128
            || id1 != 1 || base1 != 0x200 || lim1 != 256){
            fail("actualizar_contexto: segmentos no coinciden");
            err = 1;
        }
    }

    paquete_destruir(pkt);
    contexto_destruir(ctx);
    close(mem[0]); close(mem[1]);
    fd_memory = -1;
    return err;
}

/* ===================================================================
 *              PIPELINE — mini programa de varias instrucciones
 * =================================================================== */

/*
 * memory_stub_pipeline — hijo que sirve instrucciones de un programa corto:
 *
 *   PC=0: SET EAX 10
 *   PC=1: SET EBX 3
 *   PC=2: SUM EAX EBX
 *   PC=3: SUB EAX EBX
 *   PC=4: EXIT
 *
 * + responde OP_OBTENER_CONTEXTO al inicio (contexto vacío)
 * + recibe OP_ACTUALIZAR_CONTEXTO antes de EXIT
 */
static const char *programa_pipeline[] = {
    "SET EAX 10",
    "SET EBX 3",
    "SUM EAX EBX",
    "SUB EAX EBX",
    "EXIT"
};
static const uint32_t programa_pipeline_len = 5;

static void memory_stub_pipeline(int peer){
    /* 1. OP_OBTENER_CONTEXTO → responder con contexto vacío */
    t_paquete *req = recibir_paquete(peer);
    if (req == NULL || req->codigo_operacion != OP_OBTENER_CONTEXTO){
        if (req) paquete_destruir(req);
        _exit(40);
    }
    uint32_t pid = buffer_leer_uint32(req->buffer);
    paquete_destruir(req);

    /* Contexto vacío: todos registros 0, 0 segmentos */
    t_buffer *ctx_buf = buffer_crear(40);
    buffer_agregar_uint32(ctx_buf, pid);
    buffer_agregar_uint32(ctx_buf, 0);   /* PC = 0 */
    buffer_agregar_uint8(ctx_buf,  0);   /* AX */
    buffer_agregar_uint8(ctx_buf,  0);   /* BX */
    buffer_agregar_uint8(ctx_buf,  0);   /* CX */
    buffer_agregar_uint8(ctx_buf,  0);   /* DX */
    buffer_agregar_uint32(ctx_buf, 0);   /* EAX */
    buffer_agregar_uint32(ctx_buf, 0);   /* EBX */
    buffer_agregar_uint32(ctx_buf, 0);   /* ECX */
    buffer_agregar_uint32(ctx_buf, 0);   /* EDX */
    buffer_agregar_uint32(ctx_buf, 0);   /* SI */
    buffer_agregar_uint32(ctx_buf, 0);   /* DI */
    buffer_agregar_uint32(ctx_buf, 0);   /* 0 segmentos */

    t_paquete *ctx_resp = paquete_crear(OP_OBTENER_CONTEXTO, ctx_buf);
    enviar_paquete(ctx_resp, peer);
    paquete_destruir(ctx_resp);

    /* 2. Servir instrucciones (5 fetch requests) */
    for (uint32_t i = 0; i < programa_pipeline_len; i++){
        t_paquete *freq = recibir_paquete(peer);
        if (freq == NULL || freq->codigo_operacion != OP_OBTENER_INSTRUCCION){
            if (freq) paquete_destruir(freq);
            _exit(41);
        }
        (void) buffer_leer_uint32(freq->buffer); /* pid */
        uint32_t pc = buffer_leer_uint32(freq->buffer);
        paquete_destruir(freq);

        if (pc >= programa_pipeline_len){
            _exit(42);
        }

        const char *texto = programa_pipeline[pc];
        uint32_t len = (uint32_t) strlen(texto);
        t_buffer *fbuf = buffer_crear(len + sizeof(uint32_t));
        buffer_agregar_string(fbuf, len, (char *) texto);
        t_paquete *fresp = paquete_crear(OP_OBTENER_INSTRUCCION, fbuf);
        enviar_paquete(fresp, peer);
        paquete_destruir(fresp);
    }

    /* 3. Recibir OP_ACTUALIZAR_CONTEXTO (de EXIT) */
    t_paquete *upd = recibir_paquete(peer);
    if (upd == NULL || upd->codigo_operacion != OP_ACTUALIZAR_CONTEXTO){
        if (upd) paquete_destruir(upd);
        _exit(43);
    }
    uint32_t upd_pid = buffer_leer_uint32(upd->buffer);
    uint32_t upd_pc  = buffer_leer_uint32(upd->buffer);
    (void) buffer_leer_uint8(upd->buffer);  /* AX */
    (void) buffer_leer_uint8(upd->buffer);  /* BX */
    (void) buffer_leer_uint8(upd->buffer);  /* CX */
    (void) buffer_leer_uint8(upd->buffer);  /* DX */
    uint32_t upd_eax = buffer_leer_uint32(upd->buffer);
    uint32_t upd_ebx = buffer_leer_uint32(upd->buffer);
    paquete_destruir(upd);

    /*
     * Programa esperado:
     *   SET EAX 10 → EAX=10, PC=1
     *   SET EBX 3  → EBX=3,  PC=2
     *   SUM EAX EBX→ EAX=13, PC=3
     *   SUB EAX EBX→ EAX=10, PC=4
     *   EXIT       → PC=4 (sin incrementar, D-18)
     *
     * Verificamos en el lado del "Memory":
     */
    if (upd_pid != 42 || upd_pc != 4 || upd_eax != 10 || upd_ebx != 3){
        _exit(44);
    }

    _exit(0);
}

static int test_pipeline_mini_programa(void){
    int mem[2], sched[2];
    if (socketpair(AF_UNIX, SOCK_STREAM, 0, mem) != 0
        || socketpair(AF_UNIX, SOCK_STREAM, 0, sched) != 0){
        perror("socketpair");
        return 1;
    }

    pid_t child = fork();
    if (child < 0){
        perror("fork");
        close(mem[0]); close(mem[1]);
        close(sched[0]); close(sched[1]);
        return 1;
    }
    if (child == 0){
        close(mem[0]);
        close(sched[0]);
        close(sched[1]);
        memory_stub_pipeline(mem[1]);
    }

    close(mem[1]);
    fd_memory    = mem[0];
    fd_scheduler = sched[0];

    /* Simular el dispatch como lo hace main.c */
    pid_actual = 42;
    contexto_actual = obtener_contexto(pid_actual);
    debe_devolver_control = false;

    while (!debe_devolver_control && fd_scheduler >= 0){
        pc_modificado = false;

        char *texto = fetch_instruccion(pid_actual, contexto_actual->pc);
        t_instruccion *instr = decode_instruccion(texto);
        ejecutor_t ejecutar = obtener_ejecutor(instr->opcode);
        ejecutar(instr);

        if (!pc_modificado){
            contexto_actual->pc += 1;
        }

        instruccion_destruir(instr);
        free(texto);
    }

    int err = 0;
    /* Verificar estado final del contexto en la CPU */
    if (contexto_actual->eax != 10){
        char buf[64];
        snprintf(buf, sizeof(buf), "pipeline EAX: esperado 10, obtenido %u", contexto_actual->eax);
        fail(buf);
        err = 1;
    }
    if (contexto_actual->ebx != 3){
        char buf[64];
        snprintf(buf, sizeof(buf), "pipeline EBX: esperado 3, obtenido %u", contexto_actual->ebx);
        fail(buf);
        err = 1;
    }
    if (contexto_actual->pc != 4){
        char buf[64];
        snprintf(buf, sizeof(buf), "pipeline PC final: esperado 4, obtenido %u", contexto_actual->pc);
        fail(buf);
        err = 1;
    }

    /* Verificar OP_PROCESO_FINALIZADO al Scheduler */
    t_paquete *fin = recibir_paquete(sched[1]);
    if (fin == NULL || fin->codigo_operacion != OP_PROCESO_FINALIZADO){
        fail("pipeline: no llegó OP_PROCESO_FINALIZADO");
        err = 1;
    } else {
        uint32_t pid_fin    = buffer_leer_uint32(fin->buffer);
        uint32_t motivo_fin = buffer_leer_uint32(fin->buffer);
        if (pid_fin != 42 || motivo_fin != 0){
            fail("pipeline: OP_PROCESO_FINALIZADO payload incorrecto");
            err = 1;
        }
    }
    if (fin) paquete_destruir(fin);

    int st = 0;
    waitpid(child, &st, 0);
    if (!WIFEXITED(st) || WEXITSTATUS(st) != 0){
        char buf[64];
        snprintf(buf, sizeof(buf), "pipeline: memory stub exit=%d",
                 WIFEXITED(st) ? WEXITSTATUS(st) : -1);
        fail(buf);
        err = 1;
    }

    contexto_destruir(contexto_actual);
    contexto_actual = NULL;
    close(mem[0]); close(sched[0]); close(sched[1]);
    fd_memory = fd_scheduler = -1;
    return err;
}

/* ===================================================================
 *     PIPELINE — programa con JNZ (bucle): verifica loop + PC correcto
 * =================================================================== */

/*
 * Programa con bucle:
 *   PC=0: SET ECX 3        → ECX=3
 *   PC=1: SET EAX 0        → EAX=0
 *   PC=2: SUM EAX ECX      → EAX += ECX (acumulador)
 *   PC=3: SET EDX 1
 *   PC=4: SUB ECX EDX      → ECX -= 1
 *   PC=5: JNZ ECX 2        → si ECX != 0, saltar a PC=2
 *   PC=6: EXIT
 *
 * Resultado esperado: EAX = 3 + 2 + 1 = 6, ECX = 0, PC = 6
 */
static const char *programa_jnz_loop[] = {
    "SET ECX 3",
    "SET EAX 0",
    "SUM EAX ECX",
    "SET EDX 1",
    "SUB ECX EDX",
    "JNZ ECX 2",
    "EXIT"
};
static const uint32_t programa_jnz_loop_len = 7;

static void memory_stub_jnz_loop(int peer){
    t_paquete *req = recibir_paquete(peer);
    if (req == NULL || req->codigo_operacion != OP_OBTENER_CONTEXTO){
        if (req) paquete_destruir(req);
        _exit(50);
    }
    uint32_t pid = buffer_leer_uint32(req->buffer);
    paquete_destruir(req);

    t_buffer *ctx_buf = buffer_crear(40);
    buffer_agregar_uint32(ctx_buf, pid);
    buffer_agregar_uint32(ctx_buf, 0);
    for (int i = 0; i < 4; i++) buffer_agregar_uint8(ctx_buf, 0);
    for (int i = 0; i < 6; i++) buffer_agregar_uint32(ctx_buf, 0);
    buffer_agregar_uint32(ctx_buf, 0);
    t_paquete *ctx_resp = paquete_crear(OP_OBTENER_CONTEXTO, ctx_buf);
    enviar_paquete(ctx_resp, peer);
    paquete_destruir(ctx_resp);

    /* 0,1, 2,3,4,5(→2), 2,3,4,5(→2), 2,3,4,5(→6), 6 = 15 fetches */
    for (int i = 0; i < 15; i++){
        t_paquete *freq = recibir_paquete(peer);
        if (freq == NULL || freq->codigo_operacion != OP_OBTENER_INSTRUCCION){
            if (freq) paquete_destruir(freq);
            _exit(51);
        }
        (void) buffer_leer_uint32(freq->buffer);
        uint32_t pc = buffer_leer_uint32(freq->buffer);
        paquete_destruir(freq);

        if (pc >= programa_jnz_loop_len){
            _exit(52);
        }

        const char *texto = programa_jnz_loop[pc];
        uint32_t len = (uint32_t) strlen(texto);
        t_buffer *fbuf = buffer_crear(len + sizeof(uint32_t));
        buffer_agregar_string(fbuf, len, (char *) texto);
        t_paquete *fresp = paquete_crear(OP_OBTENER_INSTRUCCION, fbuf);
        enviar_paquete(fresp, peer);
        paquete_destruir(fresp);
    }

    /* OP_ACTUALIZAR_CONTEXTO (EXIT) */
    t_paquete *upd = recibir_paquete(peer);
    if (upd == NULL || upd->codigo_operacion != OP_ACTUALIZAR_CONTEXTO){
        if (upd) paquete_destruir(upd);
        _exit(53);
    }
    uint32_t upd_pid = buffer_leer_uint32(upd->buffer);
    uint32_t upd_pc  = buffer_leer_uint32(upd->buffer);
    (void) buffer_leer_uint8(upd->buffer);   /* AX */
    (void) buffer_leer_uint8(upd->buffer);   /* BX */
    (void) buffer_leer_uint8(upd->buffer);   /* CX */
    (void) buffer_leer_uint8(upd->buffer);   /* DX */
    uint32_t upd_eax = buffer_leer_uint32(upd->buffer);
    (void) buffer_leer_uint32(upd->buffer);  /* EBX */
    uint32_t upd_ecx = buffer_leer_uint32(upd->buffer);
    paquete_destruir(upd);

    if (upd_pid != 43 || upd_pc != 6 || upd_eax != 6 || upd_ecx != 0){
        _exit(54);
    }
    _exit(0);
}

static int test_pipeline_jnz_loop(void){
    int mem[2], sched[2];
    if (socketpair(AF_UNIX, SOCK_STREAM, 0, mem) != 0
        || socketpair(AF_UNIX, SOCK_STREAM, 0, sched) != 0){
        perror("socketpair");
        return 1;
    }

    pid_t child = fork();
    if (child < 0){
        perror("fork");
        close(mem[0]); close(mem[1]);
        close(sched[0]); close(sched[1]);
        return 1;
    }
    if (child == 0){
        close(mem[0]);
        close(sched[0]);
        close(sched[1]);
        memory_stub_jnz_loop(mem[1]);
    }

    close(mem[1]);
    fd_memory    = mem[0];
    fd_scheduler = sched[0];
    pid_actual   = 43;
    contexto_actual = obtener_contexto(pid_actual);
    debe_devolver_control = false;

    while (!debe_devolver_control && fd_scheduler >= 0){
        pc_modificado = false;
        char *texto = fetch_instruccion(pid_actual, contexto_actual->pc);
        t_instruccion *instr = decode_instruccion(texto);
        ejecutor_t ejecutar = obtener_ejecutor(instr->opcode);
        ejecutar(instr);
        if (!pc_modificado){
            contexto_actual->pc += 1;
        }
        instruccion_destruir(instr);
        free(texto);
    }

    int err = 0;
    if (contexto_actual->eax != 6){
        char buf[64];
        snprintf(buf, sizeof(buf), "jnz loop EAX: esperado 6, obtenido %u", contexto_actual->eax);
        fail(buf);
        err = 1;
    }
    if (contexto_actual->ecx != 0){
        char buf[64];
        snprintf(buf, sizeof(buf), "jnz loop ECX: esperado 0, obtenido %u", contexto_actual->ecx);
        fail(buf);
        err = 1;
    }
    if (contexto_actual->pc != 6){
        char buf[64];
        snprintf(buf, sizeof(buf), "jnz loop PC: esperado 6, obtenido %u", contexto_actual->pc);
        fail(buf);
        err = 1;
    }

    t_paquete *fin = recibir_paquete(sched[1]);
    if (fin == NULL || fin->codigo_operacion != OP_PROCESO_FINALIZADO){
        fail("jnz loop: no llegó OP_PROCESO_FINALIZADO");
        err = 1;
    }
    if (fin) paquete_destruir(fin);

    int st = 0;
    waitpid(child, &st, 0);
    if (!WIFEXITED(st) || WEXITSTATUS(st) != 0){
        char buf[64];
        snprintf(buf, sizeof(buf), "jnz loop: memory stub exit=%d",
                 WIFEXITED(st) ? WEXITSTATUS(st) : -1);
        fail(buf);
        err = 1;
    }

    contexto_destruir(contexto_actual);
    contexto_actual = NULL;
    close(mem[0]); close(sched[0]); close(sched[1]);
    fd_memory = fd_scheduler = -1;
    return err;
}

/* ===================================================================
 *    PIPELINE — interrupción mid-programa (syscall SLEEP + interrupt)
 * =================================================================== */

/*
 *   PC=0: SET EAX 100
 *   PC=1: SLEEP 500       → syscall → devuelve control
 *
 * Verifica que el PC persistido antes de la syscall sea 2 (instrucción
 * siguiente, tal como indica D-14/D-18).
 */
static const char *programa_syscall[] = {
    "SET EAX 100",
    "SLEEP 500"
};
static const uint32_t programa_syscall_len = 2;

static void memory_stub_syscall(int peer){
    t_paquete *req = recibir_paquete(peer);
    if (req == NULL || req->codigo_operacion != OP_OBTENER_CONTEXTO){
        if (req) paquete_destruir(req);
        _exit(60);
    }
    uint32_t pid = buffer_leer_uint32(req->buffer);
    paquete_destruir(req);

    t_buffer *ctx_buf = buffer_crear(40);
    buffer_agregar_uint32(ctx_buf, pid);
    buffer_agregar_uint32(ctx_buf, 0);
    for (int i = 0; i < 4; i++) buffer_agregar_uint8(ctx_buf, 0);
    for (int i = 0; i < 6; i++) buffer_agregar_uint32(ctx_buf, 0);
    buffer_agregar_uint32(ctx_buf, 0);
    t_paquete *ctx_resp = paquete_crear(OP_OBTENER_CONTEXTO, ctx_buf);
    enviar_paquete(ctx_resp, peer);
    paquete_destruir(ctx_resp);

    for (uint32_t i = 0; i < programa_syscall_len; i++){
        t_paquete *freq = recibir_paquete(peer);
        if (freq == NULL || freq->codigo_operacion != OP_OBTENER_INSTRUCCION){
            if (freq) paquete_destruir(freq);
            _exit(61);
        }
        (void) buffer_leer_uint32(freq->buffer);
        uint32_t pc = buffer_leer_uint32(freq->buffer);
        paquete_destruir(freq);

        const char *texto = programa_syscall[pc];
        uint32_t len = (uint32_t) strlen(texto);
        t_buffer *fbuf = buffer_crear(len + sizeof(uint32_t));
        buffer_agregar_string(fbuf, len, (char *) texto);
        t_paquete *fresp = paquete_crear(OP_OBTENER_INSTRUCCION, fbuf);
        enviar_paquete(fresp, peer);
        paquete_destruir(fresp);
    }

    /* OP_ACTUALIZAR_CONTEXTO de la syscall SLEEP */
    t_paquete *upd = recibir_paquete(peer);
    if (upd == NULL || upd->codigo_operacion != OP_ACTUALIZAR_CONTEXTO){
        if (upd) paquete_destruir(upd);
        _exit(62);
    }
    uint32_t upd_pid = buffer_leer_uint32(upd->buffer);
    uint32_t upd_pc  = buffer_leer_uint32(upd->buffer);
    paquete_destruir(upd);

    /* PC=2 tras syscall (D-14: pre-incremento antes de persistir) */
    if (upd_pid != 44 || upd_pc != 2){
        _exit(63);
    }
    _exit(0);
}

static int test_pipeline_syscall_pc_incrementado(void){
    int mem[2], sched[2];
    if (socketpair(AF_UNIX, SOCK_STREAM, 0, mem) != 0
        || socketpair(AF_UNIX, SOCK_STREAM, 0, sched) != 0){
        perror("socketpair");
        return 1;
    }

    pid_t child = fork();
    if (child < 0){
        perror("fork");
        close(mem[0]); close(mem[1]);
        close(sched[0]); close(sched[1]);
        return 1;
    }
    if (child == 0){
        close(mem[0]);
        close(sched[0]);
        close(sched[1]);
        memory_stub_syscall(mem[1]);
    }

    close(mem[1]);
    fd_memory    = mem[0];
    fd_scheduler = sched[0];
    pid_actual   = 44;
    contexto_actual = obtener_contexto(pid_actual);
    debe_devolver_control = false;

    while (!debe_devolver_control && fd_scheduler >= 0){
        pc_modificado = false;
        char *texto = fetch_instruccion(pid_actual, contexto_actual->pc);
        t_instruccion *instr = decode_instruccion(texto);
        ejecutor_t ejecutar = obtener_ejecutor(instr->opcode);
        ejecutar(instr);
        if (!pc_modificado){
            contexto_actual->pc += 1;
        }
        instruccion_destruir(instr);
        free(texto);
    }

    int err = 0;

    /* Verificar OP_SYSCALL SLEEP al Scheduler */
    t_paquete *sys = recibir_paquete(sched[1]);
    if (sys == NULL || sys->codigo_operacion != OP_SYSCALL){
        fail("pipeline syscall: no llegó OP_SYSCALL");
        err = 1;
    } else {
        uint32_t pid_rx  = buffer_leer_uint32(sys->buffer);
        uint32_t tipo_rx = buffer_leer_uint32(sys->buffer);
        if (pid_rx != 44 || tipo_rx != (uint32_t) SYSCALL_SLEEP){
            fail("pipeline syscall: OP_SYSCALL payload incorrecto");
            err = 1;
        }
    }
    if (sys) paquete_destruir(sys);

    int st = 0;
    waitpid(child, &st, 0);
    if (!WIFEXITED(st) || WEXITSTATUS(st) != 0){
        char buf[64];
        snprintf(buf, sizeof(buf), "pipeline syscall: memory stub exit=%d",
                 WIFEXITED(st) ? WEXITSTATUS(st) : -1);
        fail(buf);
        err = 1;
    }

    contexto_destruir(contexto_actual);
    contexto_actual = NULL;
    close(mem[0]); close(sched[0]); close(sched[1]);
    fd_memory = fd_scheduler = -1;
    return err;
}

/* ===================================================================
 *        CHECK INTERRUPT — sin datos pendientes (no bloquea)
 * =================================================================== */

static int test_check_interrupt_no_data(void){
    int sched[2];
    if (socketpair(AF_UNIX, SOCK_STREAM, 0, sched) != 0){
        perror("socketpair");
        return 1;
    }
    fd_scheduler = sched[0];

    t_cpu_context *ctx = contexto_crear();
    bool r = check_interrupt(sched[0], 1u, 0u, ctx);

    int err = 0;
    if (r){
        fail("check_interrupt sin datos debería retornar false");
        err = 1;
    }

    contexto_destruir(ctx);
    close(sched[0]); close(sched[1]);
    fd_scheduler = -1;
    return err;
}

/* ===================================================================
 *              TESTS EXISTENTES (refactorizados con assert_syscall_param)
 * =================================================================== */

static void assert_syscall_param(t_paquete *paquete, uint32_t pid, uint32_t tipo, const char *arg0, const char *arg1){
    if (paquete == NULL || paquete->codigo_operacion != OP_SYSCALL){
        fail("no llegó OP_SYSCALL al Scheduler");
        return;
    }

    uint32_t pid_rx = buffer_leer_uint32(paquete->buffer);
    uint32_t tipo_rx = buffer_leer_uint32(paquete->buffer);
    uint32_t cantidad = buffer_leer_uint32(paquete->buffer);
    uint32_t len0 = 0;
    uint32_t len1 = 0;
    char *param0 = buffer_leer_string(paquete->buffer, &len0);
    char *param1 = buffer_leer_string(paquete->buffer, &len1);

    if (pid_rx != pid || tipo_rx != tipo || cantidad != 2u ||
        strcmp(param0, arg0) != 0 || strcmp(param1, arg1) != 0){
        fail("OP_SYSCALL STDIN/STDOUT debe enviar dirección lógica y tamaño resueltos");
    }

    free(param0);
    free(param1);
}

static int test_execute_stdout_stdin_resuelven_registros_en_payload(void){
    int sched[2];
    int mem[2];
    if (socketpair(AF_UNIX, SOCK_STREAM, 0, sched) != 0
        || socketpair(AF_UNIX, SOCK_STREAM, 0, mem) != 0){
        perror("socketpair");
        return 1;
    }

    fd_scheduler = sched[0];
    fd_memory = mem[0];
    pid_actual = 77u;

    t_cpu_context *ctx = contexto_crear();
    contexto_actual = ctx;
    ctx->pc = 10u;
    ctx->si = 4096u;
    ctx->di = 8192u;
    ctx->ax = 12u;
    ctx->ebx = 128u;

    pc_modificado = false;
    debe_devolver_control = false;
    t_instruccion *stdout_instr = decode_instruccion("STDOUT SI AX");
    ejecutar_stdout(stdout_instr);
    t_paquete *act_stdout = recibir_paquete(mem[1]);
    if (act_stdout == NULL || act_stdout->codigo_operacion != OP_ACTUALIZAR_CONTEXTO){
        fail("STDOUT debe persistir contexto antes de la syscall");
    }
    paquete_destruir(act_stdout);
    t_paquete *sys_stdout = recibir_paquete(sched[1]);
    assert_syscall_param(sys_stdout, 77u, (uint32_t) SYSCALL_STDOUT, "4096", "12");
    paquete_destruir(sys_stdout);
    instruccion_destruir(stdout_instr);

    pc_modificado = false;
    debe_devolver_control = false;
    t_instruccion *stdin_instr = decode_instruccion("STDIN DI EBX");
    ejecutar_stdin(stdin_instr);
    t_paquete *act_stdin = recibir_paquete(mem[1]);
    if (act_stdin == NULL || act_stdin->codigo_operacion != OP_ACTUALIZAR_CONTEXTO){
        fail("STDIN debe persistir contexto antes de la syscall");
    }
    paquete_destruir(act_stdin);
    t_paquete *sys_stdin = recibir_paquete(sched[1]);
    assert_syscall_param(sys_stdin, 77u, (uint32_t) SYSCALL_STDIN, "8192", "128");
    paquete_destruir(sys_stdin);
    instruccion_destruir(stdin_instr);

    contexto_destruir(ctx);
    contexto_actual = NULL;
    close(sched[0]);
    close(sched[1]);
    close(mem[0]);
    close(mem[1]);
    fd_scheduler = fd_memory = -1;
    return 0;
}

/* ===================================================================
 *  CP3 — MMU: fórmulas de traducción (D-20, SDD §5)
 * =================================================================== */

/*
 * test_mmu_translate_basico — verifica num_segmento y desplazamiento según
 *   la fórmula ESPECIFICADA:
 *     num_seg = floor(dir_logica / SEGMENT_MAX_SIZE)
 *     desp    = dir_logica % SEGMENT_MAX_SIZE
 *   con segment_max_size = 256.
 */
static int test_mmu_translate_basico(void){
    uint32_t saved = segment_max_size;
    segment_max_size = 256;
    int err = 0;

    struct {
        uint32_t dir;
        uint32_t exp_seg;
        uint32_t exp_desp;
    } casos[] = {
        {   0, 0,   0 },
        { 255, 0, 255 },
        { 256, 1,   0 },
        { 300, 1,  44 },
        { 511, 1, 255 },
        { 512, 2,   0 },
    };
    uint32_t n = sizeof(casos) / sizeof(casos[0]);

    for (uint32_t i = 0; i < n; i++){
        t_dir_logica_traducida r;
        if (!mmu_translate(casos[i].dir, &r)){
            char buf[128];
            snprintf(buf, sizeof(buf),
                     "mmu_translate(%u): retornó false inesperadamente",
                     casos[i].dir);
            fail(buf);
            err = 1;
            continue;
        }
        if (r.num_segmento != casos[i].exp_seg
            || r.desplazamiento != casos[i].exp_desp){
            char buf[128];
            snprintf(buf, sizeof(buf),
                     "mmu_translate(%u): seg=%u (esp %u), desp=%u (esp %u)",
                     casos[i].dir,
                     r.num_segmento, casos[i].exp_seg,
                     r.desplazamiento, casos[i].exp_desp);
            fail(buf);
            err = 1;
        }
    }

    segment_max_size = saved;
    return err;
}

/*
 * test_mmu_translate_seg_max_size_cero — segment_max_size=0 debe retornar false
 *   (división por cero indefinida; la CPU lo detecta al arranque).
 */
static int test_mmu_translate_seg_max_size_cero(void){
    uint32_t saved = segment_max_size;
    segment_max_size = 0;

    t_dir_logica_traducida r;
    bool resultado = mmu_translate(100, &r);

    segment_max_size = saved;

    if (resultado){
        fail("mmu_translate con segment_max_size=0 debería retornar false");
        return 1;
    }
    return 0;
}

/* ===================================================================
 *  CP3 — MMU: mmu_buscar_segmento y mmu_hay_segfault (funciones puras)
 * =================================================================== */

static int test_mmu_buscar_segmento(void){
    t_list *tabla = list_create();
    t_segmento *s0 = malloc(sizeof(t_segmento));
    s0->id = 0; s0->base = 0;   s0->limite = 64;
    t_segmento *s1 = malloc(sizeof(t_segmento));
    s1->id = 3; s1->base = 128; s1->limite = 128;
    list_add(tabla, s0);
    list_add(tabla, s1);

    int err = 0;

    /* Caso normal: id=0 existe */
    t_segmento *enc = mmu_buscar_segmento(0, tabla);
    if (enc == NULL || enc->base != 0 || enc->limite != 64){
        fail("mmu_buscar_segmento: segmento id=0 no encontrado correctamente");
        err = 1;
    }

    /* Caso normal: id=3 existe */
    enc = mmu_buscar_segmento(3, tabla);
    if (enc == NULL || enc->base != 128 || enc->limite != 128){
        fail("mmu_buscar_segmento: segmento id=3 no encontrado correctamente");
        err = 1;
    }

    /* Caso: id=99 no existe → NULL */
    enc = mmu_buscar_segmento(99, tabla);
    if (enc != NULL){
        fail("mmu_buscar_segmento: id=99 inexistente debería retornar NULL");
        err = 1;
    }

    list_destroy_and_destroy_elements(tabla, free);
    return err;
}

static int test_mmu_hay_segfault(void){
    t_segmento seg = { .id = 0, .base = 0, .limite = 256 };
    int err = 0;

    /* desp=0, tam=1: 1 <= 256 → no fault */
    if (mmu_hay_segfault(0, 1, &seg)){
        fail("hay_segfault(0,1,lim=256): debería ser false");
        err = 1;
    }
    /* desp=252, tam=4: 256 == 256 → límite exacto, no fault */
    if (mmu_hay_segfault(252, 4, &seg)){
        fail("hay_segfault(252,4,lim=256): límite exacto debería ser false");
        err = 1;
    }
    /* desp=253, tam=4: 257 > 256 → fault */
    if (!mmu_hay_segfault(253, 4, &seg)){
        fail("hay_segfault(253,4,lim=256): debería ser true");
        err = 1;
    }
    /* desp=0, tam=257: 257 > 256 → fault */
    if (!mmu_hay_segfault(0, 257, &seg)){
        fail("hay_segfault(0,257,lim=256): debería ser true");
        err = 1;
    }

    return err;
}

/* ===================================================================
 *  CP3 — mmu_validar_acceso y mmu_obtener_direccion_fisica
 *        (necesitan sockets para drenar notificaciones de SEG_FAULT)
 * =================================================================== */

static int test_mmu_validar_acceso_segmento_inexistente(void){
    int sched[2], mem[2];
    if (socketpair(AF_UNIX, SOCK_STREAM, 0, sched) != 0
        || socketpair(AF_UNIX, SOCK_STREAM, 0, mem) != 0){
        perror("socketpair");
        return 1;
    }
    fd_scheduler = sched[0];
    fd_memory    = mem[0];

    uint32_t saved_sms = segment_max_size;
    segment_max_size = 256;

    t_cpu_context *ctx = contexto_crear();
    t_segmento *s = malloc(sizeof(t_segmento));
    s->id = 0; s->base = 0; s->limite = 64;
    list_add(ctx->tabla_segmentos, s);
    contexto_actual       = ctx;
    pid_actual            = 300;
    pc_modificado         = false;
    debe_devolver_control = false;

    /* dir_logica=256 → segmento=1, no existe en tabla → SEG_FAULT */
    bool r = mmu_validar_acceso(256, 4);

    int err = 0;
    if (r){
        fail("validar_acceso segmento inexistente: debería retornar false");
        err = 1;
    }
    if (!debe_devolver_control){
        fail("validar_acceso SEG_FAULT: debe_devolver_control debería ser true");
        err = 1;
    }
    if (!pc_modificado){
        fail("validar_acceso SEG_FAULT: pc_modificado debería ser true");
        err = 1;
    }

    /* Drenar OP_ACTUALIZAR_CONTEXTO (→ mem) y OP_SEG_FAULT (→ sched) */
    t_paquete *pm = recibir_paquete(mem[1]);
    if (pm) paquete_destruir(pm);
    t_paquete *ps = recibir_paquete(sched[1]);
    if (ps) paquete_destruir(ps);

    contexto_destruir(ctx);
    contexto_actual = NULL;
    close(sched[0]); close(sched[1]);
    close(mem[0]);   close(mem[1]);
    fd_scheduler      = fd_memory = -1;
    segment_max_size  = saved_sms;
    pc_modificado     = false;
    debe_devolver_control = false;
    return err;
}

static int test_mmu_validar_acceso_excede_limite(void){
    int sched[2], mem[2];
    if (socketpair(AF_UNIX, SOCK_STREAM, 0, sched) != 0
        || socketpair(AF_UNIX, SOCK_STREAM, 0, mem) != 0){
        perror("socketpair");
        return 1;
    }
    fd_scheduler = sched[0];
    fd_memory    = mem[0];

    uint32_t saved_sms = segment_max_size;
    segment_max_size = 256;

    t_cpu_context *ctx = contexto_crear();
    t_segmento *s = malloc(sizeof(t_segmento));
    s->id = 0; s->base = 100; s->limite = 8;
    list_add(ctx->tabla_segmentos, s);
    contexto_actual       = ctx;
    pid_actual            = 301;
    pc_modificado         = false;
    debe_devolver_control = false;

    /* dir_logica=5, tamanio=5: desp=5, 5+5=10 > limite=8 → SEG_FAULT */
    bool r = mmu_validar_acceso(5, 5);

    int err = 0;
    if (r){
        fail("validar_acceso excede límite: debería retornar false");
        err = 1;
    }
    if (!debe_devolver_control || !pc_modificado){
        fail("validar_acceso SEG_FAULT excede límite: flags no seteados");
        err = 1;
    }

    t_paquete *pm = recibir_paquete(mem[1]);
    if (pm) paquete_destruir(pm);
    t_paquete *ps = recibir_paquete(sched[1]);
    if (ps) paquete_destruir(ps);

    contexto_destruir(ctx);
    contexto_actual = NULL;
    close(sched[0]); close(sched[1]);
    close(mem[0]);   close(mem[1]);
    fd_scheduler      = fd_memory = -1;
    segment_max_size  = saved_sms;
    pc_modificado     = false;
    debe_devolver_control = false;
    return err;
}

static int test_mmu_validar_acceso_valido(void){
    uint32_t saved_sms = segment_max_size;
    segment_max_size = 256;

    t_cpu_context *ctx = contexto_crear();
    t_segmento *s = malloc(sizeof(t_segmento));
    s->id = 0; s->base = 0; s->limite = 64;
    list_add(ctx->tabla_segmentos, s);
    contexto_actual       = ctx;
    pid_actual            = 302;
    pc_modificado         = false;
    debe_devolver_control = false;

    /* dir_logica=4, tamanio=4: seg=0, desp=4, 4+4=8 <= 64 → válido */
    bool r = mmu_validar_acceso(4, 4);

    int err = 0;
    if (!r){
        fail("validar_acceso válido: debería retornar true");
        err = 1;
    }
    if (debe_devolver_control || pc_modificado){
        fail("validar_acceso válido: no debería modificar flags de ciclo");
        err = 1;
    }

    contexto_destruir(ctx);
    contexto_actual  = NULL;
    segment_max_size = saved_sms;
    return err;
}

/*
 * test_mmu_obtener_dir_fisica_valida — verifica que base + desplazamiento
 *   produce la dirección física correcta para un acceso válido.
 *   seg 0: base=1024, limite=64; dir_logica=10, tam=4 → dir_fisica=1034
 */
static int test_mmu_obtener_dir_fisica_valida(void){
    uint32_t saved_sms = segment_max_size;
    segment_max_size = 256;

    t_cpu_context *ctx = contexto_crear();
    t_segmento *s = malloc(sizeof(t_segmento));
    s->id = 0; s->base = 1024; s->limite = 64;
    list_add(ctx->tabla_segmentos, s);
    contexto_actual       = ctx;
    pid_actual            = 303;
    pc_modificado         = false;
    debe_devolver_control = false;

    uint32_t dir_fisica = 0;
    bool r = mmu_obtener_direccion_fisica(10, 4, &dir_fisica);

    int err = 0;
    if (!r){
        fail("obtener_dir_fisica válida: debería retornar true");
        err = 1;
    }
    if (dir_fisica != 1034u){
        char buf[64];
        snprintf(buf, sizeof(buf),
                 "obtener_dir_fisica: esperada=1034, obtenida=%u", dir_fisica);
        fail(buf);
        err = 1;
    }

    contexto_destruir(ctx);
    contexto_actual  = NULL;
    segment_max_size = saved_sms;
    return err;
}

/* ===================================================================
 *  CP3 — MOV_IN / MOV_OUT con stub de Memory Stick (socketpair + fork)
 * =================================================================== */

/*
 * agregar_stick_test — crea un t_stick_info y lo agrega a lista_sticks.
 *   El fd apunta al extremo CPU del socketpair (el stub usa el otro extremo).
 */
static t_stick_info *agregar_stick_test(uint32_t id, uint32_t tamanio,
                                        uint32_t base_global, int fd){
    t_stick_info *st = malloc(sizeof(t_stick_info));
    st->stick_id    = id;
    st->tamanio     = tamanio;
    st->base_global = base_global;
    st->fd          = fd;
    st->ip          = strdup("127.0.0.1");
    st->puerto      = strdup("0");
    list_add(lista_sticks, st);
    return st;
}

/*
 * limpiar_lista_sticks_test — elimina los sticks de lista_sticks sin cerrar fds
 *   (los tests cierran sus propios sockets al finalizar).
 */
static void limpiar_lista_sticks_test(void){
    int n = list_size(lista_sticks);
    for (int i = 0; i < n; i++){
        t_stick_info *st = list_get(lista_sticks, i);
        free(st->ip);
        free(st->puerto);
        free(st);
    }
    list_clean(lista_sticks);
}

/*
 * stub_leer_fisico — hijo: recibe OP_LEER_FISICO{dir_local_esp, tam_esp},
 *   responde con OP_LEER_FISICO_OK + tam_esp bytes del valor (little-endian).
 *   Termina con exit(0) si los parámetros coinciden; exit!=0 en error.
 */
static void stub_leer_fisico(int peer, uint32_t dir_local_esp,
                              uint32_t tam_esp, uint32_t valor){
    t_paquete *req = recibir_paquete(peer);
    if (req == NULL || req->codigo_operacion != OP_LEER_FISICO){
        if (req) paquete_destruir(req);
        _exit(71);
    }
    uint32_t dl = buffer_leer_uint32(req->buffer);
    uint32_t tm = buffer_leer_uint32(req->buffer);
    paquete_destruir(req);
    if (dl != dir_local_esp || tm != tam_esp){
        _exit(72);
    }

    t_buffer *rb = buffer_crear(tm);
    buffer_agregar(rb, &valor, tm);
    t_paquete *resp = paquete_crear(OP_LEER_FISICO_OK, rb);
    enviar_paquete(resp, peer);
    paquete_destruir(resp);
    _exit(0);
}

/*
 * stub_escribir_fisico — hijo: recibe OP_ESCRIBIR_FISICO{dir_local_esp, tam_esp, datos},
 *   verifica que los datos igualen valor_esp (hasta 4 bytes), responde OK (uint32 0).
 *   exit(0) si todo correcto; exit!=0 si no.
 */
static void stub_escribir_fisico(int peer, uint32_t dir_local_esp,
                                  uint32_t tam_esp, uint32_t valor_esp){
    t_paquete *req = recibir_paquete(peer);
    if (req == NULL || req->codigo_operacion != OP_ESCRIBIR_FISICO){
        if (req) paquete_destruir(req);
        _exit(73);
    }
    uint32_t dl = buffer_leer_uint32(req->buffer);
    uint32_t tm = buffer_leer_uint32(req->buffer);
    uint32_t recibido = 0;
    if (tm <= sizeof(uint32_t)){
        buffer_leer(req->buffer, &recibido, tm);
    }
    paquete_destruir(req);
    if (dl != dir_local_esp || tm != tam_esp || recibido != valor_esp){
        _exit(74);
    }

    t_buffer *rb = buffer_crear(sizeof(uint32_t));
    buffer_agregar_uint32(rb, 0u); /* MEM_OK */
    t_paquete *resp = paquete_crear(OP_ESCRIBIR_FISICO_OK, rb);
    enviar_paquete(resp, peer);
    paquete_destruir(resp);
    _exit(0);
}

/*
 * test_execute_mov_in_registro_4bytes — MOV_IN EAX con SI=0.
 *   Segmento 0: base=0, limite=64 → dir_fisica=0.
 *   Stub responde con 4 bytes = 0x12345678.
 *   Verifica que ctx->eax == 0x12345678 tras la ejecución.
 */
static int test_execute_mov_in_registro_4bytes(void){
    int fds[2];
    if (socketpair(AF_UNIX, SOCK_STREAM, 0, fds) != 0){
        perror("socketpair"); return 1;
    }
    pid_t child = fork();
    if (child < 0){ perror("fork"); close(fds[0]); close(fds[1]); return 1; }
    if (child == 0){
        close(fds[0]);
        stub_leer_fisico(fds[1], 0, 4, 0x12345678u);
    }
    close(fds[1]);

    uint32_t saved_sms = segment_max_size;
    segment_max_size = 256;

    t_cpu_context *ctx = contexto_crear();
    t_segmento *s = malloc(sizeof(t_segmento));
    s->id = 0; s->base = 0; s->limite = 64;
    list_add(ctx->tabla_segmentos, s);
    ctx->si = 0;    /* dir_logica SI=0 → seg=0, desp=0 → dir_fisica=0 */
    contexto_actual       = ctx;
    pid_actual            = 400;
    pc_modificado         = false;
    debe_devolver_control = false;

    agregar_stick_test(0, 256, 0, fds[0]);

    t_instruccion *instr = decode_instruccion("MOV_IN EAX");
    ejecutor_t ej = obtener_ejecutor(instr->opcode);
    ej(instr);

    int err = 0;
    if (ctx->eax != 0x12345678u){
        char buf[64];
        snprintf(buf, sizeof(buf),
                 "MOV_IN EAX: esperado 0x12345678, obtenido 0x%X", ctx->eax);
        fail(buf);
        err = 1;
    }

    int st = 0;
    waitpid(child, &st, 0);
    if (!WIFEXITED(st) || WEXITSTATUS(st) != 0){
        char buf[64];
        snprintf(buf, sizeof(buf), "MOV_IN EAX stub exit=%d",
                 WIFEXITED(st) ? WEXITSTATUS(st) : -1);
        fail(buf);
        err = 1;
    }

    instruccion_destruir(instr);
    contexto_destruir(ctx);
    contexto_actual = NULL;
    limpiar_lista_sticks_test();
    close(fds[0]);
    segment_max_size = saved_sms;
    return err;
}

/*
 * test_execute_mov_in_registro_1byte — MOV_IN AX con SI=0.
 *   Stub responde con 1 byte = 0xAB.
 *   Verifica que ctx->ax == 0xAB tras la ejecución.
 */
static int test_execute_mov_in_registro_1byte(void){
    int fds[2];
    if (socketpair(AF_UNIX, SOCK_STREAM, 0, fds) != 0){
        perror("socketpair"); return 1;
    }
    pid_t child = fork();
    if (child < 0){ perror("fork"); close(fds[0]); close(fds[1]); return 1; }
    if (child == 0){
        close(fds[0]);
        /* Recibir OP_LEER_FISICO, responder con 1 byte */
        t_paquete *req = recibir_paquete(fds[1]);
        if (req == NULL || req->codigo_operacion != OP_LEER_FISICO){
            if (req) paquete_destruir(req);
            _exit(75);
        }
        uint32_t dl = buffer_leer_uint32(req->buffer);
        uint32_t tm = buffer_leer_uint32(req->buffer);
        paquete_destruir(req);
        if (dl != 0 || tm != 1) _exit(76);
        t_buffer *rb = buffer_crear(1);
        buffer_agregar_uint8(rb, 0xAB);
        t_paquete *resp = paquete_crear(OP_LEER_FISICO_OK, rb);
        enviar_paquete(resp, fds[1]);
        paquete_destruir(resp);
        _exit(0);
    }
    close(fds[1]);

    uint32_t saved_sms = segment_max_size;
    segment_max_size = 256;

    t_cpu_context *ctx = contexto_crear();
    t_segmento *s = malloc(sizeof(t_segmento));
    s->id = 0; s->base = 0; s->limite = 64;
    list_add(ctx->tabla_segmentos, s);
    ctx->si = 0;
    contexto_actual       = ctx;
    pid_actual            = 401;
    pc_modificado         = false;
    debe_devolver_control = false;

    agregar_stick_test(0, 256, 0, fds[0]);

    t_instruccion *instr = decode_instruccion("MOV_IN AX");
    ejecutor_t ej = obtener_ejecutor(instr->opcode);
    ej(instr);

    int err = 0;
    if (ctx->ax != 0xAB){
        char buf[64];
        snprintf(buf, sizeof(buf),
                 "MOV_IN AX: esperado 0xAB, obtenido 0x%X", ctx->ax);
        fail(buf);
        err = 1;
    }

    int st = 0;
    waitpid(child, &st, 0);
    if (!WIFEXITED(st) || WEXITSTATUS(st) != 0){
        fail("MOV_IN AX stub terminó con error");
        err = 1;
    }

    instruccion_destruir(instr);
    contexto_destruir(ctx);
    contexto_actual = NULL;
    limpiar_lista_sticks_test();
    close(fds[0]);
    segment_max_size = saved_sms;
    return err;
}

/*
 * test_execute_mov_out_registro_4bytes — MOV_OUT EBX con DI=0, EBX=0xDEAD1234.
 *   El stub verifica que recibe OP_ESCRIBIR_FISICO con dir_local=0, tam=4,
 *   datos=0xDEAD1234 y responde OK.
 */
static int test_execute_mov_out_registro_4bytes(void){
    int fds[2];
    if (socketpair(AF_UNIX, SOCK_STREAM, 0, fds) != 0){
        perror("socketpair"); return 1;
    }
    pid_t child = fork();
    if (child < 0){ perror("fork"); close(fds[0]); close(fds[1]); return 1; }
    if (child == 0){
        close(fds[0]);
        stub_escribir_fisico(fds[1], 0, 4, 0xDEAD1234u);
    }
    close(fds[1]);

    uint32_t saved_sms = segment_max_size;
    segment_max_size = 256;

    t_cpu_context *ctx = contexto_crear();
    t_segmento *s = malloc(sizeof(t_segmento));
    s->id = 0; s->base = 0; s->limite = 64;
    list_add(ctx->tabla_segmentos, s);
    ctx->di  = 0;           /* dir_logica DI=0 → dir_fisica=0 */
    ctx->ebx = 0xDEAD1234u;
    contexto_actual       = ctx;
    pid_actual            = 402;
    pc_modificado         = false;
    debe_devolver_control = false;

    agregar_stick_test(0, 256, 0, fds[0]);

    t_instruccion *instr = decode_instruccion("MOV_OUT EBX");
    ejecutor_t ej = obtener_ejecutor(instr->opcode);
    ej(instr);

    int err = 0;

    int st = 0;
    waitpid(child, &st, 0);
    if (!WIFEXITED(st) || WEXITSTATUS(st) != 0){
        char buf[64];
        snprintf(buf, sizeof(buf), "MOV_OUT EBX stub exit=%d — datos escritos incorrectos",
                 WIFEXITED(st) ? WEXITSTATUS(st) : -1);
        fail(buf);
        err = 1;
    }

    instruccion_destruir(instr);
    contexto_destruir(ctx);
    contexto_actual = NULL;
    limpiar_lista_sticks_test();
    close(fds[0]);
    segment_max_size = saved_sms;
    return err;
}

/* ===================================================================
 *  CP3 — COPY_MEM con un solo Memory Stick
 * =================================================================== */

/*
 * stub_copy_mem — hijo: responde OP_LEER_FISICO(dir=0, tam=4) con valor_origen,
 *   luego verifica OP_ESCRIBIR_FISICO(dir=8, tam=4, datos=valor_origen) y responde OK.
 *
 * Layout esperado:
 *   SI=0 → seg=0, desp=0 → dir_fisica_origen=0
 *   DI=8 → seg=0, desp=8 → dir_fisica_destino=8
 */
static void stub_copy_mem(int peer, uint32_t valor_origen){
    /* 1. Lectura del origen */
    t_paquete *r1 = recibir_paquete(peer);
    if (r1 == NULL || r1->codigo_operacion != OP_LEER_FISICO){ _exit(77); }
    uint32_t dl1 = buffer_leer_uint32(r1->buffer);
    uint32_t tm1 = buffer_leer_uint32(r1->buffer);
    paquete_destruir(r1);
    if (dl1 != 0 || tm1 != 4) _exit(78);

    t_buffer *rb1 = buffer_crear(4);
    buffer_agregar(rb1, &valor_origen, 4);
    t_paquete *resp1 = paquete_crear(OP_LEER_FISICO_OK, rb1);
    enviar_paquete(resp1, peer);
    paquete_destruir(resp1);

    /* 2. Escritura del destino */
    t_paquete *r2 = recibir_paquete(peer);
    if (r2 == NULL || r2->codigo_operacion != OP_ESCRIBIR_FISICO){ _exit(79); }
    uint32_t dl2 = buffer_leer_uint32(r2->buffer);
    uint32_t tm2 = buffer_leer_uint32(r2->buffer);
    uint32_t recibido = 0;
    buffer_leer(r2->buffer, &recibido, 4);
    paquete_destruir(r2);
    if (dl2 != 8 || tm2 != 4 || recibido != valor_origen) _exit(79);

    t_buffer *rb2 = buffer_crear(sizeof(uint32_t));
    buffer_agregar_uint32(rb2, 0u);
    t_paquete *resp2 = paquete_crear(OP_ESCRIBIR_FISICO_OK, rb2);
    enviar_paquete(resp2, peer);
    paquete_destruir(resp2);
    _exit(0);
}

/*
 * test_execute_copy_mem_mismo_stick — copia ECX=4 bytes de SI=0 a DI=8,
 *   ambas direcciones en el segmento 0 (base=0, limite=64) dentro del mismo stick.
 */
static int test_execute_copy_mem_mismo_stick(void){
    int fds[2];
    if (socketpair(AF_UNIX, SOCK_STREAM, 0, fds) != 0){
        perror("socketpair"); return 1;
    }

    uint32_t valor_origen = 0xC0FFEE00u;

    pid_t child = fork();
    if (child < 0){ perror("fork"); close(fds[0]); close(fds[1]); return 1; }
    if (child == 0){
        close(fds[0]);
        stub_copy_mem(fds[1], valor_origen);
    }
    close(fds[1]);

    uint32_t saved_sms = segment_max_size;
    segment_max_size = 256;

    t_cpu_context *ctx = contexto_crear();
    t_segmento *s = malloc(sizeof(t_segmento));
    s->id = 0; s->base = 0; s->limite = 64;
    list_add(ctx->tabla_segmentos, s);
    ctx->si  = 0;  /* fuente: dir_fisica=0 */
    ctx->di  = 8;  /* destino: dir_fisica=8 */
    ctx->ecx = 4;  /* tamaño: 4 bytes */
    contexto_actual       = ctx;
    pid_actual            = 403;
    pc_modificado         = false;
    debe_devolver_control = false;

    agregar_stick_test(0, 256, 0, fds[0]);

    t_instruccion *instr = decode_instruccion("COPY_MEM ECX");
    ejecutor_t ej = obtener_ejecutor(instr->opcode);
    ej(instr);

    int err = 0;
    if (debe_devolver_control){
        fail("COPY_MEM válido no debería marcar debe_devolver_control");
        err = 1;
    }

    int st = 0;
    waitpid(child, &st, 0);
    if (!WIFEXITED(st) || WEXITSTATUS(st) != 0){
        char buf[64];
        snprintf(buf, sizeof(buf), "COPY_MEM stub exit=%d",
                 WIFEXITED(st) ? WEXITSTATUS(st) : -1);
        fail(buf);
        err = 1;
    }

    instruccion_destruir(instr);
    contexto_destruir(ctx);
    contexto_actual = NULL;
    limpiar_lista_sticks_test();
    close(fds[0]);
    segment_max_size = saved_sms;
    return err;
}

/* ===================================================================
 *  CP3 — Split multi-stick: mmu_leer_fisico y mmu_escribir_fisico
 * =================================================================== */

/*
 * Escenario:
 *   stick0: base_global=0, tamanio=4  → dir_fisica 0..3
 *   stick1: base_global=4, tamanio=8  → dir_fisica 4..11
 *
 * mmu_leer_fisico(2, 6, buf):
 *   → stick0: dir_local=2, tam=2   (bytes en 2..3 del stick0)
 *   → stick1: dir_local=0, tam=4   (bytes en 4..7, desde offset 0 en stick1)
 *   Resultado: {0x01,0x02,0x03,0x04,0x05,0x06}
 */
static void stub_split_leer(int peer0, int peer1){
    t_paquete *r0 = recibir_paquete(peer0);
    if (r0 == NULL || r0->codigo_operacion != OP_LEER_FISICO){ _exit(85); }
    uint32_t dl0 = buffer_leer_uint32(r0->buffer);
    uint32_t tm0 = buffer_leer_uint32(r0->buffer);
    paquete_destruir(r0);
    if (dl0 != 2 || tm0 != 2) _exit(86);

    uint8_t data0[2] = {0x01, 0x02};
    t_buffer *b0 = buffer_crear(2);
    buffer_agregar(b0, data0, 2);
    t_paquete *rsp0 = paquete_crear(OP_LEER_FISICO_OK, b0);
    enviar_paquete(rsp0, peer0);
    paquete_destruir(rsp0);

    t_paquete *r1 = recibir_paquete(peer1);
    if (r1 == NULL || r1->codigo_operacion != OP_LEER_FISICO){ _exit(87); }
    uint32_t dl1 = buffer_leer_uint32(r1->buffer);
    uint32_t tm1 = buffer_leer_uint32(r1->buffer);
    paquete_destruir(r1);
    if (dl1 != 0 || tm1 != 4) _exit(88);

    uint8_t data1[4] = {0x03, 0x04, 0x05, 0x06};
    t_buffer *b1 = buffer_crear(4);
    buffer_agregar(b1, data1, 4);
    t_paquete *rsp1 = paquete_crear(OP_LEER_FISICO_OK, b1);
    enviar_paquete(rsp1, peer1);
    paquete_destruir(rsp1);
    _exit(0);
}

static int test_mmu_leer_fisico_split_dos_sticks(void){
    int fds0[2], fds1[2];
    if (socketpair(AF_UNIX, SOCK_STREAM, 0, fds0) != 0
        || socketpair(AF_UNIX, SOCK_STREAM, 0, fds1) != 0){
        perror("socketpair"); return 1;
    }

    pid_t child = fork();
    if (child < 0){
        perror("fork");
        close(fds0[0]); close(fds0[1]);
        close(fds1[0]); close(fds1[1]);
        return 1;
    }
    if (child == 0){
        close(fds0[0]); close(fds1[0]);
        stub_split_leer(fds0[1], fds1[1]);
    }
    close(fds0[1]);
    close(fds1[1]);

    agregar_stick_test(0, 4, 0, fds0[0]);
    agregar_stick_test(1, 8, 4, fds1[0]);

    uint8_t datos[6] = {0};
    bool r = mmu_leer_fisico(2, 6, datos);

    int err = 0;
    if (!r){
        fail("mmu_leer_fisico split: debería retornar true");
        err = 1;
    }
    uint8_t esp[6] = {0x01, 0x02, 0x03, 0x04, 0x05, 0x06};
    if (memcmp(datos, esp, 6) != 0){
        char buf[128];
        snprintf(buf, sizeof(buf),
                 "mmu_leer_fisico split: bytes [%02X %02X %02X %02X %02X %02X]"
                 " esperados [01 02 03 04 05 06]",
                 datos[0], datos[1], datos[2], datos[3], datos[4], datos[5]);
        fail(buf);
        err = 1;
    }

    int st = 0;
    waitpid(child, &st, 0);
    if (!WIFEXITED(st) || WEXITSTATUS(st) != 0){
        char buf[64];
        snprintf(buf, sizeof(buf), "split leer stub exit=%d",
                 WIFEXITED(st) ? WEXITSTATUS(st) : -1);
        fail(buf);
        err = 1;
    }

    limpiar_lista_sticks_test();
    close(fds0[0]); close(fds1[0]);
    return err;
}

/*
 * mmu_escribir_fisico(2, 4, {0xAA,0xBB,0xCC,0xDD}):
 *   → stick0: dir_local=2, tam=2, data={0xAA,0xBB}
 *   → stick1: dir_local=0, tam=2, data={0xCC,0xDD}
 */
static void stub_split_escribir(int peer0, int peer1){
    t_paquete *r0 = recibir_paquete(peer0);
    if (r0 == NULL || r0->codigo_operacion != OP_ESCRIBIR_FISICO){ _exit(89); }
    uint32_t dl0 = buffer_leer_uint32(r0->buffer);
    uint32_t tm0 = buffer_leer_uint32(r0->buffer);
    uint8_t  d0[2]; buffer_leer(r0->buffer, d0, 2);
    paquete_destruir(r0);
    if (dl0 != 2 || tm0 != 2 || d0[0] != 0xAA || d0[1] != 0xBB) _exit(90);
    t_buffer *b0 = buffer_crear(sizeof(uint32_t));
    buffer_agregar_uint32(b0, 0u);
    t_paquete *rsp0 = paquete_crear(OP_ESCRIBIR_FISICO_OK, b0);
    enviar_paquete(rsp0, peer0);
    paquete_destruir(rsp0);

    t_paquete *r1 = recibir_paquete(peer1);
    if (r1 == NULL || r1->codigo_operacion != OP_ESCRIBIR_FISICO){ _exit(91); }
    uint32_t dl1 = buffer_leer_uint32(r1->buffer);
    uint32_t tm1 = buffer_leer_uint32(r1->buffer);
    uint8_t  d1[2]; buffer_leer(r1->buffer, d1, 2);
    paquete_destruir(r1);
    if (dl1 != 0 || tm1 != 2 || d1[0] != 0xCC || d1[1] != 0xDD) _exit(92);
    t_buffer *b1 = buffer_crear(sizeof(uint32_t));
    buffer_agregar_uint32(b1, 0u);
    t_paquete *rsp1 = paquete_crear(OP_ESCRIBIR_FISICO_OK, b1);
    enviar_paquete(rsp1, peer1);
    paquete_destruir(rsp1);
    _exit(0);
}

static int test_mmu_escribir_fisico_split_dos_sticks(void){
    int fds0[2], fds1[2];
    if (socketpair(AF_UNIX, SOCK_STREAM, 0, fds0) != 0
        || socketpair(AF_UNIX, SOCK_STREAM, 0, fds1) != 0){
        perror("socketpair"); return 1;
    }

    pid_t child = fork();
    if (child < 0){
        perror("fork");
        close(fds0[0]); close(fds0[1]);
        close(fds1[0]); close(fds1[1]);
        return 1;
    }
    if (child == 0){
        close(fds0[0]); close(fds1[0]);
        stub_split_escribir(fds0[1], fds1[1]);
    }
    close(fds0[1]);
    close(fds1[1]);

    agregar_stick_test(0, 4, 0, fds0[0]);
    agregar_stick_test(1, 8, 4, fds1[0]);

    uint8_t datos[4] = {0xAA, 0xBB, 0xCC, 0xDD};
    bool r = mmu_escribir_fisico(2, 4, datos);

    int err = 0;
    if (!r){
        fail("mmu_escribir_fisico split: debería retornar true");
        err = 1;
    }

    int st = 0;
    waitpid(child, &st, 0);
    if (!WIFEXITED(st) || WEXITSTATUS(st) != 0){
        char buf[64];
        snprintf(buf, sizeof(buf), "split escribir stub exit=%d",
                 WIFEXITED(st) ? WEXITSTATUS(st) : -1);
        fail(buf);
        err = 1;
    }

    limpiar_lista_sticks_test();
    close(fds0[0]); close(fds1[0]);
    return err;
}

/* ===================================================================
 *  CP3 — Hot-plug: recibir_paquete_memory + procesar_nuevo_stick (D-03)
 * =================================================================== */

/*
 * test_recibir_paquete_memory_paquete_normal — sin OP_NUEVO_STICK intercalado,
 *   el wrapper debe retornar el paquete directamente sin procesar nada.
 */
static int test_recibir_paquete_memory_paquete_normal(void){
    int fds[2];
    if (socketpair(AF_UNIX, SOCK_STREAM, 0, fds) != 0){
        perror("socketpair"); return 1;
    }
    fd_memory = fds[0];

    const char *texto = "NOOP";
    uint32_t    len   = (uint32_t) strlen(texto);
    t_buffer   *buf   = buffer_crear(sizeof(uint32_t) + len);
    buffer_agregar_string(buf, len, (char *) texto);
    t_paquete  *paq   = paquete_crear(OP_OBTENER_INSTRUCCION, buf);
    enviar_paquete(paq, fds[1]);
    paquete_destruir(paq);

    t_paquete *recibido = recibir_paquete_memory();

    int err = 0;
    if (recibido == NULL){
        fail("recibir_paquete_memory: devolvió NULL para paquete normal");
        err = 1;
    } else {
        if (recibido->codigo_operacion != OP_OBTENER_INSTRUCCION){
            fail("recibir_paquete_memory: opcode incorrecto para paquete normal");
            err = 1;
        }
        paquete_destruir(recibido);
    }

    close(fds[0]); close(fds[1]);
    fd_memory = -1;
    return err;
}

/*
 * test_recibir_paquete_memory_hotplug_intercalado — el stub envía primero
 *   OP_NUEVO_STICK (IP con puerto 1 → conexión falla, no fatal) y luego
 *   OP_OBTENER_INSTRUCCION. El wrapper debe:
 *     1. Procesar el OP_NUEVO_STICK transparentemente.
 *     2. Incrementar espacio_fisico_total += tamanio del stick.
 *     3. Retornar el OP_OBTENER_INSTRUCCION al caller.
 */
static int test_recibir_paquete_memory_hotplug_intercalado(void){
    int fds[2];
    if (socketpair(AF_UNIX, SOCK_STREAM, 0, fds) != 0){
        perror("socketpair"); return 1;
    }
    fd_memory = fds[0];

    uint32_t saved_espacio = espacio_fisico_total;
    espacio_fisico_total = 0;

    /* OP_NUEVO_STICK: stick_id=7, tamanio=128, puerto=1 (sin servidor → falla) */
    {
        const char *ip     = "127.0.0.1";
        const char *puerto = "1";
        uint32_t bsz = sizeof(uint32_t) * 2
                      + sizeof(uint32_t) + strlen(ip)
                      + sizeof(uint32_t) + strlen(puerto);
        t_buffer *nb = buffer_crear(bsz);
        buffer_agregar_uint32(nb, 7u);
        buffer_agregar_uint32(nb, 128u);
        buffer_agregar_string(nb, strlen(ip),     (char *) ip);
        buffer_agregar_string(nb, strlen(puerto), (char *) puerto);
        t_paquete *np = paquete_crear(OP_NUEVO_STICK, nb);
        enviar_paquete(np, fds[1]);
        paquete_destruir(np);
    }

    /* OP_OBTENER_INSTRUCCION normal */
    {
        const char *texto = "SET EAX 99";
        uint32_t    len   = (uint32_t) strlen(texto);
        t_buffer   *b     = buffer_crear(sizeof(uint32_t) + len);
        buffer_agregar_string(b, len, (char *) texto);
        t_paquete  *p     = paquete_crear(OP_OBTENER_INSTRUCCION, b);
        enviar_paquete(p, fds[1]);
        paquete_destruir(p);
    }

    t_paquete *resultado = recibir_paquete_memory();

    int err = 0;
    if (resultado == NULL){
        fail("hotplug intercalado: recibir_paquete_memory devolvió NULL");
        err = 1;
    } else {
        if (resultado->codigo_operacion != OP_OBTENER_INSTRUCCION){
            char buf[64];
            snprintf(buf, sizeof(buf),
                     "hotplug intercalado: opcode=%d (esperado %d)",
                     resultado->codigo_operacion, OP_OBTENER_INSTRUCCION);
            fail(buf);
            err = 1;
        }
        paquete_destruir(resultado);
    }

    if (espacio_fisico_total != 128u){
        char buf[64];
        snprintf(buf, sizeof(buf),
                 "hotplug intercalado: espacio_fisico_total=%u (esperado 128)",
                 espacio_fisico_total);
        fail(buf);
        err = 1;
    }

    limpiar_lista_sticks_test();
    close(fds[0]); close(fds[1]);
    fd_memory = -1;
    espacio_fisico_total = saved_espacio;
    return err;
}

/*
 * test_procesar_nuevo_stick_fallido_actualiza_espacio — incluso cuando la
 *   conexión al nuevo stick falla, espacio_fisico_total debe incrementar en
 *   el tamaño del stick para preservar la coherencia del espacio de
 *   direcciones (D-03).
 *
 * El paquete se pasa por un socketpair para que el buffer sea deserializado
 * por recibir_paquete (offset=0), replicando exactamente el flujo de producción.
 */
static int test_procesar_nuevo_stick_fallido_actualiza_espacio(void){
    /* Construir y serializar el OP_NUEVO_STICK a través de socketpair */
    int fds[2];
    if (socketpair(AF_UNIX, SOCK_STREAM, 0, fds) != 0){
        perror("socketpair"); return 1;
    }

    const char *ip     = "127.0.0.1";
    const char *puerto = "1";
    {
        uint32_t bsz = sizeof(uint32_t) * 2
                      + sizeof(uint32_t) + strlen(ip)
                      + sizeof(uint32_t) + strlen(puerto);
        t_buffer *nb = buffer_crear(bsz);
        buffer_agregar_uint32(nb, 10u);
        buffer_agregar_uint32(nb, 200u);
        buffer_agregar_string(nb, strlen(ip),     (char *) ip);
        buffer_agregar_string(nb, strlen(puerto), (char *) puerto);
        t_paquete *paq = paquete_crear(OP_NUEVO_STICK, nb);
        enviar_paquete(paq, fds[1]);
        paquete_destruir(paq);
        close(fds[1]);
    }

    /* Recibir con recibir_paquete: el buffer queda con offset=0 */
    t_paquete *paq_recv = recibir_paquete(fds[0]);
    close(fds[0]);
    if (paq_recv == NULL){
        fail("test_procesar_nuevo_stick: recibir_paquete devolvió NULL");
        return 1;
    }

    uint32_t saved_espacio = espacio_fisico_total;
    espacio_fisico_total = 500u;
    int lista_antes = list_size(lista_sticks);

    procesar_nuevo_stick(paq_recv);
    paquete_destruir(paq_recv);

    int err = 0;
    if (espacio_fisico_total != 700u){
        char buf[96];
        snprintf(buf, sizeof(buf),
                 "procesar_nuevo_stick falla: espacio_fisico_total=%u (esp 700)",
                 espacio_fisico_total);
        fail(buf);
        err = 1;
    }
    if (list_size(lista_sticks) != lista_antes){
        fail("stick con conexión fallida no debe agregarse a lista_sticks");
        err = 1;
    }

    espacio_fisico_total = saved_espacio;
    return err;
}

/* Macro para ejecutar un test y reportar resultado */
#define RUN_TEST(fn) do { \
    int _r = fn(); \
    if (_r == 0) test_ok(#fn); \
    printf("  %-55s %s\n", #fn, _r == 0 ? "OK" : "FAIL"); \
} while (0)

int main(void){
    failures = 0;
    passed   = 0;

    inicializar_configuracion(CONFIG_PATH);
    inicializar_globals("test");

    printf("\n=== CPU Checkpoint 2 + 3 — Test Suite ===\n\n");

    printf("[Decode]\n");
    RUN_TEST(test_decode_set);
    RUN_TEST(test_decode_noop);
    RUN_TEST(test_decode_invalid);
    RUN_TEST(test_decode_all_opcodes);
    RUN_TEST(test_decode_empty);

    printf("\n[Registros]\n");
    RUN_TEST(test_registro_leer_escribir_todos);
    RUN_TEST(test_registro_truncacion_1byte);
    RUN_TEST(test_registro_invalido);
    RUN_TEST(test_pc_modificado_al_escribir_pc);

    printf("\n[Execute — locales]\n");
    RUN_TEST(test_execute_set);
    RUN_TEST(test_execute_set_registro_1byte);
    RUN_TEST(test_execute_sum);
    RUN_TEST(test_execute_sub);
    RUN_TEST(test_execute_sub_underflow_uint8);
    RUN_TEST(test_execute_noop);
    RUN_TEST(test_execute_jnz_tomado);
    RUN_TEST(test_execute_jnz_no_tomado);

    printf("\n[Execute — syscalls]\n");
    RUN_TEST(test_execute_syscall_mutex_create);
    RUN_TEST(test_execute_syscall_sleep);
    RUN_TEST(test_execute_exit);
    RUN_TEST(test_execute_init_proc_wrong_params);
    RUN_TEST(test_execute_stdout_stdin_resuelven_registros_en_payload);

    printf("\n[Fetch + obtener_contexto]\n");
    RUN_TEST(test_fetch_instruccion);
    RUN_TEST(test_obtener_contexto);

    printf("\n[Check Interrupt]\n");
    RUN_TEST(test_check_interrupt);
    RUN_TEST(test_check_interrupt_wrong_pid_discarded);
    RUN_TEST(test_check_interrupt_no_data);

    printf("\n[Serialización contexto]\n");
    RUN_TEST(test_actualizar_contexto_formato);

    printf("\n[Pipeline integrado]\n");
    RUN_TEST(test_pipeline_mini_programa);
    RUN_TEST(test_pipeline_jnz_loop);
    RUN_TEST(test_pipeline_syscall_pc_incrementado);

    printf("\n[CP3 — MMU Traducción]\n");
    RUN_TEST(test_mmu_translate_basico);
    RUN_TEST(test_mmu_translate_seg_max_size_cero);

    printf("\n[CP3 — MMU buscar_segmento y hay_segfault]\n");
    RUN_TEST(test_mmu_buscar_segmento);
    RUN_TEST(test_mmu_hay_segfault);

    printf("\n[CP3 — MMU validar_acceso]\n");
    RUN_TEST(test_mmu_validar_acceso_segmento_inexistente);
    RUN_TEST(test_mmu_validar_acceso_excede_limite);
    RUN_TEST(test_mmu_validar_acceso_valido);
    RUN_TEST(test_mmu_obtener_dir_fisica_valida);

    printf("\n[CP3 — MOV_IN]\n");
    RUN_TEST(test_execute_mov_in_registro_4bytes);
    RUN_TEST(test_execute_mov_in_registro_1byte);

    printf("\n[CP3 — MOV_OUT]\n");
    RUN_TEST(test_execute_mov_out_registro_4bytes);

    printf("\n[CP3 — COPY_MEM]\n");
    RUN_TEST(test_execute_copy_mem_mismo_stick);

    printf("\n[CP3 — Split multi-stick]\n");
    RUN_TEST(test_mmu_leer_fisico_split_dos_sticks);
    RUN_TEST(test_mmu_escribir_fisico_split_dos_sticks);

    printf("\n[CP3 — Hot-plug de Memory Sticks (D-03)]\n");
    RUN_TEST(test_recibir_paquete_memory_paquete_normal);
    RUN_TEST(test_recibir_paquete_memory_hotplug_intercalado);
    RUN_TEST(test_procesar_nuevo_stick_fallido_actualiza_espacio);

    liberar_globals();
    liberar_configuracion();

    printf("\n=== Resultado: %d passed, %d failed ===\n\n",
           passed, failures);

    return failures == 0 ? 0 : 1;
}
