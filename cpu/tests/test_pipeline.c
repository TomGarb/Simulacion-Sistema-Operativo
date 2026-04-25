/*
 * test_pipeline.c — pruebas de decode, execute, fetch e interrupt (Check Interrupt).
 *
 * Ejecutar desde el directorio cpu/: `make test-run` (usa tests/cpu_test.config).
 */

#include "../src/configuracion.h"
#include "../src/contexto.h"
#include "../src/decode.h"
#include "../src/execute.h"
#include "../src/fetch.h"
#include "../src/globals.h"
#include "../src/interrupt.h"
#include "../src/memoria_contexto.h"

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

static void fail(const char *msg){
    fprintf(stderr, "FAIL: %s\n", msg);
    failures++;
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

int main(void){
    failures = 0;

    inicializar_configuracion(CONFIG_PATH);
    inicializar_globals("test");

    failures += test_decode_set();
    failures += test_decode_noop();
    failures += test_decode_invalid();
    failures += test_execute_set();
    failures += test_fetch_instruccion();
    failures += test_obtener_contexto();
    failures += test_check_interrupt();
    failures += test_check_interrupt_wrong_pid_discarded();
    failures += test_execute_stdout_stdin_resuelven_registros_en_payload();

    liberar_globals();
    liberar_configuracion();

    if (failures == 0){
        printf("cpu tests (decode / execute / fetch / obtener_contexto / interrupt): OK\n");
        return 0;
    }
    printf("cpu tests: %d failure(s)\n", failures);
    return 1;
}
