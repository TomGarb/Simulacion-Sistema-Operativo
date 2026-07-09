# Auditoria de hardcode y logs

Fecha: 2026-07-09

Alcance: revision estatica de `cpu`, `io`, `kernel_memory`, `kernel_scheduler`, `memory_stick`, `swap` y `utils`, mas validacion de tests focalizados para los modulos tocados.

## Resultado

No se encontro codigo de produccion condicionado por nombres de pruebas finales (`PMP`, `PHP`, `PCP`, `MEMORIA_PRE`, `PLANI_PRE`) ni por mutexes numerados (`MUTEX_1`, `MUTEX_2`) para forzar resultados de catedra.

Si se encontraron y corrigieron acoplamientos ambientales:

- `SCRIPTS_BASEPATH` en configs apuntaba a rutas absolutas de una maquina local. Quedo relativo a `../plug-n-pray-pruebas`, consistente con la documentacion de pruebas.
- `run_memory_test.sh` calcula ahora el repo desde la ubicacion del script, no desde `/home/utnso/...`, y levanta PMP con las configs finales de `pruebas_configs/4_PRUEBA_PMP`.
- En `kernel_memory` se reemplazaron usos de `sprintf`/`strcpy` por `snprintf` para claves de PID y path seguro.
- En `kernel_scheduler`, `syscalls.c` ya no depende de una funcion definida en `main.c` para conocer el ultimo resultado de memoria. El estado thread-local quedo en el modulo testeable de syscalls.
- El test integral de `kernel_memory` consume ahora el ACK real de `OP_ACTUALIZAR_CONTEXTO`, evitando desalinear el socket antes de pedir contexto.
- PMP quedo resuelto con una politica general: un `MEM_ALLOC` rechazado por falta total de memoria bloquea al proceso y se reintenta cuando Memory avisa espacio liberado por suspension, finalizacion o `MEM_FREE`; no hay excepciones por nombre de script.
- En desuspension, Kernel Memory prechequea si el total libre alcanza para restaurar todos los segmentos suspendidos antes de crear segmentos parciales, lo que evita logs intermedios confusos en reintentos.

## Evidencia estatica

Busquedas ejecutadas:

```bash
rg -n "PMP|PHP|PCP|PLANI|MEMORIA_PRE|MUTEX_[0-9]+|hardcode|hardcoded|hack|workaround|parche" cpu/src io/src kernel_memory/src kernel_scheduler/src memory_stick/src swap/src utils/src
rg -n "SCRIPTS_BASEPATH=/home/|REPO=/home/|/home/utnso/Desktop/TP2026" --glob '!docs/pruebas/diagnostico-pruebas-finales.md' --glob '!docs/pruebas/auditoria-hardcode-logs.md' --glob '!docs/EnunciadoTP.md'
rg -n "sprintf\(|strcpy\(|strcat\(|gets\(" cpu/src io/src kernel_memory/src kernel_scheduler/src memory_stick/src swap/src utils/src
```

Resultado:

- La primera busqueda solo deja falsos positivos de `PLANIFICATION`/`PLANIFICACION`; no hay ramas por scripts finales ni recursos puntuales de prueba.
- La segunda busqueda no encuentra rutas absolutas activas fuera de documentos historicos/diagnostico.
- La tercera busqueda solo conserva `fgets`, que es lectura acotada de scripts y no una funcion insegura equivalente a `gets`.

## Logs

Los logs obligatorios siguen saliendo de paths funcionales de los modulos, no de reproducciones prearmadas:

- CPU loguea fetch, ejecucion e interrupciones desde el ciclo de instruccion.
- IO loguea inicio/fin y datos de `STDIN`, `STDOUT` y `SLEEP` al procesar pedidos reales del Scheduler.
- Kernel Memory loguea creacion de procesos, segmentos, lecturas/escrituras, compactacion, suspension y des-suspension en handlers reales.
- Kernel Scheduler centraliza logs de cambios de estado, syscalls, finalizaciones, mutexes, desalojos y cambios de prioridad en `pcb.c`/`scheduler_log.c`.
- Memory Stick y Swap loguean lecturas/escrituras reales de bytes/bloques.

## Estado de red flags

PMP: el hallazgo original queda corregido. En la corrida integrada del 2026-07-09, PID 4 no finaliza por `ERROR_MEMORIA`; queda bloqueado por memoria, avanza despues de suspensiones, desuspende desde Swap, ejecuta los cuatro `MEM_FREE` y termina `SUCCESS`.

PHP: el subcaso de `MUTEX_2` observado no fuerza herencia de prioridad por orden temporal de la corrida. No se detecto codigo que nombre `MUTEX_2`; si se corrige, debe ser por planificacion/suspension general y no por el nombre del mutex.

## Validacion

Comandos corridos:

```bash
make -C kernel_memory test
make -C kernel_scheduler test
make all
./run_memory_test.sh
```

Resultado: los tests focalizados y `make all` pasan. Los mensajes de error impresos durante los tests corresponden a casos negativos esperados por los asserts.

La corrida integrada PMP uso logs acumulados de `logs/` y stdout por modulo en `logs/pmp/`. Evidencia principal:

- `logs/KERNEL_SCHEDULER.log`: PID 4 se crea a las 23:09:33, bloquea por `MEM_ALLOC` a las 23:09:35 y 23:09:39, vuelve a READY cuando se suspende memoria de otros procesos, des-suspende a las 23:11:55, ejecuta `MEM_FREE` a las 23:11:58, 23:12:05, 23:12:11 y 23:12:14, y finaliza `SUCCESS` a las 23:12:15.
- `logs/KERNEL_MEMORY.log`: se observan los `OUT_OF_MEMORY` iniciales de PID 4 como presion de memoria, luego creacion de segmentos 0..3, suspension/desuspension y fetch de `EXIT`.
- `logs/SWAP.log`: registra escrituras de bloques 0..8 y lecturas posteriores, incluyendo las lecturas 3..6 usadas para restaurar PID 4.
