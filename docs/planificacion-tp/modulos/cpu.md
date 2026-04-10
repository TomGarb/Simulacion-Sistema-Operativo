# Modulo cpu

## Objetivo
Ejecutar el ciclo de instruccion del Proceso asignado, interpretar el pseudocodigo, traducir direcciones logicas y devolver control al scheduler cuando corresponda.

## Dependencias
- Conexion a `kernel_scheduler`.
- Conexion a `kernel_memory`.
- Conexion a todos los `memory_stick` necesarios para acceder a memoria fisica.
- Archivo de configuracion y log por instancia, identificado por `cpu_id`.

## Modelo interno minimo
- `cpu_id`.
- Contexto de ejecucion actual.
- Estado de ejecucion `IDLE`, `RUNNING`, `INTERRUPTED`.
- Registro local de sticks conocidos y su rango fisico global.
- Cola o bandera de interrupcion pendiente.

## Registros obligatorios
- `PC`
- `AX`, `BX`, `CX`, `DX`
- `EAX`, `EBX`, `ECX`, `EDX`
- `SI`, `DI`

## Responsabilidades obligatorias
- Esperar un `dispatch(pid)` del scheduler.
- Pedir contexto e instrucciones a `kernel_memory`.
- Ejecutar `Fetch`, `Decode`, `Execute` y `Check Interrupt`.
- Actualizar `PC` al finalizar cada ciclo salvo que la instruccion lo haya cambiado.
- Resolver instrucciones no privilegiadas localmente.
- Devolver syscalls al scheduler sin intentar resolverlas en CPU.
- Traducir direccion logica a direccion fisica mediante MMU.
- Dividir una lectura o escritura cuando cruza multiples sticks.
- Detectar `SEG_FAULT` cuando el desplazamiento excede el limite del segmento.

## Instrucciones a soportar
- `NOOP`
- `SET`
- `MOV_IN`
- `MOV_OUT`
- `SUM`
- `SUB`
- `JNZ`
- `COPY_MEM`
- Syscalls: `MUTEX_CREATE`, `MUTEX_LOCK`, `MUTEX_UNLOCK`, `MEM_ALLOC`, `MEM_FREE`, `SLEEP`, `STDOUT`, `STDIN`, `INIT_PROC`, `EXIT`

## Regla de MMU
- `numero_segmento = floor(dir_logica / SEGMENT_MAX_SIZE)`
- `desplazamiento = dir_logica % SEGMENT_MAX_SIZE`
- La traduccion solo es valida si `desplazamiento + tamano_operacion <= limite_segmento`.
- El acceso fisico puede involucrar mas de un stick y debe consolidarse como una sola operacion logica.

## Configuracion obligatoria
- `LOG_LEVEL`

## Logs obligatorios
- Fetch de instruccion.
- Interrupcion recibida.
- Instruccion ejecutada.
- Lectura o escritura de memoria con direccion fisica y valor.

## Casos de error y borde
- Interrupcion recibida para un `pid` distinto del que esta ejecutando.
- Sticks incompletos o desactualizados frente a una traduccion.
- `COPY_MEM` que cruza sticks.
- Syscall recibida con registros fuente invalidos.
- `MOV_IN` o `MOV_OUT` sobre segmento inexistente.

## Escenarios de prueba
- Ciclo completo con instrucciones aritmeticas.
- `JNZ` modificando `PC`.
- `MOV_IN`, `MOV_OUT` y `COPY_MEM` sobre uno y varios sticks.
- Devolucion correcta de syscall al scheduler.
- Interrupcion por quantum.
- `SEG_FAULT` por desplazamiento fuera de limite.

## Trazabilidad por checkpoint
- `Checkpoint 1`: conexion con scheduler y memory.
- `Checkpoint 2`: ciclo de instruccion completo sin memoria real.
- `Checkpoint 3`: MMU completa, acceso real a sticks y CPU completa.
- `Entrega final`: ajuste fino con compactacion, reconexiones y errores distribuidos.
