#include "execute.h"
#include "contexto.h"
#include "globals.h"
#include "memoria_contexto.h"
#include "mmu.h"

#include <commons/string.h>
#include <conexion.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* 
 * join_parametros — devuelve un string en heap con los parámetros de la
 *                   instrucción separados por espacios (formato PARAMETROS
 *                   del log obligatorio). Si no hay parámetros, devuelve "".
 *                   El caller debe liberar con free().
 */
static char * join_parametros(t_instruccion *instr){
    if (instr->cantidad_parametros == 0){
        return string_new();
    }
    char *resultado = string_new();
    for (uint32_t i = 0; i < instr->cantidad_parametros; i++){
        if (i > 0){
            string_append(&resultado, " ");
        }
        string_append(&resultado, instr->parametros[i]);
    }
    return resultado;
}

/* 
 * cpu_log_instruccion_ejecutada — emite el log INFO del SDD §6.
 * Recibe: instr — instrucción decodificada; usa `pid_actual` (D-15).
 * Retorna: void.
 * Efecto: un único `log_info` con formato exacto requerido.
 */
void cpu_log_instruccion_ejecutada(t_instruccion *instr){
    char *params = join_parametros(instr);
    log_info(logger, "## PID: %u - Ejecutando: %s - %s",
             pid_actual, opcode_to_string(instr->opcode), params);
    free(params);
}

/* 
 * parsear_uint32 — convierte un string a uint32_t. En caso de entrada
 *                  inválida logea log_error y retorna 0.
 */
static uint32_t parsear_uint32(const char *s){
    char *fin = NULL;
    unsigned long valor = strtoul(s, &fin, 10);
    if (fin == s || *fin != '\0'){
        log_error(logger, "Valor numérico inválido: \"%s\"", s);
        return 0;
    }
    return (uint32_t) valor;
}

/* 
 *                       INSTRUCCIONES LOCALES (SDD §4.3.1)
 */

/* NOOP — No hace nada. Solo consume el tiempo del ciclo. */
void ejecutar_noop(t_instruccion *instr){
    cpu_log_instruccion_ejecutada(instr);
}

/* SET Reg Valor — Asigna el valor numérico al registro indicado. */
void ejecutar_set(t_instruccion *instr){
    cpu_log_instruccion_ejecutada(instr);
    if (instr->cantidad_parametros < 2){
        log_error(logger, "SET requiere 2 parámetros (recibidos: %u)",
                  instr->cantidad_parametros);
        return;
    }
    if (instr->cantidad_parametros > 2){
        log_warning(logger,
                    "SET: se esperaban 2 parámetros pero se recibieron %u — "
                    "parámetros extra serán ignorados",
                    instr->cantidad_parametros);
    }
    const char *reg    = instr->parametros[0];
    uint32_t    valor  = parsear_uint32(instr->parametros[1]);

    if (!registro_escribir(contexto_actual, reg, valor)){
        log_error(logger, "SET: registro desconocido \"%s\"", reg);
    }
}

/* SUM Dest Orig — Dest = Dest + Orig. Ambos son registros. */
void ejecutar_sum(t_instruccion *instr){
    cpu_log_instruccion_ejecutada(instr);
    if (instr->cantidad_parametros < 2){
        log_error(logger, "SUM requiere 2 parámetros (recibidos: %u)",
                  instr->cantidad_parametros);
        return;
    }
    const char *dest = instr->parametros[0];
    const char *orig = instr->parametros[1];

    uint32_t valor_dest = 0, valor_orig = 0;
    if (!registro_leer(contexto_actual, dest, &valor_dest)){
        log_error(logger, "SUM: registro destino desconocido \"%s\"", dest);
        return;
    }
    if (!registro_leer(contexto_actual, orig, &valor_orig)){
        log_error(logger, "SUM: registro origen desconocido \"%s\"", orig);
        return;
    }
    registro_escribir(contexto_actual, dest, valor_dest + valor_orig);
}

/* SUB Dest Orig — Dest = Dest - Orig. Ambos son registros. */
void ejecutar_sub(t_instruccion *instr){
    cpu_log_instruccion_ejecutada(instr);
    if (instr->cantidad_parametros < 2){
        log_error(logger, "SUB requiere 2 parámetros (recibidos: %u)",
                  instr->cantidad_parametros);
        return;
    }
    const char *dest = instr->parametros[0];
    const char *orig = instr->parametros[1];

    uint32_t valor_dest = 0, valor_orig = 0;
    if (!registro_leer(contexto_actual, dest, &valor_dest)){
        log_error(logger, "SUB: registro destino desconocido \"%s\"", dest);
        return;
    }
    if (!registro_leer(contexto_actual, orig, &valor_orig)){
        log_error(logger, "SUB: registro origen desconocido \"%s\"", orig);
        return;
    }
    registro_escribir(contexto_actual, dest, valor_dest - valor_orig);
}

/* JNZ Reg Instruccion — Si Reg != 0, PC = Instruccion (omite incremento
 *                       automático setando pc_modificado = true). */
void ejecutar_jnz(t_instruccion *instr){
    cpu_log_instruccion_ejecutada(instr);
    if (instr->cantidad_parametros < 2){
        log_error(logger, "JNZ requiere 2 parámetros (recibidos: %u)",
                  instr->cantidad_parametros);
        return;
    }
    const char *reg         = instr->parametros[0];
    uint32_t    instruccion = parsear_uint32(instr->parametros[1]);

    uint32_t valor = 0;
    if (!registro_leer(contexto_actual, reg, &valor)){
        log_error(logger, "JNZ: registro desconocido \"%s\"", reg);
        return;
    }

    if (valor != 0){
        contexto_actual->pc = instruccion;
        pc_modificado       = true;
    }
}

/*
 * MOV_IN (Registro Datos) — Lee el valor de memoria en la dirección lógica
 *                           contenida en SI y lo almacena en el Registro Datos.
 *                           Tamaño de la operación: ancho del registro destino.
 *                           Requiere MMU (traducción lógica→física + SEG_FAULT).
 *
 * SDD §4.3.1, Enunciado §CPU Execute.
 */
void ejecutar_mov_in(t_instruccion *instr)
{
    cpu_log_instruccion_ejecutada(instr);
    if (instr->cantidad_parametros < 1)
    {
        log_error(logger, "MOV_IN requiere 1 parámetro (recibidos: %u)",
                  instr->cantidad_parametros);
        return;
    }

    const char *reg = instr->parametros[0];

    uint32_t tamanio = registro_tamanio(reg);
    if (tamanio == 0)
    {
        log_error(logger, "MOV_IN: registro desconocido \"%s\"", reg);
        return;
    }

    uint32_t dir_logica = contexto_actual->si;

    uint32_t dir_fisica = 0;
    if (!mmu_obtener_direccion_fisica(dir_logica, tamanio, &dir_fisica))
    {
        return;
    }

    uint32_t valor = 0;
    if (!mmu_leer_fisico(dir_fisica, tamanio, &valor))
    {
        log_error(logger, "MOV_IN: fallo al leer %u bytes desde dir_fisica %u",
                  tamanio, dir_fisica);
        return;
    }

    registro_escribir(contexto_actual, reg, valor);

    log_info(logger,
             "PID: %u - Acción: LEER - Dirección Física: %u - Valor: %u",
             pid_actual, dir_fisica, valor);
}

/*
 * MOV_OUT (Registro Datos) — Escribe el valor del Registro Datos en la dirección
 *                            física obtenida a partir de la dirección lógica
 *                            almacenada en DI.
 *                            Tamaño de la operación: ancho del registro origen.
 *                            Requiere MMU (traducción lógica→física + SEG_FAULT).
 *
 * SDD §4.3.1, Enunciado §CPU Execute.
 */
void ejecutar_mov_out(t_instruccion *instr)
{
    cpu_log_instruccion_ejecutada(instr);
    if (instr->cantidad_parametros < 1)
    {
        log_error(logger, "MOV_OUT requiere 1 parámetro (recibidos: %u)",
                  instr->cantidad_parametros);
        return;
    }

    const char *reg = instr->parametros[0];

    uint32_t tamanio = registro_tamanio(reg);
    if (tamanio == 0)
    {
        log_error(logger, "MOV_OUT: registro desconocido \"%s\"", reg);
        return;
    }

    uint32_t valor = 0;
    if (!registro_leer(contexto_actual, reg, &valor))
    {
        log_error(logger, "MOV_OUT: registro desconocido \"%s\"", reg);
        return;
    }

    uint32_t dir_logica = contexto_actual->di;

    uint32_t dir_fisica = 0;
    if (!mmu_obtener_direccion_fisica(dir_logica, tamanio, &dir_fisica))
    {
        return;
    }

    if (!mmu_escribir_fisico(dir_fisica, tamanio, &valor))
    {
        log_error(logger, "MOV_OUT: fallo al escribir %u bytes en dir_fisica %u",
                  tamanio, dir_fisica);
        return;
    }

    log_info(logger,
             "PID: %u - Acción: ESCRIBIR - Dirección Física: %u - Valor: %u",
             pid_actual, dir_fisica, valor);
}

/*
 * COPY_MEM (Registro Tamaño) — Copia la cantidad de bytes indicada por el valor
 *                               del Registro Tamaño desde la dirección lógica en
 *                               SI hacia la dirección lógica en DI.
 *                               Requiere MMU para ambas traducciones.
 *
 * Pasos:
 *   1. Leer tamaño desde el registro indicado.
 *   2. Validar ambas direcciones (SI → origen, DI → destino) con SEG_FAULT.
 *   3. Leer `tamanio` bytes desde la dirección física de origen.
 *   4. Escribir `tamanio` bytes en la dirección física de destino.
 *   5. Emitir logs obligatorios de LEER y ESCRIBIR (SDD §6).
 *
 * SDD §4.3.1, Enunciado §CPU Execute.
 */
void ejecutar_copy_mem(t_instruccion *instr)
{
    cpu_log_instruccion_ejecutada(instr);
    if (instr->cantidad_parametros < 1)
    {
        log_error(logger, "COPY_MEM requiere 1 parámetro (recibidos: %u)",
                  instr->cantidad_parametros);
        return;
    }

    const char *reg_tamanio = instr->parametros[0];

    uint32_t tamanio = 0;
    if (!registro_leer(contexto_actual, reg_tamanio, &tamanio))
    {
        log_error(logger, "COPY_MEM: registro desconocido \"%s\"", reg_tamanio);
        return;
    }

    if (tamanio == 0)
    {
        log_debug(logger, "COPY_MEM: tamaño 0 — no-op");
        return;
    }

    uint32_t dir_logica_origen  = contexto_actual->si;
    uint32_t dir_logica_destino = contexto_actual->di;

    uint32_t dir_fisica_origen = 0;
    if (!mmu_obtener_direccion_fisica(dir_logica_origen, tamanio, &dir_fisica_origen))
    {
        return;
    }

    uint32_t dir_fisica_destino = 0;
    if (!mmu_obtener_direccion_fisica(dir_logica_destino, tamanio, &dir_fisica_destino))
    {
        return;
    }

    void *buffer_datos = malloc(tamanio);
    if (buffer_datos == NULL)
    {
        log_error(logger, "COPY_MEM: no se pudo asignar %u bytes de buffer", tamanio);
        return;
    }

    if (!mmu_leer_fisico(dir_fisica_origen, tamanio, buffer_datos))
    {
        log_error(logger, "COPY_MEM: fallo al leer %u bytes desde dir_fisica %u",
                  tamanio, dir_fisica_origen);
        free(buffer_datos);
        return;
    }

    uint32_t valor_log = 0;
    memcpy(&valor_log, buffer_datos,
           (tamanio < sizeof(uint32_t)) ? tamanio : sizeof(uint32_t));

    log_info(logger,
             "PID: %u - Acción: LEER - Dirección Física: %u - Valor: %u",
             pid_actual, dir_fisica_origen, valor_log);

    if (!mmu_escribir_fisico(dir_fisica_destino, tamanio, buffer_datos))
    {
        log_error(logger, "COPY_MEM: fallo al escribir %u bytes en dir_fisica %u",
                  tamanio, dir_fisica_destino);
        free(buffer_datos);
        return;
    }

    log_info(logger,
             "PID: %u - Acción: ESCRIBIR - Dirección Física: %u - Valor: %u",
             pid_actual, dir_fisica_destino, valor_log);

    free(buffer_datos);
}

/* 
 *                            SYSCALLS (SDD §4.3.2)
 *
 * Formato uniforme OP_SYSCALL (DECISIÓN D-14):
 *   uint32_t pid
 *   uint32_t tipo_syscall
 *   uint32_t cantidad_parametros
 *   para cada parámetro: {uint32_t length, length bytes}
 */

/* 
 * enviar_syscall — construye el paquete OP_SYSCALL con los parámetros de la
 *                  instrucción tal como fueron parseados (strings sin
 *                  interpretar) y lo envía a fd_scheduler.
 *                  Setea debe_devolver_control = true.
 */
static void enviar_syscall_parametros(t_tipo_syscall tipo, uint32_t cantidad_parametros, const char **parametros){
    /*
     * SDD §4.3.2: persistir contexto antes de devolver control al Scheduler.
     * El PC guardado debe ser el de la instrucción siguiente a la syscall
     * (mismo efecto que el incremento post-Execute), por eso avanzamos aquí
     * si el opcode aún no modificó PC y anulamos el segundo incremento en main.
     */
    if (!pc_modificado){
        contexto_actual->pc += 1;
    }
    pc_modificado = true;
    actualizar_contexto(pid_actual, contexto_actual);

    /* Calcular el tamaño total del payload para reservar el buffer. */
    uint32_t size = sizeof(uint32_t) * 3; /* pid + tipo + cantidad_parametros */
    for (uint32_t i = 0; i < cantidad_parametros; i++){
        size += sizeof(uint32_t) + (uint32_t) strlen(parametros[i]);
    }

    t_buffer *buffer = buffer_crear(size);
    buffer_agregar_uint32(buffer, pid_actual);
    buffer_agregar_uint32(buffer, (uint32_t) tipo);
    buffer_agregar_uint32(buffer, cantidad_parametros);

    for (uint32_t i = 0; i < cantidad_parametros; i++){
        uint32_t length = (uint32_t) strlen(parametros[i]);
        buffer_agregar_string(buffer, length, (char *) parametros[i]);
    }

    t_paquete *paquete = paquete_crear(OP_SYSCALL, buffer);
    enviar_paquete(paquete, fd_scheduler);
    paquete_destruir(paquete);

    log_debug(logger, "Syscall enviada — tipo: %d, parámetros: %u",
              tipo, cantidad_parametros);

    debe_devolver_control = true;
}

static void enviar_syscall(t_tipo_syscall tipo, t_instruccion *instr){
    enviar_syscall_parametros(tipo, instr->cantidad_parametros, (const char **) instr->parametros);
}

static bool resolver_registro_a_string(const char *registro, char *destino, size_t destino_size){
    uint32_t valor = 0;
    if (!registro_leer(contexto_actual, registro, &valor)){
        log_error(logger, "Registro desconocido para syscall de IO: \"%s\"", registro);
        return false;
    }
    snprintf(destino, destino_size, "%u", valor);
    return true;
}

static void ejecutar_syscall_io_resuelta(t_tipo_syscall tipo, t_instruccion *instr){
    cpu_log_instruccion_ejecutada(instr);
    if (instr->cantidad_parametros != 2){
        log_error(logger, "%s requiere exactamente 2 parámetros (Registro Dirección, Registro Tamaño); recibidos: %u",
                  tipo == SYSCALL_STDOUT ? "STDOUT" : "STDIN",
                  instr->cantidad_parametros);
        return;
    }

    char direccion[16];
    char tamanio[16];
    if (!resolver_registro_a_string(instr->parametros[0], direccion, sizeof(direccion)) ||
        !resolver_registro_a_string(instr->parametros[1], tamanio, sizeof(tamanio))){
        return;
    }

    const char *parametros_resueltos[] = {direccion, tamanio};
    enviar_syscall_parametros(tipo, 2u, parametros_resueltos);
}

/* 
 * ejecutar_syscall_generica — todos los ejecutores de syscalls comparten
 *                             la misma lógica: loguear la ejecución y
 *                             delegar en enviar_syscall. Se deja un wrapper
 *                             por tipo para mantener una entrada por
 *                             opcode en la dispatch table.
 */
static void ejecutar_syscall_generica(t_tipo_syscall tipo, t_instruccion *instr){
    cpu_log_instruccion_ejecutada(instr);
    enviar_syscall(tipo, instr);
}

void ejecutar_mutex_create(t_instruccion *instr){
    ejecutar_syscall_generica(SYSCALL_MUTEX_CREATE, instr);
}

void ejecutar_mutex_lock(t_instruccion *instr){
    ejecutar_syscall_generica(SYSCALL_MUTEX_LOCK, instr);
}

void ejecutar_mutex_unlock(t_instruccion *instr){
    ejecutar_syscall_generica(SYSCALL_MUTEX_UNLOCK, instr);
}

void ejecutar_mem_alloc(t_instruccion *instr){
    ejecutar_syscall_generica(SYSCALL_MEM_ALLOC, instr);
}

void ejecutar_mem_free(t_instruccion *instr){
    ejecutar_syscall_generica(SYSCALL_MEM_FREE, instr);
}

void ejecutar_sleep(t_instruccion *instr){
    ejecutar_syscall_generica(SYSCALL_SLEEP, instr);
}

void ejecutar_stdout(t_instruccion *instr){
    ejecutar_syscall_io_resuelta(SYSCALL_STDOUT, instr);
}

void ejecutar_stdin(t_instruccion *instr){
    ejecutar_syscall_io_resuelta(SYSCALL_STDIN, instr);
}

void ejecutar_init_proc(t_instruccion *instr){
    if (instr->cantidad_parametros != 2){
        cpu_log_instruccion_ejecutada(instr);
        log_error(logger,
                  "INIT_PROC requiere exactamente 2 parámetros (Archivo, Prioridad); recibidos: %u",
                  instr->cantidad_parametros);
        return;
    }
    ejecutar_syscall_generica(SYSCALL_INIT_PROC, instr);
}

void ejecutar_exit(t_instruccion *instr){
    cpu_log_instruccion_ejecutada(instr);
    /*
     * EXIT: persistir contexto con PC en la instrucción EXIT (sin pre-incremento
     * de enviar_syscall). SDD §4.3.2: guardar en Memory; motivo SUCCESS al Scheduler.
     */
    actualizar_contexto(pid_actual, contexto_actual);
    enviar_proceso_finalizado_success(pid_actual);
    pc_modificado       = true;
    debe_devolver_control = true;
}
