# Registro de decisiones de diseño — CPU

## Formato de entrada
** Solo registrar decisiones 'A definir' (El enunciado indica QUÉ hacer pero no CÓMO. El grupo debe tomar decisiones de diseño y defenderlas en el coloquio.)** 
- **ID**: D-XX
- **Fecha**: DD-MM-YYYY
- **Decisión**: descripción clara de qué se decidió
- **Justificación**: por qué se tomó esta decisión
- **Impacto**: qué módulos o funciones afecta
- **Estado**: Activa / Revisada / Descartada

---

## Decisiones

### D-07 — Naming de archivos de log y config por instancia
- **Fecha**: 13-04-2026
- **Decisión**: Archivo de log: `cpu_<ID>.log`. Módulo en logger: `cpu_<ID>`. Config: `cpu_<ID>.config` (convención de deploy, no impuesta por el código).
- **Justificación**: Consistencia con el patrón usado en el módulo IO. Permite correr múltiples instancias sin conflictos de archivo.
- **Impacto**: `main.c`, scripts de deploy.
- **Estado**: Activa

---

### D-10 — Orden de conexión y manejo de errores al arranque
- **Fecha**: 13-04-2026
- **Decisión**: La CPU se conecta primero al Kernel Scheduler y luego al Kernel Memory. Si cualquiera de las dos conexiones falla (`conectar_a_servidor` devuelve -1 o el handshake falla), la CPU registra el error y termina con `EXIT_FAILURE`. No hay lógica de reintentos en Checkpoint 1; los reintentos se implementarán en un hito posterior si el enunciado los requiere.
- **Justificación**: El Scheduler es quien despacha PIDs; sin conexión al Scheduler la CPU no puede operar. El Memory se necesita para fetch e instrucciones. Orden simple y fácil de depurar en coloquio.
- **Impacto**: `conexiones.c`, `main.c`.
- **Estado**: Activa

---

### D-11 — Estrategia de descubrimiento de Memory Sticks al arranque
- **Fecha**: 14-04-2026
- **Decisión**: La CPU solicita la lista de sticks disponibles a Kernel Memory mediante un nuevo opcode `OP_OBTENER_STICKS` (53). Kernel Memory responde con `OP_LISTA_STICKS` (54) que contiene, para cada stick conectado: `stick_id` (uint32_t), `tamanio` (uint32_t), `ip` (string length-prefixed), `puerto` (string length-prefixed). La CPU calcula la `base_global` de forma local acumulando tamaños en orden de `stick_id`. Si la conexión a un stick individual falla, se registra `log_error` y se omite ese stick (no fatal), ya que las operaciones MOV_IN/MOV_OUT/COPY_MEM que requieren sticks no se ejecutan en Checkpoint 1. Si la respuesta de Kernel Memory no llega (`recibir_paquete` devuelve NULL), sí es fatal (EXIT_FAILURE) porque indica que Kernel Memory está caído.
- **Justificación**: El SDD §2.3 da como opción explícita "el Kernel Memory informa al CPU en el arranque". Esta variante (pull al arranque) evita complejidad de push asíncrono y es extensible al hot-plug (Checkpoint 3) con el mismo mecanismo. El SDD también indica que la CPU debe mantener un mapa de sticks conocidos (`docs/planificacion-tp/modulos/cpu.md` §Modelo interno mínimo). No usar IPs en config fija permite múltiples sticks sin modificar configuración de CPU.
- **Impacto**: `conexiones.c`, `globals.c`, `globals.h`, `utils/src/conexion.h`, Kernel Memory (debe implementar handler de `OP_OBTENER_STICKS`).
- **Estado**: Activa

---

### D-01-parcial — Identificación de módulo en el handshake (Checkpoint 1)
- **Fecha**: 13-04-2026
- **Decisión**: El handshake usa `handshake_enviar(fd, MODULO_CPU)` que envía el tipo de módulo (`uint32_t = 3`). El cpu_id (`argv[2]`) es solo para naming del log; no se envía en el handshake del Checkpoint 1. La forma en que el Scheduler y Memory distinguen múltiples instancias de CPU es una decisión pendiente de coordinación con esos equipos (ver D-01 completo a definir en Check 2).
- **Justificación**: El helper `handshake_enviar` de utils solo admite `t_modulo`. No se modifica utils en este checkpoint para no romper otros módulos.
- **Impacto**: `conexiones.c`, Kernel Scheduler, Kernel Memory.
- **Estado**: Activa (Checkpoint 1). El registro con `cpu_id` se implementará en Check 2 como mensaje post-handshake separado (`OP_REGISTRO_CPU`), sin modificar `handshake_enviar` de utils. Esto no bloquea el bucle de dispatch: la CPU puede quedar esperando `OP_DISPATCH` en `fd_scheduler` sin haber enviado el `cpu_id` todavía.
