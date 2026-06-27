# Diagnostico Plug-n-Pray - 2026-06-27

## Alcance

Se validaron todos los scripts actualmente presentes en
`../plug-n-pray-pruebas`:

* `PLANI_PRE_0.prc`, `PLANI_PRE_1.prc`, `PLANI_PRE_2.prc`, `PLANI_PRE_3.prc`
* `MEMORIA_PRE_0.prc`, `MEMORIA_PRE_1.prc`, `MEMORIA_PRE_2.prc`,
  `MEMORIA_PRE_3.prc`

La ejecucion se hizo con el runner local `make ci-plug-n-pray`, que levanta los
modulos como procesos separados, genera configs temporales con puertos locales
aleatorios y conserva logs en `.ci-artifacts/plug-n-pray`.

Resultado global:

```text
Plug-n-Pray results: 63 passed, 0 failed
```

## Configuracion efectiva

Planificacion:

* Script inicial: `PLANI_PRE_0.prc`
* Algoritmo: `FIFO`
* `SEGMENT_MAX_SIZE=128`
* `SUSPENSION_TIMEOUT=60000`
* Memory Stick: `256` bytes
* Puertos usados: `KM=51393`, `KS=54383`, `MS=53855`
* Artefactos: `.ci-artifacts/plug-n-pray/planificacion`

Memoria:

* Script inicial: `MEMORIA_PRE_0.prc`
* Algoritmo: `FIFO`
* `SEGMENT_MAX_SIZE=128`
* `ALLOCATION_STRATEGY=BEST`
* Entrada STDIN automatizada: `ABCDEFGH`
* Memory Stick: `256` bytes
* Puertos usados: `KM=50189`, `KS=55609`, `MS=33265`
* Artefactos: `.ci-artifacts/plug-n-pray/memoria`

## Prueba de planificacion preliminar

Estado: PASA.

Evidencia observada:

* Kernel Memory registro conexion de Swap, Memory Stick, Scheduler y CPU.
* Kernel Scheduler registro conexion de CPU e I/O SLEEP.
* Se crearon los PID 0 a 5.
* Los PID 0 a 5 finalizaron con motivo `SUCCESS`.
* El primer orden de dispatch fue FIFO: PID 0, PID 1, PID 2.
* PID 3 y PID 4 corrieron sus bucles CPU-bound completos y finalizaron.
* PID 1 y PID 2 bloquearon por `SLEEP 20000`, volvieron a READY y finalizaron.
* PID 5 bloqueo por `SLEEP 100` y luego continuo con su contexto en los PC
  esperados: 11, 22 y 33.

Comportamiento esperado:

* `PLANI_PRE_0` crea cinco hijos y sale con `SUCCESS`.
* `PLANI_PRE_1` hace dos sleeps largos y conserva registros simples.
* `PLANI_PRE_2` consume CPU decrementando `AX` hasta cero.
* `PLANI_PRE_3` valida conservacion de contexto entre bloqueos cortos.

Observaciones criticas:

* La corrida base no valida suspension porque `SUSPENSION_TIMEOUT=60000`.
  Para validar mediano plazo hay que repetir con timeout menor a `20000`.
* La corrida base tampoco valida RR ni CMN; esos algoritmos quedan cubiertos por
  tests unitarios/advisory, pero no por esta ejecucion preliminar FIFO.
* El tiempo total de planificacion es alto porque se uso `INSTRUCTION_DELAY=1000`
  y los bucles de `PLANI_PRE_2` ejecutan muchas instrucciones.

## Prueba de memoria preliminar

Estado: PASA.

Evidencia observada:

* Kernel Scheduler registro conexiones de CPU, I/O SLEEP, I/O STDIN e I/O
  STDOUT.
* Kernel Memory creo los PID 0, 1, 2 y 3.
* PID 0 finalizo `SUCCESS`.
* PID 1 finalizo por `SEG_FAULT`, que era el resultado esperado de
  `MEMORIA_PRE_3.prc`.
* PID 2 finalizo `SUCCESS`.
* PID 3 finalizo `SUCCESS`.
* CPU registro `MEM_ALLOC`, `MEM_FREE`, `MOV_OUT`, `MOV_IN`, `STDIN`, `STDOUT`
  y el `SEG_FAULT`.
* Kernel Memory registro `Inicio de compactacion` y `Fin de compactacion`.
* I/O STDIN pidio 8 caracteres.
* I/O STDOUT imprimio `ABCDEFGH`.
* Memory Stick registro escrituras y lecturas fisicas.

Comportamiento esperado:

* `MEMORIA_PRE_3` reserva un segmento de 16 bytes y escribe 4 bytes desde offset
  16. Debe fallar porque `16 + 4 > 16`.
* `MEMORIA_PRE_1` crea cuatro segmentos de 32 bytes, libera dos huecos, fuerza
  compactacion y luego crea un segmento de 128 bytes.
* `MEMORIA_PRE_2` escribe 8 bytes con STDIN y los recupera con STDOUT.

Observaciones criticas:

* El `SEG_FAULT` aparece como `[ERROR]` en el log de CPU, pero en esta prueba es
  el resultado correcto; no debe contarse como falla global.
* La compactacion ocurrio y movio datos: antes de asignar el segmento de 128
  bytes se leyeron bloques existentes y luego se reescribieron en direcciones
  fisicas compactadas.
* STDOUT devolvio exactamente la entrada `ABCDEFGH`, por lo que el circuito
  CPU -> Scheduler -> I/O -> Kernel Memory -> Memory Stick funciono para I/O de
  usuario.

## Diagnostico final

El estado actual del codigo pasa las pruebas Plug-n-Pray preliminares disponibles
en el repositorio de catedra. No se detectaron fallas funcionales en la corrida
base de planificacion FIFO ni en la corrida de memoria con segmentacion,
compactacion e I/O.

Riesgos pendientes:

* Falta repetir manualmente variantes de planificacion RR, CMN y suspension si la
  catedra las evalua como parte de la misma instancia, porque los scripts
  preliminares permiten observar esas variantes cambiando configs.
* El runner automatiza STDIN con `ABCDEFGH`; en una terminal interactiva hay que
  ingresar exactamente 8 caracteres cuando I/O STDIN lo pida.
* La duracion con `INSTRUCTION_DELAY=1000` es larga; para diagnostico rapido se
  puede reducir el delay, pero para una demostracion de catedra conviene declarar
  explicitamente cualquier cambio de config.
