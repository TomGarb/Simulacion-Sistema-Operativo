# utils — Hitos de Desarrollo

## Nota sobre el módulo

`utils` no sigue el modelo de checkpoints tradicional como los módulos ejecutables, porque no es un módulo del sistema en sí mismo sino una **biblioteca compartida** que evoluciona según las necesidades de los módulos que la consumen.

Cada checkpoint documenta las funciones de `utils` que quedaron **estables y en uso** al cierre del período.

---

## Checkpoint 1: Base de conectividad y serialización (18/04/2026) ✅ COMPLETADO

### Objetivos
- [x] Biblioteca `libutils.a` compilable y linkeable por todos los módulos
- [x] Primitivas de sockets (crear servidor, conectar, accept)
- [x] Estructura de buffer con offset interno
- [x] Serialización primitiva (uint8, uint32, string)
- [x] Estructura de paquete (opcode + buffer)
- [x] Envío y recepción de paquetes con header fijo
- [x] Handshake bidireccional con id de módulo
- [x] Wrappers para logger y config sobre `so-commons-library`
- [x] Estructuras cross-módulo (enums de estado, registros, segmentos, contexto)
- [x] Serialización de alto nivel para contexto

### Entregables (completados)
- `utils/lib/libutils.a` compilable
- 3 pares `.h`/`.c`: `conexion`, `config_utils`, `estructuras`
- Todos los módulos pueden incluir `conexion.h` y usar handshake + buffers

### Funciones disponibles al cierre del CP1

**`conexion.h`:**
- `crear_servidor`, `aceptar_cliente`, `conectar_a_servidor`
- `buffer_crear`, `buffer_destruir`
- `buffer_agregar`, `buffer_leer`
- `buffer_agregar_uint8`, `buffer_leer_uint8`
- `buffer_agregar_uint32`, `buffer_leer_uint32`
- `buffer_agregar_string`, `buffer_leer_string`
- `paquete_crear`, `paquete_destruir`
- `enviar_paquete`, `recibir_paquete`
- `handshake_enviar`, `handshake_recibir`

**`config_utils.h`:**
- `logger_crear`, `logger_destruir`
- `config_abrir`, `config_destruir`

**`estructuras.h`:**
- `contexto_crear`, `contexto_destruir`
- `buffer_agregar_contexto`, `buffer_leer_contexto`

### Métricas de éxito (alcanzadas)
- ✅ Kernel Memory compila y linkea contra `libutils.a`
- ✅ IO, SWAP y Memory Stick establecen conexión con handshake exitoso
- ✅ Payload de paquetes se serializa/deserializa sin corrupción
- ✅ Contexto de ejecución viaja correctamente entre módulos

---

## Checkpoint 2: Cobertura del protocolo completo (23/05/2026) ✅ COMPLETADO

### Objetivos
- [x] Opcodes del protocolo CP2 definidos (dispatch, syscall, eventos de IO)
- [x] `OP_IDENTIFICACION` para info post-handshake específica de cada módulo
- [x] Soporte para `OP_OBTENER_STICKS` / `OP_LISTA_STICKS` (CPU pregunta a Kernel Memory)
- [x] Serialización de contexto estable (CPU ↔ Kernel Memory usa este formato)

### Entregables (completados)
- Opcodes agregados al enum `t_op_code` en `conexion.h`
- Ningún cambio de API (las funciones del CP1 siguen funcionando sin modificación)

### Decisión importante del CP2

**No se agregaron funciones nuevas de serialización.** Las primitivas del CP1 (`buffer_agregar_uint32`, `buffer_agregar_string`, `buffer_agregar_contexto`) cubren todos los casos del protocolo CP2:

| Comunicación del CP2 | Serialización usada |
|---|---|
| `OP_DISPATCH` (Scheduler → CPU) | `buffer_agregar_uint32(pid)` |
| `OP_SYSCALL` (CPU → Scheduler) | `buffer_agregar_string(nombre)` + `uint32`s de args |
| `OP_OBTENER_INSTRUCCION` | `buffer_agregar_uint32(pid)` + `buffer_agregar_uint32(pc)` |
| Respuesta de instrucción | `buffer_agregar_string(instruccion)` |
| `OP_OBTENER_CONTEXTO` / `OP_ACTUALIZAR_CONTEXTO` | `buffer_agregar_contexto` / `buffer_leer_contexto` |
| `OP_EJECUTAR_IO` / `OP_IO_FINALIZADA` | `uint32`s + `string` según tipo |

**Justificación de no agregar helpers:** Una función `enviar_pid(fd, pid)` o similar sería repetir la capa de abstracción. Las primitivas son el nivel correcto; cada módulo ensambla su serialización específica en su propio código.

### Métricas de éxito (alcanzadas)
- ✅ Todos los opcodes del protocolo CP2 están definidos
- ✅ Cero cambios breaking en la API del CP1
- ✅ Serialización de contexto estable: CPU puede enviar un contexto y Kernel Memory lo deserializa sin pérdida de datos

---

## Checkpoint 3: Estabilización (20/06/2026) ⏳ PENDIENTE

### Objetivos previstos
- [ ] Validar que no falta ninguna primitiva para los flujos del CP3 (compactación, herencia de prioridades)
- [ ] Revisar manejo de errores en `enviar_paquete` / `recibir_paquete` ante desconexiones abruptas
- [ ] Documentación de uso para cada función (cuando corresponda)

### Riesgo conocido
Si el CP3 requiere nuevas operaciones de memoria (compactación con transferencia de segmentos), puede ser necesario agregar una función de serialización de segmento masiva. Se evaluará cuando el equipo de Kernel Memory defina el flujo.

---

## Tareas por Fase

### Fase 1: Sockets ✅
- [x] `crear_servidor` con `SO_REUSEPORT`
- [x] `aceptar_cliente`
- [x] `conectar_a_servidor` con manejo de error

### Fase 2: Serialización ✅
- [x] `t_buffer` con offset
- [x] Primitivas uint8, uint32
- [x] Strings con prefijo de longitud
- [x] Paquete con opcode + buffer
- [x] Envío/recepción con header `[opcode][size][payload]`

### Fase 3: Handshake ✅
- [x] `handshake_enviar` con validación de respuesta
- [x] `handshake_recibir` retornando id de módulo
- [x] Opcode `OP_IDENTIFICACION` para info post-handshake

### Fase 4: Estructuras compartidas ✅
- [x] Enums de estado, motivos, resultados
- [x] `t_registro` con los 11 registros del enunciado
- [x] `t_segmento`, `t_contexto`
- [x] Serialización de contexto completo

### Fase 5: Wrappers de commons ✅
- [x] `logger_crear` con archivo automático `<modulo>.log`
- [x] `config_abrir` / `config_destruir` con tolerancia a NULL

### Fase 6: Estabilización (futuro)
- [ ] Revisión de manejo de error ante desconexiones
- [ ] Posible agregado de primitivas nuevas si el CP3 lo requiere

---

## Dependencias

### Dependencias de utils
- `so-commons-library` (instalada en `/usr/local/include` y `/usr/local/lib`)
- Sockets POSIX (`sys/socket.h`, `netdb.h`)
- libc estándar

### Quién depende de utils
- ✅ `kernel_memory`
- ✅ `kernel_scheduler`
- ✅ `cpu`
- ✅ `memory_stick`
- ✅ `io`
- ✅ `swap`

**Todos los módulos linkean `libutils.a`.**

---

## Riesgos y Mitigaciones

### Riesgo: Cambios en la API rompen módulos existentes
**Impacto:** Si se modifica la firma de una función, todos los módulos que la usan dejan de compilar
**Mitigación:** Solo agregar, nunca modificar. Si hay que cambiar comportamiento, crear una función nueva (`_v2`)

### Riesgo: Tamaño del buffer mal calculado
**Impacto:** `buffer_agregar_*` escribe fuera del buffer → corrupción de heap
**Mitigación:** Revisión manual de cada `buffer_crear(size)` asegurando que incluya todos los campos que se van a agregar. Cada módulo responsable de sus propios buffers.

### Riesgo: Desconexión durante envío/recepción parcial
**Impacto:** `recibir_paquete` retorna NULL, pero el estado del socket del otro lado es inconsistente
**Mitigación:** `utils` detecta y retorna NULL; cada módulo decide qué hacer (reconectar, terminar, loguear). Nunca hay crash en `utils`.

### Riesgo: Conflicto de opcodes al agregar operaciones nuevas
**Impacto:** Dos módulos usan el mismo número de opcode para cosas distintas
**Mitigación:** Opcodes agrupados por rango en `conexion.h`; cualquier agregado debe seguir el rango de su par de módulos

### Riesgo: Incluir `utils` con paths inconsistentes entre módulos
**Impacto:** Errores de compilación difíciles de rastrear
**Mitigación:** Regla del equipo: `#include "conexion.h"` sin prefijo de path. El Makefile de cada módulo provee `-I../utils/src`.

---

## Notas generales

- **Estabilidad:** utils es código base del sistema. Cualquier cambio afecta a todos los módulos.
- **Regla del equipo:** Nunca llamar directamente a funciones de `so-commons-library` (`config_create`, `log_create`). Usar siempre los wrappers de `config_utils`.
- **Estilo de código:** K&R (llaves al final de línea, 4 espacios)
- **Debugging:** Si un paquete llega corrupto, verificar que el orden de `buffer_agregar_*` del emisor coincida exactamente con el orden de `buffer_leer_*` del receptor.
- **Performance:** `utils` no es un cuello de botella. Las primitivas son `memcpy` puras.