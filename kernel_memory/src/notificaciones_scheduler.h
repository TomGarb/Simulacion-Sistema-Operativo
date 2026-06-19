#ifndef NOTIFICACIONES_SCHEDULER_H_
#define NOTIFICACIONES_SCHEDULER_H_

#include "conexion.h"
#include <stdbool.h>

bool scheduler_enviar_paquete(t_paquete* paquete);
void scheduler_notificar_memoria_disponible(void);
void scheduler_notificar_corrupcion_memoria(void);
void scheduler_notificar_pedido_compactacion(void);
void scheduler_notificar_fin_compactacion(void);

#endif
