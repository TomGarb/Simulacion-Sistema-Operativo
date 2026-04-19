# PLUG & PRAY — Software Design Document
## Módulo: IO
**Cátedra de Sistemas Operativos — 1C2026**
Versión 1.0 | Basado en enunciado Plug & Pray

---

## Leyenda de especificidad

| Etiqueta | Significado |
|---|---|
| `ESPECIFICADO` | Comportamiento definido por el enunciado. Implementación **NO negociable**. |
| `A DEFINIR` | El enunciado indica QUÉ hacer pero no CÓMO. El grupo debe tomar decisiones de diseño y defenderlas en el coloquio. |
| `ATENCIÓN` | Punto crítico que puede causar fallas de integración o desaprobación si se omite. |

---

## 1. Introducción

### 1.1 Propósito del documento

Este Software Design Document (SDD) describe en detalle el diseño e implementación del módulo **IO** del trabajo práctico Plug & Pray. IO simula las operaciones de entrada/salida (teclado, pantalla y timer) que los Procesos pueden ejecutar durante su vida, siendo intermediado siempre por el Kernel Scheduler.

### 1.2 Alcance

El módulo IO es responsable de:
- Conectarse al Kernel Scheduler como cliente e identificarse con su tipo (STDIN / STDOUT / SLEEP).
- Aguardar peticiones de IO asociadas a un PID y ejecutarlas según su tipo.
- Para STDIN: leer una cantidad fija de bytes desde teclado (con truncado o relleno con `'\0'`) y devolverlos al Scheduler.
- Para STDOUT: imprimir bytes recibidos en pantalla y en el archivo de log.
- Para SLEEP: dormir una cantidad de milisegundos recibida.
- Informar al Kernel Scheduler el fin de la operación para que éste desbloquee al Proceso.

### 1.3 Clasificación

IO es un **módulo de soporte** (no núcleo). Sin embargo, su implementación es **obligatoria** para que el sistema pueda simular los syscalls STDIN, STDOUT y SLEEP que aparecen en los scripts de pseudocódigo de los Procesos.

---

## 2. Rol en la Arquitectura del Sistema

IO actúa como un dispositivo periférico simulado. No toma decisiones de negocio: solo cumple la operación que el Kernel Scheduler le pide y reporta su finalización.

### 2.1 Dependencias de conexión

| Módulo | Tipo de conexión | Propósito |
|---|---|---|
| Kernel Scheduler | Cliente TCP | Identificarse post-handshake, recibir `OP_EJECUTAR_IO`, responder `OP_IO_FINALIZADA` |

**Nota:** IO **NO es servidor**. Es un cliente puro del Kernel Scheduler. No tiene conexión con CPU, Kernel Memory, Memory Sticks ni SWAP.

### 2.2 Topología de red

```
              Kernel Scheduler (puerto 4444)
                     ↑
                     │ IO se conecta como cliente
                     │ (conexión persistente)
                     │
              ┌──────┴──────┐
              │             │
        IO (STDIN)     IO (STDOUT)     IO (SLEEP)
        [Cliente]      [Cliente]       [Cliente]
```

Pueden coexistir múltiples instancias del mismo tipo simultáneamente. Cada instancia es un proceso independiente del sistema operativo.

### 2.3 Ejecución del módulo

- **`ESPECIFICADO`** — Parámetro de arranque: `./bin/io [Archivo Config] [Tipo]`
- **`ESPECIFICADO`** — El tipo se pasa por línea de comandos, no desde config
- **`ESPECIFICADO`** — Los tipos válidos son exactamente: `STDIN`, `STDOUT`, `SLEEP`

**Ejemplo:**
```bash
./bin/io io/io.config STDIN
./bin/io io/io.config STDOUT
./bin/io io/io.config SLEEP
```

Si el tipo recibido no es uno de los tres válidos, el módulo aborta con error.

### 2.4 Secuencia de inicio

1. Leer el archivo de configuración (`LOG_LEVEL`, `IP_KERNEL_SCHEDULER`, `PUERTO_KERNEL_SCHEDULER`).
2. Validar y parsear el parámetro `[Tipo]` del argv hacia el enum `t_tipo_io`.
3. Inicializar el logger propio del módulo (archivo `IO.log`).
4. Conectarse al Kernel Scheduler como cliente TCP.
5. Enviar handshake identificándose como `MODULO_IO`.
6. Enviar `OP_IDENTIFICACION` con el tipo como string (para que el Scheduler sepa a qué cola asociar este fd).
7. Log obligatorio: `## Conectado a Kernel Scheduler`.
8. Entrar en bucle: recibir `OP_EJECUTAR_IO` → despachar según tipo → responder con `OP_IO_FINALIZADA`.

- **`ATENCIÓN`** — Kernel Scheduler DEBE iniciarse antes que IO. Si la conexión falla, IO termina con `exit(EXIT_FAILURE)`.
- **`ESPECIFICADO`** — No se implementa reconexión automática.

---

## 3. Operaciones por tipo de IO

### 3.1 STDIN

- **`ESPECIFICADO`** — Recibe del Scheduler una `cantidad` de bytes a leer desde el teclado.
- **`ESPECIFICADO`** — Al recibir el pedido, loguea `## PID: <PID> - Ingrese <CANTIDAD A LEER> caracteres:`.
- **`ESPECIFICADO`** — Lee desde `stdin` hasta recibir ENTER o EOF.
- **`ESPECIFICADO`** — Si el input es **mayor** que `cantidad`: corta a `cantidad` bytes (pero consume el resto hasta ENTER para no ensuciar la próxima lectura).
- **`ESPECIFICADO`** — Si el input es **menor** que `cantidad`: rellena con `'\0'` hasta alcanzar el tamaño.
- Devuelve al Scheduler los `cantidad` bytes leídos dentro de `OP_IO_FINALIZADA`.

### 3.2 STDOUT

- **`ESPECIFICADO`** — Recibe del Scheduler una cadena (ya traducida desde memoria del Proceso).
- **`ESPECIFICADO`** — Imprime el contenido por pantalla **y** en el archivo de log con formato `## PID: <PID> - <CONTENIDO>`.
- Responde `OP_IO_FINALIZADA` con solo el PID (sin payload adicional).

### 3.3 SLEEP

- **`ESPECIFICADO`** — Recibe un tiempo en milisegundos.
- **`ESPECIFICADO`** — Ejecuta `usleep()` convirtiendo los ms a μs (`usleep(ms * 1000)`).
- Responde `OP_IO_FINALIZADA` con solo el PID tras completar el sleep.

---

## 4. Logs Obligatorios

Los 5 logs obligatorios del enunciado están cableados exactamente como corresponde, sin modificaciones ni marcadores adicionales:

| Evento | Log |
|---|---|
| Conexión exitosa al Scheduler | `## Conectado a Kernel Scheduler` |
| Recepción de cualquier pedido | `## PID: <PID> - Inicio de IO` |
| Fin de cualquier pedido | `## PID: <PID> - Fin de IO` |
| Solo en STDOUT, al recibir contenido | `## PID: <PID> - <CONTENIDO A IMPRIMIR>` |
| Solo en STDIN, al recibir pedido | `## PID: <PID> - Ingrese <CANTIDAD A LEER> caracteres:` |

- **`ATENCIÓN`** — Los logs son textuales y fijos. No agregar marcadores, timestamps ni metadatos al final de las cadenas, aunque algún texto externo lo sugiera.

---

## 5. Contrato con Kernel Scheduler

### 5.1 Handshake e identificación

```
1. IO → Scheduler: handshake(MODULO_IO)
2. Scheduler → IO: OP_HANDSHAKE_OK
3. IO → Scheduler: OP_IDENTIFICACION + string "STDIN" / "STDOUT" / "SLEEP"
4. IO queda a la espera de OP_EJECUTAR_IO
```

### 5.2 Pedido de operación (`OP_EJECUTAR_IO`)

Scheduler → IO, con formato variable según el tipo de la instancia:

| Tipo | Payload |
|---|---|
| STDIN | `uint32_t pid` + `uint32_t cantidad` |
| STDOUT | `uint32_t pid` + `string contenido` |
| SLEEP | `uint32_t pid` + `uint32_t milisegundos` |

### 5.3 Respuesta (`OP_IO_FINALIZADA`)

IO → Scheduler:

| Tipo | Payload |
|---|---|
| STDIN | `uint32_t pid` + `cantidad` bytes leídos (truncado o rellenado) |
| STDOUT | `uint32_t pid` |
| SLEEP | `uint32_t pid` |

---

## 6. Archivo de Configuración

### 6.1 Campos

| Campo | Tipo | Descripción |
|---|---|---|
| `LOG_LEVEL` | String | Nivel de detalle máximo. Compatible con `log_level_from_string()` |
| `IP_KERNEL_SCHEDULER` | String | Dirección IP del Kernel Scheduler |
| `PUERTO_KERNEL_SCHEDULER` | String | Puerto donde escucha el Kernel Scheduler |

### 6.2 Ejemplo

```ini
LOG_LEVEL=INFO
IP_KERNEL_SCHEDULER=127.0.0.1
PUERTO_KERNEL_SCHEDULER=8003
```

### 6.3 Justificación de campos mínimos

El enunciado no detalla explícitamente los campos del config de IO. IO solo se comunica con el Kernel Scheduler, por lo que se incluyen únicamente los 3 campos imprescindibles.

No se agregan campos extra (timeout, buffer size, etc.) porque el enunciado no los pide.

---

## 7. Decisiones de Diseño Iniciales e Imprescindibles

### 7.1 Cliente puro (sin servidor)

IO solo se conecta al Scheduler; no acepta conexiones entrantes. Esto simplifica la sincronización (sin threading) y reduce superficie de error.

### 7.2 Un proceso por tipo de IO

Cada instancia maneja un único tipo. Si el sistema necesita 3 STDINs simultáneos, se levantan 3 procesos IO. Esta decisión se alinea con el esquema `./bin/io [Config] [Tipo]` del enunciado y permite escalar sin cambios de código.

### 7.3 Operación secuencial (single-thread)

Un único hilo procesa las peticiones. El enunciado no exige multihilo para IO y el modelo semántico del sistema ("el Proceso está bloqueado en esta IO") encaja con atención secuencial: mientras IO ejecuta un pedido, no existe otro pedido simultáneo porque el Proceso asociado ya está en BLOCK.

### 7.4 Identificación post-handshake

Después del handshake básico (`MODULO_IO`), IO envía `OP_IDENTIFICACION` con el string del tipo. El Scheduler usa esto para asociar el fd a la cola correcta (cola STDIN, STDOUT o SLEEP).

**Justificación:** El handshake base sirve para distinguir tipos de módulo; para sub-variantes se usa el mecanismo extensible de `OP_IDENTIFICACION`, común a todo el sistema.

### 7.5 Separación de responsabilidades por archivo

El módulo está dividido siguiendo la regla del equipo "main limpio, lógica en archivos por característica":

| Archivo | Responsabilidad |
|---|---|
| `main.c` | Orquestación: config → globals → conexión → loop → cleanup |
| `configuracion.c/h` | Lectura de `io.config` |
| `globals.c/h` | Logger, tipo_io (string + enum) |
| `conexion_scheduler.c/h` | Conexión, handshake, identificación, loop de recepción |
| `operaciones_io.c/h` | STDIN, STDOUT, SLEEP |

---

## 8. Relación con Planificación del TP

| Checkpoint | Requisitos de IO |
|---|---|
| **CP1** (18/04/2026) ✅ | Conexión inicial al Scheduler, handshake, identificación, log obligatorio de conexión. |
| **CP2** (23/05/2026) ✅ | Módulo IO completo: STDIN, STDOUT y SLEEP operativos según enunciado. Logs obligatorios cableados. |
| **CP3** (20/06/2026) ⏳ | Integración end-to-end: CPU → Scheduler → IO → Scheduler sin cambios en IO (la lógica ya está completa). |

- **`ATENCIÓN`** — Según el cronograma oficial, IO debe estar **completo al cierre del CP2**. El CP3 no agrega funcionalidad nueva a IO; solo valida la integración con el resto del sistema cuando CPU y Scheduler estén completos.

---

## 9. Consideraciones adicionales

### 9.1 Comportamiento ante desconexión del Scheduler

Si `recibir_paquete` retorna NULL (Scheduler cerró la conexión o hubo error de red), IO:
1. Loguea un warning.
2. Cierra el socket.
3. Libera globals y config.
4. Termina con `EXIT_SUCCESS`.

No se implementa reconexión automática.

### 9.2 Validación defensiva de tipo

Si IO recibe un pedido cuyo tipo no coincide con el tipo de esta instancia (p. ej., un STDIN llega a una instancia de STDOUT), se loguea un warning y se responde `OP_IO_FINALIZADA` con tamaño 0 para no dejar al Proceso bloqueado indefinidamente en el Scheduler.

Este caso no debería ocurrir si el Scheduler está correctamente implementado, pero la validación previene bloqueos totales en caso de bug.