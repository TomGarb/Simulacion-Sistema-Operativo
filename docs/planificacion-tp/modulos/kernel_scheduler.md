# Modulo kernel_scheduler

## Objetivo
Planificar todos los Procesos del sistema, administrar sus estados y coordinar CPU, IO y Kernel Memory.

## Dependencias
- Conexion saliente a `kernel_memory`.
- Servidor multihilo para `cpu` e `io`.
- Temporizadores para quantum y suspension.

## Modelo interno minimo
- `PCB` con `pid`, estado, prioridad base, prioridad efectiva, `cpu_actual`, motivo de bloqueo y recursos tomados.
- Colas `NEW`, `READY`, `BLOCK`, `SUSP_BLOCK`, `SUSP_READY`, `EXIT`.
- Tabla de CPUs conectadas con estado `LIBRE`, `EJECUTANDO`, `DESALOJANDO`, `DESCONECTADA`.
- Registro de interfaces IO disponibles por tipo.
- Tabla de mutex con dueno actual y cola de espera.

## Estados que debe soportar
- `NEW`
- `READY`
- `EXEC`
- `BLOCK`
- `SUSP_BLOCK`
- `SUSP_READY`
- `EXIT`

## Responsabilidades obligatorias
- Crear `PID 0` al iniciar a partir del script inicial.
- Mantener planificacion de largo, mediano y corto plazo.
- Soportar `FIFO`, `RR` y `CMN`.
- Respetar `QUEUE_PREEMPTION` en `CMN`.
- Mover Procesos a `SUSP_BLOCK` cuando exceden `SUSPENSION_TIMEOUT`.
- Reintentar des-suspension por prioridad y antiguedad cuando hay memoria disponible.
- Gestionar `MUTEX_CREATE`, `MUTEX_LOCK` y `MUTEX_UNLOCK`.
- Implementar herencia de prioridades en la version completa.
- Intermediar `STDIN` y `STDOUT` con `kernel_memory`.
- Frenar dispatch durante compactacion.
- Finalizar todo el sistema ante `corrupcion_memoria`.

## Reglas funcionales clave
- En `FIFO` y `RR`, la prioridad solo sirve para otras politicas, no para elegir `READY`.
- En `CMN`, una cola mas prioritaria puede desalojar una menos prioritaria si la configuracion lo habilita.
- Los Procesos desalojados por compactacion vuelven al frente de `READY`.
- El scheduler nunca modifica directamente contexto ni segmentos; siempre delega a `kernel_memory`.
- Si no hay IO del tipo solicitado, el scheduler debe considerar la operacion como error de recurso y dejar el Proceso en un estado terminal o de fallo segun la politica que se fije en implementacion.

## Syscalls que debe aceptar desde CPU
- `MUTEX_CREATE`
- `MUTEX_LOCK`
- `MUTEX_UNLOCK`
- `MEM_ALLOC`
- `MEM_FREE`
- `SLEEP`
- `STDIN`
- `STDOUT`
- `INIT_PROC`
- `EXIT`

## Configuracion obligatoria
- `LOG_LEVEL`
- `PLANIFICATION_ALGORITHM`
- `QUEUES_ALGORITHMS`
- `RR_QUANTUM`
- `QUEUE_PREEMPTION`
- `SUSPENSION_TIMEOUT`

## Logs obligatorios
- Conexion a Kernel Memory.
- Conexion de CPU.
- Creacion de Proceso.
- Syscall recibida.
- Cambio de estado.
- Fin de IO.
- Mutex tomado y liberado.
- Cambio de prioridad.
- Desalojo por quantum.
- Desalojo por cola mas prioritaria.
- Inicio y fin de compactacion.
- Fin de Proceso con motivo.

## Casos de error y borde
- CPU desconectada con un Proceso en `EXEC`.
- Llegada de syscall para mutex inexistente.
- `INIT_PROC` con prioridad fuera de rango en `CMN`.
- `MEM_ALLOC` que deriva en compactacion o sin espacio disponible.
- `STDIN` o `STDOUT` cuando no existe una interfaz de ese tipo.
- Compactacion iniciada mientras hay mas de una CPU ejecutando.

## Escenarios de prueba
- Creacion de `PID 0` y paso `NEW -> READY -> EXEC`.
- RR con desalojo por quantum.
- CMN con desalojo por prioridad.
- IO `SLEEP`, `STDIN` y `STDOUT` con retorno a `READY`.
- Bloqueo por mutex y desbloqueo posterior.
- Herencia de prioridades sobre un mutex compartido.
- Suspension por timeout y des-suspension por memoria liberada.
- `BSOD` al recibir corrupcion de memoria.

## Trazabilidad por checkpoint
- `Checkpoint 1`: conexion a `kernel_memory`, servidor de `cpu` e `io`, logs basicos.
- `Checkpoint 2`: largo/corto plazo con `FIFO` y `RR`, IO completo, mutex sin herencia.
- `Checkpoint 3`: herencia de prioridades y planificacion completa.
- `Entrega final`: mediano plazo completo, compactacion y coordinacion integral con swap.
