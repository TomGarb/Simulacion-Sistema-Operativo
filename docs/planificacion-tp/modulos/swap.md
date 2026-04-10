# Modulo swap

## Objetivo
Persistir segmentos suspendidos en un unico archivo, exponiendo lectura y escritura por bloque a `kernel_memory`.

## Dependencias
- Conexion saliente a `kernel_memory`.
- Archivo local definido por configuracion.

## Modelo interno minimo
- Descriptor del archivo de swap.
- `swap_file_size`.
- `block_size`.

No debe mantener estructuras de asignacion de bloques mas alla de lo imprescindible para leer y escribir; esa responsabilidad pertenece a `kernel_memory`.

## Responsabilidades obligatorias
- Crear o abrir el archivo de swap segun configuracion.
- Informar `block_size` y `swap_file_size` al conectarse.
- Ejecutar lecturas y escrituras de exactamente un bloque.
- Responder confirmacion de escritura o bytes leidos.

## Operaciones publicas
- `escribir_bloque(numero_bloque, bytes)`
- `leer_bloque(numero_bloque)`

## Configuracion obligatoria
- `LOG_LEVEL`
- `SWAP_FILE_PATH`
- `SWAP_FILE_SIZE`
- `BLOCK_SIZE`

## Logs obligatorios
- Conexion a Kernel Memory.
- Escritura del bloque.
- Lectura del bloque.

## Casos de error y borde
- `SWAP_FILE_SIZE` no multiplo de `BLOCK_SIZE`.
- Pedido sobre un bloque fuera del rango del archivo.
- Caida del archivo o error de IO del sistema operativo.

## Escenarios de prueba
- Apertura correcta del archivo.
- Escritura y lectura de un bloque.
- Rechazo controlado a bloque fuera de rango.
- Persistencia correcta de datos usados en suspension y des-suspension.

## Trazabilidad por checkpoint
- `Checkpoint 1`: conexion inicial con `kernel_memory`.
- `Entrega final`: modulo completo integrado con suspension y des-suspension.
