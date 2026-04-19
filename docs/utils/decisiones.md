# utils — Decisiones de Diseño

## Rol del módulo

`utils` es una **biblioteca estática** (`libutils.a`) compartida por todos los módulos del sistema. No es un módulo ejecutable: no tiene `main`, no abre conexiones por sí mismo, no tiene estado propio.

Su propósito es proveer **código sin estado** que se reutiliza entre módulos:
- Sockets (crear servidor, conectar a servidor, accept)
- Serialización (buffers, paquetes, tipos primitivos, strings)
- Handshake entre módulos
- Logger y config con wrappers sobre `so-commons-library`
- Estructuras compartidas (registros de CPU, segmentos, contexto, enums de estado)

---

## Decisiones Arquitectónicas

### 1. Biblioteca estática, no dinámica

**Decisión:** Compilar `utils` como `libutils.a` (static library), no como `.so`.

**Justificación:**
- Cada módulo se distribuye como un binario autocontenido
- Evita problemas de `LD_LIBRARY_PATH` y versiones cruzadas entre máquinas
- Simplifica el deployment: un solo archivo ejecutable por módulo
- La cátedra provee Makefiles que ya asumen este modelo

### 2. Código sin estado global propio

**Decisión:** `utils` no define variables globales propias. Todas las funciones son puras (solo dependen de sus parámetros).

**Justificación:**
- Cada módulo define sus propios globals (logger, file descriptors, etc.) en su `globals.c` local
- Permite testear funciones de `utils` de forma aislada
- Evita conflictos de símbolos en el link.

**Implicación:** Cada módulo debe crear su propio `logger` con `logger_crear()` y gestionar su ciclo de vida.

### 3. Un header por responsabilidad

**Decisión:** Separar `utils` en 3 pares `.h`/`.c` según responsabilidad funcional.

| Archivo | Responsabilidad |
|---|---|
| `conexion.h/.c` | Sockets, buffers, paquetes, handshake, serialización primitiva |
| `config_utils.h/.c` | Wrappers para logger y config (sobre `so-commons-library`) |
| `estructuras.h/.c` | Estructuras cross-módulo (contexto, registros, segmentos) + serialización de alto nivel |

**Justificación:**
- Cada módulo incluye solo lo que necesita (IO no necesita `estructuras.h`, CPU sí)
- Permite cambios en una responsabilidad sin recompilar todo
- Hace explícitas las dependencias

### 4. Wrappers finos sobre commons

**Decisión:** `config_utils` provee wrappers triviales (`config_abrir`, `config_destruir`, `logger_crear`, `logger_destruir`) que llaman a las funciones de `so-commons-library`.

**Justificación:**
- Centraliza el uso de la librería: si mañana se cambia `so-commons-library` por otra implementación, se modifica en un solo lugar
- Permite agregar lógica de validación (NULL checks) sin que cada módulo la repita
- Convención del equipo: ningún módulo llama directamente a `config_create` / `log_create`

**Regla del equipo:** Siempre usar los wrappers, nunca las funciones de commons directamente.

---

## Decisiones de Implementación

### 1. Protocolo de paquete con header fijo

**Decisión:** Todo paquete enviado por socket tiene la forma `[opcode uint32][payload_size uint32][payload bytes]`.

**Justificación:**
- El receptor sabe leer primero 8 bytes fijos (opcode + size) antes de leer el payload variable
- `MSG_WAITALL` en `recv` garantiza que los bytes se reciben completos
- El opcode permite despachar sin necesidad de un campo "tipo" adicional

**Alternativa evaluada:** Prefijar solo con el size y que el primer campo del payload sea el opcode.
**Descartada porque:** Obliga a todos los handlers a leer el opcode desde el buffer en vez de tenerlo como campo de `t_paquete`.

### 2. Serialización manual con offset

**Decisión:** Los `t_buffer` mantienen un `offset` interno que avanza con cada `buffer_agregar_*` / `buffer_leer_*`.

**Justificación:**
- Simplifica el uso: el caller no tiene que trackear posiciones
- El mismo buffer sirve para escribir (offset de escritura) y leer (offset de lectura)
- El tamaño del buffer se calcula a priori conociendo la estructura del payload

**Atención:** Cada `buffer_crear(size)` debe tener el `size` pre-calculado correctamente. Si se agrega más de lo reservado, hay overflow (no se detecta; es responsabilidad del caller).

### 3. Strings con prefijo de longitud

**Decisión:** `buffer_agregar_string(buffer, length, string)` guarda `[length uint32][bytes sin '\0']`.

**Justificación:**
- No depende de `'\0'` para delimitar (permite binarios arbitrarios)
- `buffer_leer_string` retorna un string con `'\0'` final agregado, listo para usar como C-string
- El length se guarda explícitamente para que el lector sepa cuánto consumir

**Implicación:** El caller de `buffer_leer_string` debe hacer `free()` del string retornado.

### 4. Handshake con validación bidireccional

**Decisión:** `handshake_enviar` envía `OP_HANDSHAKE` + id de módulo, y espera recibir `OP_HANDSHAKE_OK` antes de retornar éxito.

**Justificación:**
- Valida que la contraparte habla el mismo protocolo antes de intercambiar datos
- Si la contraparte responde `OP_HANDSHAKE_ERROR` (o cualquier otro opcode), retorna -1
- Evita bugs de módulos conectándose al puerto equivocado sin darse cuenta

**`handshake_recibir` retorna el id del módulo conectado**, para que el servidor pueda distinguir quién se conectó (una CPU vs un IO vs un Memory Stick).

### 5. Identificación post-handshake extensible

**Decisión:** Después del handshake básico (que solo dice "soy un módulo X"), cada módulo puede enviar `OP_IDENTIFICACION` con datos adicionales específicos.

**Ejemplos:**
- IO envía el tipo (STDIN/STDOUT/SLEEP) como string
- SWAP envía `block_size` y `swap_file_size`
- Memory Stick envía su capacidad

**Justificación:**
- Mantiene el handshake base simple y uniforme
- Permite que cada módulo envíe info variable sin modificar el handshake core
- El servidor sabe qué esperar según el id recibido en el handshake

### 6. Serialización de contexto como bloque único

**Decisión:** `buffer_agregar_contexto` y `buffer_leer_contexto` serializan todo el contexto (PID + registros + tabla de segmentos) en una sola llamada.

**Justificación:**
- El contexto siempre viaja completo (CPU ↔ Kernel Memory)
- Evita que cada handler repita la serialización campo por campo
- Garantiza consistencia de orden entre envío y recepción

**Formato del payload:**
```
[pid uint32]
[PC uint32][AX uint8][BX uint8][CX uint8][DX uint8]
[EAX uint32][EBX uint32][ECX uint32][EDX uint32]
[SI uint32][DI uint32]
[cant_segmentos uint32]
[segmento_1: id + base + tamanio]
[segmento_2: ...]
...
```

---

## Decisiones de Concurrencia

### 1. Thread-safety de las funciones

**Decisión:** Las funciones de `utils` son thread-safe **si no comparten estado entre threads**.

**Lo que es seguro:**
- Usar `buffer_agregar_*` sobre buffers distintos en threads distintos
- Llamar `enviar_paquete` sobre sockets distintos en paralelo
- Llamar `logger_crear` múltiples veces (cada logger es independiente)

**Lo que NO es seguro:**
- Dos threads operando sobre el mismo `t_buffer`
- Dos threads escribiendo al mismo socket sin sincronización externa

**Responsabilidad:** El módulo que use `utils` debe proteger con mutex cualquier recurso compartido entre threads.

### 2. Logging de commons es thread-safe

`t_log` de `so-commons-library` es thread-safe por diseño, por lo que `log_info` / `log_error` se pueden llamar desde múltiples threads sin mutex adicional.

---

## Decisiones de Error Handling

### 1. Funciones que pueden fallar retornan -1 o NULL

**Convención:**
- Funciones que retornan `int` con sockets: retornan `-1` en error (consistente con `socket`/`connect`)
- Funciones que retornan punteros: retornan `NULL` en error
- Funciones `void` no pueden fallar de forma recuperable (asumen parámetros válidos)

### 2. No hay `errno` custom

**Decisión:** `utils` no define códigos de error propios.

**Justificación:**
- Los errores de socket ya los reporta `errno` del sistema
- Los errores de parseo son responsabilidad del caller (validar NULL)
- Agregar un enum de errores sería over-engineering para un TP de esta escala

### 3. Tolerancia a NULL en destructores

**Decisión:** `logger_destruir(NULL)` y `config_destruir(NULL)` no hacen nada ni crashean.

**Justificación:**
- Simplifica el cleanup en funciones de salida (no hay que chequear antes de cada destroy)
- Consistente con `free(NULL)` del estándar

---

## Estructuras cross-módulo

### Enums compartidos (`estructuras.h`)

| Enum | Usado por | Propósito |
|---|---|---|
| `t_estado_proceso` | Kernel Scheduler | 7 estados: NEW, READY, EXEC, BLOCK, SUSP_BLOCK, SUSP_READY, EXIT |
| `t_motivo_interrupcion` | CPU, Scheduler | Fin de quantum, desalojo, compactación |
| `t_motivo_finalizacion` | CPU, Scheduler | SUCCESS, SEG_FAULT, BSOD, ERROR_RECURSO, EXIT |
| `t_motivo_bloqueo` | Scheduler | IO, Mutex, suspensión en curso |
| `t_resultado_memoria` | Kernel Memory | OK, OUT_OF_MEMORY, REQUIERE_COMPACTACION, ERROR |
| `t_tipo_io` | IO, Scheduler | STDIN, STDOUT, SLEEP |

**Decisión de ubicación:** Todos los enums compartidos viven en `estructuras.h` de `utils`.

**Justificación:** Si cada módulo definiera su propia copia, cualquier cambio (ej: agregar un nuevo estado) requeriría modificar N archivos y sincronizarlos. Con el enum en `utils`, el cambio es atómico.

### Estructuras compartidas

| Struct | Propósito |
|---|---|
| `t_registro` | 11 registros de la CPU (PC, AX/BX/CX/DX, EAX/EBX/ECX/EDX, SI, DI) |
| `t_segmento` | Entrada de la tabla de segmentos (id, base, tamaño) |
| `t_contexto` | PID + registros + tabla de segmentos |
| `t_buffer` | Buffer de serialización (size, offset, stream) |
| `t_paquete` | Opcode + buffer |

---

## Decisiones de Configuración

### 1. Logger con nombre de archivo automático

**Decisión:** `logger_crear("IO", "INFO")` crea `IO.log` automáticamente.

**Justificación:**
- Cada módulo tiene un único archivo de log, nombrado según el módulo
- El módulo no necesita preocuparse por la ruta del archivo
- Facilita encontrar el log de un módulo específico

### 2. LOG_LEVEL parseado desde string

**Decisión:** Usar `log_level_from_string()` de commons para convertir el string del config al enum de nivel.

**Justificación:**
- El enunciado exige compatibilidad con `log_level_from_string()`
- Permite que el config sea legible (`LOG_LEVEL=INFO`) en vez de numérico

---

## Opcodes del protocolo

Todos los códigos de operación están centralizados en `conexion.h` con rangos por par de módulos:

| Rango | Par |
|---|---|
| 0-2 | Handshake genérico |
| 10-18 | Kernel Scheduler ↔ Kernel Memory |
| 20-24 | Kernel Memory → Scheduler (eventos) |
| 30-31 | Kernel Scheduler → CPU |
| 40-43 | CPU → Kernel Scheduler |
| 50-54 | CPU ↔ Kernel Memory |
| 60-61 | CPU ↔ Memory Stick |
| 70-71 | Kernel Memory ↔ SWAP |
| 80-81 | Kernel Scheduler ↔ IO |
| 90 | Identificación post-handshake (cualquier módulo) |

**Decisión:** Agrupar por rango facilita ver a qué par de módulos corresponde cada opcode y evita colisiones al agregar nuevos.

---

## Decisiones Pendientes

- [ ] ¿Agregar `buffer_agregar_uint16` si algún módulo lo necesita?
- [ ] ¿Timeout configurable en `recibir_paquete`?
- [ ] ¿Reconexión automática en `conectar_a_servidor`?
