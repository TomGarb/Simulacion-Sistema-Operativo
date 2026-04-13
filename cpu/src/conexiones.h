#ifndef CONEXIONES_H_
#define CONEXIONES_H_

/*
 * conectar_scheduler — establece la conexión TCP al Kernel Scheduler y
 *                      ejecuta el handshake de identificación.
 *                      Almacena el fd resultante en globals.fd_scheduler.
 *                      Termina el proceso con EXIT_FAILURE si la conexión
 *                      o el handshake fallan.
 */
void conectar_scheduler(void);

/*
 * conectar_memory — establece la conexión TCP al Kernel Memory y
 *                   ejecuta el handshake de identificación.
 *                   Almacena el fd resultante en globals.fd_memory.
 *                   Termina el proceso con EXIT_FAILURE si la conexión
 *                   o el handshake fallan.
 */
void conectar_memory(void);

#endif /* CONEXIONES_H_ */
