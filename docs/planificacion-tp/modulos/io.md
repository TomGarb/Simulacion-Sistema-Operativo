# Modulo io

## Objetivo
Simular dispositivos de entrada y salida del sistema para los tipos `STDIN`, `STDOUT` y `SLEEP`.

## Dependencias
- Conexion saliente a `kernel_scheduler`.
- Parametro de arranque que define el tipo de interfaz.

## Modelo interno minimo
- `tipo_io`.
- Cola o mecanismo para atender pedidos secuencialmente.
- Logger propio.

## Responsabilidades obligatorias
- Registrarse en `kernel_scheduler` indicando su tipo.
- Quedar a la espera de solicitudes hasta cierre del modulo.
- Ejecutar la operacion segun el tipo.
- Confirmar finalizacion al scheduler.

## Comportamiento por tipo

### STDIN
- Recibe cantidad de bytes a leer.
- Bloquea esperando `Enter`.
- Si el usuario ingresa mas bytes, trunca.
- Si ingresa menos, completa con `\0`.
- Devuelve los bytes al scheduler para su posterior escritura via `kernel_memory`.

### STDOUT
- Recibe bytes a imprimir.
- Imprime en consola y en el log.
- Luego informa finalizacion exitosa.

### SLEEP
- Recibe tiempo en milisegundos.
- Ejecuta la espera equivalente.
- Luego informa finalizacion exitosa.

## Configuracion obligatoria
- `LOG_LEVEL`

## Logs obligatorios
- Conexion a Kernel Scheduler.
- Inicio de IO.
- Fin de IO.
- Para `STDOUT`, contenido impreso.
- Para `STDIN`, pedido de ingreso.
- Para `SLEEP`, tiempo de espera.

## Casos de error y borde
- Tipo de IO invalido al iniciar.
- Scheduler desconectado en medio de una operacion.
- Entrada de usuario vacia o mas larga que la requerida.

## Escenarios de prueba
- Registro correcto de cada tipo.
- `STDIN` con truncamiento y con relleno `\0`.
- `STDOUT` con contenido binario y textual.
- `SLEEP` respetando la duracion esperada.

## Trazabilidad por checkpoint
- `Checkpoint 1`: conexion con `kernel_scheduler`.
- `Checkpoint 2`: modulo completo.
- `Entrega final`: comportamiento estable bajo carga e integracion con scheduler y memory.
