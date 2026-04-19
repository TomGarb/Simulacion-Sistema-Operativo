# IO — Hitos de Desarrollo

## Checkpoint 1: Conexión inicial (18/04/2026) ✅ COMPLETADO

### Objetivos
- [x] Módulo IO compilable
- [x] Lectura de configuración
- [x] Parseo del parámetro de tipo (STDIN/STDOUT/SLEEP)
- [x] Conexión al Kernel Scheduler
- [x] Handshake identificándose como `MODULO_IO`
- [x] Identificación post-handshake con el tipo de IO
- [x] Log obligatorio de conexión

### Entregables (completados)
- `io/bin/io` compilado
- Archivo `io/io.config` con `LOG_LEVEL`, `IP_KERNEL_SCHEDULER`, `PUERTO_KERNEL_SCHEDULER`
- Log file `io/IO.log` con entrada de conexión exitosa

### Prueba manual
```bash
# Terminal 1: Kernel Scheduler
....

# Terminal 2: IO de tipo STDIN
./bin/io io/io.config STDIN

# Verificar logs (actualmente por terminal, proximamente por archivo .log)
cat io/IO.log
# Esperado:
# [INFO] IO [STDIN] Inicializando...
# [INFO] ## Conectado a Kernel Scheduler
```

### Métricas de éxito (alcanzadas)
- ✅ Kernel Scheduler acepta la conexión de IO
- ✅ IO envía correctamente `OP_IDENTIFICACION` con su tipo
- ✅ Log `## Conectado a Kernel Scheduler` aparece al completar el handshake
- ✅ IO queda esperando pedidos sin consumir CPU (bloqueado en `recv`)

---

## Checkpoint 2: IO Completo (23/05/2026) ✅ COMPLETADO

### Objetivos
- [x] Recibir pedidos `OP_EJECUTAR_IO` del Scheduler
- [x] Implementar STDIN (lectura de teclado con truncado/relleno)
- [x] Implementar STDOUT (impresión por pantalla y log)
- [x] Implementar SLEEP (usleep con conversión ms → μs)
- [x] Responder con `OP_IO_FINALIZADA` en los 3 casos
- [x] Logs obligatorios (`Inicio de IO`, `Fin de IO`, específicos por tipo)
- [x] Manejo limpio de desconexión del Scheduler

### Entregables (completados)
- Despacho funcional según tipo en `operaciones_io.c`
- Contrato de serialización acordado con el equipo de Kernel Scheduler
- Logs exactamente como pide el enunciado

### Prueba manual STDIN
```bash
# Setup: levantar kernel_memory, kernel_scheduler, y el IO
./bin/kernel_memory kernel_memory/kernel_memory.config
./bin/kernel_scheduler kernel_scheduler/kernel_scheduler.config /path/al/proceso/inicial
./bin/io io/io.config STDIN

# Cuando el Scheduler despache un pedido STDIN para un PID:
# Esperado en IO.log:
# [INFO] ## PID: 3 - Inicio de IO
# [INFO] ## PID: 3 - Ingrese 10 caracteres:
# (usuario escribe "hola mundo" y ENTER)
# [INFO] ## PID: 3 - Fin de IO
```

### Prueba manual STDOUT
```bash
./bin/io io/io.config STDOUT
# Esperado en IO.log cuando el Scheduler mande STDOUT con "Resultado: 42":
# [INFO] ## PID: 7 - Inicio de IO
# [INFO] ## PID: 7 - Resultado: 42
# [INFO] ## PID: 7 - Fin de IO
# Y en pantalla: "## PID: 7 - Resultado: 42"
```

### Prueba manual SLEEP
```bash
./bin/io io/io.config SLEEP
# Scheduler envía SLEEP de 2000 ms:
# Esperado en IO.log:
# [INFO] ## PID: 5 - Inicio de IO
# (pausa de ~2 segundos)
# [INFO] ## PID: 5 - Fin de IO
```

### Métricas de éxito (alcanzadas)
- ✅ STDIN trunca el input si excede el tamaño pedido
- ✅ STDIN rellena con `'\0'` si el input es menor
- ✅ STDOUT imprime por pantalla Y en el log
- ✅ SLEEP duerme exactamente los ms pedidos (con margen del scheduler del SO)
- ✅ Todas las operaciones responden `OP_IO_FINALIZADA` con el PID
- ✅ IO valida que el pedido coincida con su tipo (defensivo)

---

## Checkpoint 3: Integración completa (20/06/2026) ⏳ PENDIENTE

### Objetivos
- [ ] Validar funcionamiento con ciclo completo CPU → Scheduler → IO → Scheduler
- [ ] Probar con múltiples instancias de IO del mismo tipo en paralelo
- [ ] Verificar comportamiento ante desconexión y reconexión del Scheduler
- [ ] Pruebas de estrés (muchos pedidos consecutivos)

### Entregables esperados
- IO funcionando sin cambios respecto al CP2 (la lógica ya está completa)
- Coordinación con Kernel Scheduler completada

---

## Tareas por Fase

### Fase 1: Setup Base ✅
- [x] Estructura de proyecto (`io/src/`)
- [x] Makefile adaptado al estilo cátedra
- [x] Lectura de config (`LOG_LEVEL`, IP/puerto del Scheduler)
- [x] Logger inicializado
- [x] Parseo del argv de tipo

### Fase 2: Red y comunicación ✅
- [x] Conexión al Kernel Scheduler
- [x] Handshake como `MODULO_IO`
- [x] Envío de identificación con el tipo (`OP_IDENTIFICACION`)
- [x] Bucle principal recibiendo pedidos (`OP_EJECUTAR_IO`)
- [x] Manejo de desconexión

### Fase 3: Operaciones ✅
- [x] Despacho por `tipo_io_enum`
- [x] `ejecutar_stdin`: lectura con truncado/relleno
- [x] `ejecutar_stdout`: impresión + log
- [x] `ejecutar_sleep`: usleep con conversión ms → μs
- [x] Respuesta `OP_IO_FINALIZADA` en cada caso

### Fase 4: Integración (en curso)
- [ ] Testing end-to-end con el resto del sistema
- [ ] Validación de logs contra los que exige el enunciado
- [ ] Documentación final

### Fase 5: Optimización (futuro)
- [ ] Performance testing con pedidos concurrentes desde varios Procesos
- [ ] Manejo de pedidos malformados

---

## Dependencias

### Para CP1
- ✅ `utils` (sockets, handshake, buffer)
- ✅ Kernel Scheduler aceptando handshake + `OP_IDENTIFICACION`

### Para CP2
- ✅ Protocolo `OP_EJECUTAR_IO` / `OP_IO_FINALIZADA` acordado con Kernel Scheduler
- ✅ Kernel Scheduler enviando pedidos correctamente serializados

### Para CP3
- ⏳ Kernel Scheduler con planificación completa (CP2 del Scheduler)
- ⏳ CPU generando syscalls que deriven en pedidos de IO

---

## Riesgos y Mitigaciones

### Riesgo: Desincronización del protocolo con Kernel Scheduler
**Impacto:** Pedidos de IO mal deserializados → crash o datos corruptos
**Mitigación:** Contrato documentado en `decisiones.md`, validación del opcode recibido, log de opcodes desconocidos

### Riesgo: STDIN bloqueante congela el Proceso Simulado
**Impacto:** Si el usuario no escribe nada, el Proceso queda bloqueado indefinidamente
**Mitigación:** Esto es comportamiento esperado (es la semántica de STDIN). Solución futura en CP3 sería timeout configurable.

### Riesgo: Pedido de tipo incorrecto
**Impacto:** Un STDIN recibiendo un pedido de STDOUT
**Mitigación:** Validación defensiva: si `pedido->tipo_io != tipo_io_enum`, se loguea y se responde `OP_IO_FINALIZADA` igualmente para no dejar bloqueado al Proceso

### Riesgo: Desconexión del Scheduler durante un pedido
**Impacto:** Pérdida del resultado del pedido en curso
**Mitigación:** Detectar `recibir_paquete` retornando NULL y terminar limpiamente

### Riesgo: Typo en nombre de archivo (`operaciones_Io.c` vs `operaciones_io.c`)
**Impacto:** El Makefile busca con I mayúscula; archivos nuevos con I minúscula no se compilan
**Mitigación:** Mantener consistencia en el nombre con el `.h` correspondiente (`operaciones_io.h`)

---

## Diferencias con SWAP / Memory Stick

| Aspecto | IO | SWAP | Memory Stick |
|---|---|---|---|
| **Interactúa con** | Usuario (teclado/pantalla) + Timer | Archivo en disco | Heap malloc |
| **Estado interno** | Ninguno | Archivo persistente | RAM in-memory |
| **Concurrencia** | Single-thread | Single-thread | Multi-thread |
| **Ciclo típico** | Recibir pedido → ejecutar → responder | Idem | Idem (multi) |
| **Tipo por parámetro** | Sí (STDIN/STDOUT/SLEEP) | No | No |
| **Logs obligatorios específicos** | 5 logs | 2 logs | 2 logs |

---

## Notas generales

- **Simplicidad:** IO es el módulo más simple del sistema (pocas operaciones, sin estado persistente)
- **Principio de diseño:** `main.c` mantiene solo orquestación; toda lógica vive en archivos específicos por característica
- **Logs:** Los 5 logs obligatorios del enunciado están cableados exactos.
- **Convención de nombres:** todos los archivos y headers en snake_case minúsculas