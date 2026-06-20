# Registro de hitos — CPU

## Checkpoint 1 — Conexión inicial (18/04/2026)
- [x] Setup del módulo: estructura de carpetas, Makefile, inclusión de `so-commons-library` — archivo de log `cpu_<ID>.log` creado vía `inicializar_globals(argv[2])` (D-07)
- [x] Lectura de config: parsear `LOG_LEVEL` e identificador usando commons
- [x] Socket al Scheduler: conectar como cliente al Kernel Scheduler con handshake
- [x] Socket al Memory: conectar como cliente al Kernel Memory con handshake
- [x] Socket a Memory Sticks: conectar a los sticks disponibles al arranque
- [x] Logs de conexión: log INFO `## CPU <ID> Conectada` al finalizar ambas conexiones

## Checkpoint 2 — CPU sin memoria real (23/05/2026)

> **Dependencia bloqueante B-1:** Kernel Scheduler es stub. No envía `OP_DISPATCH`.
> El bucle de la CPU puede codificarse pero no puede verificarse end-to-end hasta que el Scheduler implemente el dispatch.
> Contrato de `dispatch(pid)` en `docs/planificacion-tp/contratos-integracion.md §Kernel Scheduler -> CPU`.

- [x] Bucle bloqueante: `recibir_paquete(fd_scheduler)` + manejar `OP_DISPATCH` → extraer PID (stub: ciclo de instrucción pendiente Check 2)
- [x] Definir `t_segmento` y `t_cpu_context` con todos los registros y tabla de segmentos (D-04,D-05)
- [x] Fetch: solicitar instrucción al Kernel Memory por PID + PC (D-12; cableado en `main.c` con PC desde contexto tras D-19)
- [x] Parser de instrucciones: decodificar opcode y parámetros de todas las instrucciones (D-13; dispatch table con stubs, cableado en `main.c`)
- [x] Execute: instrucciones locales (`NOOP`, `SET`, `SUM`, `SUB`, `JNZ`) (D-09, D-15)
- [x] Execute: syscalls (serializar `OP_SYSCALL` y enviar al Scheduler) (D-14)
- [x] Check Interrupt: detectar y procesar interrupciones del Scheduler (D-02, D-16; `interrupt.c`)
      — Verificación 2026-04-21: ubicación en el ciclo OK (post-Execute, post-PC+=1, pre-Fetch siguiente). Firma y flujo cumplen SDD §4.4. Short-circuit si `debe_devolver_control` ya es true: correcto (no drena interrupciones de otros PIDs).
      - [x] CI-NOTA-1: discriminar `EAGAIN/EWOULDBLOCK` del resto de errores en `recv` inicial (`interrupt.c`). `log_error` si `bytes == 0` (FIN) o si `errno` no es would-block; sin log en would-block.
      - [x] CI-NOTA-2: si falla `recv` de tamaño o payload tras consumir el opcode (o opcode parcial / FIN / error duro en el primer `recv`), se cierra el socket y `fd_scheduler = -1`; `main` corta el ciclo interno con `fd_scheduler >= 0` y evita `close(-1)` al salir.
      - [x] CI-NOTA-3: `actualizar_contexto(current_pid, contexto)` antes de `OP_PROCESO_DESALOJADO` en `check_interrupt` (`interrupt.c`; firma extendida con `t_cpu_context *`).
- [x] Gestión de contexto: guardar/restaurar registros con Kernel Memory
      — `OP_ACTUALIZAR_CONTEXTO` en syscalls, `EXIT`, `check_interrupt` (CI-NOTA-3). `obtener_contexto(pid)` al `OP_DISPATCH` (`memoria_contexto.c` + `main.c`, D-19). Prueba: `cpu/tests/test_pipeline.c` (`test_obtener_contexto`).
- [x] Logs obligatorios: Fetch, instrucción ejecutada, interrupción recibida (SDD §6, `LOG_LEVEL_INFO`)
      — Fetch: `fetch.c`; Ejecutando: `cpu_log_instruccion_ejecutada` (`execute.c`) + stubs `decode.c`; Interrupción: `interrupt.c`

## Checkpoint 3 — CPU completa + MMU (20/06/2026)
- [x] MMU: fórmulas de traducción (`num_segmento` y `desplazamiento`)
- [x] MMU: verificación SEG_FAULT
- [x] MOV_IN / MOV_OUT: lectura y escritura en Memory Stick via MMU
- [x] COPY_MEM: copia entre direcciones via MMU, posiblemente multi-stick
- [x] Split multi-stick: dividir operaciones que abarquen más de un Memory Stick
- [x] Hot-plug de Memory Sticks: detectar y conectar nuevos sticks sin reiniciar
- [x] Log de lectura/escritura física

## Bugfixes — Pruebas Preliminares (20/06/2026)
- [x] BUG-2: `leer_de_stick` y `escribir_en_stick` esperaban mismo opcode que el request en la response; corregido a `OP_LEER_FISICO_OK` (62) y `OP_ESCRIBIR_FISICO_OK` (63). D-06 actualizada.
- [x] BUG-3: DESCARTADO (falso positivo). BX/CX/DX son registros de 1 byte (uint8_t) según SDD §3. El error de lectura se debía a BUG-2, no al tamaño. `registro_tamanio` ya retorna el valor correcto.
- [x] BUG-5: `ejecutar_set` ahora emite `log_warning` cuando recibe más de 2 parámetros. Comportamiento: ejecuta con los primeros 2, ignora el resto. Script `MEMORIA_PRE_1.prc` línea 18 (`SET DI 512 AX`) es un typo del script, no un bug de ejecución.
- [x] BUG-4: `kernel_scheduler/src/conexiones.c`: (a) timeout de identificación IO subido de 150ms a 5000ms — el timeout original era insuficiente bajo carga y causaba que STDIN se registrara en bucket IO_UNKNOWN. (b) Si la identificación falla/timeout, la conexión se rechaza (`close`) en lugar de registrar como IO_UNKNOWN (que dejaba un peer inútil en bucket equivocado, causando ERROR_RECURSO en syscalls STDIN).
- [x] BUG-6: (a) `utils/src/conexion.c` cambiado `SO_REUSEPORT` → `SO_REUSEADDR` (evita múltiples binds simultáneos al mismo puerto). (b) `cpu/src/main.c`: handler de SIGTERM/SIGINT con `sigaction` para shutdown limpio (cierra sockets, libera recursos).

## Re-ejecución Pruebas Preliminares (20/06/2026)
- [x] Planificación Preliminar (PLANI_PRE_0..3): PASÓ OK — 6/6 PIDs SUCCESS, FIFO correcto, SLEEP exacto, logs sin errores
- [x] Memoria Preliminar (MEMORIA_PRE_0..3): PASÓ OK — 4/4 PIDs con resultado esperado (PID 1 SEG_FAULT esperado, resto SUCCESS)
- [x] Verificación BUG-2: MOV_IN/MOV_OUT funcionan correctamente con opcodes OP_LEER_FISICO_OK/OP_ESCRIBIR_FISICO_OK
- [x] Verificación BUG-4: IO STDIN se registra correctamente en el scheduler
- [x] Verificación compactación: MEM_ALLOC 4 128 disparó compactación, finalizó OK, segmento creado post-compactación
- [ ] BUG-7: `check_interrupt` recibe OP_DISPATCH espurio (opcode 30) post-compactación — severidad BAJA, no impacta ejecución

## Entrega Final
- [ ] Pruebas distribuidas: múltiples instancias de CPU en distintas VMs
- [ ] Scripts de deploy
- [ ] Pruebas de stress
- [ ] Revisión de logs obligatorios
- [ ] Investigar BUG-7: OP_DISPATCH duplicado durante flujo de compactación

---

## Log de completados
| Fecha      | Tarea                                        | Notas                                               |
|------------|----------------------------------------------|-----------------------------------------------------|
| 2026-04-13 | Setup del módulo (main.c base + config)      | main.c leía config y creaba logger                  |
| 2026-04-13 | Lectura de config (LOG_LEVEL + identificador)| Completado en iteración previa                      |
| 2026-04-13 | Socket al Scheduler (cliente + handshake)    | D-10 aplicada: falla → EXIT_FAILURE sin reintentos  |
| 2026-04-13 | Socket al Memory (cliente + handshake)       | D-10 aplicada: falla → EXIT_FAILURE sin reintentos  |
| 2026-04-13 | Log de conexión exitosa `## CPU <ID> Conectada` | Emitido en main.c tras conectar_scheduler() + conectar_memory() |
| 2026-04-13 | Archivo de log `cpu_<ID>.log` por identificador | Implementado en globals.c via logger_crear; D-07 activa |
| 2026-04-13 | Bucle bloqueante esperando OP_DISPATCH           | main.c — bloquea en recv(); ciclo instrucción: TODO Check 2 |
| 2026-04-14 | Socket a Memory Sticks: conectar al arranque    | D-11: CPU consulta OP_OBTENER_STICKS a Kernel Memory; lista_sticks en globals |
| 2026-04-18 | `t_segmento` y `t_cpu_context` (contexto.h/c)  | D-04 + D-05: registros ESPECIFICADOS + tabla_segmentos como t_list*          |
| 2026-04-20 | Fetch: `fetch_instruccion(pid, pc)` + log INFO | D-12: OP_OBTENER_INSTRUCCION en request/response; integrado en main.c con PC=0 |
| 2026-04-20 | Decode + dispatch table (`decode.h/c`)          | D-13: `t_opcode`, `t_instruccion`, `ejecutores[OPCODE_COUNT]` con stubs; cableado en main.c tras fetch |
| 2026-04-21 | Execute locales (NOOP, SET, SUM, SUB, JNZ)      | D-09 (registros) + D-15 (contexto global + flags); log INFO obligatorio en `execute.c`                  |
| 2026-04-21 | Execute syscalls (`OP_SYSCALL` al Scheduler)    | D-14: payload uniforme `{pid, tipo, cant_params, strings}`; EXIT como `SYSCALL_EXIT`; documentado en contratos |
| 2026-04-21 | Bucle interno Fetch→Decode→Execute→PC+=1        | En `main.c` dentro de `case OP_DISPATCH`; corta cuando syscall setea `debe_devolver_control`            |
| 2026-04-21 | Check Interrupt (`interrupt.c/h`)               | D-02: `MSG_DONTWAIT` sobre fd_scheduler al final de cada ciclo. D-16: OP_INTERRUMPIR/OP_PROCESO_DESALOJADO con `{pid, motivo}`. Log INFO "## Interrupción recibida"; descarte si PID no coincide. Dependencia: Scheduler debe enviar OP_INTERRUMPIR. |
| 2026-04-21 | Auditoría Check Interrupt vs enunciado          | Orden del ciclo F→D→E→CI verificado en `main.c` L63-95 (CI es última operación de la iteración; nunca en medio). Firma, MSG_DONTWAIT local, descarte por PID y log INFO: OK. Pendientes registrados como CI-NOTA-1 (discriminar EAGAIN), CI-NOTA-2 (desync de stream en recv corto), CI-NOTA-3 (actualizar_contexto) en el item Check Interrupt. |
| 2026-04-22 | PC+=1 si la instrucción no modificó PC (SDD §4) | Ya implementado en `main.c` (`pc_modificado` al inicio del ciclo; `PC+=1` tras Execute si `!pc_modificado`). Completado: escrituras a `PC` vía `registro_escribir` marcan `pc_modificado` (D-17) para `SET`/`SUM`/`SUB` con destino `PC`. |
| 2026-04-24 | INIT_PROC (validación 2 params + syscall); EXIT (`actualizar_contexto` + `OP_PROCESO_FINALIZADO` FIN_SUCCESS) | D-18; `memoria_contexto.c`; persistencia previa a `OP_SYSCALL` en `enviar_syscall`. |
| 2026-04-24 | CI-NOTA-1 (`interrupt.c`) | `recv` inicial: `bytes==0` → log_error (FIN); `EAGAIN`/`EWOULDBLOCK` → false silencioso; otro errno → log_error con `strerror`. |
| 2026-04-24 | CI-NOTA-2 (`interrupt.c` + `main.c`) | Tras opcode leído: fallo en size/payload → cierre + `fd_scheduler=-1`. Opcode parcial (1–3 B) o FIN/error duro en recv opcode → idem. Opcode inesperado con paquete completo → sin cierre. |
| 2026-04-24 | CI-NOTA-3 (`interrupt.c` + `interrupt.h` + `main.c`) | `actualizar_contexto` tras log de interrupción y antes de `OP_PROCESO_DESALOJADO`; `check_interrupt(..., t_cpu_context *)`. |
| 2026-04-24 | Pruebas automáticas `cpu/tests/test_pipeline.c` | `make test-run` en `cpu/`: decode, execute (SET), fetch (stub fork + `socketpair`), `check_interrupt` + descarte por PID (`select`). |
| 2026-04-24 | `obtener_contexto` al dispatch (D-19) | `memoria_contexto.c/h`, `main.c`; test `test_obtener_contexto`; contrato §CPU↔Kernel Memory. |
| 2026-05-09 | Logs obligatorios Check 2 (Fetch, Ejecutando, Interrupción) | SDD §6: formatos exactos en `fetch.c`, `cpu_log_instruccion_ejecutada` + stubs `decode.c`, `interrupt.c`. |
| 2026-05-27 | MMU: fórmulas de traducción (`mmu_translate`) | D-20: `segment_max_size` obtenido de `OP_LISTA_STICKS`; `mmu.h/c` implementa `num_segmento = dir_logica / segment_max_size`, `desplazamiento = dir_logica % segment_max_size`. |
| 2026-05-27 | Test suite Check 2 (31 tests en `test_pipeline.c`) | Decode (18 opcodes + vacío + inválido), registros (11 regs + truncación 1B + D-17 pc_modificado), execute locales (SET/SUM/SUB/JNZ/NOOP), syscalls (MUTEX_CREATE/SLEEP/EXIT/INIT_PROC params erróneos/STDOUT+STDIN), fetch, obtener_contexto, check_interrupt (match/descarte/sin datos), serialización actualizar_contexto, pipeline integrado (lineal + JNZ loop + syscall PC pre-incrementado). |
| 2026-05-27 | MMU: verificación SEG_FAULT (D-21) | `mmu_buscar_segmento`, `mmu_hay_segfault`, `mmu_notificar_segfault`, `mmu_validar_acceso` en `mmu.h/c`. `enviar_proceso_finalizado_segfault` en `memoria_contexto.h/c`. Usa `OP_PROCESO_FINALIZADO` + `FIN_SEG_FAULT`. PC no se incrementa ante fault. |
| 2026-06-01 | Split multi-stick (D-06) | `mmu_obtener_direccion_fisica`, `mmu_leer_fisico`, `mmu_escribir_fisico` en `mmu.h/c`. Helpers internos: `buscar_stick_por_direccion`, `leer_de_stick` (OP_LEER_FISICO), `escribir_en_stick` (OP_ESCRIBIR_FISICO). Algoritmo iterativo: para cada sub-rango calcula stick + dir_local + bytes disponibles y emite petición individual. |
| 2026-06-04 | MOV_IN / MOV_OUT: ejecutores completos (D-22) | `ejecutar_mov_in` y `ejecutar_mov_out` en `execute.c`; `registro_tamanio` en `contexto.h/c`; dispatch table actualizada en `decode.c`. Traducción lógica→física via `mmu_obtener_direccion_fisica`, lectura/escritura via `mmu_leer_fisico`/`mmu_escribir_fisico`. Log obligatorio SDD §6 (dirección física + valor) implementado en `LOG_LEVEL_INFO`. |
| 2026-06-04 | Log de lectura/escritura física (SDD §6) | Formato: `PID: <PID> - Acción: <LEER/ESCRIBIR> - Dirección Física: <DIR> - Valor: <VAL>`. Emitido al final de `ejecutar_mov_in` (LEER) y `ejecutar_mov_out` (ESCRIBIR). |
| 2026-06-04 | Fix compatibilidad CPU↔Memory Stick (post-pull cb69029) | `leer_de_stick`: valida `resp->buffer->size >= tamanio` antes de leer (MS envía buffer vacío en error). `escribir_en_stick`: lee `uint32_t resultado` del response y verifica `MEM_OK==0` (MS envía `MEM_OK`/`MEM_ERROR` como uint32_t, la CPU no lo leía). |
| 2026-06-04 | COPY_MEM: ejecutor completo | `ejecutar_copy_mem` en `execute.c`. Lee tamaño del registro parámetro; valida ambas traducciones (SI→origen, DI→destino) antes de I/O; lee `tamanio` bytes de origen y escribe en destino via `mmu_leer_fisico`/`mmu_escribir_fisico`. Emite logs LEER + ESCRIBIR (SDD §6). Buffer heap-allocated y liberado. Dispatch table actualizada. |
| 2026-06-09 | Tests Checkpoint 3 (17 nuevos) | `cpu/tests/test_pipeline.c`: 17 tests CP3 — MMU translate (6 casos), seg_max_size=0, buscar_segmento, hay_segfault (4 casos), validar_acceso (seg inexistente + excede límite + válido), obtener_dir_fisica, MOV_IN EAX + AX, MOV_OUT EBX, COPY_MEM ECX, split multi-stick LEER + ESCRIBIR, recibir_paquete_memory normal + hotplug intercalado, procesar_nuevo_stick fallido. Total suite: 48/48 OK. |
| 2026-06-09 | Hot-plug de Memory Sticks (D-03) | `OP_NUEVO_STICK` (55) en `utils/src/conexion.h`. CPU: `recibir_paquete_memory()` wrapper en `conexiones.c/h` que procesa notificaciones transparentemente; `procesar_nuevo_stick()` conecta al nuevo stick y agrega a `lista_sticks`; `espacio_fisico_total` global para base_global de nuevos sticks. Callers actualizados: `fetch.c`, `memoria_contexto.c`. KM: `notificar_sticks_nuevos()` en `handler_cpu.c` envía `OP_NUEVO_STICK` por cada stick nuevo antes de procesar cada request. |
| 2026-06-20 | BUG-2: fix opcodes response en `mmu.c` | `leer_de_stick` ahora espera `OP_LEER_FISICO_OK` (62); `escribir_en_stick` espera `OP_ESCRIBIR_FISICO_OK` (63). D-06 actualizada en `decisiones.md`. |
| 2026-06-20 | Re-ejecución Pruebas Preliminares completa | Planificación OK (6/6), Memoria OK (4/4). BUGs 2-6 verificados como resueltos. BUG-7 nuevo detectado (OP_DISPATCH espurio post-compactación, severidad BAJA). |
| 2026-06-20 | BUG-7 resuelto: doble OP_DISPATCH post-compactación (D-23) | Root cause: `replanificar_cpu` en OP_FIN_COMPACTACION + `reanudar_syscall_continua` ambos enviaban OP_DISPATCH al mismo PID. Fix scheduler: comparar `dispatch_generation` pre/post syscall para detectar re-dispatch. Fix defensivo CPU: `check_interrupt` loguea OP_DISPATCH como DEBUG en vez de ERROR. Verificado con prueba MEMORIA_PRE_0 sin errores. |
