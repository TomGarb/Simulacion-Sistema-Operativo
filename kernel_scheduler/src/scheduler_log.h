#ifndef KERNEL_SCHEDULER_SCHEDULER_LOG_H_
#define KERNEL_SCHEDULER_SCHEDULER_LOG_H_

#include <stdint.h>

char *scheduler_log_formatear_fin_io(uint32_t pid);
char *scheduler_log_formatear_desalojo_quantum(uint32_t pid);
char *scheduler_log_formatear_syscall(uint32_t pid, const char *nombre_syscall);
char *scheduler_log_formatear_mutex_tomado(uint32_t pid, const char *nombre_mutex);
char *scheduler_log_formatear_mutex_liberado(uint32_t pid, const char *nombre_mutex);
char *scheduler_log_formatear_finalizacion(uint32_t pid, const char *motivo);
char *scheduler_log_formatear_cambio_prioridad(uint32_t pid, int prioridad_anterior, int prioridad_nueva);
char *scheduler_log_formatear_desalojo_prioridad(uint32_t pid_desalojado,
                                                 int prioridad_desalojado,
                                                 uint32_t pid_nuevo,
                                                 int prioridad_nueva);

#endif
