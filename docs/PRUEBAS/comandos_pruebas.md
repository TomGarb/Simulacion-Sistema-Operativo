# Plug & Pray - Comandos para Ejecutar las Pruebas Preliminares

Este documento contiene la guía de comandos para ejecutar los scripts de prueba preliminares provistas por la cátedra (de [plug-n-pray-pruebas](file:///c:/Users/GonzaloPontnau/OneDrive/Desktop/UTN/SO/TP_2026/plug-n-pray-pruebas)) en tu entorno local o distribuido.

---

## PRUEBA 1: Planificación Preliminar

Esta prueba valida la planificación de corto plazo (FIFO, RR o CMN) y el comportamiento de las ráfagas de I/O de tipo `SLEEP`.

### Terminales Necesarias: 8

Para ejecutar esta prueba se recomienda abrir 8 terminales:
* 5 para levantar los módulos del sistema.
* 3 para levantar las interfaces de I/O correspondientes (SLEEP, STDIN, STDOUT).

#### **Orden de Ejecución de los Módulos:**

1. **Terminal 1 - Kernel Memory:**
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

5. **Terminal 5 - IO SLEEP (Tipo: SLEEP):**
   ```bash
   cd io
   ./bin/io io.config SLEEP
   ```

6. **Terminal 6 - IO STDIN (Tipo: STDIN):**
   ```bash
   cd io
   ./bin/io io.config STDIN
   ```

7. **Terminal 7 - IO STDOUT (Tipo: STDOUT):**
   ```bash
   cd io
   ./bin/io io.config STDOUT
   ```

8. **Terminal 8 - Kernel Scheduler (Inicia la Prueba):**
   ```bash
   cd kernel_scheduler
   # Reemplaza /home/utnso/plug-n-pray-pruebas/ con la ruta de tu repo de pruebas
   ./bin/kernel_scheduler kernel_scheduler.config /home/utnso/plug-n-pray-pruebas/PLANI_PRE_0.prc
   ```

---

## PRUEBA 2: Memoria Preliminar

Esta prueba busca validar la asignación dinámica de segmentos, algoritmos de selección de huecos (`BEST` o `WORST` fit), compactación de memoria, operaciones de lectura/escritura y el disparo de fallos de segmentación (`SEG_FAULT`).

### Terminales Necesarias: 8

De la misma forma que en la prueba de planificación, se necesitan las 8 terminales para dar soporte a todos los módulos:

1. **Terminal 1 - Kernel Memory:**
   *(Configura el archivo `kernel_memory.config` con `SEGMENT_MAX_SIZE=128` y la estrategia `BEST` o `WORST` fit antes de iniciar).*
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

8. **Terminal 8 - Kernel Scheduler (Inicia la Prueba):**
   ```bash
   cd kernel_scheduler
   # Se inicia con el script MEMORIA_PRE_0
   ./bin/kernel_scheduler kernel_scheduler.config /home/utnso/plug-n-pray-pruebas/MEMORIA_PRE_0.prc
   ```

---

## Configs Clave a Revisar Antes de Correr

### 1. Ruta de los Scripts en Kernel Memory
Asegúrate de que la propiedad `SCRIPTS_BASEPATH` en `kernel_memory/kernel_memory.config` apunte a la ruta absoluta donde clonaste el repositorio de pruebas:
```ini
SCRIPTS_BASEPATH=/home/utnso/plug-n-pray-pruebas
```

### 2. Algoritmos de Planificación en Kernel Scheduler
Modifica `kernel_scheduler/kernel_scheduler.config` para probar los distintos algoritmos:
* **FIFO:**
  ```ini
  PLANIFICATION_ALGORITHM=FIFO
  ```
* **Round Robin (Quantum de 1.5s):**
  ```ini
  PLANIFICATION_ALGORITHM=RR
  RR_QUANTUM=1500
  ```
* **Colas Multinivel (CMN) con Desalojo:**
  ```ini
  PLANIFICATION_ALGORITHM=CMN
  QUEUES_ALGORITHMS=[FIFO,RR,FIFO,RR]
  QUEUE_PREEMPTION=TRUE
  ```
