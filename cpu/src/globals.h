#ifndef GLOBALS_H_
#define GLOBALS_H_

#include <commons/log.h>
#include <commons/collections/list.h>
#include <stdint.h>

/*
 * t_stick_info — descripción de un Memory Stick conectado.
 *
 * stick_id    — identificador único asignado por Kernel Memory.
 * tamanio     — tamaño en bytes del espacio físico del stick.
 * base_global — offset global donde comienza este stick en el espacio físico.
 *               Calculado localmente: sum(tamanio[0..i-1]) para el stick i-ésimo.
 * fd          — file descriptor TCP abierto hacia este stick.
 * ip          — IP del stick (string en heap; se usa para hot-plug en Check 3).
 * puerto      — puerto del stick (string en heap; se usa para hot-plug en Check 3).
 */
typedef struct
{
    uint32_t stick_id;
    uint32_t tamanio;
    uint32_t base_global;
    int      fd;
    char    *ip;
    char    *puerto;
} t_stick_info;

/*
 * logger       — instancia de log compartida por todos los módulos de la CPU.
 * cpu_id       — string original de argv[2]; usado para nombrar el log.
 * fd_scheduler — file descriptor de la conexión TCP al Kernel Scheduler.
 * fd_memory    — file descriptor de la conexión TCP al Kernel Memory.
 * lista_sticks — lista de t_stick_info* de los sticks actualmente conectados.
 */
extern t_log    *logger;
extern char     *cpu_id;
extern int       fd_scheduler;
extern int       fd_memory;
extern t_list   *lista_sticks;

/*
 * inicializar_globals — crea el logger con nombre "cpu_<id>" y nivel leído
 *                       del config; guarda el cpu_id en heap; inicializa
 *                       lista_sticks vacía.
 *                       Termina el proceso si el logger no puede crearse.
 */
void inicializar_globals(const char *id);

/*
 * liberar_globals — destruye el logger, libera cpu_id y destruye lista_sticks
 *                   liberando cada t_stick_info (cierra fd y libera strings).
 */
void liberar_globals(void);

#endif /* GLOBALS_H_ */
