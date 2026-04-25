#ifndef KERNEL_SCHEDULER_SCHEDULER_LOG_H_
#define KERNEL_SCHEDULER_SCHEDULER_LOG_H_

#include <stdint.h>

char *scheduler_log_formatear_fin_io(uint32_t pid);
char *scheduler_log_formatear_desalojo_quantum(uint32_t pid);
char *scheduler_log_formatear_syscall(uint32_t pid, const char *nombre_syscall);
char *scheduler_log_formatear_mutex_tomado(uint32_t pid, const char *nombre_mutex);
char *scheduler_log_formatear_mutex_liberado(uint32_t pid, const char *nombre_mutex);
char *scheduler_log_formatear_finalizacion(uint32_t pid, const char *motivo);

#endif
