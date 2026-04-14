# Memory Stick — Hitos de Desarrollo

## Checkpoint 1: Conexiones y Setup (18/04/2026)

### Objetivos
- [ ] Módulo Memory Stick compilable
- [ ] Lectura de configuración
- [ ] Conexión a Kernel Memory
- [ ] Servidor escuchando en puerto 8002
- [ ] Aceptar conexión de CPU
- [ ] Logs obligatorios

### Entregables
- `memory_stick/bin/memory_stick` compilado
- Archivo `memory_stick/memory_stick.config` con parámetros
- Log file `memory_stick/MEMORY_STICK.log` con entradas requeridas

### Prueba Manual
```bash
# Terminal 1: Kernel Memory
./bin/kernel_memory kernel_memory/kernel_memory.config

# Terminal 2: Memory Stick
./bin/memory_stick memory_stick/memory_stick.config 65536

# Verificar logs
cat memory_stick/MEMORY_STICK.log
# Esperado:
# [INFO] ...Memoria simulada de 65536 bytes reservada
# [INFO] ...## Conectado a Kernel Memory
# [INFO] ...Servidor Memory Stick escuchando en puerto 8002
```

### Métricas de éxito
- ✅ Kernel Memory acepta conexión de Memory Stick
- ✅ Memory Stick sale correctamente del handshake
- ✅ Servidor escucha en puerto correcto
- ✅ Logs exactos como especificado

---

## Checkpoint 2: Operaciones de Lectura/Escritura (25/04/2026)

### Objetivos
- [ ] Implementar OP_LEER_FISICO
- [ ] Implementar OP_ESCRIBIR_FISICO
- [ ] Validación de direcciones
- [ ] Latencia configurable (MEMORY_DELAY)
- [ ] Logs de operaciones
- [ ] Manejo de threads múltiples (1+ CPU conectada)

### Entregables
- Operaciones implementadas
- Logs de lectura/escritura
- CPU loguea cada operación

### Prueba Manual
```bash
# Terminal 1: Kernel Memory
./bin/kernel_memory kernel_memory/kernel_memory.config

# Terminal 2: Memory Stick
./bin/memory_stick memory_stick/memory_stick.config 65536

# Terminal 3: CPU
./bin/cpu cpu/cpu.config CPU1

# Terminal 4: Verificar logs
tail -f memory_stick/MEMORY_STICK.log
# Esperado:
# [INFO] ...## Lectura de 32 bytes
# [INFO] ...## Escritura de 64 bytes
```

### Métricas de éxito
- ✅ CPU puede leer de Memory Stick
- ✅ CPU puede escribir en Memory Stick
- ✅ Datos se escriben y leen correctamente
- ✅ Logs capturan cada operación

---

## Checkpoint 3: Integración Completa (02/05/2026)

### Objetivos
- [ ] Integración con Kernel Scheduler
- [ ] Manejo de múltiples CPUs simultáneamente
- [ ] Comportamiento bajo carga
- [ ] Performance aceptable

### Entregables
- Sistema completo funcionando
- CPUs ejecutando instrucciones
- Acceso a memoria sin errores

### Métricas de éxito
- ✅ Múltiples CPUs no interfieren entre sí
- ✅ No hay pérdida de datos
- ✅ Sistema stable bajo carga

---

## Tareas por Fase

### Fase 1: Setup Base
- [x] Estructura de proyecto
- [x] Makefile compilando
- [x] Lectura de config
- [x] Logger inicializado
- [x] Conexión a Kernel Memory

### Fase 2: Red y Comunicación
- [x] Handshake con Kernel Memory
- [x] Servidor escuchando CPUs
- [x] Aceptar conexión CPU
- [x] Handshake con CPU

### Fase 3: Datos
- [ ] Parseo de paquetes OP_LEER_FISICO
- [ ] Parseo de paquetes OP_ESCRIBIR_FISICO
- [ ] Validación de direcciones
- [ ] Lectura de memoria
- [ ] Escritura de memoria

### Fase 4: Threading
- [ ] Crear thread por CPU
- [ ] Sincronización de memoria (mutex si necesario)
- [ ] Cleanup de threads

### Fase 5: Optimización
- [ ] Performance testing
- [ ] Eliminación de bottlenecks
- [ ] Documentación final

---

## Dependencias

### Para CP1
- ✅ Kernel Memory (debe estar listo primero)
- ✅ Utils library (conexiones, buffers)

### Para CP2
- ✅ CPU module (para pruebas)
- ✅ Protocolo de paquetes definido

### Para CP3
- ✅ Kernel Scheduler (coordinación)
- ✅ Todos los módulos integrados

---

## Riesgos y Mitigaciones

### Riesgo: Contención en acceso a memoria
**Impacto:** Múltiples CPUs escribiendo simultáneamente
**Mitigación:** Evaluar necesidad de mutex en CP2

### Riesgo: Latencia configurada inadecuadamente
**Impacto:** Pruebas demasiado rápidas o lentas
**Mitigación:** Parametrizar MEMORY_DELAY

### Riesgo: Leak de memoria en threads
**Impacto:** Consumo creciente de RAM
**Mitigación:** Usar pthread_detach() correctamente

### Riesgo: Direcciones inválidas desde CPU
**Impacto:** Segmentation fault
**Mitigación:** Validar SIEMPRE antes de acceder

---

## Notas Generales

- **Comunicación:** Mantener comunicación clara con CPU y Kernel Memory en logs
- **Testing:** Escribir pruebas simples antes de integración
- **Documentation:** Actualizar decisiones.md con elecciones reales
- **Code Review:** Revisar code con compañeros antes de push

