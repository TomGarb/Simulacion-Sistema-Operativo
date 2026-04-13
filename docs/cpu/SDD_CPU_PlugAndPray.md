# PLUG & PRAY — Software Design Document
## Módulo: CPU
**Cátedra de Sistemas Operativos — 1C2026**
Versión 1.0 | Basado en enunciado Plug & Pray v1.0 (07/04/2026)

> ⚠ **ADVERTENCIA:** Implementar únicamente módulos de soporte (IO, SWAP, Memory Stick) sin los módulos núcleo es motivo de desaprobación directa.

---

## Leyenda de especificidad

| Etiqueta | Significado |
|---|---|
| `ESPECIFICADO` | Comportamiento definido por el enunciado. Implementación **NO negociable**. |
| `A DEFINIR` | El enunciado indica QUÉ hacer pero no CÓMO. El grupo debe tomar decisiones de diseño y defenderlas en el coloquio. |
| `ATENCIÓN` | Punto crítico que puede causar fallas de integración o desaprobación si se omite. |
| `CRÍTICO` | Error de este tipo implica desaprobación directa del TP. |

---

## 1. Introducción

### 1.1 Propósito del documento

Este Software Design Document (SDD) describe en detalle el diseño e implementación del módulo **CPU** del trabajo práctico Plug & Pray, correspondiente a la cátedra de Sistemas Operativos (1C2026). El documento distingue explícitamente qué comportamientos están especificados por el enunciado y cuáles quedan a criterio del grupo.

### 1.2 Alcance

El módulo CPU simula el ciclo de instrucción de un procesador real simplificado dentro de un sistema operativo distribuido. Es uno de los tres módulos núcleo del TP (junto con **Kernel Scheduler** y **Kernel Memory**) y su implementación es obligatoria para la aprobación.

### 1.3 Leyenda de especificidad

- **`ESPECIFICADO`** — Comportamiento definido por el enunciado. Implementación NO negociable.
- **`A DEFINIR`** — El enunciado indica QUÉ hacer pero no CÓMO. El grupo debe tomar decisiones de diseño y defenderlas en el coloquio.
- **`ATENCIÓN`** — Punto crítico que puede causar fallas de integración o desaprobación si se omite.
- **`CRÍTICO`** — Error de este tipo implica desaprobación directa del TP.

---

## 2. Rol en la Arquitectura del Sistema

La CPU es el módulo ejecutor del sistema. No toma decisiones de planificación (eso es el Kernel Scheduler) ni gestiona la memoria (eso es el Kernel Memory): simplemente ejecuta instrucciones y delega al Scheduler cuando encuentra una syscall o cuando recibe una interrupción.

### 2.1 Dependencias de conexión

| Módulo | Tipo de conexión | Propósito |
|---|---|---|
| Kernel Scheduler | Cliente → Servidor | Recibe PIDs para ejecutar, envía syscalls e interrupciones, devuelve contexto |
| Kernel Memory | Cliente → Servidor | Solicita instrucciones (Fetch), envía/recibe contexto de ejecución, solicita traducción de segmentos |
| Memory Stick(s) | Cliente → Servidor(es) | Lectura y escritura física de datos de usuario (MOV_IN, MOV_OUT, COPY_MEM) |

### 2.2 Ejecución del módulo

- **`ESPECIFICADO`** — Parámetros obligatorios de arranque: `./bin/cpu [Archivo Config] [Identificador]`
- **`ESPECIFICADO`** — Cada CPU tiene su propio archivo de log y archivo de configuración, identificados con el parámetro `Identificador`.
- **`A DEFINIR`** — Formato del nombre del archivo de log/config. Ejemplo: `cpu_0.log`, `cpu_1.config`. El grupo elige la convención, pero debe ser consistente.

### 2.3 Secuencia de inicio

1. Leer archivo de configuración usando `so-commons-library`.
2. Conectarse al Kernel Scheduler.
3. Conectarse al Kernel Memory.
4. Conectarse a todos los Memory Sticks disponibles al momento del arranque.
5. Entrar en bucle: esperar PID del Scheduler → ejecutar ciclo de instrucción → repetir.

- **`A DEFINIR`** — Orden exacto de los pasos 2-4 y manejo de errores de conexión (reintentos, timeouts). El grupo debe definir una estrategia robusta de reconexión.
- **`ATENCIÓN`** — Los Memory Sticks pueden conectarse en cualquier momento durante la ejecución. El grupo debe implementar un mecanismo para que la CPU conozca los nuevos sticks sin reiniciarse (coordinado con Kernel Memory).

---

## 3. Registros de la CPU

El módulo CPU mantiene en memoria los siguientes registros para cada proceso en ejecución. Estos valores forman parte del **contexto de ejecución** que se intercambia con Kernel Memory.

> **`ESPECIFICADO`** — La tabla completa de registros, sus tamaños y tipos de dato están definidos por el enunciado y no pueden modificarse.

| Registro | Tamaño | Tipo C | Descripción |
|---|---|---|---|
| PC | 4 bytes | `uint32_t` | Program Counter — número de la próxima instrucción a ejecutar |
| AX | 1 byte | `uint8_t` | Registro numérico de propósito general |
| BX | 1 byte | `uint8_t` | Registro numérico de propósito general |
| CX | 1 byte | `uint8_t` | Registro numérico de propósito general |
| DX | 1 byte | `uint8_t` | Registro numérico de propósito general |
| EAX | 4 bytes | `uint32_t` | Registro numérico de propósito general (extendido) |
| EBX | 4 bytes | `uint32_t` | Registro numérico de propósito general (extendido) |
| ECX | 4 bytes | `uint32_t` | Registro numérico de propósito general (extendido) |
| EDX | 4 bytes | `uint32_t` | Registro numérico de propósito general (extendido) |
| SI | 4 bytes | `uint32_t` | Dirección lógica de origen para operaciones de memoria |
| DI | 4 bytes | `uint32_t` | Dirección lógica de destino para operaciones de memoria |

- **`ESPECIFICADO`** — Si una instrucción modifica el PC, se omite el incremento automático de `PC+1` al final del ciclo.
- **`A DEFINIR`** — Estructura en C para el contexto de ejecución. Se recomienda un `struct t_cpu_context` que agrupe todos los registros + tabla de segmentos, facilitando la serialización al enviar/recibir del Kernel Memory.

---

## 4. Ciclo de Instrucción

El ciclo de instrucción tiene cuatro etapas que se ejecutan secuencialmente por cada instrucción. Al finalizar cada ciclo, si PC no fue modificado por la instrucción, se incrementa en 1.

> **`ESPECIFICADO`** — Las cuatro etapas son: **Fetch → Decode → Execute → Check Interrupt**. Este orden es obligatorio.

### 4.1 Fetch

Se solicita al Kernel Memory la instrucción correspondiente al valor actual del PC del proceso en ejecución.

- **`ESPECIFICADO`** — El Fetch se realiza enviando al Kernel Memory el PID y el valor actual del PC. El Kernel Memory devuelve la instrucción en texto.
- **`ESPECIFICADO`** — El log de Fetch es obligatorio:
  ```
  ## PID: <PID> - FETCH - Program Counter: <PROGRAM_COUNTER>
  ```
- **`A DEFINIR`** — Protocolo de serialización del mensaje de Fetch (estructura del paquete, campos, encoding). El grupo define el formato de los mensajes, debe ser consistente con Kernel Memory.

### 4.2 Decode

Se interpreta el texto de la instrucción recibida: se identifica el opcode y los parámetros. También se determina si la instrucción requiere traducción de dirección lógica a física.

- **`ESPECIFICADO`** — Las instrucciones tienen opcode + argumentos separados por espacios en el archivo de pseudocódigo.
- **`A DEFINIR`** — Implementación del parser de instrucciones (`strtok`, `sscanf`, tabla de dispatch, etc.). El grupo elige la estrategia de parsing y la estructura de datos para representar una instrucción decodificada.
- **`A DEFINIR`** — Determinación de qué instrucciones requieren MMU. Las que acceden a memoria (`MOV_IN`, `MOV_OUT`, `COPY_MEM`, `STDOUT`, `STDIN`) necesitan traducción. El grupo debe documentar esta clasificación.

### 4.3 Execute

Se ejecuta la instrucción decodificada. Las instrucciones se dividen en dos categorías: instrucciones que ejecuta la CPU localmente, y **Syscalls** que requieren la intervención del Kernel Scheduler.

> **`ESPECIFICADO`** — Al encontrar una Syscall, la CPU debe guardar el contexto de ejecución en Kernel Memory y devolver el control al Kernel Scheduler, indicando el motivo (la syscall solicitada).

#### 4.3.1 Instrucciones locales (ejecutadas por la CPU)

| Instrucción | Comportamiento especificado |
|---|---|
| `NOOP` | No hace nada. Solo consume el tiempo del ciclo. |
| `SET Reg Valor` | Asigna el valor numérico al registro indicado. |
| `MOV_IN Reg` | Lee desde la dirección lógica en SI, almacena en Reg. Requiere MMU. |
| `MOV_OUT Reg` | Escribe el valor de Reg en la dirección física obtenida de DI. Requiere MMU. |
| `SUM Dest Orig` | `Dest = Dest + Orig`. Ambos son registros. |
| `SUB Dest Orig` | `Dest = Dest - Orig`. Ambos son registros. |
| `JNZ Reg Instruccion` | Si `Reg != 0`, actualiza PC al número de instrucción indicado (omite incremento automático). |
| `COPY_MEM RegTamaño` | Copia la cantidad de bytes indicada por RegTamaño desde SI hacia DI. Requiere MMU. |

#### 4.3.2 Syscalls (requieren Kernel Scheduler)

> **`ATENCIÓN`** — Ante una Syscall, la CPU DEBE:
> 1. Guardar el contexto actualizado en Kernel Memory.
> 2. Enviar al Scheduler la syscall con sus parámetros.
> 3. Quedarse esperando un nuevo PID para ejecutar.

| Syscall | Parámetros enviados al Scheduler | Qué resuelve el Scheduler |
|---|---|---|
| `MUTEX_CREATE Nombre` | Nombre del mutex | Crea estructura de mutex en el Scheduler |
| `MUTEX_LOCK Nombre` | Nombre del mutex | Toma el mutex o bloquea el proceso |
| `MUTEX_UNLOCK Nombre` | Nombre del mutex | Libera el mutex, desbloquea procesos en espera |
| `MEM_ALLOC IdSeg Tamaño` | ID segmento + tamaño | Solicita a Kernel Memory crear el segmento |
| `MEM_FREE IdSeg` | ID del segmento | Solicita a Kernel Memory eliminar el segmento |
| `SLEEP Tiempo` | Tiempo en ms | Deriva a IO-SLEEP, bloquea el proceso |
| `STDOUT RegDir RegTam` | Dir. lógica + tamaño (desde registros) | Lee de Kernel Memory, envía a IO-STDOUT |
| `STDIN RegDir RegTam` | Dir. lógica + tamaño (desde registros) | Pide a IO-STDIN, escribe en Kernel Memory |
| `INIT_PROC Archivo Prio` | Path de instrucciones + prioridad | Crea nuevo proceso con ese PID y prioridad |
| `EXIT` | — | Finaliza el proceso en ejecución |

- **`A DEFINIR`** — Protocolo de comunicación CPU ↔ Scheduler para cada syscall. El grupo define el formato de los mensajes: qué campos van en el paquete, en qué orden, con qué tipos. Debe coordinarse con el equipo del Scheduler.
- **`A DEFINIR`** — Para `STDOUT` y `STDIN`, la CPU extrae la dirección lógica y el tamaño directamente de los registros indicados (no de literales). El grupo debe implementar una función de resolución de registros por nombre.

### 4.4 Check Interrupt

Luego de ejecutar cada instrucción, la CPU verifica si el Kernel Scheduler envió una interrupción para el PID actualmente en ejecución.

- **`ESPECIFICADO`** — Si hay interrupción para el PID actual: guardar contexto en Kernel Memory y devolver el PID al Scheduler con el motivo de la interrupción.
- **`ESPECIFICADO`** — Si la interrupción NO corresponde al PID en ejecución: descartarla.
- **`ESPECIFICADO`** — Log obligatorio al recibir interrupción:
  ```
  ## Interrupción recibida
  ```
- **`A DEFINIR`** — Mecanismo de detección de interrupciones. Opciones: socket no bloqueante + `poll`/`select`, hilo dedicado que escribe en variable atómica, señal. El grupo debe elegir e implementar la estrategia, garantizando que **no bloquee el ciclo de instrucción**.
- **`A DEFINIR`** — Motivos de interrupción que puede enviar el Scheduler (ej: fin de quantum en RR, desalojo por cola prioritaria en CMN, desalojo por compactación). El grupo debe definir los códigos/tipos de interrupción junto con el equipo del Scheduler.

---

## 5. MMU — Traducción de Direcciones

La CPU implementa una **MMU** (Memory Management Unit) para traducir direcciones lógicas a físicas. El esquema de memoria es **segmentación pura**.

> **`ESPECIFICADO`** — Fórmula de traducción definida por el enunciado (en decimal, no binario):
> ```
> num_segmento  = floor(dir_logica / SEGMENT_MAX_SIZE)
> desplazamiento = dir_logica % SEGMENT_MAX_SIZE
> ```

- **`ESPECIFICADO`** — `SEGMENT_MAX_SIZE` se obtiene del archivo de configuración del **Kernel Memory**, no del CPU.
- **`ESPECIFICADO`** — **SEG_FAULT**: si `desplazamiento + tamaño_a_leer_escribir > tamaño del segmento`, se devuelve el proceso al Scheduler con motivo `"Error: Segmentation Fault (SEG_FAULT)"`.
- **`ESPECIFICADO`** — Una operación de lectura/escritura puede abarcar más de un Memory Stick. La CPU debe dividir la petición y consolidar el resultado como una única operación.

### 5.1 Proceso de traducción paso a paso

1. Calcular `num_segmento` y `desplazamiento` usando las fórmulas anteriores.
2. Consultar la tabla de segmentos del proceso (obtenida del contexto en Kernel Memory) para obtener la base física del segmento.
3. Verificar que `desplazamiento + tamaño ≤ límite del segmento`. Si no → **SEG_FAULT**.
4. Calcular dirección física: `base_segmento + desplazamiento`.
5. Determinar qué Memory Stick(s) cubren esa dirección física (considerando que los sticks se indexan desde 0 y están concatenados lógicamente).
6. Si la operación abarca múltiples sticks, dividir en sub-peticiones y enviarlas a cada stick correspondiente.
7. Consolidar resultados y retornar como una única operación.

---

- **`A DEFINIR`** — Estructura de la tabla de segmentos en el contexto de ejecución. El grupo define cómo se representa: array de structs `{id, base, límite}`, lista enlazada, etc.
- **`A DEFINIR`** — Lógica de split de operaciones entre Memory Sticks. El grupo debe determinar, dada una dirección física y un tamaño, qué porción va a cada stick. Requiere conocer el tamaño de cada stick conectado.
- **`A DEFINIR`** — Estrategia para que la CPU conozca el mapa de Memory Sticks (cuántos hay, qué tamaño tiene cada uno). Opciones: el Kernel Memory informa al CPU en el arranque y actualiza en cada conexión nueva de un stick, o la CPU consulta al Kernel Memory antes de cada operación de memoria. Cualquier estrategia es válida pero debe documentarse y coordinarse.
- **`ATENCIÓN`** — Las direcciones físicas de cada Memory Stick comienzan en 0. La dirección física global se mapea a `(stick_index, offset_dentro_del_stick)`. Este cálculo es responsabilidad del grupo.

---

## 6. Logs Mínimos y Obligatorios

Todos los logs deben implementarse usando la `so-commons-library` provista por la cátedra. Los logs obligatorios deben estar en `LOG_LEVEL_INFO`. El TP no es evaluable sin logs completos.

> **`CRÍTICO`** — Sin logs mínimos en `LOG_LEVEL_INFO` el TP se considera no apto para evaluación y está **desaprobado**.

| Log | Formato exacto | Nivel |
|---|---|---|
| Fetch instrucción | `## PID: <PID> - FETCH - Program Counter: <PROGRAM_COUNTER>` | INFO |
| Interrupción recibida | `## Interrupción recibida` | INFO |
| Instrucción ejecutada | `## PID: <PID> - Ejecutando: <INSTRUCCION> - <PARAMETROS>` | INFO |
| Lectura/escritura memoria | `PID: <PID> - Acción: <LEER / ESCRIBIR> - Dirección Física: <DIRECCION_FISICA> - Valor: <VALOR LEIDO / ESCRITO>` | INFO |

- **`A DEFINIR`** — Logs adicionales a nivel `LOG_LEVEL_DEBUG` para facilitar el debugging del equipo: decodificación de instrucción, resultado de traducción MMU, envío/recepción de mensajes al Scheduler y Kernel Memory.

### 6.1 Archivo de configuración

| Campo | Tipo | Descripción |
|---|---|---|
| `LOG_LEVEL` | String | Nivel de detalle máximo. Compatible con `log_level_from_string()` de `so-commons-library`. |

**Ejemplo de archivo de configuración:**
```
LOG_LEVEL=INFO
```

> **`ATENCIÓN`** — El identificador de CPU debe quedar reflejado en el nombre del archivo de log. El grupo elige el formato pero debe ser consistente con el sistema de deploy.

---

## 7. Decisiones de Diseño a Cargo del Grupo

Esta sección consolida todos los puntos donde el enunciado indica QUÉ debe hacerse pero no CÓMO. Cada decisión debe documentarse y estar lista para defenderse en el coloquio.

| # | Decisión de diseño | Impacto | Módulos involucrados |
|---|---|---|---|
| D-01 | Protocolo de serialización de mensajes entre módulos (formato de paquetes, tipos de mensajes, campos) | Alto — afecta toda la integración | CPU, Scheduler, Memory, Memory Stick |
| D-02 | Estrategia de detección de interrupciones (poll/select, hilo dedicado, señales) | Alto — determina responsividad del sistema | CPU, Scheduler |
| D-03 | Mecanismo de descubrimiento de nuevos Memory Sticks en caliente | Alto — hot-plug requerido por enunciado | CPU, Kernel Memory, Memory Stick |
| D-04 | Estructura de datos del contexto de ejecución (struct con registros + tabla de segmentos) | Medio — serialización con Kernel Memory | CPU, Kernel Memory |
| D-05 | Representación interna de la tabla de segmentos (array, lista, hash) | Medio — performance de traducción MMU | CPU, Kernel Memory |
| D-06 | Lógica de split de operaciones de memoria entre múltiples Memory Sticks | Medio — correctitud de MOV_IN, MOV_OUT, COPY_MEM | CPU, Memory Stick |
| D-07 | Estrategia de naming y ubicación de archivos de log/config por instancia de CPU | Bajo — afecta deploy y debugging | CPU, deploy scripts |
| D-08 | Implementación del parser de instrucciones (strtok, tabla de dispatch, etc.) | Bajo — complejidad interna | CPU |
| D-09 | Función de resolución de registros por nombre para STDOUT/STDIN | Bajo — legibilidad del código | CPU |
| D-10 | Manejo de errores de conexión al arranque (reintentos, timeouts, orden de conexión) | Medio — robustez del sistema | CPU, todos los módulos |

> **`ATENCIÓN`** — Cualquier decisión de diseño que contradiga la teoría vista en clase o lo especificado en el enunciado es motivo de desaprobación en el coloquio, independientemente de que el código funcione.

---

## 8. Plan de Implementación por Checkpoint

### Check 1 — Conexión inicial (18/04/2026)

| Tarea | Descripción | Estado |
|---|---|---|
| Setup del módulo | Estructura de carpetas, Makefile, inclusión de `so-commons-library` | Pendiente |
| Lectura de config | Parsear `LOG_LEVEL` e identificador usando commons | Pendiente |
| Socket al Scheduler | Conectar como cliente al Kernel Scheduler | Pendiente |
| Socket al Memory | Conectar como cliente al Kernel Memory | Pendiente |
| Socket a Memory Sticks | Conectar a los sticks disponibles al arranque | Pendiente |
| Logs de conexión | Implementar logs de debug para verificar conexiones | Pendiente |

### Check 2 — CPU sin memoria real (23/05/2026)

| Tarea | Descripción | Estado |
|---|---|---|
| Fetch | Solicitar instrucción al Kernel Memory por PID + PC | Pendiente |
| Parser de instrucciones | Decodificar opcode y parámetros de todas las instrucciones | Pendiente |
| Execute: instrucciones locales | `NOOP`, `SET`, `SUM`, `SUB`, `JNZ` (sin memoria) | Pendiente |
| Execute: syscalls | Detectar syscalls y reportar al Scheduler (sin memoria real aún) | Pendiente |
| Check Interrupt | Detectar y procesar interrupciones del Scheduler | Pendiente |
| Gestión de contexto | Guardar/restaurar registros con Kernel Memory (mock) | Pendiente |
| Logs obligatorios | Fetch, instrucción ejecutada, interrupción recibida | Pendiente |

### Check 3 — CPU completa + MMU (20/06/2026)

| Tarea | Descripción | Estado |
|---|---|---|
| MMU: fórmulas de traducción | `num_segmento` y `desplazamiento` en decimal | Pendiente |
| MMU: verificación SEG_FAULT | Detectar acceso fuera de límite de segmento | Pendiente |
| MOV_IN / MOV_OUT | Lectura y escritura en Memory Stick via MMU | Pendiente |
| COPY_MEM | Copia entre direcciones via MMU, posiblemente multi-stick | Pendiente |
| Split multi-stick | Dividir operaciones que abarquen más de un Memory Stick | Pendiente |
| Hot-plug de Memory Sticks | Detectar y conectar nuevos sticks sin reiniciar la CPU | Pendiente |
| Log de lectura/escritura física | Log con dirección física y valor leído/escrito | Pendiente |

### Entrega Final (11/07 · 18/07 · 01/08/2026)

| Tarea | Descripción | Estado |
|---|---|---|
| Pruebas distribuidas | Ejecutar múltiples instancias de CPU en distintas VMs | Pendiente |
| Scripts de deploy | Automatizar arranque con configs correctas para cada prueba | Pendiente |
| Pruebas de stress | Múltiples CPUs, múltiples sticks, múltiples IOs concurrentes | Pendiente |
| Revisión de logs | Verificar que todos los logs obligatorios aparecen correctamente | Pendiente |

---

## 9. Interfaz con Otros Módulos

Esta sección resume los contratos de comunicación que la CPU debe acordar con cada módulo. Las interfaces marcadas como `A DEFINIR` requieren coordinación activa entre los integrantes responsables de cada módulo.

### 9.1 CPU ↔ Kernel Scheduler

| Mensaje | Dirección | Especificado / A definir |
|---|---|---|
| Recepción de PID para ejecutar | Scheduler → CPU | `ESPECIFICADO` |
| Envío de syscall + parámetros | CPU → Scheduler | `A DEFINIR` (formato) |
| Recepción de interrupción | Scheduler → CPU | `A DEFINIR` (canal, formato) |
| Devolución de PID + motivo | CPU → Scheduler | `A DEFINIR` (formato) |

### 9.2 CPU ↔ Kernel Memory

| Mensaje | Dirección | Especificado / A definir |
|---|---|---|
| Solicitud de instrucción (Fetch) | CPU → Memory | `ESPECIFICADO` (PID + PC) |
| Solicitud de contexto de ejecución | CPU → Memory | `A DEFINIR` (formato) |
| Guardado de contexto | CPU → Memory | `A DEFINIR` (formato) |
| Consulta de tabla de segmentos | CPU → Memory | `A DEFINIR` (estrategia) |

### 9.3 CPU ↔ Memory Stick

| Mensaje | Dirección | Especificado / A definir |
|---|---|---|
| Lectura: dirección física + tamaño | CPU → Memory Stick | `ESPECIFICADO` (retorna bytes leídos) |
| Escritura: dirección física + datos | CPU → Memory Stick | `ESPECIFICADO` (retorna confirmación) |
| Notificación de nuevo stick | Memory / Stick → CPU | `A DEFINIR` (estrategia de descubrimiento) |
