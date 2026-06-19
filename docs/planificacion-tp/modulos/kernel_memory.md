# Modulo kernel_memory

## Objetivo
Administrar la memoria del sistema, los contextos de ejecucion, los scripts de pseudocodigo, la segmentacion sobre `memory_stick` y la persistencia temporal en `swap`.

## Dependencias
- Servidor multihilo para `kernel_scheduler`, `cpu`, `memory_stick` y `swap`.
- Base de scripts configurada por `SCRIPTS_BASEPATH`.
- Estructuras sincronizadas para contextos, sticks, huecos y metadata de swap.

## Modelo interno minimo
- Diccionario `pid -> contexto`.
- Diccionario `pid -> script`.
- Diccionario `pid -> tabla de segmentos`.
- Lista ordenada de `memory_stick` conectados con `stick_id`, tamano, base global y socket.
- Lista de huecos libres sobre el espacio fisico global.
- Mapa `segmento -> bloques swap`.
- Estado global de compactacion para evitar compactaciones concurrentes.

## Responsabilidades obligatorias
- Crear contextos con registros en `0`.
- Devolver instrucciones por `pid` y `pc`.
- Mantener tablas de segmentos por Proceso.
- Implementar `BEST` y `WORST` para seleccion de huecos.
- Detectar `OUT_OF_MEMORY` versus `REQUIERE_COMPACTACION`.
- Reubicar segmentos y actualizar tablas durante compactacion.
- Suspender y des-suspender Procesos moviendo segmentos entre memoria principal y swap.
- Leer y escribir datos por direccion logica para pedidos del scheduler.
- Informar `memoria_disponible`, `pedido_compactacion` y `corrupcion_memoria` al scheduler.

## Reglas funcionales clave
- La segmentacion es pura; las direcciones logicas se interpretan con `SEGMENT_MAX_SIZE`.
- La asignacion de memoria principal es global a todos los sticks conectados.
- Si un `memory_stick` se desconecta, toda la memoria se considera corrupta.
- `swap` no decide asignacion de bloques; `kernel_memory` mantiene ese mapa.
- La suspension copia segmento por segmento y libera memoria principal solo despues de confirmar la copia.
- La des-suspension regenera la tabla de segmentos desde cero en memoria principal.

## Operaciones publicas
- `crear_proceso`
- `obtener_contexto`
- `actualizar_contexto`
- `obtener_instruccion`
- `crear_segmento`
- `eliminar_segmento`
- `suspender_proceso`
- `desuspender_proceso`
- `finalizar_proceso`
- `leer_memoria`
- `escribir_memoria`

## Configuracion obligatoria
- `LOG_LEVEL`
- `PUERTO_ESCUCHA`
- `SEGMENT_MAX_SIZE`
- `ALLOCATION_STRATEGY`
- `INSTRUCTION_DELAY`
- `COMPACTION_DELAY`
- `SCRIPTS_BASEPATH`

## Logs obligatorios
- `## CPU <ID CPU> Conectada`
- `## Memory Stick de <TAMAÑO> bytes Conectada`
- `## Kernel Scheduler Conectado - FD del socket: <FD_DEL_SOCKET>`
- `## PID: <PID> - Proceso Creado`
- `## PID: <PID> - Obtener instrucción: <PC> - Instrucción: <INSTRUCCIÓN> <...ARGS>`
- `## PID: <PID> - Segmento Creado <ID_SEGMENTO> - Tamaño: <TAMAÑO_SEGMENTO>`
- `## PID: <PID> - <Escritura/Lectura> - Dir. Física: <DIRECCIÓN_FÍSICA> - Tamaño: <TAMAÑO>`

## Casos de error y borde
- Script inexistente o fuera de `SCRIPTS_BASEPATH`.
- `pc` fuera del rango de instrucciones.
- Segmento solicitado mayor a `SEGMENT_MAX_SIZE`.
- Compactacion pedida sin hueco total suficiente.
- Des-suspension imposible por falta de espacio contiguo sin compactar.
- Lectura o escritura logica que cruza multiples sticks.
- Desconexion de `swap` durante una suspension o restauracion.

## Escenarios de prueba
- Alta de Proceso con contexto inicial vacio.
- Fetch correcto de instrucciones consecutivas.
- Creacion y borrado de segmentos con `BEST` y `WORST`.
- Lectura y escritura de bytes que cruzan sticks.
- Compactacion con actualizacion correcta de tablas.
- Suspension a swap y des-suspension posterior.
- Finalizacion de Proceso con liberacion total de recursos.
- Notificacion de corrupcion al perder un stick.

## Trazabilidad por checkpoint
- `Checkpoint 1`: conexion con scheduler, CPUs, sticks y swap.
- `Checkpoint 2`: instrucciones reales, memoria mock, respuestas `OK` a lectura/escritura.
- `Checkpoint 3`: memoria principal completa, lectura/escritura real y `memory_stick` real.
- `Entrega final`: compactacion, suspension, des-suspension, swap, notificaciones al scheduler y corrupcion de memoria integrados.
