#ifndef OPERACIONES_IO_H_
#define OPERACIONES_IO_H_
 
#include "conexion.h"
 
/* Despacha un pedido OP_EJECUTAR_IO recibido del Kernel Scheduler a la
 * operacion correspondiente (STDIN, STDOUT o SLEEP) segun el tipo de IO
 * con el que este modulo haya sido iniciado. Ademas responde al Scheduler
 * con OP_IO_FINALIZADA cuando la operacion termina. */
void ejecutar_operacion_io(int fd_scheduler, t_paquete* paquete);
 
#endif