# PLUG & PRAY — Software Design Document
## Módulo: utils (biblioteca compartida)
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

Este Software Design Document (SDD) describe en detalle el diseño e implementación de **utils**, la biblioteca estática compartida por todos los módulos del trabajo práctico Plug & Pray. Utils provee primitivas de sockets, serialización, handshake y wrappers sobre `so-commons-library`, además de estructuras y enums compartidos entre módulos.

### 1.2 Alcance

`utils` es responsable de proveer:
- Primitivas de sockets TCP (servidor, cliente, accept).
- Mecanismo de serialización basado en buffers con offset y paquetes con header fijo.
- Protocolo de handshake entre módulos con identificación de tipo.
- Wrappers sobre `so-commons-library` para logger y config.
- Estructuras cross-módulo: contexto de ejecución, registros de CPU, tabla de segmentos.
- Enums cross-módulo: estados de proceso, motivos de interrupción/finalización/bloqueo, resultados de memoria, tipos de IO.
- Catálogo centralizado de códigos de operación (`t_op_code`) para todo el protocolo inter-módulo.

### 1.3 Clasificación

`utils` **no es un módulo ejecutable del sistema**. Es una **biblioteca estática** (`libutils.a`) linkeada por cada uno de los 6 módulos ejecutables del TP. No tiene `main`, no abre conexiones por sí mismo, no mantiene estado global propio.

- **`ATENCIÓN`** — A diferencia de los otros módulos, utils no se entrega como binario ni tiene un archivo de log propio. Su "entrega" consiste en que los 6 módulos puedan linkearlo y usarlo sin errores.

---

## 2. Rol en la Arquitectura del Sistema

### 2.1 Dependencias

`utils` depende únicamente de componentes externos; no depende de ningún otro módulo del TP.

| Dependencia | Uso |
|---|---|
| `so-commons-library` | Logger (`t_log`), config (`t_config`), listas (`t_list`), diccionarios |
| Sockets POSIX | `socket`, `bind`, `listen`, `accept`, `connect`, `send`, `recv`, `getaddrinfo` |
| libc estándar | `malloc`, `free`, `memcpy`, `strdup`, `strlen` |

### 2.2 Quién depende de utils

```
                        libutils.a
                            ↑
        ┌────────┬──────────┼──────────┬────────┬────────┐
        │        │          │          │        │        │
   kernel_    kernel_      cpu      memory_    io      swap
   memory    scheduler              stick
```

**Todos los módulos del sistema linkean contra `libutils.a`.** Esto garantiza que la serialización, el handshake y el protocolo sean bit-exactos entre emisor y receptor.

### 2.3 Ejecución del módulo

- **`ESPECIFICADO`** — utils no se ejecuta. Se compila como biblioteca estática y se linkea al resto de los módulos.

**Compilación:**
```bash
cd utils
make
# Produce: utils/lib/libutils.a
```

**Uso desde otro módulo** (ejemplo desde IO):
```bash
# En el Makefile del módulo consumidor:
-I../utils/src   # headers
-L../utils/lib   # biblioteca
-lutils          # flag de link
```

- **`ATENCIÓN`** — Si se modifica un archivo de utils, los módulos consumidores deben recompilarse. La biblioteca debe regenerarse con `make clean && make` para evitar tener `.o` obsoletos dentro del `.a`.

---

## 3. Estructura del módulo

### 3.1 Organización de archivos

utils se divide en **3 pares de archivos**, cada uno con una responsabilidad única:

| Archivo | Responsabilidad |
|---|---|
| `conexion.h/.c` | Sockets, buffers, paquetes, serialización primitiva, handshake |
| `config_utils.h/.c` | Wrappers thin sobre `so-commons-library` (logger, config) |
| `estructuras.h/.c` | Estructuras y enums cross-módulo + serialización de contexto |

### 3.2 Catálogo de funciones de `conexion.h`

**Sockets:**
```c
int crear_servidor(const char* puerto);
int aceptar_cliente(int fd_escucha);
int conectar_a_servidor(const char* ip, const char* puerto);
```

**Buffer:**
```c
t_buffer* buffer_crear(uint32_t size);
void      buffer_destruir(t_buffer* buffer);
void      buffer_agregar(t_buffer* buffer, void* data, uint32_t size);
void      buffer_leer(t_buffer* buffer, void* data, uint32_t size);
void      buffer_agregar_uint8(t_buffer* buffer, uint8_t data);
uint8_t   buffer_leer_uint8(t_buffer* buffer);
void      buffer_agregar_uint32(t_buffer* buffer, uint32_t data);
uint32_t  buffer_leer_uint32(t_buffer* buffer);
void      buffer_agregar_string(t_buffer* buffer, uint32_t length, char* string);
char*     buffer_leer_string(t_buffer* buffer, uint32_t* length);
```

**Paquete y comunicación:**
```c
t_paquete* paquete_crear(t_op_code codigo, t_buffer* buffer);
void       paquete_destruir(t_paquete* paquete);
void       enviar_paquete(t_paquete* paquete, int socket_fd);
t_paquete* recibir_paquete(int socket_fd);
```

**Handshake:**
```c
int handshake_enviar(int socket_fd, t_modulo modulo);
int handshake_recibir(int socket_fd);
```

### 3.3 Catálogo de funciones de `config_utils.h`

```c
t_log*    logger_crear(const char* nombre_modulo, const char* log_level);
void      logger_destruir(t_log* logger);
t_config* config_abrir(const char* path_config);
void      config_destruir(t_config* config);
```

### 3.4 Catálogo de funciones de `estructuras.h`

```c
t_contexto* contexto_crear(uint32_t pid);
void        contexto_destruir(t_contexto* contexto);
void        buffer_agregar_contexto(t_buffer* buffer, t_contexto* contexto);
t_contexto* buffer_leer_contexto(t_buffer* buffer);
```

---

## 4. Protocolo de Comunicación

### 4.1 Formato de paquete

Todo paquete enviado por socket sigue el mismo formato binario:

```
[opcode: uint32_t][payload_size: uint32_t][payload: payload_size bytes]
```

- **Header fijo de 8 bytes**: permite al receptor saber cuánto esperar antes de leer el cuerpo.
- **`MSG_WAITALL`** en `recv`: garantiza recepción completa del header y payload.
- **Opcode como campo**: evita que cada handler tenga que leer el opcode desde el buffer.

### 4.2 Códigos de operación (`t_op_code`)

Los opcodes están agrupados por rangos numéricos según el par de módulos que los usa:

| Rango | Par | Opcodes |
|---|---|---|
| 0-2 | Handshake genérico | `OP_HANDSHAKE`, `OP_HANDSHAKE_OK`, `OP_HANDSHAKE_ERROR` |
| 10-18 | Kernel Scheduler ↔ Kernel Memory | `OP_CREAR_PROCESO`, `OP_FINALIZAR_PROCESO`, `OP_LEER_MEMORIA`, etc. |
| 20-24 | Kernel Memory → Scheduler (eventos) | `OP_PEDIDO_COMPACTACION`, `OP_FIN_COMPACTACION`, etc. |
| 30-31 | Kernel Scheduler → CPU | `OP_DISPATCH`, `OP_INTERRUMPIR` |
| 40-43 | CPU → Kernel Scheduler | `OP_SYSCALL`, `OP_PROCESO_DESALOJADO`, etc. |
| 50-54 | CPU ↔ Kernel Memory | `OP_OBTENER_CONTEXTO`, `OP_OBTENER_INSTRUCCION`, `OP_OBTENER_STICKS`, etc. |
| 60-61 | CPU ↔ Memory Stick | `OP_LEER_FISICO`, `OP_ESCRIBIR_FISICO` |
| 70-71 | Kernel Memory ↔ SWAP | `OP_ESCRIBIR_BLOQUE`, `OP_LEER_BLOQUE` |
| 80-81 | Kernel Scheduler ↔ IO | `OP_EJECUTAR_IO`, `OP_IO_FINALIZADA` |
| 90 | Post-handshake (todos) | `OP_IDENTIFICACION` |

- **`ATENCIÓN`** — Al agregar opcodes nuevos, respetar el rango correspondiente al par de módulos involucrados. Esto previene colisiones.

### 4.3 Flujo de handshake

```
Cliente                           Servidor
  │                                 │
  │ handshake_enviar(MODULO_X)      │
  ├────── OP_HANDSHAKE + id ───────>│
  │                                 │ handshake_recibir()
  │<───── OP_HANDSHAKE_OK ──────────┤   (retorna el id)
  │                                 │
  │ [opcional: OP_IDENTIFICACION    │
  │  con info adicional por tipo]   │
  ├────── OP_IDENTIFICACION ──────> │
  │                                 │
```

### 4.4 Identificación post-handshake

El handshake base solo distingue tipos de módulo. Para sub-variantes (p. ej., un IO que puede ser STDIN/STDOUT/SLEEP), se envía un `OP_IDENTIFICACION` inmediatamente después del handshake con los datos específicos.

Ejemplos de uso actual:
- **IO**: envía el string del tipo ("STDIN" / "STDOUT" / "SLEEP").
- **SWAP**: envía `block_size` y `swap_file_size`.
- **Memory Stick**: envía capacidad en bytes.

---

## 5. Estructuras Cross-Módulo

### 5.1 Enums compartidos

| Enum | Usado por | Propósito |
|---|---|---|
| `t_estado_proceso` | Scheduler | 7 estados: NEW, READY, EXEC, BLOCK, SUSP_BLOCK, SUSP_READY, EXIT |
| `t_motivo_interrupcion` | CPU, Scheduler | FIN_QUANTUM, DESALOJO_PRIORIDAD, COMPACTACION, NO_INTERRUPCION |
| `t_motivo_finalizacion` | CPU, Scheduler | SUCCESS, SEG_FAULT, BSOD, ERROR_RECURSO, EXIT |
| `t_motivo_bloqueo` | Scheduler | IO, MUTEX, SUSPENSION_EN_CURSO |
| `t_resultado_memoria` | Kernel Memory | OK, OUT_OF_MEMORY, REQUIERE_COMPACTACION, ERROR |
| `t_tipo_io` | IO, Scheduler | STDIN, STDOUT, SLEEP |

**Decisión:** todos viven en `estructuras.h` de utils. Si cada módulo definiera su copia local, cualquier cambio (ej: agregar un estado) requeriría sincronizar N archivos. Con una definición única, el cambio es atómico.

### 5.2 Structs compartidos

| Struct | Descripción |
|---|---|
| `t_registro` | Los 11 registros de la CPU exigidos por el enunciado: PC, AX/BX/CX/DX, EAX/EBX/ECX/EDX, SI, DI |
| `t_segmento` | Entrada de tabla de segmentos: id, base, tamaño |
| `t_contexto` | PID + `t_registro` + `t_list*` de segmentos |
| `t_buffer` | Buffer de serialización con offset interno |
| `t_paquete` | Opcode + buffer |

### 5.3 Serialización de contexto

`t_contexto` es la estructura más grande que viaja por la red (CPU ↔ Kernel Memory en `OP_OBTENER_CONTEXTO` / `OP_ACTUALIZAR_CONTEXTO`). Para evitar que cada handler replique la lógica de serialización campo por campo, utils provee dos funciones de alto nivel:

- `buffer_agregar_contexto(buffer, contexto)` — escribe todos los campos al buffer.
- `buffer_leer_contexto(buffer)` — reconstruye el contexto desde el buffer.

Formato del payload:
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

- **`ATENCIÓN`** — Emisor y receptor deben usar las mismas funciones (`buffer_agregar_contexto` / `buffer_leer_contexto`). Si un módulo serializa a mano y otro usa la función, cualquier cambio de formato rompe la integración sin que el linker lo detecte.

---

## 6. Decisiones de Diseño Iniciales e Imprescindibles

### 6.1 Biblioteca sin estado global propio

utils no define variables globales. Cada módulo mantiene sus propios globals (`logger`, file descriptors) en su `globals.c` local.

**Justificación:** una biblioteca con globals provoca conflictos de símbolos cuando múltiples módulos la linkean. Además fuerza a todos los módulos a un esquema único de ciclo de vida que quizá no les sirva.

### 6.2 Wrappers finos sobre commons

Todos los módulos acceden a `logger_crear`, `logger_destruir`, `config_abrir`, `config_destruir` a través de utils, nunca directamente a `log_create` / `config_create` de commons.

**Justificación:** centralizar el uso permite agregar validación (NULL-safety en destructores), cambiar la implementación sin tocar los módulos, y mantener convención uniforme.

### 6.3 Strings con prefijo de longitud

`buffer_agregar_string` guarda `[length uint32][bytes sin '\0']`. El lector reserva `length + 1` y agrega el terminador al final.

**Justificación:** no depender de `'\0'` permite transportar datos binarios arbitrarios (útil por ejemplo para STDIN, donde los bytes pueden incluir `\0` intermedios).

### 6.4 Thread-safety por delegación

Las funciones de utils son seguras de usar concurrentemente **si no comparten datos entre threads**. Proteger buffers o sockets compartidos entre threads es responsabilidad del módulo consumidor, no de utils.

**Justificación:** simplifica utils (sin mutex internos) y permite a cada módulo decidir la granularidad de sus locks.

### 6.5 Paths de include sin prefijo

Dentro de cada módulo consumidor, los includes de utils se escriben sin path:

```c
#include "conexion.h"        /* ✅ */
#include "../utils/src/conexion.h"   /* ❌ */
```

El Makefile de cada módulo provee `-I../utils/src`.

**Justificación:** permite reorganizar el árbol de directorios sin tocar código. Además es la forma recomendada por la cátedra.

---

## 7. Logs Obligatorios

**utils no genera logs propios.** No es un módulo ejecutable y no tiene un archivo de log. Los mensajes de error relevantes se retornan como valores especiales (`-1`, `NULL`) y cada módulo consumidor decide cómo loguearlos usando su propio `logger`.

---

## 8. Relación con Planificación del TP

| Checkpoint | Aporte de utils |
|---|---|
| **CP1** (18/04/2026) ✅ | Primitivas de sockets, buffer, paquete, handshake, wrappers de commons, estructuras y enums cross-módulo, serialización de contexto. |
| **CP2** (23/05/2026) ✅ | Ampliación del enum de opcodes para cubrir el protocolo completo: dispatch, syscalls, eventos de IO, pedido de sticks, identificación post-handshake. Sin cambios en la API. |
| **CP3** (20/06/2026) ⏳ | Estabilización. Posible agregado de primitivas si el flujo de compactación / herencia de prioridades lo requiere. |
| **Finales** | Ningún cambio previsto. La biblioteca debería estar congelada. |

- **`ATENCIÓN`** — Cualquier cambio en la API de utils afecta a los 6 módulos. La política del equipo es **solo agregar, nunca modificar**. Si hay que cambiar comportamiento, crear una función nueva (`_v2`) y deprecar la anterior cuando todos los consumidores hayan migrado.

---

## 9. Consideraciones adicionales

### 9.1 Manejo de errores

Convenciones uniformes en toda la biblioteca:
- Funciones que retornan `int` para sockets: `-1` en error.
- Funciones que retornan punteros: `NULL` en error.
- Destructores: toleran `NULL` sin crashear (consistente con `free(NULL)`).

No se define un `errno` custom. Los errores de socket ya los reporta `errno` del sistema; los de parseo son responsabilidad del caller.

### 9.2 Debugging de problemas de serialización

Si un paquete llega corrupto al receptor, la causa más frecuente es que el **orden de `buffer_agregar_*` del emisor no coincide con el orden de `buffer_leer_*` del receptor**. Para diagnosticar:

1. Revisar que el opcode esperado sea el que llega.
2. Verificar que el `size` del payload coincida con la suma de campos esperados.
3. Leer campo por campo y comparar con los valores que el emisor dice haber enviado (usando logs temporales de debug).

### 9.3 Convención de nombres

- Todos los símbolos públicos usan `snake_case`.
- Los tipos empiezan con `t_` (p. ej. `t_buffer`, `t_paquete`, `t_op_code`).
- Los enums de códigos usan prefijos que identifican el dominio (`OP_`, `MODULO_`, `ESTADO_`, `INT_`, `FIN_`, `BLOQUEO_`, `MEM_`, `IO_`).