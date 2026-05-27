#include "mmu.h"
#include "globals.h"
#include "memoria_contexto.h"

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
