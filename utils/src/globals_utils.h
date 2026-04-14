#ifndef GLOBALS_UTILS_H_
#define GLOBALS_UTILS_H_

#include <commons/log.h>

/**
 * VARIABLES GLOBALES COMUNES A TODOS LOS MÓDULOS
 * Declaradas aquí para evitar duplicación en cada módulo
 */
extern t_log *logger;              // Logger del módulo
extern int fd_kernel_memory;       // File descriptor de conexión a Kernel Memory

/**
 * inicializar_logger_modulo
 * 
 * Crea e inicializa el logger para el módulo actual.
 * 
 * @param nombre_modulo: Nombre del módulo para el log (ej: "MEMORY_STICK", "SWAP")
 * @param log_level: Nivel de log (ej: "INFO", "DEBUG", "WARNING", "ERROR")
 * 
 * @return: Puntero a logger si éxito, NULL si error
 * 
 * Comportamiento:
 * - Crea logger con nombre_modulo.log
 * - Si falla, imprime error a stderr y devuelve NULL
 * - Caller debe verificar retorno antes de usar
 */
t_log *inicializar_logger_modulo(const char *nombre_modulo, const char *log_level);

/**
 * liberar_logger_modulo
 * 
 * Destruye el logger de forma segura.
 * 
 * @param logger: Puntero al logger a destruir
 * 
 * Comportamiento:
 * - Verifica que logger != NULL antes de destruir
 * - Llama a logger_destruir() de commons
 * - Asigna logger a NULL después de destruir
 */
void liberar_logger_modulo(t_log *logger);

/**
 * inicializar_fd_kernel_memory
 * 
 * Inicializa el file descriptor de Kernel Memory a valor inválido.
 * Debe llamarse al inicio de cada módulo.
 */
void inicializar_fd_kernel_memory(void);

/**
 * cerrar_fd_kernel_memory
 * 
 * Cierra de forma segura el file descriptor a Kernel Memory.
 */
void cerrar_fd_kernel_memory(void);

#endif /* GLOBALS_UTILS_H_ */
