# Ejecucion manual de pruebas preliminares

Guia para ejecutar manualmente los scripts preliminares provistos por la catedra en
`plug-n-pray-pruebas`. Estas pruebas no son pruebas de CI/CD: se levantan varios
procesos del TP en terminales separadas y se contrastan los logs de cada modulo.

Se asume esta estructura de directorios:

```text
TP2026/
+-- plug-n-pray-pruebas/
`-- tp-2026-1c-CuervosXeneizes/
```

Si el repositorio de pruebas esta en otra ubicacion, ajustar `SCRIPTS_BASEPATH` en
`kernel_memory/kernel_memory.config` o usar configs temporales equivalentes.

## Preparacion comun

Compilar desde la raiz del TP antes de abrir las terminales:

```bash
make
```

Valores de configuracion recomendados para correr igual que la prueba preliminar:

```ini
# kernel_memory/kernel_memory.config
SEGMENT_MAX_SIZE=128
ALLOCATION_STRATEGY=BEST
SCRIPTS_BASEPATH=../plug-n-pray-pruebas
```

```ini
# kernel_scheduler/kernel_scheduler.config
PLANIFICATION_ALGORITHM=FIFO
QUEUES_ALGORITHMS=[FIFO]
RR_QUANTUM=1000
QUEUE_PREEMPTION=FALSE
SUSPENSION_TIMEOUT=60000
```

Notas:

* `SUSPENSION_TIMEOUT=60000` evita suspensiones en la corrida base. Para validar
  suspension en planificacion, bajarlo a un valor menor a `20000`.
* Con una sola CPU alcanza para las pruebas preliminares oficiales.
* Para memoria alcanza con un `memory_stick` de `256` bytes.
* Si se usan puertos distintos a los configs versionados, los cuatro configs
  deben apuntar a los mismos puertos entre si.

## Orden base de terminales

Abrir una terminal por proceso. El orden recomendado es:

1. Kernel Memory:
   ```bash
   cd kernel_memory
   ./bin/kernel_memory kernel_memory.config
   ```

2. Swap:
   ```bash
   cd swap
   ./bin/swap swap.config
   ```

3. Memory Stick:
   ```bash
   cd memory_stick
   ./bin/memory_stick memory_stick.config 256
   ```

4. Kernel Scheduler, cambiando el script inicial segun la prueba:
   ```bash
   cd kernel_scheduler
   ./bin/kernel_scheduler kernel_scheduler.config <SCRIPT_INICIAL>
   ```

5. I/O SLEEP:
   ```bash
   cd io
   ./bin/io io.config SLEEP
   ```

6. I/O STDIN, solo necesaria para memoria:
   ```bash
   cd io
   ./bin/io io.config STDIN
   ```

7. I/O STDOUT, solo necesaria para memoria:
   ```bash
   cd io
   ./bin/io io.config STDOUT
   ```

8. CPU:
   ```bash
   cd cpu
   ./bin/cpu cpu_0.config 0
   ```

La CPU se puede levantar al final para que todas las interfaces ya esten
conectadas cuando el scheduler empiece a despachar.

## Prueba 1: Planificacion preliminar

Script inicial:

```bash
./bin/kernel_scheduler kernel_scheduler.config PLANI_PRE_0.prc
```

Terminales necesarias: 6 para la corrida base (`kernel_memory`, `swap`,
`memory_stick`, `kernel_scheduler`, `io SLEEP`, `cpu`). `STDIN` y `STDOUT` no son
usadas por estos scripts.

### Que ejecutan los scripts

`PLANI_PRE_0.prc` crea cinco procesos hijos y finaliza:

* PID 1: `PLANI_PRE_1.prc`, prioridad 3.
* PID 2: `PLANI_PRE_1.prc`, prioridad 3.
* PID 3: `PLANI_PRE_2.prc`, prioridad 2.
* PID 4: `PLANI_PRE_2.prc`, prioridad 2.
* PID 5: `PLANI_PRE_3.prc`, prioridad 1.

Comportamiento esperado por script:

* `PLANI_PRE_0.prc`: debe ejecutar cinco `INIT_PROC` y luego `EXIT`. El scheduler
  debe registrar la creacion de los PID 0 a 5 y la finalizacion `SUCCESS` del
  PID 0.
* `PLANI_PRE_1.prc`: cada instancia carga `AX=1`, `BX=1`, hace `SLEEP 20000`,
  repite la carga de registros, vuelve a dormir `20000` y finaliza `SUCCESS`.
  Con `SUSPENSION_TIMEOUT=60000` no deberia pasar a suspendido. Con timeout menor
  a `20000`, deberia pasar a `SUSP. BLOCK` y luego volver cuando despierte.
* `PLANI_PRE_2.prc`: cada instancia hace un bucle CPU-bound decrementando `AX`
  desde 50 hasta 0 y finaliza `SUCCESS`. En FIFO no debe haber desalojo por
  quantum. En RR debe alternar con otros procesos CPU-bound al vencer el quantum.
* `PLANI_PRE_3.prc`: carga todos los registros generales con valores conocidos,
  hace tres `SLEEP 100` y finaliza `SUCCESS`. Al volver de cada bloqueo, la CPU
  debe conservar el contexto de registros.

### Resultado esperado en FIFO

Con la configuracion base (`PLANIFICATION_ALGORITHM=FIFO`):

* Kernel Memory debe registrar conexion de Swap, Memory Stick de 256 bytes,
  Kernel Scheduler y CPU.
* Kernel Scheduler debe registrar conexion de CPU e I/O SLEEP.
* Los seis procesos (PID 0 a 5) deben crearse y finalizar con `SUCCESS`.
* Las primeras transiciones relevantes a `EXEC` deben respetar el ingreso FIFO:
  PID 0, luego PID 1, luego PID 2. Despues avanzan los procesos restantes segun
  bloqueos y disponibilidad.
* I/O debe registrar operaciones de sleep.
* No deberia aparecer `SEG_FAULT`, `ERROR_MEMORIA`, desconexion de CPU ni logs
  de error.

### Variantes utiles de planificacion

Para validar Round Robin:

```ini
PLANIFICATION_ALGORITHM=RR
RR_QUANTUM=1000
```

Resultado esperado: los procesos CPU-bound (`PLANI_PRE_2`) deben ser desalojados
por fin de quantum y volver a `READY` hasta finalizar.

Para validar colas multinivel:

```ini
PLANIFICATION_ALGORITHM=CMN
QUEUES_ALGORITHMS=[FIFO,RR,FIFO,RR]
QUEUE_PREEMPTION=TRUE
```

Resultado esperado: la prioridad 1 de `PLANI_PRE_3` debe tener precedencia sobre
prioridad 2 y 3. Si un proceso de mayor prioridad vuelve de bloqueo mientras uno
menos prioritario esta en CPU, el scheduler debe interrumpir a la CPU y despachar
al de mayor prioridad.

## Prueba 2: Memoria preliminar

Script inicial:

```bash
./bin/kernel_scheduler kernel_scheduler.config MEMORIA_PRE_0.prc
```

Terminales necesarias: 8 (`kernel_memory`, `swap`, `memory_stick`,
`kernel_scheduler`, `io SLEEP`, `io STDIN`, `io STDOUT`, `cpu`).

Cuando `STDIN` pida 8 caracteres, ingresar exactamente 8 bytes visibles, por
ejemplo:

```text
ABCDEFGH
```

### Que ejecutan los scripts

`MEMORIA_PRE_0.prc` crea primero `MEMORIA_PRE_3.prc`, espera `10000` ms, crea
`MEMORIA_PRE_1.prc` y `MEMORIA_PRE_2.prc`, y finaliza.

Comportamiento esperado por script:

* `MEMORIA_PRE_0.prc` (PID 0): debe crear los procesos hijos en el orden indicado
  y finalizar `SUCCESS`.
* `MEMORIA_PRE_3.prc` (PID 1): reserva el segmento 0 de 16 bytes, configura
  `DI=16` y ejecuta `MOV_OUT EAX`. Con `SEGMENT_MAX_SIZE=128`, la direccion
  logica 16 cae en segmento 0, offset 16. Escribir `EAX` requiere 4 bytes, por lo
  que `offset 16 + size 4 > segmento 16`. Debe finalizar por `SEG_FAULT`.
* `MEMORIA_PRE_1.prc` (PID 2): reserva cuatro segmentos de 32 bytes, escribe el
  valor `10` en las direcciones logicas 0, 128, 256 y 384, libera los segmentos 0
  y 2, duerme `5000`, reserva un segmento 4 de 128 bytes, escribe en direccion
  logica 512 y luego lee desde 128, 384 y 512. Debe finalizar `SUCCESS`.
* `MEMORIA_PRE_2.prc` (PID 3): reserva un segmento de 64 bytes, pide `STDIN` de
  8 bytes desde direccion logica 0, espera varios `NOOP`, hace `STDOUT` de 8
  bytes desde la misma direccion, libera el segmento y finaliza `SUCCESS`.

### Resultado esperado

* Kernel Memory debe registrar conexion de Swap, Memory Stick de 256 bytes,
  Kernel Scheduler y CPU.
* Kernel Scheduler debe registrar conexion de CPU, I/O SLEEP, I/O STDIN e I/O
  STDOUT.
* Los PID 0, 1, 2 y 3 deben crearse en Kernel Memory.
* PID 0, PID 2 y PID 3 deben finalizar `SUCCESS`.
* PID 1 debe finalizar por `SEG_FAULT`; este fallo es esperado y no implica que
  la prueba falle.
* CPU debe registrar ejecucion de `MEM_ALLOC`, `MEM_FREE`, `MOV_OUT`, `MOV_IN`,
  `STDIN`, `STDOUT` y el `SEG_FAULT` del PID 1.
* Kernel Memory debe registrar creacion/liberacion de segmentos, escrituras,
  lecturas y compactacion. La compactacion esperada aparece cuando PID 2 libera
  segmentos y luego pide un segmento grande de 128 bytes.
* Memory Stick debe registrar lecturas y escrituras fisicas.
* I/O STDIN debe pedir 8 caracteres e I/O STDOUT debe imprimir los mismos 8 bytes
  ingresados.

### Criterios de falla

Considerar falla si ocurre alguno de estos casos:

* Un proceso distinto de PID 1 finaliza por `SEG_FAULT` o error de memoria.
* PID 1 no finaliza por `SEG_FAULT`.
* No se registra compactacion en la prueba de memoria.
* STDOUT no reproduce los 8 bytes ingresados por STDIN.
* La CPU se desconecta antes de que los procesos terminen.
* Alguna conexion base entre modulos no queda registrada.

## Runner automatizado local como apoyo

El repo tambien incluye un runner que levanta los mismos modulos con configs
temporales, puertos aleatorios y logs en `.ci-artifacts/plug-n-pray`:

```bash
make ci-plug-n-pray
```

Sirve como verificacion repetible, pero no reemplaza la observacion manual en
terminales pedida por la catedra.
