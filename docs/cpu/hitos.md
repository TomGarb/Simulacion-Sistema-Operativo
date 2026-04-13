# Registro de hitos — CPU

## Checkpoint 1 — Conexión inicial (18/04/2026)
- [x] Setup del módulo: estructura de carpetas, Makefile, inclusión de `so-commons-library`
- [x] Lectura de config: parsear `LOG_LEVEL` e identificador usando commons
- [x] Socket al Scheduler: conectar como cliente al Kernel Scheduler con handshake
- [x] Socket al Memory: conectar como cliente al Kernel Memory con handshake
- [ ] Socket a Memory Sticks: conectar a los sticks disponibles al arranque
- [x] Logs de conexión: log INFO `## CPU <ID> Conectada` al finalizar ambas conexiones

## Checkpoint 2 — CPU sin memoria real (23/05/2026)
- [ ] Fetch: solicitar instrucción al Kernel Memory por PID + PC
- [ ] Parser de instrucciones: decodificar opcode y parámetros de todas las instrucciones
- [ ] Execute: instrucciones locales (`NOOP`, `SET`, `SUM`, `SUB`, `JNZ`)
- [ ] Execute: syscalls (detectar y reportar al Scheduler)
- [ ] Check Interrupt: detectar y procesar interrupciones del Scheduler
- [ ] Gestión de contexto: guardar/restaurar registros con Kernel Memory (mock)
- [ ] Logs obligatorios: Fetch, instrucción ejecutada, interrupción recibida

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
