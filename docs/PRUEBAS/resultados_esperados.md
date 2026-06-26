# Resultados Esperados de las Pruebas Preliminares y de Integración (CI)

Este documento describe el comportamiento detallado y los resultados esperados para cada una de las pruebas de la cátedra y los scripts de integración automatizada del CI, permitiendo verificar el correcto funcionamiento del TP a través de los logs y estados de los procesos.

---

## 1. Prueba 1: Planificación Preliminar

* **Script Inicial:** [PLANI_PRE_0.prc](file:///c:/Users/GonzaloPontnau/OneDrive/Desktop/UTN/SO/TP_2026/plug-n-pray-pruebas/PLANI_PRE_0.prc)
* **Parámetro Base:** `SUSPENSION_TIMEOUT = 25000` (alto, para evitar suspensión involuntaria inicial) o menor a `20000` si se quiere validar la suspensión de `PLANI_PRE_1`.

### Secuencia del Proceso Inicial (`PID 0` / `PLANI_PRE_0.prc`)
1. El Kernel Scheduler crea el proceso inicial `PLANI_PRE_0` (PID 0) en estado `NEW` y pasa a `READY` y luego a `EXEC`.
2. `PID 0` ejecuta sus instrucciones secuenciales `INIT_PROC` e inicializa 5 procesos en este orden:
   * `PID 1` -> script `PLANI_PRE_1.prc` con prioridad 3.
   * `PID 2` -> script `PLANI_PRE_1.prc` con prioridad 3.
   * `PID 3` -> script `PLANI_PRE_2.prc` con prioridad 2.
   * `PID 4` -> script `PLANI_PRE_2.prc` con prioridad 2.
   * `PID 5` -> script `PLANI_PRE_3.prc` con prioridad 1.
3. `PID 0` ejecuta `EXIT` y finaliza su ejecución de forma normal.

---

### Comportamiento según el Algoritmo de Planificación:

#### **Caso A: FIFO (First In, First Out)**
* Los procesos se ejecutan en el orden exacto en que ingresaron a la cola de `READY`:
  1. `PID 1` (corre, hace `SLEEP 20000` y pasa a `BLOCK`).
  2. `PID 2` (corre, hace `SLEEP 20000` y pasa a `BLOCK`).
  3. `PID 3` (corre su bucle completo de 50 ciclos de cómputo y finaliza con `EXIT`).
  4. `PID 4` (corre su bucle completo de 50 ciclos de cómputo y finaliza con `EXIT`).
  5. `PID 5` (corre sus asignaciones, hace `SLEEP 100` y pasa a `BLOCK`).
* Las prioridades (1, 2, 3) no tienen ninguna injerencia en el orden de ejecución.

#### **Caso B: RR (Round Robin)**
* Igual que FIFO, pero `PID 3` y `PID 4` (procesos CPU-bound) serán desalojados periódicamente cada vez que expire su quantum (`RR_QUANTUM`), volviendo al final de la cola de `READY`.
* Debes observar en los logs de CPU y Scheduler la rotación constante entre `PID 3` y `PID 4` hasta que ambos finalicen.

#### **Caso C: CMN (Colas Multinivel)**
Las prioridades (donde 1 es la más prioritaria, y 3 es la menos prioritaria) determinan qué cola se ejecuta primero.

1. **Sin Preempción (`QUEUE_PREEMPTION = FALSE`):**
   * El scheduler buscará siempre procesos en la cola más prioritaria disponible (Cola 1 -> `PID 5`).
   * `PID 5` se ejecuta, hace `SLEEP 100` y se bloquea.
   * Al estar la Cola 1 vacía (bloqueado), el scheduler pasa a la Cola 2 (`PID 3` y `PID 4`).
   * `PID 3` se ejecuta hasta terminar (ya que no hay desalojo entre colas). Luego `PID 4` se ejecuta hasta terminar.
   * Finalmente, se ejecutan `PID 1` y `PID 2` (prioridad 3) cuando despierten de sus sleeps.

2. **Con Preempción (`QUEUE_PREEMPTION = TRUE`):**
   * `PID 5` (prioridad 1) se ejecuta y pasa a `BLOCK` por `SLEEP 100`.
   * El scheduler manda a ejecutar `PID 3` (prioridad 2).
   * Cuando `PID 5` despierta (pasa a `READY` en Cola 1), como su prioridad es mayor a la de `PID 3` ($1 < 2$), el scheduler debe **desalojar a `PID 3` inmediatamente** enviando una interrupción a la CPU.
   * `PID 3` es desalojado y vuelve a `READY`. `PID 5` toma el control de la CPU.

#### **Caso D: Suspensión de Procesos (Mediano Plazo)**
* Si configuras `SUSPENSION_TIMEOUT = 10000` (10 segundos):
* Como `PID 1` y `PID 2` solicitan `SLEEP 20000` (20 segundos), al pasar 10 segundos bloqueados, el Kernel Scheduler debe moverlos al estado `SUSP. BLOCK`.
* Se debe solicitar al Kernel Memory liberar sus recursos enviando sus datos a SWAP.
* Al despertar, pasarán a `SUSP. READY` y luego a `READY` cuando haya espacio libre en la memoria.

#### **Verificación de Registros (`PID 5` / `PLANI_PRE_3.prc`):**
* Este proceso carga registros específicos: AX=1, BX=2, CX=3, DX=4, EAX=1001, EBX=1001...
* Se bloquea con `SLEEP 100`.
* **Resultado Esperado:** Al reanudarse en la CPU tras el sleep, los logs de ejecución de instrucciones deben mostrar que los valores de los registros se mantuvieron intactos.

---

## 2. Prueba 2: Memoria Preliminar

* **Script Inicial:** [MEMORIA_PRE_0.prc](file:///c:/Users/GonzaloPontnau/OneDrive/Desktop/UTN/SO/TP_2026/plug-n-pray-pruebas/MEMORIA_PRE_0.prc)
* **Parámetro Base:** `SEGMENT_MAX_SIZE = 128` en `kernel_memory.config`, y al menos 1 `Memory Stick` de 256 bytes conectado.

### Secuencia del Proceso `PID 1` (`MEMORIA_PRE_3.prc`)
* Es el primer proceso iniciado por `MEMORIA_PRE_0`.
* Reserva el Segmento 0 con tamaño **16 bytes**.
* Intenta escribir el registro `EAX` (4 bytes) en la dirección lógica 16.
* **Resultado Esperado:** La MMU calcula:
  $$\text{Segmento} = \lfloor 16 / 128 \rfloor = 0$$
  $$\text{Desplazamiento} = 16 \pmod{128} = 16$$
  Validación de límite: $\text{Desplazamiento} (16) + \text{Tamaño de Escritura} (4) = 20 > \text{Tamaño Segmento} (16)$.
* Al exceder el tamaño asignado, la CPU detiene la ejecución y reporta un fallo de segmentación.
* **Log del Scheduler:** `## (1) finalizó su ejecución con motivo de Error: Segmentation Fault (SEG_FAULT)`

---

### Secuencia del Proceso `PID 2` (`MEMORIA_PRE_1.prc`)
1. Realiza `MEM_ALLOC` de 4 segmentos de 32 bytes cada uno (segmentos 0, 1, 2 y 3).
   * La memoria del Memory Stick (256 bytes) queda ocupada de la siguiente forma (asumiendo asignación contigua inicial):
     `[Seg 0: 0-31] [Seg 1: 32-63] [Seg 2: 64-95] [Seg 3: 96-127] [Libre: 128-255]`
2. Escribe el valor 10 (`AX=10`) en las direcciones lógicas 0, 128, 256 y 384.
   * Dirección 0 -> Segmento 0, Offset 0.
   * Dirección 128 -> Segmento 1, Offset 0.
   * Dirección 256 -> Segmento 2, Offset 0.
   * Dirección 384 -> Segmento 3, Offset 0.
3. Ejecuta `MEM_FREE 0` y `MEM_FREE 2`.
   * Los segmentos 0 y 2 se liberan, dejando huecos libres en la memoria física:
     `[Hueco Libre: 0-31] [Seg 1: 32-63] [Hueco Libre: 64-95] [Seg 3: 96-127] [Libre: 128-255]`
4. Tras un `SLEEP 5000`, ejecuta `MEM_ALLOC 4 128` (segmento 4 de 128 bytes).
   * **Algoritmo BEST/WORST FIT:** El segmento 4 (128 bytes) se ubica en el hueco final libre (`128-255`), que es el único de tamaño suficiente.
5. Asigna `DI = 512` y ejecuta `MOV_OUT AX` para escribir en la dirección lógica 512 ($\text{Segmento 4}, \text{Offset } 0$).
6. Lee los valores de las direcciones lógicas 128 (Seg 1), 384 (Seg 3) y 512 (Seg 4) y valida que todos contengan el valor `10` original.

---

### Secuencia del Proceso `PID 3` (`MEMORIA_PRE_2.prc`)
1. Reserva el segmento 0 de 64 bytes.
2. Ejecuta `STDIN 0 8` (dirección lógica 0, tamaño 8 bytes).
   * **Resultado Esperado:** La consola de I/O de tipo STDIN debe pedir al usuario que ingrese 8 caracteres. Supongamos que el usuario ingresa `"HOLA SO"`.
   * El texto se guarda en el Memory Stick en la dirección física de base del segmento 0.
3. Tras varios `NOOP`, ejecuta `STDOUT 0 8`.
   * **Resultado Esperado:** La consola de I/O de tipo STDOUT debe leer del Memory Stick la dirección física asociada a la dirección lógica 0 e imprimir por pantalla `"HOLA SO"`.
4. El proceso libera el segmento 0 y finaliza normalmente.

---

## 3. Pruebas de Integración de CI (`scripts/ci/`)

Estas pruebas son los escenarios oficiales automatizados que la cátedra utiliza para evaluar las entregas del TP a través del pipeline de integración.

### A. Checkpoint 2 (`scripts/ci/integration-cp2.sh`)
Esta prueba corre con planificación **Round Robin** (`RR_QUANTUM=100`) y ejecuta el script `init.pseudo` (PID 0) y su hijo `child.pseudo` (PID 1):

1. **Escritura y Lectura de Memoria:**
   * PID 0 reserva el segmento 0 (64 bytes).
   * Ejecuta `STDOUT` en dirección lógica 32 para leer 4 bytes.
   * Ejecuta `STDIN` en dirección lógica 64 para escribir 4 bytes (enviando `"wxyz"` por consola).
   * **Logs Esperados:**
     * `## PID: 0 - Segmento Creado 0 - Tamaño: 64`
     * `## PID: 0 - Lectura - Dir. Física: 32 - Tamaño: 4`
     * `## PID: 0 - Escritura - Dir. Física: 64 - Tamaño: 4`
2. **Mutex y Bloqueo:**
   * PID 0 crea y adquiere `LOCK_A`, ejecuta `SLEEP 20` y luego lo libera.
   * **Logs Esperados:**
     * `## (0) Toma el Mutex LOCK_A`
     * `## (0) Libera el Mutex LOCK_A`
3. **Creación de Proceso Hijo:**
   * PID 0 crea a PID 1 (`child.pseudo`) con prioridad 1. Ambos terminan exitosamente (`SUCCESS`).

---

### B. Checkpoint 3 (`scripts/ci/integration-cp3.sh`)
Esta prueba valida la **Planificación CMN (Colas Multinivel)**, el **Desalojo Prioritario** y la **Herencia de Prioridades (Priority Inheritance)**:

1. **Configuración inicial:**
   * Se definen 3 colas de prioridades (`[FIFO, RR, FIFO]`) con `QUEUE_PREEMPTION=TRUE`.
   * PID 0 (`init.pseudo`) crea a:
     * `PID 1` (`low_owner.pseudo`) con prioridad 2.
     * `PID 2` (`low_worker.pseudo`) con prioridad 2.
   * PID 1 toma el Mutex `LOCK_A` y entra en un bucle infinito local (`SET AX 1`, `JNZ AX 2`).
2. **Desalojo y Bloqueo por Mutex:**
   * PID 0 crea a `PID 3` (`high_waiter.pseudo`) con prioridad 0 (máxima prioridad).
   * Al crearse `PID 3`, desaloja de inmediato a cualquier proceso menos prioritario que esté en CPU.
   * **Log Esperado:** `## (X) Prioridad: Y - Desalojado por cola más prioritaria por el proceso 3 con prioridad 0`
   * `PID 3` intenta ejecutar `MUTEX_LOCK LOCK_A`. Como el Mutex pertenece a `PID 1` (de prioridad menor), `PID 3` se bloquea.
3. **Herencia de Prioridad:**
   * Al bloquearse `PID 3` (prioridad 0), `PID 1` (dueño de `LOCK_A`) debe heredar temporalmente la prioridad 0 para poder terminar rápido y liberar el mutex.
   * **Log Esperado:** `## 1 Cambio de prioridad: 2 - 0`
   * Esto permite a `PID 1` ejecutarse por sobre `PID 2` (que sigue en prioridad 2) y resolver la sección crítica.
