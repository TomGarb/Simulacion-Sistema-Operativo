#include "mmu.h"
#include "globals.h"
#include "memoria_contexto.h"

#include <conexion.h>
#include <stdlib.h>
#include <string.h>

bool mmu_translate(uint32_t dir_logica, t_dir_logica_traducida *resultado){
    if (segment_max_size == 0){
        log_error(logger,
                  "mmu_translate: segment_max_size es 0 — no se puede traducir dir_logica %u",
                  dir_logica);
        return false;
    }

    resultado->num_segmento   = dir_logica / segment_max_size;
    resultado->desplazamiento = dir_logica % segment_max_size;

    log_debug(logger,
              "MMU translate: dir_logica=%u → segmento=%u, desplazamiento=%u (SEGMENT_MAX_SIZE=%u)",
              dir_logica, resultado->num_segmento, resultado->desplazamiento, segment_max_size);

    return true;
}

t_segmento *mmu_buscar_segmento(uint32_t num_segmento, t_list *tabla_segmentos){
    int n = list_size(tabla_segmentos);
    for (int i = 0; i < n; i++){
        t_segmento *seg = (t_segmento *) list_get(tabla_segmentos, i);
        if (seg->id == num_segmento){
            return seg;
        }
    }
    return NULL;
}

bool mmu_hay_segfault(uint32_t desplazamiento, uint32_t tamanio, t_segmento *segmento){
    return (desplazamiento + tamanio) > segmento->limite;
}

void mmu_notificar_segfault(uint32_t dir_logica, uint32_t tamanio){
    log_error(logger,
              "SEG_FAULT — PID: %u, dir_logica: %u, tamaño: %u",
              pid_actual, dir_logica, tamanio);

    actualizar_contexto(pid_actual, contexto_actual);
    enviar_proceso_finalizado_segfault(pid_actual);

    pc_modificado         = true;
    debe_devolver_control = true;
}

bool mmu_validar_acceso(uint32_t dir_logica, uint32_t tamanio){
    t_dir_logica_traducida traducida;
    if (!mmu_translate(dir_logica, &traducida)){
        mmu_notificar_segfault(dir_logica, tamanio);
        return false;
    }

    t_segmento *seg = mmu_buscar_segmento(traducida.num_segmento,
                                           contexto_actual->tabla_segmentos);
    if (seg == NULL){
        log_error(logger,
                  "SEG_FAULT — PID: %u, segmento %u no existe en la tabla",
                  pid_actual, traducida.num_segmento);
        mmu_notificar_segfault(dir_logica, tamanio);
        return false;
    }

    if (mmu_hay_segfault(traducida.desplazamiento, tamanio, seg)){
        log_error(logger,
                  "SEG_FAULT — PID: %u, segmento %u: desplazamiento(%u) + tamaño(%u) > límite(%u)",
                  pid_actual, traducida.num_segmento,
                  traducida.desplazamiento, tamanio, seg->limite);
        mmu_notificar_segfault(dir_logica, tamanio);
        return false;
    }

    log_debug(logger,
              "MMU acceso válido — PID: %u, dir_logica: %u, segmento: %u, "
              "desplazamiento: %u, tamaño: %u, límite: %u",
              pid_actual, dir_logica, traducida.num_segmento,
              traducida.desplazamiento, tamanio, seg->limite);

    return true;
}

/* ───────────────────────────────────────────────────────────────────────────
 *  Traducción completa lógica → física (D-06)
 * ─────────────────────────────────────────────────────────────────────────── */

bool mmu_obtener_direccion_fisica(uint32_t dir_logica, uint32_t tamanio,
                                  uint32_t *dir_fisica_out)
{
    t_dir_logica_traducida traducida;
    if (!mmu_translate(dir_logica, &traducida))
    {
        mmu_notificar_segfault(dir_logica, tamanio);
        return false;
    }

    t_segmento *seg = mmu_buscar_segmento(traducida.num_segmento,
                                           contexto_actual->tabla_segmentos);
    if (seg == NULL)
    {
        log_error(logger,
                  "SEG_FAULT — PID: %u, segmento %u no existe en la tabla",
                  pid_actual, traducida.num_segmento);
        mmu_notificar_segfault(dir_logica, tamanio);
        return false;
    }

    if (mmu_hay_segfault(traducida.desplazamiento, tamanio, seg))
    {
        log_error(logger,
                  "SEG_FAULT — PID: %u, segmento %u: desplazamiento(%u) + tamaño(%u) > límite(%u)",
                  pid_actual, traducida.num_segmento,
                  traducida.desplazamiento, tamanio, seg->limite);
        mmu_notificar_segfault(dir_logica, tamanio);
        return false;
    }

    *dir_fisica_out = seg->base + traducida.desplazamiento;

    log_debug(logger,
              "MMU traducción completa — PID: %u, dir_logica=%u → "
              "segmento=%u, desplazamiento=%u, base=%u, dir_fisica=%u",
              pid_actual, dir_logica, traducida.num_segmento,
              traducida.desplazamiento, seg->base, *dir_fisica_out);

    return true;
}

/* ───────────────────────────────────────────────────────────────────────────
 *  Operaciones físicas multi-stick (D-06)
 * ─────────────────────────────────────────────────────────────────────────── */

/*
 * buscar_stick_por_direccion — busca en lista_sticks el Memory Stick cuyo rango
 *                              [base_global, base_global + tamanio) contiene
 *                              la dirección física global dada.
 *
 * Recibe: dir_fisica_global — dirección física global a localizar.
 * Retorna: puntero al t_stick_info correspondiente; NULL si no se encontró.
 */
static t_stick_info *
buscar_stick_por_direccion(uint32_t dir_fisica_global)
{
    int n = list_size(lista_sticks);
    for (int i = 0; i < n; i++)
    {
        t_stick_info *stick = (t_stick_info *) list_get(lista_sticks, i);
        if (dir_fisica_global >= stick->base_global &&
            dir_fisica_global < stick->base_global + stick->tamanio)
        {
            return stick;
        }
    }
    return NULL;
}

/*
 * leer_de_stick — envía OP_LEER_FISICO al stick y copia los bytes leídos.
 *
 * Recibe:
 *   stick     — stick destino (fd válido).
 *   dir_local — dirección local dentro del stick (base 0).
 *   tamanio   — bytes a leer.
 *   datos_out — buffer donde se copian los datos leídos.
 *
 * Retorna: true si la operación fue exitosa; false ante fallo de red o
 *          opcode inesperado.
 */
static bool
leer_de_stick(t_stick_info *stick, uint32_t dir_local,
              uint32_t tamanio, void *datos_out)
{
    if (stick->fd < 0)
    {
        log_error(logger,
                  "Memory Stick %u desconectado (fd=%d) — no se puede leer",
                  stick->stick_id, stick->fd);
        return false;
    }

    t_buffer *req_buf = buffer_crear(sizeof(uint32_t) * 2);
    buffer_agregar_uint32(req_buf, dir_local);
    buffer_agregar_uint32(req_buf, tamanio);

    t_paquete *req = paquete_crear(OP_LEER_FISICO, req_buf);
    enviar_paquete(req, stick->fd);
    paquete_destruir(req);

    t_paquete *resp = recibir_paquete(stick->fd);
    if (resp == NULL)
    {
        log_error(logger,
                  "Memory Stick %u no respondió a OP_LEER_FISICO "
                  "(dir_local=%u, tam=%u)",
                  stick->stick_id, dir_local, tamanio);
        return false;
    }

    if (resp->codigo_operacion != OP_LEER_FISICO_OK)
    {
        log_error(logger,
                  "Opcode inesperado de Memory Stick %u: %d "
                  "(esperado OP_LEER_FISICO_OK=%d)",
                  stick->stick_id, resp->codigo_operacion, OP_LEER_FISICO_OK);
        paquete_destruir(resp);
        return false;
    }

    if (resp->buffer->size < tamanio)
    {
        log_error(logger,
                  "Memory Stick %u devolvió %u bytes (esperados %u) — "
                  "posible error de lectura en el stick",
                  stick->stick_id, resp->buffer->size, tamanio);
        paquete_destruir(resp);
        return false;
    }

    buffer_leer(resp->buffer, datos_out, tamanio);
    paquete_destruir(resp);

    return true;
}

/*
 * escribir_en_stick — envía OP_ESCRIBIR_FISICO al stick y espera confirmación.
 *
 * Recibe:
 *   stick     — stick destino (fd válido).
 *   dir_local — dirección local dentro del stick (base 0).
 *   tamanio   — bytes a escribir.
 *   datos     — buffer con los datos a escribir.
 *
 * Retorna: true si el stick confirmó la escritura; false ante fallo de red
 *          o respuesta inesperada.
 */
static bool
escribir_en_stick(t_stick_info *stick, uint32_t dir_local,
                  uint32_t tamanio, void *datos)
{
    if (stick->fd < 0)
    {
        log_error(logger,
                  "Memory Stick %u desconectado (fd=%d) — no se puede escribir",
                  stick->stick_id, stick->fd);
        return false;
    }

    t_buffer *req_buf = buffer_crear(sizeof(uint32_t) * 2 + tamanio);
    buffer_agregar_uint32(req_buf, dir_local);
    buffer_agregar_uint32(req_buf, tamanio);
    buffer_agregar(req_buf, datos, tamanio);

    t_paquete *req = paquete_crear(OP_ESCRIBIR_FISICO, req_buf);
    enviar_paquete(req, stick->fd);
    paquete_destruir(req);

    t_paquete *resp = recibir_paquete(stick->fd);
    if (resp == NULL)
    {
        log_error(logger,
                  "Memory Stick %u no respondió a OP_ESCRIBIR_FISICO "
                  "(dir_local=%u, tam=%u)",
                  stick->stick_id, dir_local, tamanio);
        return false;
    }

    if (resp->codigo_operacion != OP_ESCRIBIR_FISICO_OK)
    {
        log_error(logger,
                  "Opcode inesperado de Memory Stick %u: %d "
                  "(esperado OP_ESCRIBIR_FISICO_OK=%d)",
                  stick->stick_id, resp->codigo_operacion, OP_ESCRIBIR_FISICO_OK);
        paquete_destruir(resp);
        return false;
    }

    /* El Memory Stick envía un uint32_t con el resultado (t_resultado_memoria):
     * MEM_OK = 0 indica éxito; cualquier otro valor indica error.
     * No incluimos estructuras.h por conflicto con t_segmento (D-18). */
    uint32_t resultado = 0;
    if (resp->buffer->size >= sizeof(uint32_t))
    {
        resultado = buffer_leer_uint32(resp->buffer);
    }

    paquete_destruir(resp);

    if (resultado != 0)
    {
        log_error(logger,
                  "Memory Stick %u rechazó OP_ESCRIBIR_FISICO "
                  "(dir_local=%u, tam=%u, resultado=%u)",
                  stick->stick_id, dir_local, tamanio, resultado);
        return false;
    }

    return true;
}

bool mmu_leer_fisico(uint32_t dir_fisica, uint32_t tamanio, void *datos_out)
{
    if (tamanio == 0)
    {
        return true;
    }

    uint32_t bytes_restantes = tamanio;
    uint32_t dir_actual      = dir_fisica;
    uint32_t offset_datos    = 0;

    while (bytes_restantes > 0)
    {
        t_stick_info *stick = buscar_stick_por_direccion(dir_actual);
        if (stick == NULL)
        {
            log_error(logger,
                      "mmu_leer_fisico: no se encontró Memory Stick para "
                      "dir_fisica=%u (PID %u)",
                      dir_actual, pid_actual);
            return false;
        }

        uint32_t dir_local         = dir_actual - stick->base_global;
        uint32_t bytes_disponibles = stick->tamanio - dir_local;
        uint32_t bytes_a_leer      = (bytes_restantes < bytes_disponibles)
                                         ? bytes_restantes
                                         : bytes_disponibles;

        log_debug(logger,
                  "mmu_leer_fisico: stick %u — dir_local=%u, bytes=%u "
                  "(restantes=%u)",
                  stick->stick_id, dir_local, bytes_a_leer, bytes_restantes);

        if (!leer_de_stick(stick, dir_local, bytes_a_leer,
                           (char *) datos_out + offset_datos))
        {
            return false;
        }

        offset_datos    += bytes_a_leer;
        dir_actual      += bytes_a_leer;
        bytes_restantes -= bytes_a_leer;
    }

    return true;
}

bool mmu_escribir_fisico(uint32_t dir_fisica, uint32_t tamanio, void *datos)
{
    if (tamanio == 0)
    {
        return true;
    }

    uint32_t bytes_restantes = tamanio;
    uint32_t dir_actual      = dir_fisica;
    uint32_t offset_datos    = 0;

    while (bytes_restantes > 0)
    {
        t_stick_info *stick = buscar_stick_por_direccion(dir_actual);
        if (stick == NULL)
        {
            log_error(logger,
                      "mmu_escribir_fisico: no se encontró Memory Stick para "
                      "dir_fisica=%u (PID %u)",
                      dir_actual, pid_actual);
            return false;
        }

        uint32_t dir_local         = dir_actual - stick->base_global;
        uint32_t bytes_disponibles = stick->tamanio - dir_local;
        uint32_t bytes_a_escribir  = (bytes_restantes < bytes_disponibles)
                                         ? bytes_restantes
                                         : bytes_disponibles;

        log_debug(logger,
                  "mmu_escribir_fisico: stick %u — dir_local=%u, bytes=%u "
                  "(restantes=%u)",
                  stick->stick_id, dir_local, bytes_a_escribir, bytes_restantes);

        if (!escribir_en_stick(stick, dir_local, bytes_a_escribir,
                               (char *) datos + offset_datos))
        {
            return false;
        }

        offset_datos    += bytes_a_escribir;
        dir_actual      += bytes_a_escribir;
        bytes_restantes -= bytes_a_escribir;
    }

    return true;
}
