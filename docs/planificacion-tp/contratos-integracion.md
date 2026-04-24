# Contratos de integracion

## Objetivo
Unificar como se comunican los modulos para que la implementacion pueda dividirse por equipo sin redefinir payloads, ownership ni secuencias de handshake.

## Reglas generales de contrato
- Todo paquete lleva `opcode`, `origen` y `payload`.
- Toda operacion asociada a un Proceso lleva `pid`.
- Las operaciones sincronicamente bloqueantes deben responder con `OK`, `ERROR` o un payload tipado.
- Los eventos asincronicos deben tener un opcode propio y no reutilizar respuestas sincronicas.
- El formato binario concreto se implementa en `utils`, pero el contrato funcional se fija aqui.

## Ownership de datos
- `kernel_scheduler` es dueno del estado de planificacion del Proceso.
- `kernel_memory` es dueno del contexto de ejecucion, tabla de segmentos y metadata de swap.
- `cpu` es duena solo del contexto temporal mientras ejecuta.
- `memory_stick` y `swap` no administran asignacion global; ejecutan lecturas y escrituras sobre offsets o bloques ya validados.
- `io` no persiste estado del Proceso; solo ejecuta el trabajo pedido y reporta fin.

## Handshakes obligatorios

### Kernel Scheduler <-> Kernel Memory
- `kernel_scheduler` inicia conexion saliente a `kernel_memory`.
- `kernel_memory` responde identificacion y estado listo.
- Debe quedar habilitado un canal para eventos asincronicos: `memoria_disponible`, `pedido_compactacion`, `corrupcion_memoria`.

### CPU <-> Kernel Scheduler
- La CPU se registra con `cpu_id`.
- El scheduler marca CPU libre u ocupada.
- Debe existir un canal para dispatch y otro para interrupciones, aunque ambos pueden multiplexarse sobre un mismo socket si `utils` lo abstrae.

### CPU <-> Kernel Memory
- La CPU se registra con `cpu_id`.
- `kernel_memory` habilita operaciones de `obtener_contexto`, `actualizar_contexto` y `obtener_instruccion`.

### CPU <-> Memory Stick
- Cada `memory_stick` acepta conexiones de multiples CPUs.
- La CPU debe conocer los sticks disponibles y sus rangos fisicos globales antes de ejecutar `MOV_IN`, `MOV_OUT` o `COPY_MEM`.

### Kernel Memory <-> Memory Stick
- El stick se conecta a `kernel_memory` informando `tamano`.
- `kernel_memory` le asigna posicion en el espacio fisico global y mantiene la tabla de sticks conectados.

### Kernel Memory <-> SWAP
- `swap` se conecta a `kernel_memory` informando `block_size` y `swap_file_size`.
- `kernel_memory` administra el mapa de bloques ocupados y libres.

### IO <-> Kernel Scheduler
- El modulo `io` se registra indicando `tipo = STDIN | STDOUT | SLEEP`.
- El scheduler mantiene una cola por instancia o por tipo segun la estrategia elegida, pero el contrato externo es siempre una solicitud seguida de una finalizacion.

## Operaciones publicas por enlace

### Kernel Scheduler -> Kernel Memory
- `crear_proceso(pid, path_script)`
- `crear_segmento(pid, segmento_id, tamano)`
- `eliminar_segmento(pid, segmento_id)`
- `suspender_proceso(pid)`
- `desuspender_proceso(pid)`
- `finalizar_proceso(pid)`
- `leer_memoria(pid, dir_logica, tamano)`
- `escribir_memoria(pid, dir_logica, bytes)`
- `confirmar_desalojo_para_compactacion()`

### Kernel Memory -> Kernel Scheduler
- `memoria_disponible()`
- `pedido_compactacion(pid, segmento_id, tamano)`
- `fin_compactacion()`
- `corrupcion_memoria()`
- `resultado_operacion_memoria(pid, estado, detalle)`

### Kernel Scheduler -> CPU
- `dispatch(pid)`
- `interrumpir(pid, motivo)` — Scheduler envía `OP_INTERRUMPIR` (31) con payload `{uint32_t pid, uint32_t motivo}`. El `motivo` es un valor del enum `t_motivo_interrupcion`: `MOTIVO_FIN_QUANTUM=0`, `MOTIVO_DESALOJO_PRIORIDAD=1`, `MOTIVO_COMPACTACION=2`. La CPU hace `recv` no bloqueante al final de cada ciclo de instrucción; si el `pid` del paquete no coincide con el PID en ejecución, la interrupción se descarta sin respuesta. (Decisión D-02 y D-16 del módulo CPU)

### CPU -> Kernel Scheduler
- `syscall(pid, tipo, parametros)` — CPU envía `OP_SYSCALL` (40). Payload: `{uint32_t pid, uint32_t tipo_syscall, uint32_t cantidad_parametros, {uint32_t length, length bytes}[]}`. Los parámetros viajan como **strings sin interpretar** (tal como aparecen en el pseudocódigo); el Scheduler convierte según el tipo. Valores de `tipo_syscall`: `SYSCALL_MUTEX_CREATE=0` (params: `Nombre`), `SYSCALL_MUTEX_LOCK=1` (`Nombre`), `SYSCALL_MUTEX_UNLOCK=2` (`Nombre`), `SYSCALL_MEM_ALLOC=3` (`IdSeg`, `Tamaño`), `SYSCALL_MEM_FREE=4` (`IdSeg`), `SYSCALL_SLEEP=5` (`Tiempo`), `SYSCALL_STDOUT=6` (`RegDir`, `RegTam` — nombres de registro), `SYSCALL_STDIN=7` (`RegDir`, `RegTam` — nombres de registro), `SYSCALL_INIT_PROC=8` (`Archivo`, `Prioridad` — dos strings). `SYSCALL_EXIT=9` queda reservado en el enum por compatibilidad; la instrucción `EXIT` no usa `OP_SYSCALL` (ver `proceso_finalizado`). Antes de cualquier `OP_SYSCALL` la CPU persiste el contexto en Kernel Memory (`OP_ACTUALIZAR_CONTEXTO`) con el PC ya apuntando a la instrucción siguiente a la syscall. (D-14 revisada + D-18 CPU)
- `proceso_desalojado(pid, motivo)` — CPU envía `OP_PROCESO_DESALOJADO` (41) con payload `{uint32_t pid, uint32_t motivo}` como respuesta a una `OP_INTERRUMPIR` dirigida al PID en ejecución. El `motivo` es el mismo valor de `t_motivo_interrupcion` recibido por la CPU (reenviado sin modificación). La CPU envía este mensaje **después** de actualizar contexto en Kernel Memory. (Decisión D-16 del módulo CPU)
- `proceso_finalizado(pid, motivo)` — CPU envía `OP_PROCESO_FINALIZADO` (42) con payload `{uint32_t pid, uint32_t motivo}` donde `motivo` es un valor de `t_motivo_finalizacion` (`FIN_SUCCESS=0`, etc.). Tras la instrucción `EXIT`, la CPU hace `OP_ACTUALIZAR_CONTEXTO` y luego `OP_PROCESO_FINALIZADO` con `FIN_SUCCESS`. (D-18 CPU)
- `seg_fault(pid)`

### CPU <-> Kernel Memory
- `obtener_contexto(pid)` — CPU envía `OP_OBTENER_CONTEXTO` (50) con payload `{uint32_t pid}`. Kernel Memory responde con el mismo opcode y payload binario alineado con `buffer_agregar_contexto` / `actualizar_contexto` (registros + tabla de segmentos: tercer campo por segmento es `tamanio` en utils y `limite` en la CPU). Fallo de red u opcode inesperado: la CPU aborta (`EXIT_FAILURE`), criterio análogo a Fetch (D-19 CPU).
- `actualizar_contexto(pid, contexto)`
- `obtener_instruccion(pid, pc)` — CPU envía `OP_OBTENER_INSTRUCCION` con payload `{uint32_t pid, uint32_t pc}`. Kernel Memory responde con el mismo opcode `OP_OBTENER_INSTRUCCION` y payload `{string instruccion}` (length-prefixed via `buffer_agregar_string`). Si el PC no es válido se asume que el Scheduler garantiza rango correcto; no hay opcode de error específico en Checkpoint 2. (Decisión D-12 del módulo CPU)
- `obtener_sticks()` — CPU envía `OP_OBTENER_STICKS` (sin payload); Kernel Memory responde con `OP_LISTA_STICKS` cuyo payload es: `uint32_t cantidad` seguido de `cantidad` entradas de `{uint32_t stick_id, uint32_t tamanio, string ip, string puerto}`. Kernel Memory debe implementar el handler de este opcode. (Decisión D-11 del módulo CPU)

### CPU <-> Memory Stick
- `leer_fisico(stick_id, direccion_fisica_local, tamano)`
- `escribir_fisico(stick_id, direccion_fisica_local, bytes)`

### Kernel Memory <-> SWAP
- `escribir_bloque(numero_bloque, bytes)`
- `leer_bloque(numero_bloque)`

### Kernel Scheduler <-> IO
- `ejecutar_io(pid, tipo, parametros)`
- `io_finalizada(pid, tipo, resultado)`

## Motivos tipados que deben existir
- Interrupcion CPU: `FIN_QUANTUM`, `DESALOJO_PRIORIDAD`, `COMPACTACION`.
- Finalizacion de Proceso: `SUCCESS`, `SEG_FAULT`, `BSOD`, `ERROR_RECURSO`, `EXIT`.
- Bloqueo: `IO`, `MUTEX`, `SUSPENSION_EN_CURSO`.
- Resultado de memoria: `OK`, `OUT_OF_MEMORY`, `REQUIERE_COMPACTACION`, `ERROR`.

## Reglas de secuencia importantes
- Una syscall siempre vuelve primero al scheduler; la CPU nunca habla directo con IO ni con swap.
- `STDIN` y `STDOUT` pasan por scheduler y luego por `kernel_memory` para la escritura o lectura logica.
- Durante compactacion el scheduler no hace nuevos dispatch hasta recibir `fin_compactacion`.
- `memory_stick` y `swap` nunca reciben un pedido si la direccion o bloque no fue validado antes por `kernel_memory` o CPU segun el caso.
- La CPU actualiza contexto en `kernel_memory` cada vez que devuelve el control por syscall, interrupcion o fin de Proceso.

## Casos de error a contemplar
- Opcode invalido o payload inconsistente.
- Desconexion de peer durante una operacion en curso.
- Pedido de IO a una instancia inexistente.
- Pedido de memoria con segmento o desplazamiento invalido.
- Solicitud de compactacion concurrente con otra compactacion.
- CPU que devuelve un `pid` distinto del que estaba ejecutando.
