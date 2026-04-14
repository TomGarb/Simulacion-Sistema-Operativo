# SWAP — Decisiones de Diseño

## Decisiones Arquitectónicas

### 1. Cliente puro: Sin servidor

**Decisión:** SWAP solo se conecta a Kernel Memory. NO abre servidor.

**Justificación:**
- SWAP no interactúa directamente con CPUs
- Solo Kernel Memory puede solicitar I/O a SWAP
- Simplifica sincronización (sin threading)
- Reduce complejidad respecto a Memory Stick

**Implicación:** Kernel Memory es el orquestador central.

### 2. Bloque como unidad de trabajo

**Decisión:** Todas las operaciones trabajan con bloques completos (64 bytes).

**Contraste con Memory Stick:**
- Memory Stick: Acceso a nivel de byte
- SWAP: Acceso a nivel de bloque (64 bytes mínimo)

**Justificación:**
- Simula I/O real (siempre en chunks)
- Simplifica búsqueda de datos (desplazamiento = índice × tamaño)
- Evita fragmentación lógica

### 3. Operación secuencial

**Decisión:** Un único thread (el main) procesa todas las órdenes de Kernel Memory.

**Ventajas:**
- Sin race conditions
- Sin necesidad de locks
- Más simple de debuggear

**Desventajas:**
- Una operación lenta bloquea otras
- No aprovecha múltiples CPUs (pero SWAP es I/O bound)

**Justificación:** I/O a disco es el cuello de botella, no CPU.

---

## Decisiones de Implementación

### 1. Uso de pread/pwrite

**Decisión:** `pread()` y `pwrite()` en lugar de `lseek()` + `read()` + `write()`.

**Ventajas:**
- Atomic: no hay race entre seek y read/write
- Más seguro en multi-threading (aunque usamos single-thread)
- Estándar POSIX

### 2. Creación de archivo con O_CREAT

**Decisión:** Usar `open(SWAP_FILE_PATH, O_CREAT | O_RDWR, 0644)`.

**Implicaciones:**
- Si el archivo existe: se abre sin truncar (append mode)
- Si no existe: se crea vacío (lo inicializa Kernel Memory si es necesario)
- Permisos: rw-r--r-- (usuario=rw, grupo=r, otros=r)

### 3. Inicialización de archivo

**Decisión:** SWAP NO pre-inicializa el archivo a tamaño completo.

**Alternativa 1:** `fallocate()` o `ftruncate()` en startup
- Asegura que el archivo tenga la capacidad correcta
- Más lento en startup

**Alternativa 2:** Lazy initialization (dejar crecer on-demand)
- Más rápido en startup
- Riesgo de llenar disco inesperadamente

**Decisión actual:** Confiar en Kernel Memory para no escribir bloques inválidos.

### 4. Handshake y capacidad

**Decisión:** Enviar capacidad post-handshake.

**Protocolo:**
```
1. Handshake: SWAP → Kernel Memory: MODULO_SWAP
2. Capacidad: SWAP → Kernel Memory: (block_size, total_blocks, swap_file_size)
3. Kernel Memory valida y luego empieza a enviar órdenes
```

**Alternativa:** Pasar capacidad por parámetros en handshake
- Menos flexible
- Requiere cambiar estructura de t_paquete

### 5. Manejo de desconexión

**Decisión (CP1):** Terminar con `exit(EXIT_FAILURE)` si Kernel Memory se desconecta.

**Justificación:**
- SWAP sin Kernel Memory no tiene razón de existir
- Sistema debe reiniciarse

**Revisión en CP2:** Evaluar si implementar reconexión automática.

---

## Decisiones de Configuración

### 1. Valores por defecto

**swap.config:**
```ini
LOG_LEVEL=INFO                           # No muy verbose
SWAP_FILE_PATH=/tmp/tp_so_swapfile.bin  # Ubicación estándar /tmp
SWAP_FILE_SIZE=2048                      # 32 bloques (pequeño para desarrollo)
BLOCK_SIZE=64                            # Mínimo realista
IP_KERNEL_MEMORY=127.0.0.1              # Localhost
PUERTO_KERNEL_MEMORY=8001               # Puerto estándar
```

### 2. Validación en startup

**Validaciones obligatorias:**
- `SWAP_FILE_SIZE % BLOCK_SIZE == 0` (tamaño debe ser múltiplo)
- `BLOCK_SIZE > 0` (debe ser positivo)
- `SWAP_FILE_SIZE > 0` (debe ser positivo)

---

## Decisiones de Logging

### 1. Log de inicio

```
[INFO] Archivo de SWAP inicializado: /tmp/tp_so_swapfile.bin (tamaño: 2048 bytes, bloque: 64 bytes)
[INFO] SWAP iniciando (tamaño: 2048 bytes, bloque: 64 bytes)
[DEBUG] Conectando a Kernel Memory en 127.0.0.1:8001...
[INFO] ## Conectado a Kernel Memory
[INFO] SWAP esperando peticiones de Kernel Memory...
```

### 2. Log de operaciones

```
[INFO] ## Lectura del bloque: 5
[INFO] ## Escritura del bloque: 8
```

### 3. Log de errores

```
[ERROR] No se pudo abrir/crear archivo de swap: /tmp/tp_so_swapfile.bin
[ERROR] Bloque fuera de rango: 100 (máximo: 32)
[WARNING] Operación desconocida: <codigo>
```

---

## Comparación: Memory Stick vs SWAP

| Aspecto | Memory Stick | SWAP |
|---------|-------------|------|
| **Rol** | Memoria RAM | Almacenamiento secun. |
| **Servidor** | Sí (para CPUs) | No |
| **Threading** | Multi-thread | Single-thread |
| **Almacenamiento** | Heap malloc | Archivo disco |
| **Acceso** | Dirección física (bytes) | Número bloque (64B) |
| **Latencia** | Baja (1-2 seg) | Alta (disco real) |
| **Sincronización** | Mutex (futuro) | Secuencial |
| **Clientes** | CPUs | Solo KM |

---

## Decisiones Pendientes (Completar durante CP2+)

- [ ] ¿Timeout para operaciones de lectura?
- [ ] ¿Máximo número de bloques pre-inicializados?
- [ ] ¿Compresión de datos en SWAP? (probablemente NO)
- [ ] ¿Cifrado de SWAP? (probablemente NO)
- [ ] ¿Reconexión automática a Kernel Memory?
- [ ] ¿Capacidad de expandir archivo SWAP dinámicamente?

