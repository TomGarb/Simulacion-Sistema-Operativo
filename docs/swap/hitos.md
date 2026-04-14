# SWAP — Hitos de Desarrollo

## Checkpoint 1: Conexiones y Setup (18/04/2026)

### Objetivos
- [ ] Módulo SWAP compilable
- [ ] Lectura de configuración
- [ ] Creación/apertura de archivo SWAP
- [ ] Conexión a Kernel Memory
- [ ] Handshake y envío de capacidad
- [ ] Logs obligatorios

### Entregables
- `swap/bin/swap` compilado
- Archivo `swap/swap.config` con parámetros
- Archivo SWAP creado en `SWAP_FILE_PATH`
- Log file `swap/SWAP.log` con entradas requeridas

### Prueba Manual
```bash
# Terminal 1: Kernel Memory
./bin/kernel_memory kernel_memory/kernel_memory.config

# Terminal 2: SWAP
./bin/swap swap/swap.config

# Verificar que archivo se crea
ls -la /tmp/tp_so_swapfile.bin

# Verificar logs
cat swap/SWAP.log
# Esperado:
# [INFO] Archivo de SWAP inicializado: /tmp/tp_so_swapfile.bin (tamaño: 2048 bytes, bloque: 64 bytes)
# [INFO] SWAP iniciando (tamaño: 2048 bytes, bloque: 64 bytes)
# [DEBUG] Conectando a Kernel Memory en 127.0.0.1:8001...
# [INFO] ## Conectado a Kernel Memory
# [INFO] SWAP esperando peticiones de Kernel Memory...
```

### Métricas de éxito
- ✅ Kernel Memory acepta conexión de SWAP
- ✅ SWAP envía información de capacidad
- ✅ Archivo SWAP existe en disco
- ✅ Logs exactos como especificado

---

## Checkpoint 2: Operaciones de Lectura/Escritura (25/04/2026)

### Objetivos
- [ ] Implementar OP_LEER_BLOQUE
- [ ] Implementar OP_ESCRIBIR_BLOQUE
- [ ] Validación de bloques
- [ ] Lectura/escritura en archivo con pread/pwrite
- [ ] Logs de operaciones
- [ ] Manejo de errores

### Entregables
- Operaciones implementadas
- Logs de lectura/escritura
- Kernel Memory puede guardar/recuperar datos

### Prueba Manual
```bash
# Terminal 1: Kernel Memory
./bin/kernel_memory kernel_memory/kernel_memory.config

# Terminal 2: SWAP
./bin/swap swap/swap.config

# Simular escribir bloque (desde Kernel Memory o CPU)
# Verificar logs
tail -f swap/SWAP.log
# Esperado:
# [INFO] ## Lectura del bloque: 5
# [INFO] ## Escritura del bloque: 8
```

### Métricas de éxito
- ✅ Se pueden escribir bloques en archivo
- ✅ Se pueden leer bloques del archivo
- ✅ Datos persisten en disco
- ✅ Logs capturan cada operación
- ✅ Validación de bloques funciona

---

## Checkpoint 3: Integración Completa (02/05/2026)

### Objetivos
- [ ] Integración con Kernel Scheduler
- [ ] Suspensión/reanudación de procesos
- [ ] Manejo correcto de fragmentación
- [ ] Performance aceptable

### Entregables
- Sistema completo funcionando
- Procesos pueden ser suspendidos a SWAP
- Procesos pueden ser reanudados desde SWAP

### Métricas de éxito
- ✅ Procesos suspendidos correctamente
- ✅ Procesos reanudados sin corrupción
- ✅ Datos en SWAP persisten correctamente

---

## Tareas por Fase

### Fase 1: Setup Base
- [x] Estructura de proyecto
- [x] Makefile compilando
- [x] Lectura de config
- [x] Logger inicializado
- [x] Creación de archivo SWAP

### Fase 2: Red y Comunicación
- [x] Conexión a Kernel Memory
- [x] Handshake con Kernel Memory
- [x] Envío de información de capacidad
- [x] Bucle principal recibiendo órdenes

### Fase 3: Datos
- [ ] Parseo de OP_LEER_BLOQUE
- [ ] Parseo de OP_ESCRIBIR_BLOQUE
- [ ] Validación de número de bloque
- [ ] Cálculo de offset (bloque * BLOCK_SIZE)
- [ ] pread() para lectura
- [ ] pwrite() para escritura

### Fase 4: Persistencia
- [ ] Garantizar que datos persisten en archivo
- [ ] Recuperación ante cierre/reinicio
- [ ] Integridad de datos

### Fase 5: Optimización
- [ ] Performance testing
- [ ] Manejo de bloques grandes
- [ ] Documentación final

---

## Dependencias

### Para CP1
- ✅ Kernel Memory (debe estar listo primero)
- ✅ Utils library (conexiones, buffers)

### Para CP2
- ✅ Protocolo de paquetes definido
- ✅ Kernel Memory enviando órdenes

### Para CP3
- ✅ Kernel Scheduler (decisiones de suspensión)
- ✅ Todos los módulos integrados

---

## Riesgos y Mitigaciones

### Riesgo: Corrupción de datos en archivo
**Impacto:** Pérdida de datos de procesos suspendidos
**Mitigación:** Usar pread/pwrite (atomic), validar offsets

### Riesgo: Bloque inválido solicitud
**Impacto:** Segmentation fault en SWAP
**Mitigación:** Validar `numero_bloque < total_blocks`

### Riesgo: Archivo SWAP lleno
**Impacto:** No poder suspender más procesos
**Mitigación:** Kernel Scheduler debe monitorear capacidad

### Riesgo: Desconexión de Kernel Memory
**Impacto:** SWAP queda sin recibir órdenes
**Mitigación:** Detectar desconexión y terminar limpiamente

---

## Diferencias con Memory Stick

| Aspecto | Memory Stick | SWAP |
|---------|-------------|------|
| **Almacenamiento** | Heap (RAM) | Archivo (Disco) |
| **Servidor** | Sí | No |
| **Threading** | Multi-thread | Single-thread |
| **Clientes** | CPUs | Solo KM |
| **Acceso** | Dirección byte | Número bloque |
| **Latencia** | Baja | Alta |
| **Sincronización** | Compleja | Simple |

---

## Notas Generales

- **Simplicidad:** SWAP es más simple que Memory Stick (no threading)
- **Debugging:** Usar `hexdump` para visualizar archivo SWAP durante debug
- **Validación:** SIEMPRE validar número de bloque antes de acceder
- **Logs:** Mantener logs claros para auditar operaciones SWAP

