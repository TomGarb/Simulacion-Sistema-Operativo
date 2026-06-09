#ifndef CONEXIONES_H_
#define CONEXIONES_H_

#include <conexion.h>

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

/*
 * recibir_paquete_memory — wrapper sobre recibir_paquete(fd_memory) que maneja
 *                          transparentemente notificaciones OP_NUEVO_STICK (D-03).
 *
 * Lee paquetes de fd_memory en un loop: si el opcode es OP_NUEVO_STICK, lo
 * procesa (conecta al nuevo stick, actualiza lista_sticks y espacio_fisico_total)
 * y lee de nuevo. Cualquier otro opcode se retorna al caller sin modificar.
 *
 * Retorna: t_paquete* con la respuesta esperada, o NULL si fd_memory se cerró.
 */
t_paquete *recibir_paquete_memory(void);

/*
 * procesar_nuevo_stick — maneja una notificación OP_NUEVO_STICK del Kernel Memory.
 *
 * Deserializa {stick_id, tamanio, ip, puerto}, calcula base_global a partir de
 * espacio_fisico_total, intenta conectar al stick y agrega a lista_sticks.
 * Siempre incrementa espacio_fisico_total (aun si la conexión falla) para
 * preservar la coherencia del espacio de direcciones físico.
 *
 * Recibe: paquete — paquete con opcode OP_NUEVO_STICK (no se destruye; el caller
 *                    es responsable de liberarlo).
 */
void procesar_nuevo_stick(t_paquete *paquete);

#endif /* CONEXIONES_H_ */
