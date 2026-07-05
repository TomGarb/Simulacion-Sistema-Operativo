# Resultados esperados - Pruebas finales Plug & Pray

Este documento toma como fuente principal `docs/pruebas/PRUEBAS FINALES.md` y baja cada prueba a una guia operativa: que levantar, en que terminal, que configuracion minima usar y que mirar en logs.

> Regla mental: NO estamos probando "que arranque algo". Estamos probando conceptos del enunciado: conexion distribuida, planificacion, MMU/segmentacion, compactacion, suspension/desuspension, IO y mutex con herencia de prioridades. Si el log no prueba el concepto, todavia no probaste nada.

---

## 0. Preparacion comun para todas las pruebas

### Repos y paths

Las pruebas finales usan scripts del repo hermano:

```text
../plug-n-pray-pruebas
```

En `kernel_memory/*.config` completar:

```properties
SCRIPTS_BASEPATH=/ruta/absoluta/o/relativa/a/plug-n-pray-pruebas
LOG_LEVEL=INFO
```

Si copias scripts al repo local, respeta exactamente los nombres (`PLANI_PRE_0.prc`, `PCP.prc`, `PLANI_MEM.prc`, `PMP.prc`, `PHP.prc`, etc.).

### Prioridades

En estas pruebas, menor numero significa mayor prioridad:

```text
prioridad 0 > prioridad 1 > prioridad 2 > prioridad 3 > ...
```

Por eso, en `CMN`, una cola `1` debe poder desalojar una cola `2`, y una cola `0` debe desalojar a todas las demas si `QUEUE_PREEMPTION=TRUE`.

### Terminales base

Orden recomendado. La idea es que la CPU arranque al final, cuando Scheduler, Kernel Memory y Memory Sticks ya estan disponibles.

| Terminal | PC/VM sugerida | Modulo | Comando base |
| --- | --- | --- | --- |
| T1 | PC2 Memoria | Kernel Memory | `./kernel_memory/bin/kernel_memory kernel_memory/kernel_memory.config` |
| T2 | PC2 Memoria | Swap | `./swap/bin/swap swap/swap.config` |
| T3..T6 | PC3 Hardware | Memory Stick(s) | `./memory_stick/bin/memory_stick memory_stick/ms_N.config <tamano>` |
| T7 | PC1 Coordinacion | Kernel Scheduler | `./kernel_scheduler/bin/kernel_scheduler kernel_scheduler/kernel_scheduler.config <SCRIPT_INICIAL>` |
| T8 | PC1 Coordinacion | IO SLEEP | `./io/bin/io io/io.config SLEEP` |
| T9 | PC1 Coordinacion | IO STDIN | `./io/bin/io io/io.config STDIN` |
| T10 | PC1 Coordinacion | IO STDOUT | `./io/bin/io io/io.config STDOUT` |
| T11 | PC1 Coordinacion | CPU 0 | `./cpu/bin/cpu cpu/cpu_0.config 0` |

No todas las pruebas necesitan STDIN/STDOUT. Si un script no usa esas instrucciones, podes no levantarlas.

### Logs minimos a revisar

| Modulo | Que debe mostrar |
| --- | --- |
| Kernel Memory | conexion de Scheduler, CPU, Swap y Memory Sticks; creacion de procesos; creacion/liberacion de segmentos; compactacion cuando corresponda. |
| Kernel Scheduler | transiciones `NEW -> READY -> EXEC`, bloqueos, suspension/desuspension, desalojos, mutex, cambios de prioridad y motivo final de cada PID. |
| CPU | `FETCH`, instruccion ejecutada, MMU, interrupciones por quantum/prioridad/compactacion. |
| IO | pedido atendido (`SLEEP`, `STDIN`, `STDOUT`) y finalizacion de IO. |
| Memory Stick | lecturas/escrituras fisicas. |
| Swap | escrituras/lecturas de bloques cuando haya suspension. |

### Limpieza entre pruebas

Despues de cada prueba:

1. Cortar todos los modulos.
2. Reiniciar logs si queres evitar mezcla de evidencia.
3. Revisar que no queden procesos viejos escuchando en los mismos puertos.
4. Cambiar solo los valores de config indicados para la siguiente prueba.

---

## 1. Prueba Base

### Objetivo

Validar que el TP completo corre distribuido, conecta todos los modulos y puede ejecutar dos scripts base: uno de planificacion y otro de memoria.

### Configuracion final

`KernelScheduler.config`:

```properties
LOG_LEVEL=INFO
PLANIFICATION_ALGORITHM=CMN
QUEUES_ALGORITHMS=[FIFO,RR,FIFO,RR]
RR_QUANTUM=600
QUEUE_PREEMPTION=TRUE
SUSPENSION_TIMEOUT=60000
```

`KernelMemory.config`:

```properties
LOG_LEVEL=INFO
SEGMENT_MAX_SIZE=256
ALLOCATION_STRATEGY=BEST
INSTRUCTION_DELAY=250
COMPACTION_DELAY=30000
SCRIPTS_BASEPATH=../plug-n-pray-pruebas
```

Memory Stick:

```text
1 Memory Stick de 256 bytes
MEMORY_DELAY=1500
```

### Que levantar

Para `PLANI_PRE_0.prc`:

| Terminal | Modulo |
| --- | --- |
| T1 | Kernel Memory |
| T2 | Swap |
| T3 | Memory Stick 256 |
| T7 | Kernel Scheduler con `PLANI_PRE_0.prc` |
| T8 | IO `SLEEP` |
| T11 | CPU 0 |

Para `MEMORIA_PRE_0.prc`, reiniciar limpio y levantar ademas:

| Terminal | Modulo |
| --- | --- |
| T9 | IO `STDIN` |
| T10 | IO `STDOUT` |

### Resultado esperado - `PLANI_PRE_0.prc`

El script inicial crea cinco procesos:

| PID esperado | Script | Prioridad | Comportamiento esperado |
| --- | --- | ---: | --- |
| 0 | `PLANI_PRE_0.prc` | inicial | crea hijos y finaliza por `SUCCESS`. |
| 1 | `PLANI_PRE_1.prc` | 3 | ejecuta `SLEEP 20000` dos veces y finaliza. |
| 2 | `PLANI_PRE_1.prc` | 3 | igual a PID 1. |
| 3 | `PLANI_PRE_2.prc` | 2 | bucle CPU-bound y finaliza. |
| 4 | `PLANI_PRE_2.prc` | 2 | igual a PID 3. |
| 5 | `PLANI_PRE_3.prc` | 1 | prioridad mas alta; duerme varias veces y debe conservar registros al volver. |

Que mirar:

- Kernel Memory registra `Proceso Creado` para PIDs 0..5.
- Kernel Scheduler registra creacion, paso a READY/EXEC y finalizacion `SUCCESS` de todos los procesos.
- Con `CMN` + `QUEUE_PREEMPTION=TRUE`, cuando PID 5 vuelve de `SLEEP`, puede desalojar a procesos de prioridad 2 o 3.
- CPU muestra ejecucion de `INIT_PROC`, `SLEEP`, `SUB`, `JNZ`, `SET` y `EXIT`.
- En PID 5, los registros seteados antes del `SLEEP` deben seguir coherentes cuando el proceso vuelve a CPU. Si se pierden registros, el contexto no se esta persistiendo/restaurando bien.

### Resultado esperado - `MEMORIA_PRE_0.prc` en Base

OJO: esta corrida usa `SEGMENT_MAX_SIZE=256` porque asi lo indica la prueba final Base. No arrastres ciegamente el desglose viejo de memoria preliminar con `SEGMENT_MAX_SIZE=128`.

El script inicial crea:

| PID esperado | Script | Resultado esperado con config Base |
| --- | --- | --- |
| 0 | `MEMORIA_PRE_0.prc` | crea hijos y finaliza por `SUCCESS`. |
| 1 | `MEMORIA_PRE_3.prc` | `SEG_FAULT`: reserva segmento 0 de 16 bytes y escribe 4 bytes desde direccion logica 16; offset 16 + 4 excede el limite 16. |
| 2 | `MEMORIA_PRE_1.prc` | en este repo, con `SEGMENT_MAX_SIZE=256`, el primer `MOV_OUT` a dir logica 0 entra, pero el siguiente `MOV_OUT` a dir logica 128 traduce a segmento 0 offset 128; como el segmento 0 mide 32 bytes, debe terminar por `SEG_FAULT`. Esto NO coincide con el desglose preliminar clasico de 128. |
| 3 | `MEMORIA_PRE_2.prc` | pide STDIN de 8 bytes, luego STDOUT de los mismos bytes y finaliza si IO/memoria responden bien. |

Que mirar:

- `STDIN` pide 8 caracteres.
- `STDOUT` imprime exactamente lo leido para PID 3.
- Los `SEG_FAULT` deben explicarse por MMU/limite de segmento, no por caida de modulo.
- No debe haber `BSOD`, desconexiones o errores de conexion.

---

## 2. Prueba Planificacion Corto Plazo

### Objetivo

Validar desalojo por prioridad en planificacion de corto plazo con `CMN`.

### Configuracion final

`KernelScheduler.config`:

```properties
LOG_LEVEL=INFO
PLANIFICATION_ALGORITHM=CMN
QUEUES_ALGORITHMS=[FIFO,RR,RR,RR]
RR_QUANTUM=1500
QUEUE_PREEMPTION=TRUE
SUSPENSION_TIMEOUT=35000
```

`KernelMemory.config`:

```properties
LOG_LEVEL=INFO
SEGMENT_MAX_SIZE=256
ALLOCATION_STRATEGY=BEST
INSTRUCTION_DELAY=500
COMPACTION_DELAY=30000
SCRIPTS_BASEPATH=../plug-n-pray-pruebas
```

Memory Stick:

```text
1 Memory Stick de 256 bytes
MEMORY_DELAY=1500
```

### Que levantar

| Terminal | Modulo |
| --- | --- |
| T1 | Kernel Memory |
| T2 | Swap |
| T3 | Memory Stick 256 |
| T7 | Kernel Scheduler con `PCP.prc` |
| T8 | IO `SLEEP` |
| T11 | CPU 0 |

### Scripts involucrados

`PCP.prc` crea:

| Script | Prioridad | Idea de la prueba |
| --- | ---: | --- |
| `PCP_1.prc` x4 | 3 | procesos de baja prioridad con loop (`SET PC 0`). |
| `PCP_2.prc` x2 | 2 | procesos intermedios con sleeps. |
| `PCP_3.prc` x1 | 1 | proceso de mayor prioridad con sleeps y loop. |

### Resultado esperado

Que tiene que pasar:

1. Primero aparece carga de prioridad 3.
2. Cuando entran procesos prioridad 2, deben tener preferencia sobre prioridad 3.
3. Cuando entra el proceso prioridad 1, debe poder desalojar al proceso menos prioritario que esta ejecutando.
4. En los logs del Scheduler debe verse el desalojo por cola mas prioritaria, con forma equivalente a:

```text
## (<pid_desalojado>) Prioridad: <p_actual> - Desalojado por cola mas prioritaria por el proceso <pid_nuevo> con prioridad <p_nueva>
```

Que NO esperar:

- No uses esta prueba como prueba de finalizacion limpia de todos los procesos: `PCP_1.prc` y `PCP_3.prc` tienen loops con `SET PC 0` para sostener carga. Cortala manualmente cuando hayas verificado el desalojo.
- No alcanza con ver `READY -> EXEC`. El concepto a probar es que una cola mas prioritaria interrumpe a una menos prioritaria.

---

## 3. Prueba Memoria

### Objetivo

Validar asignacion de huecos libres, compactacion y preservacion de datos despues de compactar.

### Configuracion final

`KernelScheduler.config`:

```properties
LOG_LEVEL=INFO
PLANIFICATION_ALGORITHM=RR
RR_QUANTUM=1500
QUEUE_PREEMPTION=TRUE
SUSPENSION_TIMEOUT=35000
```

`KernelMemory.config` primera corrida:

```properties
LOG_LEVEL=INFO
SEGMENT_MAX_SIZE=128
ALLOCATION_STRATEGY=BEST
INSTRUCTION_DELAY=500
COMPACTION_DELAY=30000
SCRIPTS_BASEPATH=../plug-n-pray-pruebas
```

Repetir la prueba cambiando solo:

```properties
ALLOCATION_STRATEGY=WORST
```

Memory Sticks:

```text
4 Memory Sticks: 16, 32, 64 y 128 bytes
MEMORY_DELAY=1500 en todos
```

Aunque el documento final repite nombres `MemoryStick_1`/`MemoryStick_2`, para esta prueba la lectura practica es: levanta cuatro procesos `memory_stick`, cada uno con puerto propio y tamano `16`, `32`, `64`, `128`.

### Que levantar

| Terminal | Modulo |
| --- | --- |
| T1 | Kernel Memory |
| T2 | Swap |
| T3 | Memory Stick 16 |
| T4 | Memory Stick 32 |
| T5 | Memory Stick 64 |
| T6 | Memory Stick 128 |
| T7 | Kernel Scheduler con `PLANI_MEM.prc` |
| T11 | CPU 0 |

No necesitas IO para `PLANI_MEM.prc`.

### Resultado esperado

`PLANI_MEM.prc` hace, en orden:

| Paso | Accion | Que validar |
| --- | --- | --- |
| 1 | `MEM_ALLOC 0 64` y escribe `64` en dir logica 0 | segmento 0 creado y escritura fisica exitosa. |
| 2 | `MEM_ALLOC 1 32` y escribe `65` en dir logica 128 | segmento 1 creado; con `SEGMENT_MAX_SIZE=128`, dir 128 = segmento 1 offset 0. |
| 3 | `MEM_ALLOC 2 16` y escribe `66` en dir logica 256 | segmento 2 creado. |
| 4 | `MEM_ALLOC 3 32` y escribe `67` en dir logica 384 | segmento 3 creado. |
| 5 | `MEM_ALLOC 4 64` y escribe `68` en dir logica 512 | segmento 4 creado. |
| 6 | `MEM_FREE 0` | queda un hueco libre al inicio. |
| 7 | `MEM_ALLOC 5 32` y escribe `69` en dir logica 640 | la ubicacion depende de BEST/WORST. |
| 8 | `MEM_ALLOC 6 48` y escribe `70` en dir logica 768 | en una estrategia debe requerir compactacion. |
| 9 | `MOV_IN` sobre dirs 128, 256, 384, 512, 640, 768 | deben leerse los mismos valores escritos antes/despues de compactar. |

### Diferencia BEST vs WORST

Con memoria total 240 bytes y `SEGMENT_MAX_SIZE=128`:

- En `BEST`, despues de liberar segmento 0, el alloc de 32 tiende a ocupar el hueco exacto final de 32; el alloc de 48 todavia entra en el hueco inicial de 64. Puede no compactar.
- En `WORST`, el alloc de 32 puede partir el hueco grande de 64, dejando huecos separados de 32 y 32; el alloc de 48 no entra en ningun hueco individual aunque haya espacio total. Ahi debe compactar.

Resultado final exigido por catedra:

- En una de las dos estrategias se observa compactacion.
- Kernel Memory loguea inicio y fin de compactacion:

```text
## Inicio de compactacion
## Fin de compactacion
```

- Kernel Scheduler tambien se entera de la compactacion y detiene/desaloja lo necesario mientras dure.
- Despues de compactar, las lecturas devuelven los valores correctos. Si despues de compactar cambian valores, la compactacion movio bytes pero no actualizo bases/tablas correctamente. ESO ES GRAVE.

---

## 4. Prueba Planificacion Mediano Plazo

### Objetivo

Validar bloqueo por IO, suspension a `SUSP. BLOCK`, desuspension a `SUSP. READY/READY`, uso de Swap y desbloqueo correcto.

### Configuracion final

`KernelScheduler.config`:

```properties
LOG_LEVEL=INFO
PLANIFICATION_ALGORITHM=CMN
QUEUES_ALGORITHMS=[FIFO,FIFO,FIFO,FIFO]
RR_QUANTUM=1500
QUEUE_PREEMPTION=TRUE
SUSPENSION_TIMEOUT=10000
```

`KernelMemory.config`:

```properties
LOG_LEVEL=INFO
SEGMENT_MAX_SIZE=128
ALLOCATION_STRATEGY=BEST
INSTRUCTION_DELAY=500
COMPACTION_DELAY=30000
SCRIPTS_BASEPATH=../plug-n-pray-pruebas
```

Memory Sticks:

```text
4 Memory Sticks: 16, 16, 32 y 64 bytes
MEMORY_DELAY=1500 en todos
```

### Que levantar

| Terminal | Modulo |
| --- | --- |
| T1 | Kernel Memory |
| T2 | Swap |
| T3 | Memory Stick 16 |
| T4 | Memory Stick 16 |
| T5 | Memory Stick 32 |
| T6 | Memory Stick 64 |
| T7 | Kernel Scheduler con `PMP.prc` |
| T8 | IO `SLEEP` |
| T9 | IO `STDIN` |
| T10 | IO `STDOUT` |
| T11 | CPU 0 |

### Entrada manual

Cada vez que `STDIN` pida texto, ingresar 16 caracteres para respetar el tamano solicitado por los scripts. Ejemplos utiles:

```text
AAAABBBBCCCCDDDD
EEEEFFFFGGGGHHHH
1111222233334444
5555666677778888
```

### Scripts involucrados

| Script | Que hace |
| --- | --- |
| `PMP.prc` | crea procesos con pausas entre `INIT_PROC`. |
| `PMP_1.prc` | reserva 64 bytes, hace cuatro `STDIN` de 16 bytes, duerme 60000 ms y luego hace cuatro `STDOUT`. |
| `PMP_2.prc` | reserva 32 bytes, hace dos `STDIN`, duerme 30000 ms, luego `STDOUT`. |
| `PMP_3.prc` | igual a `PMP_2.prc`. |
| `PMP_4.prc` | reserva cuatro segmentos de 32 bytes, duerme y libera gradualmente. |

### Resultado esperado

Que mirar:

- Los procesos que quedan bloqueados mas de `SUSPENSION_TIMEOUT=10000` pasan de `BLOCK` a `SUSP. BLOCK`.
- Kernel Scheduler solicita a Kernel Memory suspender esos procesos.
- Kernel Memory mueve datos a Swap; Swap loguea escrituras de bloques.
- Cuando termina la IO o vuelve a haber memoria disponible, el proceso pasa a `SUSP. READY` y luego a `READY`.
- Los `STDOUT` deben imprimir el mismo contenido ingresado por `STDIN` antes de la suspension.

Logs conceptuales esperados:

```text
## (<pid>) Pasa del estado BLOCK al estado SUSP. BLOCK
## (<pid>) finaliz IO y pasa a READY / SUSP. READY
## Escritura del bloque: <n>
## Lectura del bloque: <n>
```

Si el proceso vuelve pero imprime basura, el problema no es IO: el problema es persistencia de memoria/contexto durante suspension. No maquilles eso con sleeps mas grandes; hay que arreglar el contrato Scheduler-Memory-Swap.

---

## 5. Prueba Herencia de Prioridades

### Objetivo

Validar mutexes y herencia temporal de prioridades. El dueno de un mutex debe heredar la prioridad del proceso mas prioritario que esta esperando por ese mutex.

### Configuracion final

`KernelScheduler.config`:

```properties
LOG_LEVEL=INFO
PLANIFICATION_ALGORITHM=CMN
QUEUES_ALGORITHMS=[FIFO,FIFO,FIFO,FIFO,FIFO,FIFO]
RR_QUANTUM=1500
QUEUE_PREEMPTION=TRUE
SUSPENSION_TIMEOUT=10000
```

`KernelMemory.config`:

```properties
LOG_LEVEL=INFO
SEGMENT_MAX_SIZE=128
ALLOCATION_STRATEGY=BEST
INSTRUCTION_DELAY=500
COMPACTION_DELAY=30000
SCRIPTS_BASEPATH=../plug-n-pray-pruebas
```

Memory Sticks:

```text
2 Memory Sticks: 16 y 16 bytes
MEMORY_DELAY=1500 en ambos
```

### Que levantar

| Terminal | Modulo |
| --- | --- |
| T1 | Kernel Memory |
| T2 | Swap |
| T3 | Memory Stick 16 |
| T4 | Memory Stick 16 |
| T7 | Kernel Scheduler con `PHP.prc` |
| T8 | IO `SLEEP` |
| T11 | CPU 0 |

No necesitas STDIN/STDOUT.

### Scripts involucrados

`PHP.prc` crea tres mutexes y procesos con prioridades 5, 4, 3, 2 y 1.

| Script | Prioridad | Rol |
| --- | ---: | --- |
| `PHP_1.prc` | 5 | toma `MUTEX_1`, trabaja, duerme y libera. |
| `PHP_2.prc` | 4 | luego toma `MUTEX_2`, trabaja, duerme y libera. |
| `PHP_3.prc` x5 | 3 | procesos que quedan vivos mas tiempo; usan `MUTEX_3`. |
| `PHP_4.prc` | 2 | espera y luego intenta tomar `MUTEX_1`. |
| `PHP_5.prc` | 1 | espera y luego intenta tomar `MUTEX_2`. |

### Resultado esperado

Que mirar:

1. Se crean `MUTEX_1`, `MUTEX_2`, `MUTEX_3`.
2. Un proceso de baja prioridad toma un mutex.
3. Mas tarde, un proceso de mayor prioridad intenta tomar ese mismo mutex y queda bloqueado.
4. El dueno del mutex hereda temporalmente la prioridad mas alta.
5. Cuando libera el mutex, el dueno debe recuperar su prioridad base o recalcular su prioridad efectiva segun otros waiters.

Logs esperados:

```text
## (<pid>) Toma el Mutex MUTEX_1
## <pid_dueno> Cambio de prioridad: <base> - <heredada>
## (<pid_dueno>) Libera el Mutex MUTEX_1
## <pid_dueno> Cambio de prioridad: <heredada> - <base>
```

Para `MUTEX_2` debe pasar el mismo concepto con `PHP_2` y `PHP_5`.

La prueba final pide esperar hasta que solo queden procesos creados a partir de `PHP_3.prc`. Eso significa:

- `PHP_1`, `PHP_2`, `PHP_4` y `PHP_5` ya resolvieron sus mutexes y finalizaron.
- Los `PHP_3` pueden seguir vivos/looping; no confundas eso con falla.

Si nunca ves cambio de prioridad, no hay herencia. Si ves cambio pero el dueno no corre antes que procesos menos importantes, la herencia esta calculada pero no integrada al scheduler. Ambas fallas son de concepto, no de formato de log.

---

## 6. Prueba Estabilidad General

### Objetivo

Validar robustez frente al escenario que indique el ayudante: sin esperas activas visibles, sin leaks relevantes y sin procesos colgados por mala sincronizacion.

### Que levantar

Lo que indique el ayudante evaluador. Usar la misma disciplina:

1. Kernel Memory.
2. Swap.
3. Memory Sticks necesarios.
4. Kernel Scheduler con el script indicado.
5. IOs necesarias.
6. CPU(s) al final.

### Resultado esperado

- CPU del sistema razonable cuando no hay trabajo. Si un modulo consume CPU constantemente mientras espera eventos, hay busy wait.
- No aparecen logs repetidos infinitos de error por la misma causa.
- No hay desconexiones inesperadas entre modulos.
- No hay crecimiento indefinido de memoria del proceso durante una corrida estable.
- Al finalizar o cortar la prueba, los modulos liberan recursos sin dejar puertos ocupados.

Herramientas utiles en Linux:

```bash
top
htop
ps aux | grep -E 'kernel|cpu|io|memory|swap'
valgrind --leak-check=full ./modulo/bin/modulo ...
```

Us `valgrind` solo si el ayudante o el equipo lo decide para diagnostico; para la prueba manual rapida, primero valid comportamiento y logs.

---

## 7. Checklist final de aprobacion manual

Antes de ir al laboratorio, cada prueba final deberia tener evidencia de:

- [ ] Arranque distribuido en mas de una VM/PC.
- [ ] Todos los modulos conectan segun el diagrama del enunciado.
- [ ] `LOG_LEVEL=INFO` en configs finales.
- [ ] `SCRIPTS_BASEPATH` apunta al repo `plug-n-pray-pruebas` correcto.
- [ ] Prueba Base ejecutada con `PLANI_PRE_0.prc`.
- [ ] Prueba Base ejecutada con `MEMORIA_PRE_0.prc`.
- [ ] PCP muestra desalojo por prioridad.
- [ ] Memoria muestra compactacion en una estrategia y preservacion de datos.
- [ ] PMP muestra suspension/desuspension y Swap.
- [ ] PHP muestra herencia y restauracion/recalculo de prioridades.
- [ ] Estabilidad sin busy wait ni leaks evidentes.

Si una prueba falla, no sigas acumulando cambios a ciegas. Aisla: script, config, modulo, log exacto y concepto roto. CONCEPTOS > PARCHE.
