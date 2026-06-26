#include "notificaciones_scheduler.h"
#include "globals.h"

#include <stdint.h>

bool scheduler_enviar_paquete(t_paquete* paquete) {
    if (paquete == NULL) {
        return false;
    }

    pthread_mutex_lock(&mutex_envio_scheduler);
    int fd = fd_kernel_scheduler;
    if (fd == -1) {
        pthread_mutex_unlock(&mutex_envio_scheduler);
        return false;
    }

    enviar_paquete(paquete, fd);
    pthread_mutex_unlock(&mutex_envio_scheduler);
    return true;
}

static void scheduler_notificar_simple(t_op_code opcode) {
    t_buffer* buffer = buffer_crear(0);
    t_paquete* paquete = paquete_crear(opcode, buffer);
    scheduler_enviar_paquete(paquete);
    paquete_destruir(paquete);
}

void scheduler_notificar_memoria_disponible(void) {
    scheduler_notificar_simple(OP_MEMORIA_DISPONIBLE);
}

void scheduler_notificar_corrupcion_memoria(void) {
    scheduler_notificar_simple(OP_CORRUPCION_MEMORIA);
}

void scheduler_notificar_pedido_compactacion(void) {
    scheduler_notificar_simple(OP_PEDIDO_COMPACTACION);
}

void scheduler_notificar_fin_compactacion(void) {
    scheduler_notificar_simple(OP_FIN_COMPACTACION);
}
