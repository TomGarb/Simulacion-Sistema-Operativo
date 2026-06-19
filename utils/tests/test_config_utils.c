#include "config_utils.h"

#include <assert.h>
#include <commons/log.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static char *crear_archivo_temporal(const char *contenido)
{
    char template_path[] = "/tmp/utils_cfg_XXXXXX";
    int fd = mkstemp(template_path);
    FILE *file = fdopen(fd, "w");

    fputs(contenido, file);
    fclose(file);

    return strdup(template_path);
}

static char *crear_base_temporal(void)
{
    char template_path[] = "/tmp/utils_logger_XXXXXX";
    int fd = mkstemp(template_path);

    close(fd);
    unlink(template_path);
    return strdup(template_path);
}

static void destruir_archivo_temporal(char *ruta)
{
    unlink(ruta);
    free(ruta);
}

static void assert_archivo_contiene(const char *ruta, const char *texto)
{
    FILE *file = fopen(ruta, "r");
    assert(file != NULL);

    char buffer[512] = {0};
    size_t bytes = fread(buffer, 1, sizeof(buffer) - 1, file);
    fclose(file);

    assert(bytes > 0u);
    assert(strstr(buffer, texto) != NULL);
}

int run_test_config_utils(void)
{
    char *config_path = crear_archivo_temporal("LOG_LEVEL=INFO\nPUERTO=8080\n");
    t_config *config = config_abrir(config_path);
    assert(config != NULL);
    assert(strcmp(config_get_string_value(config, "LOG_LEVEL"), "INFO") == 0);
    assert(strcmp(config_get_string_value(config, "PUERTO"), "8080") == 0);
    config_destruir(config);
    destruir_archivo_temporal(config_path);

    assert(config_abrir("/tmp/utils_cfg_missing_file") == NULL);

    char *logger_base = crear_base_temporal();
    size_t logger_path_size = strlen(logger_base) + 5u;
    char *logger_path = malloc(logger_path_size + 1u);
    assert(logger_path != NULL);
    snprintf(logger_path, logger_path_size + 1u, "%s.log", logger_base);

    t_log *logger = logger_crear(logger_base, "INFO");
    assert(logger != NULL);
    log_info(logger, "mensaje de prueba");
    logger_destruir(logger);

    assert_archivo_contiene(logger_path, "mensaje de prueba");

    unlink(logger_path);
    free(logger_path);
    free(logger_base);

    t_log *logger_modulo = logger_crear("UTILS_TEST", "DEBUG");
    assert(logger_modulo != NULL);
    log_debug(logger_modulo, "mensaje en logs del modulo");
    logger_destruir(logger_modulo);

    assert_archivo_contiene("logs/UTILS_TEST.log", "mensaje en logs del modulo");
    unlink("logs/UTILS_TEST.log");
    rmdir("logs");

    assert(logger_crear("UTILS_TEST_INVALIDO", "VERBOSE") == NULL);
    assert(logger_crear("UTILS_TEST_NULL_LEVEL", NULL) == NULL);
    logger_destruir(NULL);
    return 0;
}
