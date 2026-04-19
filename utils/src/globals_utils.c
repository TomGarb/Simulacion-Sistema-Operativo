#include "globals_utils.h"
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

/**
 * VARIABLES GLOBALES COMUNES
 * Se definen aquí una sola vez y se linkean en todos los módulos
 */
t_log *logger = NULL;
int fd_kernel_memory = -1;