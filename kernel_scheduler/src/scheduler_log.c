#include "scheduler_log.h"

#include <stdio.h>
#include <stdlib.h>

static char *formatear_pid(const char *fmt, uint32_t pid)
{
    int needed = snprintf(NULL, 0, fmt, pid);
    if (needed < 0)
    {
        return NULL;
    }

    char *resultado = malloc((size_t) needed + 1u);
    if (resultado != NULL)
    {
        snprintf(resultado, (size_t) needed + 1u, fmt, pid);
    }
    return resultado;
}

char *scheduler_log_formatear_fin_io(uint32_t pid)
{
    return formatear_pid("## (%u) finalizó IO y pasa a READY / SUSP. READY", pid);
}

char *scheduler_log_formatear_desalojo_quantum(uint32_t pid)
{
    return formatear_pid("## (%u) - Desalojado por fin de quantum", pid);
}

char *scheduler_log_formatear_syscall(uint32_t pid, const char *nombre_syscall)
{
    const char *nombre = nombre_syscall != NULL ? nombre_syscall : "UNKNOWN";
    int needed = snprintf(NULL, 0, "## (%u) - Solicitó syscall: %s", pid, nombre);
    if (needed < 0)
    {
        return NULL;
    }

    char *resultado = malloc((size_t) needed + 1u);
    if (resultado != NULL)
    {
        snprintf(resultado, (size_t) needed + 1u, "## (%u) - Solicitó syscall: %s", pid, nombre);
    }
    return resultado;
}

static char *formatear_mutex(const char *fmt, uint32_t pid, const char *nombre_mutex)
{
    const char *nombre = nombre_mutex != NULL ? nombre_mutex : "";
    int needed = snprintf(NULL, 0, fmt, pid, nombre);
    if (needed < 0)
    {
        return NULL;
    }

    char *resultado = malloc((size_t) needed + 1u);
    if (resultado != NULL)
    {
        snprintf(resultado, (size_t) needed + 1u, fmt, pid, nombre);
    }
    return resultado;
}

char *scheduler_log_formatear_mutex_tomado(uint32_t pid, const char *nombre_mutex)
{
    return formatear_mutex("## (%u) Toma el Mutex %s", pid, nombre_mutex);
}

char *scheduler_log_formatear_mutex_liberado(uint32_t pid, const char *nombre_mutex)
{
    return formatear_mutex("## (%u) Libera el Mutex %s", pid, nombre_mutex);
}

char *scheduler_log_formatear_finalizacion(uint32_t pid, const char *motivo)
{
    const char *motivo_seguro = motivo != NULL ? motivo : "UNKNOWN";
    int needed = snprintf(NULL, 0, "## (%u) finalizó su ejecución con motivo de %s", pid, motivo_seguro);
    if (needed < 0)
    {
        return NULL;
    }

    char *resultado = malloc((size_t) needed + 1u);
    if (resultado != NULL)
    {
        snprintf(resultado, (size_t) needed + 1u, "## (%u) finalizó su ejecución con motivo de %s", pid, motivo_seguro);
    }
    return resultado;
}

char *scheduler_log_formatear_cambio_prioridad(uint32_t pid, int prioridad_anterior, int prioridad_nueva)
{
    int needed = snprintf(NULL, 0, "## %u Cambio de prioridad: %d - %d", pid, prioridad_anterior, prioridad_nueva);
    if (needed < 0)
    {
        return NULL;
    }

    char *resultado = malloc((size_t) needed + 1u);
    if (resultado != NULL)
    {
        snprintf(resultado, (size_t) needed + 1u, "## %u Cambio de prioridad: %d - %d", pid, prioridad_anterior, prioridad_nueva);
    }
    return resultado;
}

char *scheduler_log_formatear_desalojo_prioridad(uint32_t pid_desalojado,
                                                 int prioridad_desalojado,
                                                 uint32_t pid_nuevo,
                                                 int prioridad_nueva)
{
    int needed = snprintf(NULL,
                          0,
                          "## (%u) Prioridad: %d - Desalojado por cola más prioritaria por el proceso %u con prioridad %d",
                          pid_desalojado,
                          prioridad_desalojado,
                          pid_nuevo,
                          prioridad_nueva);
    if (needed < 0)
    {
        return NULL;
    }

    char *resultado = malloc((size_t) needed + 1u);
    if (resultado != NULL)
    {
        snprintf(resultado,
                 (size_t) needed + 1u,
                 "## (%u) Prioridad: %d - Desalojado por cola más prioritaria por el proceso %u con prioridad %d",
                 pid_desalojado,
                 prioridad_desalojado,
                 pid_nuevo,
                 prioridad_nueva);
    }
    return resultado;
}
