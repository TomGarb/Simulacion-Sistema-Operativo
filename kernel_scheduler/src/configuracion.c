#include "configuracion.h"

#include <config_utils.h>
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

t_scheduler_config scheduler_config = {0};

static const char *CAMPOS_REQUERIDOS[] = {
    "LOG_LEVEL",
    "PLANIFICATION_ALGORITHM",
    "QUEUES_ALGORITHMS",
    "RR_QUANTUM",
    "QUEUE_PREEMPTION",
    "SUSPENSION_TIMEOUT",
    "IP_KERNEL_MEMORY",
    "PUERTO_KERNEL_MEMORY",
    "PUERTO_ESCUCHA"
};

static char *duplicar_campo_string(t_config *cfg, const char *campo)
{
    char *valor = config_get_string_value(cfg, (char *) campo);
    return valor != NULL ? strdup(valor) : NULL;
}

static bool parsear_algoritmo_planificacion(const char *valor, t_algoritmo_planificacion *algoritmo)
{
    if (valor == NULL || algoritmo == NULL)
    {
        return false;
    }

    if (strcmp(valor, "FIFO") == 0)
    {
        *algoritmo = PLANIFICACION_FIFO;
        return true;
    }

    if (strcmp(valor, "RR") == 0)
    {
        *algoritmo = PLANIFICACION_RR;
        return true;
    }

    if (strcmp(valor, "CMN") == 0)
    {
        *algoritmo = PLANIFICACION_CMN;
        return true;
    }

    *algoritmo = PLANIFICACION_INVALIDA;
    return false;
}

static bool parsear_algoritmo_cola(const char *valor, t_algoritmo_cola_planificacion *algoritmo)
{
    if (valor == NULL || algoritmo == NULL)
    {
        return false;
    }

    if (strcmp(valor, "FIFO") == 0)
    {
        *algoritmo = COLA_PLANIFICACION_FIFO;
        return true;
    }

    if (strcmp(valor, "RR") == 0)
    {
        *algoritmo = COLA_PLANIFICACION_RR;
        return true;
    }

    return false;
}

static char *trim_mutable(char *valor)
{
    if (valor == NULL)
    {
        return NULL;
    }

    while (isspace((unsigned char) *valor))
    {
        valor++;
    }

    char *fin = valor + strlen(valor);
    while (fin > valor && isspace((unsigned char) *(fin - 1)))
    {
        fin--;
    }
    *fin = '\0';
    return valor;
}

static bool parsear_colas_algoritmos(const char *valor,
                                     t_algoritmo_cola_planificacion **algoritmos_out,
                                     size_t *cantidad_out)
{
    if (algoritmos_out != NULL)
    {
        *algoritmos_out = NULL;
    }
    if (cantidad_out != NULL)
    {
        *cantidad_out = 0u;
    }
    if (valor == NULL || algoritmos_out == NULL || cantidad_out == NULL)
    {
        return false;
    }

    char *copia = strdup(valor);
    if (copia == NULL)
    {
        return false;
    }

    char *contenido = trim_mutable(copia);
    size_t largo = strlen(contenido);
    if (largo >= 2u && contenido[0] == '[' && contenido[largo - 1u] == ']')
    {
        contenido[largo - 1u] = '\0';
        contenido++;
    }

    size_t capacidad = 4u;
    size_t cantidad = 0u;
    t_algoritmo_cola_planificacion *algoritmos = calloc(capacidad, sizeof(*algoritmos));
    if (algoritmos == NULL)
    {
        free(copia);
        return false;
    }

    bool ok = true;
    for (char *token = strtok(contenido, ",");
         token != NULL;
         token = strtok(NULL, ","))
    {
        char *normalizado = trim_mutable(token);
        t_algoritmo_cola_planificacion algoritmo = COLA_PLANIFICACION_FIFO;
        if (normalizado[0] == '\0' || !parsear_algoritmo_cola(normalizado, &algoritmo))
        {
            ok = false;
            break;
        }

        if (cantidad == capacidad)
        {
            capacidad *= 2u;
            t_algoritmo_cola_planificacion *nuevo = realloc(algoritmos, capacidad * sizeof(*algoritmos));
            if (nuevo == NULL)
            {
                ok = false;
                break;
            }
            algoritmos = nuevo;
        }
        algoritmos[cantidad++] = algoritmo;
    }

    if (!ok || cantidad == 0u)
    {
        free(algoritmos);
        free(copia);
        return false;
    }

    *algoritmos_out = algoritmos;
    *cantidad_out = cantidad;
    free(copia);
    return true;
}

static bool colas_incluyen_rr(const t_algoritmo_cola_planificacion *algoritmos, size_t cantidad)
{
    for (size_t i = 0; i < cantidad; i++)
    {
        if (algoritmos[i] == COLA_PLANIFICACION_RR)
        {
            return true;
        }
    }
    return false;
}

static bool log_level_es_valido(const char *valor)
{
    return valor != NULL
        && (strcmp(valor, "TRACE") == 0
            || strcmp(valor, "DEBUG") == 0
            || strcmp(valor, "INFO") == 0
            || strcmp(valor, "WARNING") == 0
            || strcmp(valor, "ERROR") == 0);
}

static void limpiar_config(t_scheduler_config *config)
{
    free(config->LOG_LEVEL);
    free(config->PLANIFICATION_ALGORITHM);
    free(config->QUEUES_ALGORITHMS);
    free(config->QUEUES_ALGORITHMS_PARSEADOS);
    free(config->IP_KERNEL_MEMORY);
    free(config->PUERTO_KERNEL_MEMORY);
    free(config->PUERTO_ESCUCHA);
    memset(config, 0, sizeof(*config));
}

bool configuracion_tiene_campos_requeridos(t_config *cfg, const char **campo_faltante)
{
    size_t cantidad = sizeof(CAMPOS_REQUERIDOS) / sizeof(CAMPOS_REQUERIDOS[0]);

    for (size_t i = 0; i < cantidad; i++)
    {
        if (!config_has_property(cfg, (char *) CAMPOS_REQUERIDOS[i]))
        {
            if (campo_faltante != NULL)
            {
                *campo_faltante = CAMPOS_REQUERIDOS[i];
            }
            return false;
        }
    }

    if (campo_faltante != NULL)
    {
        *campo_faltante = NULL;
    }

    return true;
}

bool inicializar_configuracion(const char *config_path)
{
    const char *campo_faltante = NULL;
    t_config *cfg = config_abrir(config_path);

    if (cfg == NULL)
    {
        fprintf(stderr, "Error fatal: no se pudo abrir '%s'\n", config_path);
        return false;
    }

    if (!configuracion_tiene_campos_requeridos(cfg, &campo_faltante))
    {
        fprintf(stderr, "Error fatal: falta el campo requerido '%s' en '%s'\n",
                campo_faltante,
                config_path);
        config_destruir(cfg);
        return false;
    }

    limpiar_config(&scheduler_config);

    char *log_level = config_get_string_value(cfg, "LOG_LEVEL");
    char *algoritmo = config_get_string_value(cfg, "PLANIFICATION_ALGORITHM");

    if (!log_level_es_valido(log_level))
    {
        fprintf(stderr, "Error fatal: LOG_LEVEL invalido '%s' en '%s'\n",
                log_level != NULL ? log_level : "(null)",
                config_path);
        config_destruir(cfg);
        return false;
    }

    if (!parsear_algoritmo_planificacion(algoritmo, &scheduler_config.ALGORITMO_PLANIFICACION))
    {
        fprintf(stderr, "Error fatal: PLANIFICATION_ALGORITHM invalido '%s' en '%s'\n",
                algoritmo != NULL ? algoritmo : "(null)",
                config_path);
        limpiar_config(&scheduler_config);
        config_destruir(cfg);
        return false;
    }

    scheduler_config.LOG_LEVEL = duplicar_campo_string(cfg, "LOG_LEVEL");
    scheduler_config.PLANIFICATION_ALGORITHM = duplicar_campo_string(cfg, "PLANIFICATION_ALGORITHM");
    scheduler_config.QUEUES_ALGORITHMS = duplicar_campo_string(cfg, "QUEUES_ALGORITHMS");
    scheduler_config.RR_QUANTUM = (uint32_t) config_get_int_value(cfg, "RR_QUANTUM");
    char *preemption_str = config_get_string_value(cfg, "QUEUE_PREEMPTION");
    scheduler_config.QUEUE_PREEMPTION = (preemption_str != NULL && strcmp(preemption_str, "TRUE") == 0);
    scheduler_config.SUSPENSION_TIMEOUT = (uint32_t) config_get_int_value(cfg, "SUSPENSION_TIMEOUT");
    scheduler_config.IP_KERNEL_MEMORY = duplicar_campo_string(cfg, "IP_KERNEL_MEMORY");
    scheduler_config.PUERTO_KERNEL_MEMORY = duplicar_campo_string(cfg, "PUERTO_KERNEL_MEMORY");
    scheduler_config.PUERTO_ESCUCHA = duplicar_campo_string(cfg, "PUERTO_ESCUCHA");

    if (preemption_str == NULL || (strcmp(preemption_str, "TRUE") != 0 && strcmp(preemption_str, "FALSE") != 0))
    {
        fprintf(stderr, "Error fatal: QUEUE_PREEMPTION invalido '%s' en '%s'\n",
                preemption_str != NULL ? preemption_str : "(null)",
                config_path);
        limpiar_config(&scheduler_config);
        config_destruir(cfg);
        return false;
    }

    if (!parsear_colas_algoritmos(scheduler_config.QUEUES_ALGORITHMS,
                                  &scheduler_config.QUEUES_ALGORITHMS_PARSEADOS,
                                  &scheduler_config.CANTIDAD_COLAS))
    {
        fprintf(stderr, "Error fatal: QUEUES_ALGORITHMS invalido '%s' en '%s'\n",
                scheduler_config.QUEUES_ALGORITHMS != NULL ? scheduler_config.QUEUES_ALGORITHMS : "(null)",
                config_path);
        limpiar_config(&scheduler_config);
        config_destruir(cfg);
        return false;
    }

    bool requiere_quantum = scheduler_config.ALGORITMO_PLANIFICACION == PLANIFICACION_RR ||
                            (scheduler_config.ALGORITMO_PLANIFICACION == PLANIFICACION_CMN &&
                             colas_incluyen_rr(scheduler_config.QUEUES_ALGORITHMS_PARSEADOS,
                                               scheduler_config.CANTIDAD_COLAS));
    if (requiere_quantum && scheduler_config.RR_QUANTUM == 0u)
    {
        fprintf(stderr, "Error fatal: RR_QUANTUM debe ser mayor a 0 en '%s'\n", config_path);
        limpiar_config(&scheduler_config);
        config_destruir(cfg);
        return false;
    }

    config_destruir(cfg);
    return true;
}

void liberar_configuracion(void)
{
    limpiar_config(&scheduler_config);
}
