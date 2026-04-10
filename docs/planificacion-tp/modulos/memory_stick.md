# Modulo memory_stick

## Objetivo
Simular un chip de memoria fisica con espacio direccionable local, atendiendo lecturas y escrituras de CPUs y de `kernel_memory`.

## Dependencias
- Conexion saliente a `kernel_memory`.
- Servidor para conexiones de `cpu`.
- Reserva de memoria con `malloc()` usando el tamano recibido por parametro.

## Modelo interno minimo
- `stick_id` asignado por `kernel_memory` o derivado del registro interno.
- `tamano`.
- Buffer de memoria.
- Lista de CPUs conectadas.

## Responsabilidades obligatorias
- Informar su tamano al conectarse a `kernel_memory`.
- Mantener sus direcciones fisicas locales comenzando en `0`.
- Aplicar `MEMORY_DELAY` antes de responder lecturas y escrituras.
- Responder confirmacion de escritura.
- Devolver bytes leidos en lectura.

## Operaciones publicas
- `leer_fisico(direccion_local, tamano)`
- `escribir_fisico(direccion_local, bytes)`

## Configuracion obligatoria
- `LOG_LEVEL`
- `MEMORY_DELAY`

## Logs obligatorios
- Conexion a Kernel Memory.
- Conexion de CPU.
- Escritura de bytes.
- Lectura de bytes.

## Casos de error y borde
- Pedido de escritura fuera del buffer reservado.
- CPU desconectada en medio de una operacion.
- Conexion a `kernel_memory` perdida luego de exponer memoria al sistema.

## Escenarios de prueba
- Alta del stick e informe correcto de tamano.
- Lectura y escritura en offsets validos.
- Rechazo o error controlado ante offset fuera de rango.
- Concurrencia de lecturas y escrituras de varias CPUs.

## Trazabilidad por checkpoint
- `Checkpoint 1`: conexion con `kernel_memory`.
- `Checkpoint 3`: modulo completo con lectura y escritura real.
- `Entrega final`: robustez frente a desconexiones y compactacion.
