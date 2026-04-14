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

/*
 * conectar_sticks — consulta a Kernel Memory la lista de Memory Sticks
 *                   disponibles (OP_OBTENER_STICKS) y se conecta a cada uno.
 *
 *                   Por cada stick recibido en OP_LISTA_STICKS:
 *                     - Intenta conectar_a_servidor(ip, puerto).
 *                     - Envía handshake MODULO_CPU.
 *                     - Si la conexión o handshake fallan: log_error y continúa
 *                       (no fatal; los sticks se necesitan recién en Check 3).
 *                     - Si tiene éxito: agrega un t_stick_info a globals.lista_sticks.
 *
 *                   Termina con EXIT_FAILURE únicamente si Kernel Memory no
 *                   responde (recibir_paquete devuelve NULL), ya que eso indica
 *                   que el servidor de Memory está caído.
 *
 *                   DECISIÓN D-11: Activa.
 */
void conectar_sticks(void);

#endif /* CONEXIONES_H_ */
