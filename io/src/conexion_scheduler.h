#ifndef CONEXION_SCHEDULER_H_
#define CONEXION_SCHEDULER_H_
 
/* Funcion principal del modulo IO: se conecta al Kernel Scheduler, realiza
 * el handshake identificandose como MODULO_IO, envia el tipo de IO mediante
 * OP_IDENTIFICACION y queda en loop esperando pedidos OP_EJECUTAR_IO.
 * Cuando la conexion se pierde, retorna para que el main libere recursos. */
void conectar_y_atender_scheduler(void);
 
#endif