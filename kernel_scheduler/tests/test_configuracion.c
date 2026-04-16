#include "configuracion.h"

#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static char *crear_archivo_temporal(const char *contenido)
{
    char template_path[] = "/tmp/kernel_scheduler_cfg_XXXXXX";
    int fd = mkstemp(template_path);
    FILE *file = fdopen(fd, "w");

    fputs(contenido, file);
    fclose(file);

    return strdup(template_path);
}

static void destruir_archivo_temporal(char *ruta)
{
    unlink(ruta);
    free(ruta);
}

static void assert_config_invalida(const char *contenido)
{
    char *ruta = crear_archivo_temporal(contenido);
    assert(!inicializar_configuracion(ruta));
    destruir_archivo_temporal(ruta);
}

int run_test_configuracion(void)
{
    char *config_valida = crear_archivo_temporal(
        "LOG_LEVEL=INFO\n"
        "PLANIFICATION_ALGORITHM=FIFO\n"
        "QUEUES_ALGORITHMS=FIFO\n"
        "RR_QUANTUM=2\n"
        "QUEUE_PREEMPTION=TRUE\n"
        "SUSPENSION_TIMEOUT=250\n"
        "IP_KERNEL_MEMORY=127.0.0.1\n"
        "PUERTO_KERNEL_MEMORY=8001\n"
        "PUERTO_ESCUCHA=8003\n"
    );

    const char *config_sin_puerto_escucha =
        "LOG_LEVEL=INFO\n"
        "PLANIFICATION_ALGORITHM=FIFO\n"
        "QUEUES_ALGORITHMS=FIFO\n"
        "RR_QUANTUM=2\n"
        "QUEUE_PREEMPTION=TRUE\n"
        "SUSPENSION_TIMEOUT=250\n"
        "IP_KERNEL_MEMORY=127.0.0.1\n"
        "PUERTO_KERNEL_MEMORY=8001\n";

    const char *config_sin_ip_kernel_memory =
        "LOG_LEVEL=INFO\n"
        "PLANIFICATION_ALGORITHM=FIFO\n"
        "QUEUES_ALGORITHMS=FIFO\n"
        "RR_QUANTUM=2\n"
        "QUEUE_PREEMPTION=TRUE\n"
        "SUSPENSION_TIMEOUT=250\n"
        "PUERTO_KERNEL_MEMORY=8001\n"
        "PUERTO_ESCUCHA=8003\n";

    const char *config_sin_puerto_kernel_memory =
        "LOG_LEVEL=INFO\n"
        "PLANIFICATION_ALGORITHM=FIFO\n"
        "QUEUES_ALGORITHMS=FIFO\n"
        "RR_QUANTUM=2\n"
        "QUEUE_PREEMPTION=TRUE\n"
        "SUSPENSION_TIMEOUT=250\n"
        "IP_KERNEL_MEMORY=127.0.0.1\n"
        "PUERTO_ESCUCHA=8003\n";

    assert(inicializar_configuracion(config_valida));
    assert(strcmp(scheduler_config.LOG_LEVEL, "INFO") == 0);
    assert(strcmp(scheduler_config.IP_KERNEL_MEMORY, "127.0.0.1") == 0);
    assert(strcmp(scheduler_config.PUERTO_KERNEL_MEMORY, "8001") == 0);
    assert(strcmp(scheduler_config.PUERTO_ESCUCHA, "8003") == 0);
    assert(scheduler_config.RR_QUANTUM == 2u);
    liberar_configuracion();

    assert_config_invalida(config_sin_puerto_escucha);
    assert_config_invalida(config_sin_ip_kernel_memory);
    assert_config_invalida(config_sin_puerto_kernel_memory);

    destruir_archivo_temporal(config_valida);

    return 0;
}
