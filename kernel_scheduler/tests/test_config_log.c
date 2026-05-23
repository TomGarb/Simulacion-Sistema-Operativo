#include "configuracion.h"
#include "scheduler_log.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static char *crear_config_temporal(const char *contenido)
{
    char template_path[] = "/tmp/kernel_scheduler_cp2_cfg_XXXXXX";
    int fd = mkstemp(template_path);
    FILE *file = fdopen(fd, "w");
    assert(file != NULL);
    fputs(contenido, file);
    fclose(file);
    return strdup(template_path);
}

static void destruir_config_temporal(char *ruta)
{
    unlink(ruta);
    free(ruta);
}

static void assert_config_valida(const char *contenido, t_algoritmo_planificacion esperado_algoritmo)
{
    char *ruta = crear_config_temporal(contenido);
    assert(inicializar_configuracion(ruta));
    assert(scheduler_config.ALGORITMO_PLANIFICACION == esperado_algoritmo);
    liberar_configuracion();
    destruir_config_temporal(ruta);
}

int run_test_config_log(void)
{
    assert_config_valida(
        "LOG_LEVEL=INFO\n"
        "PLANIFICATION_ALGORITHM=FIFO\n"
        "QUEUES_ALGORITHMS=FIFO\n"
        "RR_QUANTUM=5\n"
        "QUEUE_PREEMPTION=FALSE\n"
        "SUSPENSION_TIMEOUT=250\n"
        "IP_KERNEL_MEMORY=127.0.0.1\n"
        "PUERTO_KERNEL_MEMORY=8001\n"
        "PUERTO_ESCUCHA=8003\n",
        PLANIFICACION_FIFO);

    assert_config_valida(
        "LOG_LEVEL=DEBUG\n"
        "PLANIFICATION_ALGORITHM=RR\n"
        "QUEUES_ALGORITHMS=FIFO\n"
        "RR_QUANTUM=1500\n"
        "QUEUE_PREEMPTION=FALSE\n"
        "SUSPENSION_TIMEOUT=250\n"
        "IP_KERNEL_MEMORY=127.0.0.1\n"
        "PUERTO_KERNEL_MEMORY=8001\n"
        "PUERTO_ESCUCHA=8003\n",
        PLANIFICACION_RR);

    assert_config_valida(
        "LOG_LEVEL=INFO\n"
        "PLANIFICATION_ALGORITHM=CMN\n"
        "QUEUES_ALGORITHMS=[FIFO,RR]\n"
        "RR_QUANTUM=1500\n"
        "QUEUE_PREEMPTION=FALSE\n"
        "SUSPENSION_TIMEOUT=250\n"
        "IP_KERNEL_MEMORY=127.0.0.1\n"
        "PUERTO_KERNEL_MEMORY=8001\n"
        "PUERTO_ESCUCHA=8003\n",
        PLANIFICACION_CMN);

    char *log_io = scheduler_log_formatear_fin_io(42);
    assert(strcmp(log_io, "## (42) finalizó IO y pasa a READY / SUSP. READY") == 0);
    free(log_io);

    char *log_quantum = scheduler_log_formatear_desalojo_quantum(42);
    assert(strcmp(log_quantum, "## (42) - Desalojado por fin de quantum") == 0);
    free(log_quantum);

    char *log_prioridad = scheduler_log_formatear_cambio_prioridad(7, 3, 1);
    assert(strcmp(log_prioridad, "## 7 Cambio de prioridad: 3 - 1") == 0);
    free(log_prioridad);

    char *log_desalojo = scheduler_log_formatear_desalojo_prioridad(8, 4, 9, 1);
    assert(strcmp(log_desalojo, "## (8) Prioridad: 4 - Desalojado por cola más prioritaria por el proceso 9 con prioridad 1") == 0);
    free(log_desalojo);

    return 0;
}
