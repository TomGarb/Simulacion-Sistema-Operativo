#ifndef GLOBALS_H_
#define GLOBALS_H_

#include <commons/log.h>

/* Tipo de IO leído desde argv[2] */
typedef enum
{
    IO_STDIN,
    IO_STDOUT,
    IO_SLEEP
} t_tipo_io;

extern t_log*     logger;
extern t_tipo_io  tipo_io_enum;
extern char*      tipo_io;      /* String original para logs */

void inicializar_globals(const char* tipo_str);
void liberar_globals(void);

#endif