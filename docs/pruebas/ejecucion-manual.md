# Ejecucion manual de pruebas preliminares

Guia de comandos para ejecutar manualmente los scripts preliminares provistos por la catedra. Se asume que el repositorio de pruebas esta clonado al lado del TP:

```text
../plug-n-pray-pruebas
```

Si esta en otra ubicacion, ajustar `SCRIPTS_BASEPATH` en `kernel_memory/*.config`.

## Prueba 1: Planificacion preliminar

Valida planificacion de corto plazo (`FIFO`, `RR` o `CMN`) y rafagas de I/O `SLEEP`.

### Terminales necesarias: 8

Para ejecutar esta prueba se recomienda abrir 8 terminales:

* 5 para levantar los modulos del sistema.
* 3 para levantar las interfaces de I/O correspondientes (SLEEP, STDIN, STDOUT).

### Orden de ejecucion

1. Terminal 1 - Kernel Memory:
   ```bash
   cd kernel_memory
   ./bin/kernel_memory kernel_memory.config
   ```

2. Terminal 2 - SWAP:
   ```bash
   cd swap
   ./bin/swap swap.config
   ```

3. Terminal 3 - Memory Stick (256 bytes):
   ```bash
   cd memory_stick
   ./bin/memory_stick memory_stick.config 256
   ```

4. Terminal 4 - CPU:
   ```bash
   cd cpu
   ./bin/cpu cpu_0.config 0
   ```

5. Terminal 5 - IO SLEEP:
   ```bash
   cd io
   ./bin/io io.config SLEEP
   ```

6. Terminal 6 - IO STDIN:
   ```bash
   cd io
   ./bin/io io.config STDIN
   ```

7. Terminal 7 - IO STDOUT:
   ```bash
   cd io
   ./bin/io io.config STDOUT
   ```

8. Terminal 8 - Kernel Scheduler:
   ```bash
   cd kernel_scheduler
   ./bin/kernel_scheduler kernel_scheduler.config ../plug-n-pray-pruebas/PLANI_PRE_0.prc
   ```

## Prueba 2: Memoria preliminar

Valida asignacion dinamica de segmentos, algoritmos `BEST`/`WORST`, compactacion, lectura/escritura y `SEG_FAULT`.

### Terminales necesarias: 8

Usar el mismo orden de arranque que en planificacion. Antes de iniciar, configurar:

```ini
SEGMENT_MAX_SIZE=128
ALLOCATION_STRATEGY=BEST
```

1. Terminal 1 - Kernel Memory:
   ```bash
   cd kernel_memory
   ./bin/kernel_memory kernel_memory.config
   ```

2. **Terminal 2 - SWAP:**
   ```bash
   cd swap
   ./bin/swap swap.config
   ```

3. **Terminal 3 - Memory Stick (256 bytes):**
   ```bash
   cd memory_stick
   ./bin/memory_stick memory_stick.config 256
   ```

4. **Terminal 4 - CPU (1 sola CPU):**
   ```bash
   cd cpu
   ./bin/cpu cpu_0.config 0
   ```

5. **Terminal 5 - IO SLEEP:**
   ```bash
   cd io
   ./bin/io io.config SLEEP
   ```

6. **Terminal 6 - IO STDIN:**
   ```bash
   cd io
   ./bin/io io.config STDIN
   ```

7. **Terminal 7 - IO STDOUT:**
   ```bash
   cd io
   ./bin/io io.config STDOUT
   ```

8. Terminal 8 - Kernel Scheduler:
   ```bash
   cd kernel_scheduler
   ./bin/kernel_scheduler kernel_scheduler.config ../plug-n-pray-pruebas/MEMORIA_PRE_0.prc
   ```

## Configs clave antes de correr

### 1. Ruta de los Scripts en Kernel Memory

La propiedad `SCRIPTS_BASEPATH` en `kernel_memory/kernel_memory.config` debe apuntar al repositorio de pruebas:

```ini
SCRIPTS_BASEPATH=../plug-n-pray-pruebas
```

### 2. Algoritmos de Planificación en Kernel Scheduler

Modificar `kernel_scheduler/kernel_scheduler.config` para probar los distintos algoritmos:

* FIFO:
  ```ini
  PLANIFICATION_ALGORITHM=FIFO
  ```
* Round Robin:
  ```ini
  PLANIFICATION_ALGORITHM=RR
  RR_QUANTUM=1500
  ```
* Colas Multinivel con desalojo:
  ```ini
  PLANIFICATION_ALGORITHM=CMN
  QUEUES_ALGORITHMS=[FIFO,RR,FIFO,RR]
  QUEUE_PREEMPTION=TRUE
  ```
