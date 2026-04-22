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
- [x] Fetch: solicitar instrucción al Kernel Memory por PID + PC (D-12; cableado en `main.c` con PC=0 inicial, pendiente `obtener_contexto`)
- [x] Parser de instrucciones: decodificar opcode y parámetros de todas las instrucciones (D-13; dispatch table con stubs, cableado en `main.c`)
- [x] Execute: instrucciones locales (`NOOP`, `SET`, `SUM`, `SUB`, `JNZ`) (D-09, D-15)
- [x] Execute: syscalls (serializar `OP_SYSCALL` y enviar al Scheduler) (D-14)
- [x] Check Interrupt: detectar y procesar interrupciones del Scheduler (D-02, D-16; `interrupt.c`)
      — Verificación 2026-04-21: ubicación en el ciclo OK (post-Execute, post-PC+=1, pre-Fetch siguiente). Firma y flujo cumplen SDD §4.4. Short-circuit si `debe_devolver_control` ya es true: correcto (no drena interrupciones de otros PIDs).
      - [ ] CI-NOTA-1: discriminar `EAGAIN/EWOULDBLOCK` del resto de errores en `recv` inicial (`interrupt.c` L23-27). Hoy `bytes <= 0` colapsa los tres casos (sin datos / error real / peer cerró FIN) en un `return false` silencioso. Agregar `log_error` para `errno != EAGAIN && errno != EWOULDBLOCK` y para `bytes == 0`.
      - [ ] CI-NOTA-2: desincronización del stream si `recv` del `size`/`payload` falla tras haber consumido el opcode (`interrupt.c` L36-57). Caso borde de desconexión; evaluar si corresponde cerrar el socket o marcarlo como inválido para evitar un paquete mal-formado tras reconexión.
      - [ ] CI-NOTA-3: `actualizar_contexto(pid_actual, contexto_actual)` pendiente antes de enviar `OP_PROCESO_DESALOJADO` (`interrupt.c` L88-93). Bloqueado por hito "Gestión de contexto".
- [ ] Gestión de contexto: guardar/restaurar registros con Kernel Memory (mock)
- [ ] Logs obligatorios: Fetch, instrucción ejecutada, interrupción recibida
      — Fetch ✓ (D-12); Instrucción ejecutada ✓ (en execute.c); Interrupción recibida ✓ (en interrupt.c)

## Checkpoint 3 — CPU completa + MMU (20/06/2026)
- [ ] MMU: fórmulas de traducción (`num_segmento` y `desplazamiento`)
- [ ] MMU: verificación SEG_FAULT
- [ ] MOV_IN / MOV_OUT: lectura y escritura en Memory Stick via MMU
- [ ] COPY_MEM: copia entre direcciones via MMU, posiblemente multi-stick
- [ ] Split multi-stick: dividir operaciones que abarquen más de un Memory Stick
- [ ] Hot-plug de Memory Sticks: detectar y conectar nuevos sticks sin reiniciar
- [ ] Log de lectura/escritura física

## Entrega Final
- [ ] Pruebas distribuidas: múltiples instancias de CPU en distintas VMs
- [ ] Scripts de deploy
- [ ] Pruebas de stress
- [ ] Revisión de logs obligatorios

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
| 2026-04-21 | Check Interrupt (`interrupt.c/h`)               | D-02: `MSG_DONTWAIT \| MSG_PEEK` sobre fd_scheduler al final de cada ciclo. D-16: OP_INTERRUMPIR/OP_PROCESO_DESALOJADO con `{pid, motivo}`. Log INFO "## Interrupción recibida"; descarte si PID no coincide. TODO: `actualizar_contexto` pendiente del hito de Gestión de contexto. Dependencia: Scheduler debe enviar OP_INTERRUMPIR. |
| 2026-04-21 | Auditoría Check Interrupt vs enunciado          | Orden del ciclo F→D→E→CI verificado en `main.c` L63-95 (CI es última operación de la iteración; nunca en medio). Firma, MSG_DONTWAIT local, descarte por PID y log INFO: OK. Pendientes registrados como CI-NOTA-1 (discriminar EAGAIN), CI-NOTA-2 (desync de stream en recv corto), CI-NOTA-3 (actualizar_contexto) en el item Check Interrupt. |
| 2026-04-22 | PC+=1 si la instrucción no modificó PC (SDD §4) | Ya implementado en `main.c` (`pc_modificado` al inicio del ciclo; `PC+=1` tras Execute si `!pc_modificado`). Completado: escrituras a `PC` vía `registro_escribir` marcan `pc_modificado` (D-17) para `SET`/`SUM`/`SUB` con destino `PC`. |
