# PLUG & PRAY — Software Design Document
## Módulo: Memory Stick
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

Este Software Design Document (SDD) describe en detalle el diseño e implementación del módulo **Memory Stick** del trabajo práctico Plug & Pray. Memory Stick es un módulo de **soporte** que simula la memoria RAM física del sistema.

### 1.2 Alcance

El módulo Memory Stick es responsable de:
- Gestionar un bloque de memoria simulada (simulación de RAM)
- Responder a solicitudes de lectura/escritura desde CPUs
- Reportar disponibilidad a Kernel Memory
- Coordinar con Kernel Memory para traducción de direcciones

### 1.3 Clasificación

Memory Stick es un **módulo de soporte** (no núcleo). Sin embargo, su implementación es **obligatoria** para que el sistema pueda ejecutar instrucciones que accedan a memoria.

---

## 2. Rol en la Arquitectura del Sistema

Memory Stick actúa como intermediaria entre CPUs (que solicitan memoria) y Kernel Memory (que coordina). No toma decisiones de negocio: solo ejecuta órdenes.

### 2.1 Dependencias de conexión

| Módulo | Tipo de conexión | Propósito |
|---|---|---|
| Kernel Memory | Cliente TCP | Reportar disponibilidad, recibir órdenes, reportar estado |
| CPUs (múltiples) | Servidor TCP | Recibir solicitudes de lectura/escritura en direcciones físicas |

### 2.2 Topología de red

```
                    Kernel Memory (puerto 8001)
                           ↑
                           │ Cliente
                           │
    ┌─────────────────────────────────────────┐
    │      Memory Stick (puerto 8002)         │
    │  - Servidor para CPUs                   │
    │  - Cliente de Kernel Memory             │
    └─────────────────────────────────────────┘
                      ↑
                  Servidor
                      │
        ┌─────────────┼─────────────┐
        │             │             │
      CPU1          CPU2          CPU3
   (Clientes)   (Clientes)   (Clientes)
```

### 2.3 Ejecución del módulo

- **`ESPECIFICADO`** — Parámetro de arranque: `./bin/memory_stick [Archivo Config] [Tamaño en bytes]`
- **`ESPECIFICADO`** — El tamaño es pasado como parámetro de línea de comandos (no desde config)
- **`ESPECIFICADO`** — Memory Stick usa `malloc()` para reservar memoria simulada

**Ejemplo:**
```bash
./bin/memory_stick memory_stick/memory_stick.config 65536
```
Esto crea un Memory Stick con 65 KB de memoria simulada.

### 2.4 Secuencia de inicio

1. Leer archivo de configuración (`LOG_LEVEL`, `PUERTO_ESCUCHA`, conexión a Kernel Memory)
2. Reservar memoria simulada con `malloc(tamaño)`
3. Inicializar logger del módulo
4. **Conectarse a Kernel Memory como cliente**
5. Enviar handshake: identificarse como `MODULO_MEMORY_STICK`
6. Log obligatorio: `"## Conectado a Kernel Memory"`
7. **Iniciar servidor en `PUERTO_ESCUCHA`** para aceptar conexiones de CPUs
8. Entrar en bucle: aceptar conexión de CPU → crear thread → procesar operaciones

- **`ATENCIÓN`** — Kernel Memory DEBE iniciarse antes que Memory Stick. Si la conexión falla, Memory Stick debe terminar con `exit(EXIT_FAILURE)`.
- **`ESPECIFICADO`** — Cada CPU que se conecta genera un nuevo thread de atención (`pthread_create`).

---

## 3. Gestión de Memoria Simulada

### 3.1 Estructura de memoria

Memory Stick administra un bloque contiguo de memoria simulada.

```
Dirección física:
┌───────────────────────────────────────────┐
│  0x00000   →   Bloque de memoria          │
│             →   (malloc'd en startup)     │
│  0xFFFFF   →                              │
└───────────────────────────────────────────┘

Tamaño total: Parámetro de arranque (ej: 65536 bytes)
Acceso: Dirección física directa = offset en el puntero malloc'd
```

### 3.2 Operaciones de lectura/escritura

#### Lectura: OP_LEER_FISICO

**Entrada (desde CPU):**
```
Paquete {
  codigo_operacion: OP_LEER_FISICO (101)
  buffer {
    uint32_t direccion_fisica    // Offset en memoria simulada
    uint32_t cantidad_bytes      // Bytes a leer
  }
}
```

**Proceso:**
1. Extraer `direccion_fisica` y `cantidad_bytes`
2. Validar: `direccion_fisica + cantidad_bytes ≤ tamanio_memoria`
3. Si error → responder con error, continuar
4. Simular latencia: `usleep(MEMORY_DELAY * 1000)` (configurable)
5. Copiar datos: `memcpy(buffer_respuesta, memoria[direccion_fisica], cantidad_bytes)`
6. Log obligatorio: `"## Lectura de X bytes"` (donde X = cantidad_bytes)
7. Enviar respuesta con datos

#### Escritura: OP_ESCRIBIR_FISICO

**Entrada (desde CPU):**
```
Paquete {
  codigo_operacion: OP_ESCRIBIR_FISICO (102)
  buffer {
    uint32_t direccion_fisica    // Offset en memoria simulada
    uint32_t cantidad_bytes      // Bytes a escribir
    [datos]                      // cantidad_bytes de datos a escribir
  }
}
```

**Proceso:**
1. Extraer `direccion_fisica`, `cantidad_bytes`, y datos
2. Validar: `direccion_fisica + cantidad_bytes ≤ tamanio_memoria`
3. Si error → responder con error, continuar
4. Simular latencia: `usleep(MEMORY_DELAY * 1000)`
5. Escribir datos: `memcpy(memoria[direccion_fisica], datos, cantidad_bytes)`
6. Log obligatorio: `"## Escritura de X bytes"` (donde X = cantidad_bytes)
7. Enviar confirmación OK

### 3.3 Parámetros de configuración

**Archivo: `memory_stick.config`**

```ini
LOG_LEVEL=DEBUG
MEMORY_DELAY=1500              # Latencia en ms para simular tiempo de RAM
PUERTO_ESCUCHA=8002            # Puerto donde escucha CPUs
IP_KERNEL_MEMORY=127.0.0.1
PUERTO_KERNEL_MEMORY=8001
```

- **`ESPECIFICADO`** — `MEMORY_DELAY` simula la latencia de acceso a RAM física
- **`A DEFINIR`** — Valor exacto del delay. Sugerencia: 1000-2000 ms

---

## 4. Manejo de Conexiones

### 4.1 Cliente de Kernel Memory

Memory Stick **se conecta como cliente** a Kernel Memory al inicio.

**Protocolo de handshake:**

```c
// Memory Stick → Kernel Memory
handshake_enviar(fd_kernel_memory, MODULO_MEMORY_STICK);  // Envía: 5

// Kernel Memory recibe y valida
int id_modulo = handshake_recibir(fd_cliente);
if (id_modulo == MODULO_MEMORY_STICK) {
    log_info(logger, "Conexion de Memory Stick aceptada");
}
```

**Logs obligatorios:**
- Servidor (Kernel Memory): `"Conexion de Memory Stick aceptada"`
- Cliente (Memory Stick): `"## Conectado a Kernel Memory"`

### 4.2 Servidor para CPUs

Memory Stick **abre un servidor** para aceptar múltiples conexiones de CPUs.

**Protocolo de handshake (por CPU):**

```c
// CPU → Memory Stick
handshake_enviar(fd_memory_stick, MODULO_CPU);  // Envía: 1

// Memory Stick recibe y valida
int id_modulo = handshake_recibir(socket_cliente);
if (id_modulo == MODULO_CPU) {
    log_info(logger, "## CPU %d Conectada", socket_cliente);  // ID = socket FD
}
```

**Logs obligatorios:**
- `"## CPU <ID CPU> Conectada"` (donde ID es un identificador de la CPU, ej: socket file descriptor)

### 4.3 Manejo de desconexiones

Si una CPU se desconecta:
- El thread de atención detecta que `recibir_paquete()` retorna NULL
- Log: `"Conexión con CPU cerrada"`
- Thread termina: `pthread_exit(NULL)`
- Kernel Memory se encarga de detectar desconexión de Memory Stick

---

## 5. Threading

### 5.1 Modelo de threading

Memory Stick usa un modelo de **threading por cliente**:

```c
while (1) {
    int fd_cliente = aceptar_cliente(fd_escucha);
    if (fd_cliente == -1) continue;
    
    pthread_t thread;
    int *arg_fd = malloc(sizeof(int));
    *arg_fd = fd_cliente;
    pthread_create(&thread, NULL, atender_cpu, arg_fd);
    pthread_detach(&thread);  // Thread auto-limpia al terminar
}
```

### 5.2 Sincronización de acceso a memoria simulada

- **`A DEFINIR`** — ¿Usar mutex para proteger acceso a `memoria_simulada`?
  - **Opción A:** Sin mutex (más rápido, asume SO single-core o bajo contention)
  - **Opción B:** Con mutex `pthread_mutex_t` (más seguro, puede causar contention)
  - **Decisión recomendada:** Usar mutex si hay múltiples CPUs escribiendo simultáneamente

---

## 6. Estados y Transiciones

Memory Stick sigue el siguiente diagrama de estados:

```
┌─────────────────────────────────────────────┐
│ INICIO                                      │
│ - Leer config                               │
│ - malloc(tamaño)                            │
│ - Conectar a Kernel Memory                  │
└────────────────┬────────────────────────────┘
                 │
                 ↓
┌─────────────────────────────────────────────┐
│ ACTIVO - Servidor escuchando                │
│ - Aceptar CPUs                              │
│ - Crear threads                             │
│ - Procesar operaciones de lectura/escritura │
└────────────────┬────────────────────────────┘
                 │
        ┌────────┴──────────┐
        │                   │
        ↓                   ↓
   THREAD 1          THREAD 2 ... N
  (Atender CPU1)   (Atender CPU2 ... N)
  - Recibir paquete
  - Validar direcciones
  - Leer/escribir memoria
  - Enviar respuesta
```

---

## 7. Comunicación con otros módulos

### 7.1 Kernel Memory

**Dirección:** Memory Stick → Kernel Memory (como cliente)

**Propósito:**
- Reportar disponibilidad al startup
- Recibir notificaciones de cambios en memoria (futuro)

**Frecuencia:** Al inicio (Checkpoint 1), según demanda (Checkpoints siguientes)

### 7.2 CPUs

**Dirección:** CPUs → Memory Stick (como servidores)

**Propósito:**
- Solicitar lectura/escritura de memoria física

**Frecuencia:** Continua durante ejecución de procesos

**Ejemplo de flujo:**

```
1. CPU ejecuta MOV_IN AX, [SI]
2. CPU calcula: dirección física = 0x5000, cantidad = 1 byte
3. CPU → Memory Stick: OP_LEER_FISICO(0x5000, 1)
4. Memory Stick: 
   ├─ Valida dirección (0x5000 < 65536) ✓
   ├─ Espera 1500 ms
   ├─ Lee 1 byte desde memoria[0x5000]
   ├─ Log: "## Lectura de 1 bytes"
   └─ Envía 1 byte a CPU
5. CPU recibe byte y continúa ejecución
```

---

## 8. Logs Obligatorios

### Checkpoint 1 (Conexiones)

```
[INFO] XX:XX:XX:XXX MEMORY_STICK/(PID:TID): Memoria simulada de 65536 bytes reservada
[INFO] XX:XX:XX:XXX MEMORY_STICK/(PID:TID): Memory Stick iniciando con tamaño de memoria: 65536 bytes
[INFO] XX:XX:XX:XXX MEMORY_STICK/(PID:TID): ## Conectado a Kernel Memory
[INFO] XX:XX:XX:XXX MEMORY_STICK/(PID:TID): Servidor Memory Stick escuchando en puerto 8002
[INFO] XX:XX:XX:XXX MEMORY_STICK/(PID:13159): ## CPU <ID> Conectada
```

### Checkpoint 2+ (Operaciones)

```
[INFO] XX:XX:XX:XXX MEMORY_STICK/(PID:TID): ## Lectura de 32 bytes
[INFO] XX:XX:XX:XXX MEMORY_STICK/(PID:TID): ## Escritura de 64 bytes
```

---

## 9. Errores y Excepciones

### Error: Dirección inválida

```
CPU solicita: OP_LEER_FISICO(60000, 10000)  // Total: 70000 > 65536
Memory Stick: 
  ├─ Detecta overflow
  ├─ Log: "Error: dirección inválida"
  └─ Responde con error o descarta
```

### Error: Desconexión de Kernel Memory

```
Memory Stick pierde conexión con Kernel Memory → exit(EXIT_FAILURE)
```

### Error: malloc fallido

```
Memory Stick no puede reservar memoria → 
  ├─ Log error
  └─ exit(EXIT_FAILURE)
```

---

## 10. Decisiones de Diseño del Grupo

> Completar durante el desarrollo:

- [ ] ¿Usar mutex para proteger `memoria_simulada`?
- [ ] ¿Valor de `MEMORY_DELAY`?
- [ ] ¿Estrategia de identificación de CPUs? (socket FD, nombre enviado, etc.)
- [ ] ¿Comportamiento ante acceso fuera de rango?

---

## 11. Relación con Planificación del TP

| Checkpoint | Requisitos |
|---|---|
| CP1 (18/04) | Conexión a Kernel Memory, servidor escuchando, conexión de CPUs, logs |
| CP2 (25/04) | Operaciones lectura/escritura, logs de operaciones |
| CP3 (02/05) | Integración completa con CPU y Kernel Memory |

