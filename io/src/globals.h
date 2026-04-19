#ifndef GLOBALS_H_
#define GLOBALS_H_
 
#include <commons/log.h>
#include "estructuras.h"
 
/* Logger del modulo IO (inicializado al arranque). */
extern t_log* logger;
 
/* Tipo de IO recibido por parametro al iniciar el modulo.
 * Se guarda tanto como string (para enviarlo al Scheduler en el
 * OP_IDENTIFICACION post-handshake) como con el enum compartido en
 * utils/estructuras.h (para despachar las operaciones internamente). */
extern char*     tipo_io;
extern t_tipo_io tipo_io_enum;
 
/* Inicializa el logger, valida el tipo recibido por parametro y
 * completa las globales. Aborta si el tipo no es STDIN, STDOUT ni SLEEP. */
void inicializar_globals(const char* tipo);
 
/* Libera recursos globales (logger y string del tipo). */
void liberar_globals(void);
 
#endif