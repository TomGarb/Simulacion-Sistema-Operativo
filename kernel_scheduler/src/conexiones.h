#ifndef KERNEL_SCHEDULER_CONEXIONES_H_
#define KERNEL_SCHEDULER_CONEXIONES_H_

#include "peer_registry.h"
#include <stdbool.h>
#include <conexion.h>

bool conectar_kernel_memory(void);
bool iniciar_servidor_scheduler(void);
void esperar_servidor_scheduler(void);
void detener_servidor_scheduler(void);

t_tipo_io_sched conexiones_clasificar_io_desde_paquete(t_paquete *paquete, char **nombre);

#endif
