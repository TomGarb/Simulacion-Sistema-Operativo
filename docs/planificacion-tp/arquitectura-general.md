# Arquitectura general

## Objetivo del sistema
El TP simula un sistema distribuido que planifica Procesos, ejecuta pseudocodigo, administra memoria segmentada, atiende IO y persiste segmentos suspendidos en swap. La arquitectura debe soportar multiples CPUs, multiples `memory_stick` y reconexiones durante la ejecucion.

## Modulos y responsabilidad principal
- `kernel_scheduler`: orquestacion de estados, dispatch a CPU, syscalls, mutex, IO, suspension y finalizacion.
- `kernel_memory`: contexto de ejecucion, scripts, tablas de segmentos, asignacion de huecos, compactacion, suspension y acceso a memoria.
- `cpu`: fetch, decode, execute, MMU e interrupciones.
- `memory_stick`: lectura y escritura sobre un rango fisico local.
- `io`: simulacion de `STDIN`, `STDOUT` y `SLEEP`.
- `swap`: persistencia por bloques para segmentos suspendidos.
- `utils`: capa comun de sockets, serializacion, configuracion, logs, enums, estructuras y helpers de concurrencia.

## Orden de arranque recomendado
1. Iniciar `swap`.
2. Iniciar `kernel_memory`.
3. Iniciar al menos un `memory_stick`.
4. Iniciar `kernel_scheduler` con el script del proceso inicial.
5. Iniciar modulos `io`.
6. Iniciar una o mas `cpu`.

Este orden reduce ventanas de error. Aun asi, `kernel_memory` y `kernel_scheduler` deben mantener sockets de escucha para conexiones tardias de `cpu`, `io` y `memory_stick`.

## Modelo global de datos
- `PID`: identificador unico del Proceso.
- `PCB`: estado visible para planificacion, prioridad base, prioridad efectiva, motivo de bloqueo y referencias a recursos.
- `Contexto de ejecucion`: registros CPU + tabla de segmentos.
- `Tabla de segmentos`: lista de entradas `{segmento_id, base_logica, base_fisica_global, limite, ubicacion}`.
- `Mapa de memoria`: descripcion de sticks conectados y huecos libres sobre el espacio fisico global.
- `Mapa de swap`: relacion segmento -> bloques ocupados.
- `Solicitud de IO`: tipo, `pid`, parametros y callback de finalizacion.
- `Motivo de retorno de CPU`: syscall, quantum, desalojo por prioridad, `EXIT`, `SEG_FAULT`, compactacion o desconexion.

## Flujos criticos

### Creacion y primera ejecucion
1. `kernel_scheduler` arranca con el path del proceso inicial y crea `PID 0`.
2. `kernel_scheduler` pide a `kernel_memory` crear el Proceso y asociar el script.
3. El Proceso entra en `NEW`, luego en `READY`.
4. El scheduler elige CPU disponible y hace dispatch.
5. La CPU pide contexto e instrucciones a `kernel_memory` y comienza el ciclo.

### Syscalls e IO
1. La CPU detecta una syscall y devuelve el control al scheduler con `pid`, tipo y parametros.
2. El scheduler mueve el Proceso a `BLOCK` o `EXIT` segun corresponda.
3. Para `STDIN` y `STDOUT`, el scheduler intermedia con `kernel_memory`.
4. Al finalizar la IO, el scheduler decide si vuelve a `READY` o `SUSP_READY`.

### Memoria y compactacion
1. Las syscalls `MEM_ALLOC` y `MEM_FREE` se resuelven via `kernel_scheduler` hacia `kernel_memory`.
2. Si hay hueco contiguo, `kernel_memory` crea el segmento.
3. Si hay espacio total pero no contiguo, `kernel_memory` solicita compactacion al scheduler.
4. El scheduler drena las CPUs, espera confirmaciones y congela nuevo dispatch hasta `fin de compactacion`.
5. `kernel_memory` reubica segmentos, actualiza tablas y notifica disponibilidad.

### Suspension y des-suspension
1. Un Proceso bloqueado supera `SUSPENSION_TIMEOUT`.
2. `kernel_scheduler` pide suspender el Proceso a `kernel_memory`.
3. `kernel_memory` copia cada segmento a `swap`, libera memoria principal y deja metadata suficiente para restaurar.
4. Ante memoria liberada, nuevo stick o compactacion, el scheduler intenta des-suspender por prioridad y antiguedad.

### Fallas globales
- Si se desconecta un `memory_stick`, `kernel_memory` informa corrupcion y `kernel_scheduler` dispara `BSOD`.
- Si una CPU detecta acceso fuera de segmento, devuelve `SEG_FAULT` y el scheduler finaliza el Proceso.
- Si falla un dispositivo de IO o una CPU durante una operacion activa, el scheduler debe dejar trazabilidad y evitar perder ownership del Proceso afectado.

## Decisiones de calidad
- Ningun modulo de negocio debe serializar manualmente payloads por su cuenta; todo paquete sale desde `utils`.
- Los logs obligatorios se modelan como funciones dedicadas para evitar divergencias de formato.
- Los enums de opcodes, estados, tipos de IO, motivos de bloqueo y motivos de finalizacion deben vivir en `utils`.
- Cada modulo debe separar claramente: `main`, inicializacion, networking, dominio, planificacion y handlers.
- La sincronizacion debe proteger colas, tablas globales, listas de conexiones y estructuras de memoria; no mezclar locks de networking con locks de negocio.

## Roadmap por checkpoint
- `Checkpoint 1`: sockets, handshakes, config, logs y descubrimiento basico de peers.
- `Checkpoint 2`: planificacion corta/larga con FIFO/RR, IO completo, mutex sin herencia, CPU con instruccion completa sin memoria real, Kernel Memory con mock de memoria.
- `Checkpoint 3`: memoria principal real, sticks reales, MMU completa y herencia de prioridades.
- `Entrega final`: mediano plazo completo, suspension/des-suspension, swap, compactacion integral, CMN y tratamiento de corrupcion de memoria.
