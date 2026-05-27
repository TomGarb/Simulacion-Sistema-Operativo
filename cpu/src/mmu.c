#include "mmu.h"
#include "globals.h"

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
