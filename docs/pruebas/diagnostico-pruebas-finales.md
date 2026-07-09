# Diagnostico de pruebas finales

Fecha de revision: 2026-07-08

Actualizacion: 2026-07-09, despues de correcciones focalizadas en memoria/scheduler.

Fuente de criterios: [`PRUEBAS FINALES.md`](./PRUEBAS%20FINALES.md) y [`resultados-esperados.md`](./resultados-esperados.md).

Alcance: revision de comportamiento por prueba, contrastando acciones de los modulos con logs y timestamps. No se modifico codigo durante el diagnostico.

## Evidencia usada

Se generaron corridas locales con las configuraciones de `pruebas_configs/` y los scripts finales del repositorio hermano:

```text
/home/utnso/Desktop/TP2026/plug-n-pray-pruebas
```

Directorios de evidencia:

```text
/tmp/tp_final_review_20260708_r3
/tmp/tp_final_review_20260708_focus
/tmp/tp_final_review_20260708_php_focus
```

Nota: algunos logs de CPU terminan con `Kernel Memory no respondio al Fetch` despues del corte controlado del runner. Esos eventos ocurrieron cuando la corrida ya habia capturado la evidencia objetivo y se estaban apagando modulos, por lo que no se toman como red flags del TP.

## Resumen ejecutivo

| Prueba | Estado diagnostico | Hallazgo principal |
| --- | --- | --- |
| Base - `PLANI_PRE_0.prc` | OK con observaciones | Conexiones y desalojos por prioridad visibles. |
| Base - `MEMORIA_PRE_0.prc` | OK con observaciones | `SEG_FAULT` esperados y STDIN/STDOUT funcional para PID 3. |
| PCP | OK | Se observan desalojos por cola mas prioritaria. |
| Memoria BEST/WORST | OK | WORST compacta y finaliza; BEST finaliza sin compactar. |
| PMP | Corregida y validada | PID 4 ya no finaliza `ERROR_MEMORIA`; espera memoria, se reintenta y termina `SUCCESS`. |
| PHP | Parcial | `MUTEX_1` valida herencia completa; `MUTEX_2` no valida la herencia esperada porque el orden se invierte. |

## Red flags

### 1. PMP finaliza un proceso por `ERROR_MEMORIA` antes de resolver presion de memoria

Evidencia principal:

```text
/tmp/tp_final_review_20260708_focus/pmp/logs/KERNEL_SCHEDULER.log
```

Eventos relevantes:

```text
01:42:53:147 - PID 0 finalizo SUCCESS
01:42:54:162 - PID 4 finalizo con motivo ERROR_MEMORIA
01:42:58:621 - PID 2 pasa BLOCK -> SUSP. BLOCK
01:43:03:663 - PID 3 pasa BLOCK -> SUSP. BLOCK
01:43:04:668 - PID 1 pasa BLOCK -> SUSP. BLOCK
01:43:20:592 - PID 2 pasa SUSP. BLOCK -> SUSP. READY
01:43:23:605 - Kernel Memory des-suspende PID 2
01:43:26:134 - PID 2 ejecuta STDOUT
01:43:50:595 - PID 3 pasa SUSP. BLOCK -> SUSP. READY
01:43:53:611 - Kernel Memory des-suspende PID 3
01:43:56:156 - PID 3 ejecuta STDOUT
```

Swap tambien registra movimiento real:

```text
01:43:00:128 - Escritura del bloque: 0
01:43:05:165 - Escritura del bloque: 1
01:43:09:680 - Escritura del bloque: 2
01:43:20:592 - Lectura del bloque: 0
01:43:50:595 - Lectura del bloque: 1
```

Diagnostico:

`PMP_4.prc` empieza con cuatro `MEM_ALLOC 32`. Cuando intenta reservar el primer segmento, los procesos previos ya ocupan la memoria disponible. El proceso termina inmediatamente con `ERROR_MEMORIA`, antes de que venza el `SUSPENSION_TIMEOUT=10000` de los procesos bloqueados y antes de que la suspension libere espacio.

Esto es grave para la prueba de planificacion de mediano plazo porque el escenario espera observar bloqueo, suspension, desuspension, Swap y desbloqueos. Aunque PID 1, 2 y 3 muestran suspension/desuspension, PID 4 muere antes de cumplir su rol de liberar memoria gradualmente.

Punto de codigo relacionado:

```text
kernel_scheduler/src/syscalls.c
```

La ruta de `MEM_ALLOC` fallido termina el proceso con `ERROR_MEMORIA` mediante `atender_mem_con_recursos(...)`; no queda bloqueado ni se reintenta cuando Kernel Memory avisa memoria disponible.

### 2. PHP no prueba herencia en `MUTEX_2` por orden invertido

Evidencia principal:

```text
/tmp/tp_final_review_20260708_php_focus/php/logs/KERNEL_SCHEDULER.log
```

Eventos relevantes de `MUTEX_2`:

```text
01:59:08:751 - PID 9 toma MUTEX_2
01:59:09:763 - PID 9 libera MUTEX_2
01:59:10:277 - PID 9 finaliza SUCCESS
02:00:53:781 - PID 2 toma MUTEX_2
02:05:30:458 - PID 2 libera MUTEX_2
02:05:30:964 - PID 2 finaliza SUCCESS
```

Segun los scripts finales:

```text
PHP_2.prc - prioridad 4 - deberia tomar MUTEX_2 y trabajar.
PHP_5.prc - prioridad 1 - deberia esperar por MUTEX_2 y forzar herencia.
```

Diagnostico:

El orden observado invierte la intencion pedagogica: el proceso mas prioritario (`PHP_5`, PID 9, prioridad 1) toma y libera `MUTEX_2` antes de que el supuesto duenio de menor prioridad (`PHP_2`, PID 2, prioridad 4) lo tome. Por lo tanto, no se observa un proceso de alta prioridad bloqueado esperando por el mutex ni un cambio de prioridad del duenio asociado a `MUTEX_2`.

Esto no significa que la tabla de mutex no funcione, sino que la corrida no valida el concepto pedido para `MUTEX_2`.

### 3. PHP valida `MUTEX_1`, pero con latencia alta por suspension/desuspension

Evidencia principal:

```text
/tmp/tp_final_review_20260708_php_focus/php/logs/KERNEL_SCHEDULER.log
```

Eventos relevantes:

```text
01:58:46:342 - PID 1 toma MUTEX_1
01:59:28:757 - PID 1 cambio de prioridad: 5 -> 2
02:02:43:634 - PID 1 libera MUTEX_1
02:02:43:635 - PID 8 toma MUTEX_1
02:02:43:635 - PID 1 cambio de prioridad: 2 -> 5
02:02:44:143 - PID 1 finaliza SUCCESS
02:02:50:200 - PID 8 libera MUTEX_1
02:02:50:712 - PID 8 finaliza SUCCESS
```

Diagnostico:

La herencia temporal para `MUTEX_1` funciona: PID 1 hereda la prioridad efectiva del waiter y luego restaura la prioridad base cuando libera el mutex. La observacion a seguir es la latencia: pasan mas de 3 minutos entre el cambio `5 -> 2` y el unlock efectivo. En esta corrida la demora se explica por suspension/desuspension y competencia con procesos `PHP_3`, pero conviene tenerlo presente porque en laboratorio puede parecer un cuelgue si se mira solo la consola.

## Resultado por prueba

### Prueba Base - `PLANI_PRE_0.prc`

Evidencia:

```text
/tmp/tp_final_review_20260708_r3/base_plani/logs
```

Observaciones:

- Kernel Memory conecta Swap, Memory Stick de 256 bytes, Scheduler y CPU.
- Kernel Memory crea PIDs 0..5.
- Scheduler finaliza PID 0 con `SUCCESS`.
- Se observan desalojos por cola mas prioritaria:

```text
00:43:07:343 - PID 3 prioridad 2 desalojado por PID 5 prioridad 1
00:43:10:430 - PID 3 prioridad 2 desalojado por PID 5 prioridad 1
00:43:13:495 - PID 3 prioridad 2 desalojado por PID 5 prioridad 1
```

Diagnostico:

El comportamiento observado cubre conexion distribuida local, creacion de procesos y desalojo por prioridad. No se detecto una red flag propia de la prueba.

### Prueba Base - `MEMORIA_PRE_0.prc`

Evidencia:

```text
/tmp/tp_final_review_20260708_r3/base_memoria/logs
```

Eventos relevantes:

```text
00:43:18:999 - PID 1 finaliza SEG_FAULT
00:43:28:736 - PID 0 finaliza SUCCESS
00:43:32:547 - PID 2 finaliza SEG_FAULT
00:43:39:440 - PID 3 solicita STDOUT
00:43:41:449 - PID 3 finaliza SUCCESS
```

Diagnostico:

Los `SEG_FAULT` coinciden con accesos fuera de limite en CPU:

```text
PID 1 - desplazamiento(16) + tamanio(4) > limite(16)
PID 2 - desplazamiento(128) + tamanio(1) > limite(32)
```

PID 3 completa el flujo de STDIN/STDOUT y finaliza `SUCCESS`. No se detecto red flag propia de esta prueba.

### PCP

Evidencia:

```text
/tmp/tp_final_review_20260708_r3/pcp/logs
```

Eventos relevantes:

```text
00:44:06:560 - PID 1 prioridad 3 desalojado por PID 7 prioridad 1
00:44:11:567 - PID 3 prioridad 3 desalojado por PID 5 prioridad 2
00:44:16:576 - PID 4 prioridad 3 desalojado por PID 6 prioridad 2
```

Diagnostico:

La prueba valida el concepto central: procesos de colas mas prioritarias desalojan a procesos menos prioritarios. Los loops de carga no deben interpretarse como falla, porque el documento esperado indica que esta prueba no necesariamente busca finalizacion limpia de todos los procesos.

### Memoria BEST/WORST

Evidencia:

```text
/tmp/tp_final_review_20260708_r3/memoria_best/logs
/tmp/tp_final_review_20260708_r3/memoria_worst/logs
```

BEST:

```text
00:45:03:305 - PID 0 finaliza SUCCESS
```

WORST:

```text
00:45:40:354 - Scheduler inicia compactacion
00:45:40:355 - Kernel Memory inicia compactacion
00:46:29:945 - Scheduler y Kernel Memory finalizan compactacion
00:46:29:945 - Kernel Memory crea segmento 6 de 48 bytes
00:46:49:063 - PID 0 finaliza SUCCESS
```

Memory Stick registra lecturas y escrituras durante la compactacion:

```text
00:45:41:855..00:45:49:388 - lecturas de bloques/segmentos
00:46:20:902..00:46:29:945 - escrituras reubicadas
00:46:35:979..00:46:48:552 - lecturas finales de 1 byte
```

Diagnostico:

La prueba cumple el criterio principal: una estrategia compacta y la otra no. Despues de compactar, el proceso ejecuta las lecturas finales y termina `SUCCESS`, lo que es evidencia fuerte de preservacion de datos y actualizacion de bases/tablas.

### PMP

Estado: corregida y validada el 2026-07-09.

Resumen:

- El hallazgo original era real: PID 4 finalizaba `ERROR_MEMORIA` antes de que las suspensiones liberaran memoria.
- La correccion implementa espera/reintento general para `MEM_ALLOC` rechazado por falta total de memoria.
- En la corrida integrada actual, PID 4 participa en la prueba completa y finaliza `SUCCESS`.

Diagnostico final:

La implementacion ya cubre el contrato central de mediano plazo para PMP: el proceso que no puede alocar por falta total de memoria no se mata inmediatamente, queda bloqueado, se reintenta cuando Kernel Memory avisa memoria disponible y continua cuando las suspensiones/desuspensiones liberan espacio.

Evidencia de la corrida del 2026-07-09:

```text
logs/KERNEL_SCHEDULER.log
23:09:33:429 - PID 4 se crea y pasa a READY
23:09:35:947 - PID 4 EXEC -> BLOCK por MEM_ALLOC
23:09:39:382 - PID 2 pasa a SUSP. BLOCK; PID 4 BLOCK -> READY -> EXEC
23:09:39:886 - PID 4 vuelve a BLOCK por MEM_ALLOC
23:09:47:965 - PID 3 pasa a SUSP. BLOCK; PID 4 BLOCK -> READY -> EXEC
23:09:52:552 - PID 4 solicita MEM_ALLOC
23:09:53:058 - PID 4 solicita MEM_ALLOC
23:10:03:604 - PID 4 pasa BLOCK -> SUSP. BLOCK
23:11:40:389 - PID 4 pasa SUSP. BLOCK -> SUSP. READY
23:11:55:938 - PID 4 pasa SUSP. READY -> READY -> EXEC
23:11:58:979 - PID 4 solicita MEM_FREE
23:12:05:005 - PID 4 solicita MEM_FREE
23:12:11:034 - PID 4 solicita MEM_FREE
23:12:14:045 - PID 4 solicita MEM_FREE
23:12:15:056 - PID 4 finaliza SUCCESS
```

```text
logs/KERNEL_MEMORY.log
23:09:35:947 - OUT_OF_MEMORY inicial de PID 4 segmento 0
23:09:39:382 - PID 2 suspendido; PID 4 segmento 0 creado
23:09:39:886 - OUT_OF_MEMORY de PID 4 segmento 1
23:09:47:963 - PID 3 suspendido
23:09:47:965 - PID 4 segmento 1 creado
23:09:52:550 - PID 4 segmento 2 creado
23:09:53:058 - PID 4 segmento 3 creado
23:10:11:125 - PID 4 suspendido
23:11:48:395 - PID 4 segmentos 0..3 restaurados
23:11:55:937 - PID 4 des-suspendido
23:12:15:053 - PID 4 obtiene EXIT
```

```text
logs/SWAP.log
23:09:39:382, 23:09:47:963, 23:09:52:498 - escrituras por suspensiones iniciales
23:10:05:111..23:10:11:125 - escrituras de PID 4 suspendido
23:11:48:395..23:11:54:426 - lecturas para restaurar PID 4
```

### PHP

Estado: parcial.

Resumen:

- `MUTEX_1`: herencia y restauracion correctas.
- `MUTEX_2`: no valida herencia porque PID 9 toma el mutex antes que PID 2.
- La prueba llega al punto pedido de que PID 1, PID 2, PID 8 y PID 9 resuelven sus mutexes y finalizan; quedan procesos `PHP_3` activos, esperado por el diseno de la prueba.

Diagnostico final:

La logica de herencia existe y funciona en al menos un caso (`MUTEX_1`). El problema esta en el comportamiento temporal de la corrida frente a suspension/desuspension y prioridades: el orden observado para `MUTEX_2` no fuerza el bloqueo del proceso mas prioritario sobre un duenio menos prioritario, por lo que ese subcaso no prueba lo que pide la catedra.

## Recomendaciones pendientes

1. Revisar el orden de desuspension/dispatch en PHP para que `PHP_2` pueda tomar `MUTEX_2` antes de que `PHP_5` despierte e intente tomarlo.
2. En laboratorio, para PHP, mirar especificamente si aparecen ambos cambios esperados:

```text
MUTEX_1: duenio prioridad 5 hereda prioridad 2 y restaura 5.
MUTEX_2: duenio prioridad 4 deberia heredar prioridad 1 y restaurar 4.
```

3. Para PMP, seguir verificando en cada corrida que no haya `ERROR_MEMORIA` prematuro y que PID 4 termine `SUCCESS`.
