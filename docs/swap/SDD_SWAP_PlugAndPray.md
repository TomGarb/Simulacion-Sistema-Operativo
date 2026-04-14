# PLUG & PRAY — Software Design Document
## Módulo: SWAP
**Cátedra de Sistemas Operativos — 1C2026**
Versión 1.0 | Basado en enunciado Plug & Pray v1.0 (07/04/2026)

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

Este Software Design Document (SDD) describe en detalle el diseño e implementación del módulo **SWAP** del trabajo práctico Plug & Pray. SWAP es un módulo de **soporte** que simula el almacenamiento secundario (disco) donde se guardan procesos suspendidos.

### 1.2 Alcance

El módulo SWAP es responsable de:
- Gestionar un archivo de swap en disco
- Responder a solicitudes de lectura/escritura de bloques desde Kernel Memory
- Coordinar con Kernel Memory para suspensión de procesos
- Mantener integridad de datos en disco

### 1.3 Clasificación

SWAP es un **módulo de soporte** (no núcleo). Sin embargo, su implementación es **obligatoria** para que el sistema pueda suspender procesos cuando la memoria RAM se agota.

---

## 2. Rol en la Arquitectura del Sistema

SWAP actúa como almacenamiento secundario. Kernel Memory decide cuándo guardar/restaurar procesos. SWAP simplemente cumple órdenes.

### 2.1 Dependencias de conexión

| Módulo | Tipo de conexión | Propósito |
|---|---|---|
| Kernel Memory | Cliente TCP | Recibir órdenes de lectura/escritura, reportar disponibilidad |

**Nota:** SWAP **NO es servidor**. Es un cliente puro de Kernel Memory.

### 2.2 Topología de red

```
        Kernel Memory (puerto 8001)
               ↑
               │ SWAP se conecta como cliente
               │ (conexión persistente)
               │
        ┌──────┴──────┐
        │              │
      SWAP         Memory Stick
   (Cliente)      (Cliente + Servidor)
     [Disco]        [RAM simulada]
```

### 2.3 Ejecución del módulo

- **`ESPECIFICADO`** — Parámetro de arranque: `./bin/swap [Archivo Config]`
- **`ESPECIFICADO`** — SWAP crea/abre archivo de swap en ruta configurada
- **`ESPECIFICADO`** — Ruta configurable: `SWAP_FILE_PATH=/tmp/tp_so_swapfile.bin`

**Ejemplo:**
```bash
./bin/swap swap/swap.config
```
Esto crea/abre el archivo `/tmp/tp_so_swapfile.bin` (configurado).

### 2.4 Secuencia de inicio

1. Leer archivo de configuración (`LOG_LEVEL`, `SWAP_FILE_PATH`, `SWAP_FILE_SIZE`, `BLOCK_SIZE`, conexión a Kernel Memory)
2. Crear/abrir archivo de swap con `open(SWAP_FILE_PATH, O_CREAT | O_RDWR)`
3. Inicializar logger del módulo
4. **Conectarse a Kernel Memory como cliente**
5. Enviar handshake: identificarse como `MODULO_SWAP`
6. Enviar información de capacidad: (block_size, total_blocks, swap_file_size)
7. Log obligatorio: `"## Conectado a Kernel Memory"`
8. Entrar en bucle: recibir órdenes de Kernel Memory → procesar → responder

- **`ATENCIÓN`** — Kernel Memory DEBE iniciarse antes que SWAP. Si la conexión falla, SWAP debe terminar con `exit(EXIT_FAILURE)`.
- **`ESPECIFICADO`** — El archivo de SWAP debe existir o crearse. No es un error si ya existe (append mode).

---

## 3. Gestión de Archivo de SWAP

### 3.1 Estructura del archivo

El archivo de SWAP está dividido en **bloques** de tamaño fijo.

```
Archivo: /tmp/tp_so_swapfile.bin
Tamaño total: 2048 bytes (SWAP_FILE_SIZE)
Tamaño de bloque: 64 bytes (BLOCK_SIZE)
Cantidad de bloques: 2048 / 64 = 32 bloques

Estructura física:

Byte en archivo:
0 ┌─────────┬─────────┬─────────┬───...───┬─────────┐
  │ Bloque0 │ Bloque1 │ Bloque2 │         │Bloque31 │
  │ 64B     │ 64B     │ 64B     │         │ 64B     │
64├─────────┼─────────┼─────────┤         │
  │         │         │         │         │
2048└─────────┴─────────┴─────────┴───...───┴─────────┘

Offset de bloque N = N × BLOCK_SIZE
Ejemplo: Bloque 5 está en bytes 320-383 (5 × 64)
```

### 3.2 Operaciones de lectura/escritura

#### Lectura: OP_LEER_BLOQUE

**Entrada (desde Kernel Memory):**
```
Paquete {
  codigo_operacion: OP_LEER_BLOQUE (201)
  buffer {
    uint32_t numero_bloque     // Índice del bloque
  }
}
```

**Proceso:**
1. Extraer `numero_bloque`
2. Validar: `numero_bloque < total_blocks` (ej: `< 32`)
3. Si error → responder con error, continuar
4. Calcular offset: `offset = numero_bloque × BLOCK_SIZE`
5. Leer desde archivo: `pread(swap_file_fd, buffer, BLOCK_SIZE, offset)`
6. Log obligatorio: `"## Lectura del bloque: X"` (donde X = numero_bloque)
7. Enviar respuesta con datos del bloque

#### Escritura: OP_ESCRIBIR_BLOQUE

**Entrada (desde Kernel Memory):**
```
Paquete {
  codigo_operacion: OP_ESCRIBIR_BLOQUE (202)
  buffer {
    uint32_t numero_bloque     // Índice del bloque
    [datos]                    // BLOCK_SIZE bytes de datos
  }
}
```

**Proceso:**
1. Extraer `numero_bloque` y datos
2. Validar: `numero_bloque < total_blocks` (ej: `< 32`)
3. Si error → responder con error, continuar
4. Calcular offset: `offset = numero_bloque × BLOCK_SIZE`
5. Escribir en archivo: `pwrite(swap_file_fd, datos, BLOCK_SIZE, offset)`
6. Log obligatorio: `"## Escritura del bloque: X"` (donde X = numero_bloque)
7. Enviar confirmación OK

### 3.3 Parámetros de configuración

**Archivo: `swap.config`**

```ini
LOG_LEVEL=INFO
SWAP_FILE_PATH=/tmp/tp_so_swapfile.bin
SWAP_FILE_SIZE=2048              # Tamaño total en bytes
BLOCK_SIZE=64                    # Tamaño de cada bloque
IP_KERNEL_MEMORY=127.0.0.1
PUERTO_KERNEL_MEMORY=8001
```

**Relaciones:**
- `SWAP_FILE_SIZE` debe ser múltiplo de `BLOCK_SIZE`
- Número de bloques: `SWAP_FILE_SIZE / BLOCK_SIZE`
- Ejemplo: 2048 / 64 = 32 bloques

---

## 4. Manejo de Conexiones

### 4.1 Único cliente de Kernel Memory

SWAP se conecta como cliente y mantiene esa conexión durante toda su ejecución.

**Protocolo de handshake:**

```c
// SWAP → Kernel Memory
handshake_enviar(fd_kernel_memory, MODULO_SWAP);  // Envía: 6

// Kernel Memory recibe y valida
int id_modulo = handshake_recibir(fd_cliente);
if (id_modulo == MODULO_SWAP) {
    log_info(logger, "Conexion de SWAP aceptada");
}
```

**Luego SWAP envía capacidad:**

```c
// SWAP → Kernel Memory
t_paquete *capacidad = paquete_crear(OP_INFO_CAPACIDAD_SWAP);
buffer_agregar_uint32(capacidad->buffer, BLOCK_SIZE);
buffer_agregar_uint32(capacidad->buffer, total_blocks);  // SWAP_FILE_SIZE / BLOCK_SIZE
buffer_agregar_uint32(capacidad->buffer, SWAP_FILE_SIZE);
enviar_paquete(fd_kernel_memory, capacidad);
```

**Logs obligatorios:**
- Servidor (Kernel Memory): `"Conexion de SWAP aceptada"`
- Cliente (SWAP): `"## Conectado a Kernel Memory"`

### 4.2 Manejo de desconexiones

Si Kernel Memory se desconecta:
- SWAP detecta que `recibir_paquete()` retorna NULL
- SWAP puede terminar o reintentar conexión (decisión del grupo)
- Log: `"Conexión con Kernel Memory perdida"`

---

## 5. Bucle Principal de Ejecución

```c
int main(...) {
    // Inicialización (ver sección 2.4)
    
    // Bucle principal
    while (1) {
        t_paquete *paquete = recibir_paquete(fd_kernel_memory);
        
        if (paquete == NULL) {
            // Kernel Memory desconectado
            log_info(logger, "Conexión con Kernel Memory perdida");
            break;
        }
        
        switch (paquete->codigo_operacion) {
            case OP_LEER_BLOQUE:
                // Procesar lectura
                break;
            case OP_ESCRIBIR_BLOQUE:
                // Procesar escritura
                break;
            default:
                log_warning(logger, "Operación desconocida");
        }
        
        paquete_destruir(paquete);
    }
    
    // Limpieza
}
```

---

## 6. Estados y Transiciones

SWAP sigue el siguiente diagrama de estados:

```
┌─────────────────────────────────────────────┐
│ INICIO                                      │
│ - Leer config                               │
│ - open(SWAP_FILE_PATH)                      │
│ - Conectar a Kernel Memory                  │
│ - Enviar capacidad                          │
└────────────────┬────────────────────────────┘
                 │
                 ↓
┌─────────────────────────────────────────────┐
│ ACTIVO - Esperando órdenes                  │
│ - Recibir OP_LEER_BLOQUE                    │
│ - Recibir OP_ESCRIBIR_BLOQUE                │
│ - Procesar → responder                      │
│ - Loop infinito                             │
└────────────────┬────────────────────────────┘
                 │
         (Kernel Memory cierra)
                 │
                 ↓
┌─────────────────────────────────────────────┐
│ TERMINADO - Limpiar y salir                 │
│ - close(SWAP_FILE_PATH)                     │
│ - free(recursos)                            │
└─────────────────────────────────────────────┘
```

---

## 7. Comunicación con otros módulos

### 7.1 Kernel Memory (único módulo)

**Dirección:** SWAP → Kernel Memory (como cliente)

**Propósito:**
- Reportar disponibilidad al startup
- Recibir órdenes de lectura/escritura

**Frecuencia:** Al inicio (handshake + capacidad), luego según demanda

**Ejemplo de flujo:**

```
1. Kernel Scheduler decide suspender proceso P1 (512 bytes)
2. Kernel Memory ordena: "Guarda P1 en bloques 2-9 de SWAP"
3. Kernel Memory → SWAP: OP_ESCRIBIR_BLOQUE(2, [64 bytes])
4. SWAP:
   ├─ Calcula offset: 2 × 64 = 128 bytes
   ├─ pwrite(fd, datos, 64, 128)
   ├─ Log: "## Escritura del bloque: 2"
   └─ Responde OK
5. Kernel Memory → SWAP: OP_ESCRIBIR_BLOQUE(3, [64 bytes])
6. ... repite para bloques 3-9
7. Cuando necesita P1: OP_LEER_BLOQUE(2), OP_LEER_BLOQUE(3), ...
```

---

## 8. Logs Obligatorios

### Checkpoint 1 (Conexiones)

```
[INFO] XX:XX:XX:XXX SWAP/(PID:TID): Archivo de SWAP inicializado: /tmp/tp_so_swapfile.bin (tamaño: 2048 bytes, bloque: 64 bytes)
[INFO] XX:XX:XX:XXX SWAP/(PID:TID): SWAP iniciando (tamaño: 2048 bytes, bloque: 64 bytes)
[DEBUG] XX:XX:XX:XXX SWAP/(PID:TID): Conectando a Kernel Memory en 127.0.0.1:8001...
[INFO] XX:XX:XX:XXX SWAP/(PID:TID): ## Conectado a Kernel Memory
[INFO] XX:XX:XX:XXX SWAP/(PID:TID): SWAP esperando peticiones de Kernel Memory...
```

### Checkpoint 2+ (Operaciones)

```
[INFO] XX:XX:XX:XXX SWAP/(PID:TID): ## Lectura del bloque: 5
[INFO] XX:XX:XX:XXX SWAP/(PID:TID): ## Escritura del bloque: 8
```

---

## 9. Errores y Excepciones

### Error: Bloque inválido

```
Kernel Memory solicita: OP_LEER_BLOQUE(100)  // Total bloques: 32
SWAP:
  ├─ Detecta bloque_inválido (100 > 32)
  ├─ Log: "Error: bloque fuera de rango"
  └─ Responde con error
```

### Error: Archivo no creado

```
SWAP intenta open(SWAP_FILE_PATH) y falla →
  ├─ Log error
  └─ exit(EXIT_FAILURE)
```

### Error: Desconexión de Kernel Memory

```
SWAP pierde conexión con Kernel Memory →
  ├─ Log: "Conexión con Kernel Memory perdida"
  └─ exit(EXIT_FAILURE) o reintentar (decisión del grupo)
```

---

## 10. Diferencias con Memory Stick

| Aspecto | Memory Stick | SWAP |
|---------|-------------|------|
| Tipo de conexión a KM | Cliente | Cliente |
| ¿Es servidor? | Sí (para CPUs) | No |
| Threading | Sí (un thread por CPU) | No (secuencial) |
| Almacenamiento | RAM malloc'd | Archivo en disco |
| Unidad de acceso | Bytes | Bloques (64 bytes) |
| Latencia | Baja (configurable) | Alta (disco real) |
| Acceso | Dirección física directa | Número de bloque |

---

## 11. Decisiones de Diseño del Grupo

> Completar durante el desarrollo:

- [ ] ¿Qué hacer si Kernel Memory se desconecta? ¿Reintentar o terminar?
- [ ] ¿Comportamiento ante bloque inválido? ¿Error silent o loguear y continuar?
- [ ] ¿Inicializar archivo SWAP a ceros o dejar con datos previos?
- [ ] ¿Usar `pread`/`pwrite` o `lseek`/`read`/`write`?

---

## 12. Relación con Planificación del TP

| Checkpoint | Requisitos |
|---|---|
| CP1 (18/04) | Conexión a Kernel Memory, handshake, envío de capacidad, logs |
| CP2 (25/04) | Operaciones lectura/escritura de bloques, logs de operaciones |
| CP3 (02/05) | Integración completa con Kernel Scheduler y Memory Stick |

