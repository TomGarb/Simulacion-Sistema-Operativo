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

### Comportamiento y Resultados Esperados

Esta prueba ejecuta `PLANI_PRE_0.prc` (PID 0) el cual inicia 5 procesos: PIDs 1 y 2 con prioridad 3 (`PLANI_PRE_1.prc`), PIDs 3 y 4 con prioridad 2 (`PLANI_PRE_2.prc`), y PID 5 con prioridad 1 (`PLANI_PRE_3.prc`).

1. **Caso FIFO**:
   * Los procesos se ejecutan en orden de llegada a READY (0 -> 1 -> 2 -> 3 -> 4 -> 5).
   * PID 1 y 2 ejecutan `SLEEP 20000` (20 seg), pasando a BLOCK, lo que permite el paso de los siguientes.
   * PID 3 y 4 (CPU-bound) corren 50 ciclos secuencialmente sin desalojo.
   * PID 5 setea registros, ejecuta `SLEEP 100` y termina.
2. **Caso Round Robin (RR)**:
   * Similar a FIFO, pero los procesos CPU-bound (PID 3 y 4) rotan en la CPU desalojados por Quantum.
3. **Caso Colas Multinivel (CMN)**:
   * Prioridad 1 es la más prioritaria, 3 la menos.
   * Con `QUEUE_PREEMPTION=TRUE`, cuando PID 5 (prioridad 1) vuelve de su sleep, desaloja inmediatamente al proceso en ejecución de prioridad menor (ej. PID 3 o 4).
4. **Suspensión**:
   * Con `SUSPENSION_TIMEOUT < 20000` (ej. 10000), PID 1 y 2 (que duermen 20s) se suspenden (`SUSP_BLOCK`), liberando su memoria física hacia SWAP. Al despertar pasan a `SUSP_READY` y luego `READY`.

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

### Comportamiento y Resultados Esperados

Esta prueba ejecuta `MEMORIA_PRE_0.prc` (PID 0) el cual inicia `MEMORIA_PRE_3.prc` (PID 1), `MEMORIA_PRE_1.prc` (PID 2) y `MEMORIA_PRE_2.prc` (PID 3).

1. **Secuencia de PID 1 (Fallo de Segmentación)**:
   * Asigna segmento 0 de 16 bytes.
   * Intenta escribir 4 bytes en offset 16 (fuera de límite).
   * **Resultado esperado**: CPU detecta `SEG_FAULT` y finaliza el proceso de forma anormal.
2. **Secuencia de PID 2 (Compactación y BEST FIT)**:
   * Crea 4 segmentos de 32 bytes (0-3). Ocupación: 128 bytes.
   * Escribe valor 10 en offsets lógicos.
   * Libera segmentos 0 y 2. Huecos libres: [0-31] y [64-95].
   * Pide segmento 4 de 128 bytes. No entra en los huecos liberados, por lo que se dispara compactación.
   * Post-compactación, se asigna segmento 4 y se valida que los datos en segmentos 1 y 3 persistan tras la reubicación física.
3. **Secuencia de PID 3 (E/S STDIN y STDOUT)**:
   * Pide segmento 0 de 64 bytes.
   * Llama a `STDIN 0 8`, lo que solicita 8 caracteres desde consola interactiva.
   * Llama a `STDOUT 0 8`, mostrando los mismos caracteres por consola.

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
