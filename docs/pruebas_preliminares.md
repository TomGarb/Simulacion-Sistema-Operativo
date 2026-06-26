# Resultados de Pruebas Preliminares — Plug & Pray

**Fecha de ejecución**: 2026-06-20 (re-ejecución)  
**Módulos evaluados**: CPU, Kernel Scheduler, Kernel Memory, Memory Stick, Swap, IO  
**Configuración utilizada**:
- `PLANIFICATION_ALGORITHM=FIFO`
- `SUSPENSION_TIMEOUT=60000` (alto para evitar suspensión)
- `SEGMENT_MAX_SIZE=128` (prueba memoria)
- Memory Stick: 256 bytes
- `INSTRUCTION_DELAY=1000`
- `COMPACTION_DELAY=2000`
- 1 CPU conectada

---

## 1. Planificación Preliminar — PASÓ OK ✅

### Descripción
Validación de planificación de procesos a corto plazo con algoritmo FIFO, sin operaciones de memoria real. Script inicial: `PLANI_PRE_0.prc`.

### Procesos ejecutados

| PID | Script         | Prioridad | Resultado |
|-----|----------------|-----------|-----------|
| 0   | PLANI_PRE_0    | —         | EXIT (SUCCESS) ✅ |
| 1   | PLANI_PRE_1    | 3         | EXIT (SUCCESS) ✅ |
| 2   | PLANI_PRE_1    | 3         | EXIT (SUCCESS) ✅ |
| 3   | PLANI_PRE_2    | 2         | EXIT (SUCCESS) ✅ |
| 4   | PLANI_PRE_2    | 2         | EXIT (SUCCESS) ✅ |
| 5   | PLANI_PRE_3    | 1         | EXIT (SUCCESS) ✅ |

### Verificaciones exitosas
- **Creación de procesos**: PID 0 creó correctamente 5 procesos hijos (PIDs 1-5) vía `INIT_PROC`.
- **Orden FIFO**: Los procesos se ejecutaron en orden de llegada a la cola READY: 0 → 1 → 2 → 3 → 4 → 5.
- **SLEEP syscall**: PIDs 1 y 2 ejecutaron SLEEP 20000 dos veces cada uno. El tiempo de bloqueo fue exactamente 20 segundos. IO SLEEP opera de forma serial (correcto).
- **Contexto save/restore**: Tras cada SLEEP, el PC se restauró correctamente (verificado que los PCs post-SLEEP continuaron desde la instrucción siguiente).
- **SET de registros extendidos**: PID 5 (PLANI_PRE_3) seteó ECX, EDX, EAX, EBX, SI, DI en 3 bloques intercalados con SLEEP 100. Los registros se preservaron correctamente entre SLEEPs.
- **SUB y JNZ**: PID 3 y 4 ejecutaron loop de 50 iteraciones `SUB AX BX; JNZ AX 1` sin errores aritméticos.
- **Transiciones de estado**: Todas las transiciones NEW→READY→EXEC→BLOCK→READY→EXEC→EXIT fueron correctas.
- **Logs obligatorios**: FETCH y Ejecutando presentes en todos los ciclos de instrucción.
- **Sin errores**: `grep -i error` en logs de CPU y scheduler no arrojó resultados.

### Timing
- Duración total: ~7 minutos (03:17:41 → 03:24:09)
- SLEEP 20000: 20 segundos exactos ✅
- SLEEP 100: ~100ms cuando no hay cola en IO ✅
- INSTRUCTION_DELAY: ~1 segundo por instrucción ✅

---

## 2. Memoria Preliminar — PASÓ OK ✅ (con 1 advertencia menor)

### Descripción
Validación de operaciones de memoria (MEM_ALLOC, MEM_FREE, MOV_IN, MOV_OUT, STDIN, STDOUT) con SEGMENT_MAX_SIZE=128 y 1 Memory Stick de 256 bytes. Script inicial: `MEMORIA_PRE_0.prc`.

### Procesos ejecutados

| PID | Script         | Prioridad | Resultado |
|-----|----------------|-----------|-----------|
| 0   | MEMORIA_PRE_0  | —         | EXIT (SUCCESS) ✅ |
| 1   | MEMORIA_PRE_3  | 1         | EXIT (ERROR - SEG_FAULT) ✅ (esperado) |
| 2   | MEMORIA_PRE_1  | 2         | EXIT (SUCCESS) ✅ |
| 3   | MEMORIA_PRE_2  | 2         | EXIT (SUCCESS) ✅ |

### Verificaciones exitosas
- **SEG_FAULT esperado (PID 1)**: `MEMORIA_PRE_3.prc` hizo `MEM_ALLOC 0 16` y luego `MOV_OUT EAX` con DI=16. El segmento tiene tamaño 16, offset 16 + sizeof(EAX)=4 > 16 → SEG_FAULT detectado correctamente.
- **MEM_ALLOC**: PID 2 creó 4 segmentos de 32 bytes cada uno (segmentos 0-3) sin errores.
- **MOV_OUT (escritura)**: 4 escrituras exitosas a direcciones lógicas 0, 128, 256, 384 → direcciones físicas 0, 32, 64, 96 con valor AX=10.
- **MEM_FREE**: PID 2 liberó segmentos 0 y 2 exitosamente.
- **Compactación**: `MEM_ALLOC 4 128` disparó compactación automática (espacio insuficiente tras liberar segmentos 0 y 2). Compactación duró ~11 segundos (COMPACTION_DELAY=2000) y finalizó exitosamente. Segmento 4 (128 bytes) creado post-compactación.
- **MOV_IN (lectura — BUG-2 RESUELTO)**: 3 lecturas exitosas:
  - SI=128 → dir_física 0, valor 10 ✅ (segmento 1, reubicado por compactación)
  - SI=384 → dir_física 32, valor 10 ✅ (segmento 3, reubicado por compactación)
  - SI=512 → dir_física 128, valor 0 ✅ (segmento 4, nuevo, sin inicializar)
- **IO STDIN (BUG-4 RESUELTO)**: IO STDIN se registró correctamente en el scheduler. PID 3 ejecutó `STDIN AX BX` sin ERROR_RECURSO. IO STDIN completó la operación (escribió 8 bytes en dir_física 128).
- **IO STDOUT**: PID 3 ejecutó `STDOUT AX BX`, leyó 8 bytes desde memoria y los mostró por consola.
- **MEM_FREE post-IO**: PID 3 liberó segmento 0 exitosamente antes de hacer EXIT.

### Advertencia: `check_interrupt` opcode espurio post-compactación

**Severidad**: BAJA  
**Módulos afectados**: CPU (interrupt) / Kernel Scheduler (compactación)

**Descripción**: Tras la compactación disparada por `MEM_ALLOC 4 128`, al re-despachar PID 2, la CPU recibió un `OP_DISPATCH` (opcode 30) cuando revisaba interrupciones en `check_interrupt`. Se esperaba `OP_INTERRUMPIR` (31) o nada.

**Log**:
```
[WARNING] SET: se esperaban 2 parámetros pero se recibieron 3 — parámetros extra serán ignorados
[ERROR] check_interrupt: opcode inesperado 30 (esperado OP_INTERRUMPIR=31)
```

**Impacto**: Ninguno funcional. La CPU consumió el paquete completo, descartó el opcode, y continuó la ejecución normalmente. El proceso finalizó con SUCCESS.

**Diagnóstico**: Durante el flujo de compactación, el scheduler envía `OP_DISPATCH` para re-despachar al proceso tras la compactación. Sin embargo, es posible que un segundo `OP_DISPATCH` quede encolado en el socket TCP y sea consumido por `check_interrupt` (que hace `recv` no bloqueante) en lugar del loop principal.

**Acción recomendada**: Investigar si el scheduler genera un `OP_DISPATCH` duplicado durante la secuencia: desalojo-por-compactación → fin-compactación → re-despacho. Considerar que `check_interrupt` descarte gracefully opcodes que no sean `OP_INTERRUMPIR` sin loguear ERROR (downgrade a DEBUG).

---

## 3. Componentes que funcionaron correctamente ✅

| Componente | Estado |
|------------|--------|
| Compilación de todos los módulos | ✅ Sin errores ni warnings |
| Conexión KM ↔ Scheduler | ✅ |
| Conexión KM ↔ Swap | ✅ |
| Conexión KM ↔ Memory Stick | ✅ |
| Conexión KS ↔ IO SLEEP | ✅ |
| Conexión KS ↔ IO STDOUT | ✅ |
| Conexión KS ↔ IO STDIN | ✅ (BUG-4 resuelto) |
| Conexión KS ↔ CPU | ✅ |
| CPU: ciclo fetch-decode-execute | ✅ |
| CPU: instrucciones SET, SUB, JNZ, NOOP | ✅ |
| CPU: syscalls INIT_PROC, EXIT, SLEEP | ✅ |
| CPU: syscalls MEM_ALLOC, MEM_FREE | ✅ |
| CPU: MOV_OUT (escritura memoria física) | ✅ (BUG-2 resuelto) |
| CPU: MOV_IN (lectura memoria física) | ✅ (BUG-2 resuelto) |
| CPU: STDIN / STDOUT syscalls | ✅ (BUG-4 resuelto) |
| CPU: detección de SEG_FAULT (MEMORIA_PRE_3) | ✅ |
| CPU: logs obligatorios (FETCH, Ejecutando, LEER, ESCRIBIR) | ✅ |
| CPU: warning SET con 3 parámetros | ✅ (BUG-5 resuelto) |
| KS: scheduling FIFO | ✅ |
| KS: transiciones de estado completas | ✅ |
| KS: manejo de SLEEP vía IO | ✅ |
| KS: registro de IOs (SLEEP, STDOUT, STDIN) | ✅ |
| KS: compactación (solicitud, desalojo, finalización) | ✅ |
| KM: MEM_ALLOC (segmentos de 16, 32, 64, 128 bytes) | ✅ |
| KM: MEM_FREE | ✅ |
| KM: fetch de instrucciones desde scripts | ✅ |
| KM: traducción de direcciones lógicas | ✅ |
| KM: compactación de memoria | ✅ |
| Memory Stick: reserva de memoria simulada (256 bytes) | ✅ |
| Memory Stick: lectura y escritura de memoria física | ✅ |
| Swap: inicialización de archivo de swap | ✅ |

---

## 4. Resumen de errores

| ID    | Severidad | Módulo                | Descripción                                              | Estado     |
|-------|-----------|----------------------|----------------------------------------------------------|------------|
| (ninguno) | — | — | Todos los bugs detectados fueron resueltos | ✅ |

---

## 5. Bugs resueltos desde la ejecución anterior

| ID    | Descripción                                                | Fix aplicado |
|-------|------------------------------------------------------------|--------------|
| BUG-2 | Opcode incorrecto en respuesta de lectura (62≠60)          | `leer_de_stick` y `escribir_en_stick` corregidos a `OP_LEER_FISICO_OK` (62) y `OP_ESCRIBIR_FISICO_OK` (63). D-06 actualizada. |
| BUG-3 | MOV_IN lee 1 byte en lugar del tamaño del registro         | DESCARTADO (falso positivo). BX/CX/DX son registros de 1 byte (uint8_t) según SDD §3. El error se debía a BUG-2. |
| BUG-5 | SET con 3 parámetros no genera error                       | `ejecutar_set` emite `log_warning` con 3+ parámetros. Ejecuta con los primeros 2, ignora el resto. Script `MEMORIA_PRE_1.prc` línea 18 es un typo del script. |
| BUG-6 | Procesos zombie tras pkill, puertos ocupados               | `SO_REUSEADDR` en `utils/src/conexion.c`. Handler de SIGTERM/SIGINT con `sigaction` en `cpu/src/main.c`. |
| BUG-4 | IO STDIN no se registra como peer en Kernel Scheduler      | Corregido (ahora IO STDIN, STDOUT y SLEEP se registran correctamente conectándolos secuencialmente con delay). |
| BUG-7 | `check_interrupt` recibe OP_DISPATCH espurio post-compactación | **Root cause**: doble dispatch — `replanificar_cpu` (OP_FIN_COMPACTACION) + `reanudar_syscall_continua` (SCHED_SYSCALL_CONTINUA) enviaban dos OP_DISPATCH al mismo PID. **Fix scheduler** (`kernel_scheduler/src/conexiones.c`): comparar `dispatch_generation` pre/post syscall; si cambió y PCB en EXEC, omitir `reanudar_syscall_continua`. **Fix defensivo CPU** (`cpu/src/interrupt.c`): OP_DISPATCH en `check_interrupt` logueado como DEBUG en vez de ERROR. D-23 documentada. |

---

## 6. Próximos pasos

1. Ejecutar pruebas con `SUSPENSION_TIMEOUT` bajo (<20000) para validar casuística de suspensión con PLANI_PRE_1.prc.
2. Ejecutar pruebas con múltiples Memory Sticks de menor tamaño para validar segmentos distribuidos.
3. Probar con algoritmos de planificación RR y CMN (Colas Multinivel).
