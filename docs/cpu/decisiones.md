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

### D-04 — Estructura del contexto de ejecución (`t_cpu_context`)
- **Fecha**: 18-04-2026
- **Decisión**: El contexto de ejecución se representa como un `struct t_cpu_context` que agrupa los once registros especificados por el enunciado y un puntero a `t_list` con las entradas de la tabla de segmentos. Los nombres de campo son idénticos al nombre del registro en minúscula (`pc`, `ax`, `bx`, `cx`, `dx`, `eax`, `ebx`, `ecx`, `edx`, `si`, `di`). La lista de segmentos se llama `tabla_segmentos`.
- **Justificación**: Agrupar contexto + tabla en un solo struct facilita el paso de contexto como parámetro único en `actualizar_contexto` / `obtener_contexto` (contratos-integracion §CPU↔Kernel Memory) y su serialización en un único paquete. El SDD §3 recomienda explícitamente este enfoque.
- **Impacto**: `contexto.h`, `contexto.c`, serialización CPU↔Kernel Memory (Check 2), gestión de contexto en `main.c`.
- **Estado**: Activa

---

### D-05 — Representación interna de la tabla de segmentos
- **Fecha**: 18-04-2026
- **Decisión**: La tabla de segmentos dentro de `t_cpu_context` es una `t_list*` de punteros a `t_segmento`. Cada `t_segmento` contiene: `id` (uint32_t), `base` (uint32_t, dirección física de inicio), `limite` (uint32_t, tamaño del segmento en bytes). La lista es dinámica y no tiene tamaño fijo porque el número de segmentos por proceso varía durante la ejecución (MEM_ALLOC / MEM_FREE).
- **Justificación**: `t_list` de `so-commons-library` evita reimplementar estructuras dinámicas. El array fijo requeriría un tamaño máximo arbitrario o gestión manual de realloc. La lista es consistente con el modelo de Kernel Memory (segmentos se crean y destruyen en vida del proceso). La búsqueda por `id` es O(n) pero el número de segmentos activos es pequeño en las pruebas del TP. Si se requiere mayor performance, la decisión puede revisarse en Checkpoint 3.
- **Impacto**: `contexto.h`, `contexto.c`, serialización de tabla de segmentos en Check 2, MMU en Check 3.
- **Estado**: Activa

---

### D-13 — Parser de instrucciones y dispatch table
- **Fecha**: 20-04-2026
- **Decisión**:
  - **Parsing**: `decode_instruccion(const char *texto)` usa `string_split` de so-commons sobre una copia en heap del texto (previo `string_trim`). El primer token es el nombre del opcode y el resto son los parámetros. Los parámetros se guardan tal cual (strings sin interpretar) en `t_instruccion.parametros`. La conversión a número y la resolución de registros por nombre se difieren al momento de ejecutar la instrucción (cada ejecutor parsea lo que necesita). Un opcode desconocido se representa con `OPCODE_INVALIDO`.
  - **`t_opcode`**: enum propio del módulo CPU (distinto de `t_op_code` de utils, que identifica opcodes de socket) con una entrada por cada una de las 18 instrucciones del enunciado, más `OPCODE_COUNT` (sentinel para dimensionar la dispatch table) y `OPCODE_INVALIDO = -1`.
  - **`t_instruccion`**: `{t_opcode opcode, char **parametros, uint32_t cantidad_parametros}`. Los parámetros se liberan con `string_array_destroy` al destruir la instrucción.
  - **Dispatch table**: array estático `static ejecutor_t ejecutores[OPCODE_COUNT]` en `decode.c`, inicializado con designated-initializers (indexado por `t_opcode`). Consulta externa vía `obtener_ejecutor(op)` que devuelve el puntero a función correspondiente; si el opcode es inválido o el slot no tiene implementación, `obtener_ejecutor` devuelve un stub que logea warning y no-op. En el Checkpoint 2 todos los slots apuntan a stubs debug; las implementaciones reales se insertan en los hitos "Execute: instrucciones locales" y "Execute: syscalls".
  - **Firma del ejecutor**: `typedef void (*ejecutor_t)(t_instruccion *instr)`. El ejecutor accede al contexto de ejecución y las conexiones vía globals (una sola CPU ejecuta un único contexto a la vez; el contexto se hará global en el hito de gestión de contexto).
- **Justificación**:
  - El SDD §4.2 menciona `strtok`, `sscanf` y tabla de dispatch como opciones válidas. Elegimos `string_split` porque la propia cátedra recomienda so-commons y ofrece `string_array_destroy` simétrico, evitando fugas.
  - Diferir la interpretación de parámetros al ejecutor mantiene el parser simple y sin lógica ad-hoc por tipo (registros, literales, nombres de mutex, paths): cada ejecutor sabe qué esperar y cómo interpretarlo.
  - La dispatch table indexada por enum da lookup O(1) vs. una cadena de `if (strcmp...)` en execute; además hace trivial reemplazar un stub por la implementación real sin modificar el flujo de decode/execute.
  - Enum propio (`t_opcode`) evita mezclar el namespace de mensajes de red (`t_op_code`) con el namespace de instrucciones del pseudocódigo, que son conceptualmente ortogonales.
- **Impacto**: `cpu/src/decode.h`, `cpu/src/decode.c`, `cpu/src/main.c`. Todos los futuros ejecutores (Execute locales, Execute syscalls, MMU de MOV_IN/MOV_OUT/COPY_MEM) se conectan a través de esta dispatch table.
- **Estado**: Activa

---

### D-12 — Protocolo de `obtener_instruccion` (Fetch)
- **Fecha**: 20-04-2026
- **Decisión**: El Fetch se implementa con un request–response sobre el socket `fd_memory`.
  - **Request**: `OP_OBTENER_INSTRUCCION` (52). Payload: `uint32_t pid` seguido de `uint32_t pc`.
  - **Response**: Kernel Memory responde con el mismo opcode `OP_OBTENER_INSTRUCCION`. Payload: un único string length-prefixed (serializado con `buffer_agregar_string`, que antepone `uint32_t length` y luego `length` bytes sin `\0`). Representa el texto plano de la instrucción correspondiente al `pc` solicitado.
  - **Errores**: si `recibir_paquete` devuelve `NULL`, la CPU lo considera fatal (Kernel Memory caído → `EXIT_FAILURE`). Si el opcode recibido no es `OP_OBTENER_INSTRUCCION`, se logea `log_error` y también se aborta (protocolo violado). En Checkpoint 2 no se implementa un opcode de error específico desde Kernel Memory (ej. PC inválido): se asume que el Scheduler solo despacha PIDs con PC dentro del rango válido de su programa.
  - **Ownership**: el string devuelto se asigna en heap por `buffer_leer_string`; el llamador (CPU) es responsable de hacer `free`.
- **Justificación**: El SDD §4.1 especifica que el mensaje incluye PID + PC y que la respuesta es la instrucción en texto, pero no fija el formato binario. Usar el mismo opcode en request/response simplifica la correspondencia de mensajes porque `fd_memory` es un canal sincrónico dedicado a operaciones CPU↔Memory (no hay eventos asincrónicos multiplexados). Usar `buffer_agregar_string` evita inventar un formato custom y reutiliza los helpers de `utils`. El campo `pid` viaja explícito en el request (aunque Kernel Memory ya recibió el `cpu_id` en el handshake) para dejar el mensaje autocontenido, facilitar trazas y permitir que Kernel Memory use el PID como clave de búsqueda en sus tablas sin asumir asociación 1:1 con la CPU.
- **Impacto**: `cpu/src/fetch.c`, `cpu/src/fetch.h`, `docs/planificacion-tp/contratos-integracion.md`, Kernel Memory (debe implementar el handler de `OP_OBTENER_INSTRUCCION`).
- **Estado**: Activa

---

### D-09 — Resolución de registros por nombre
- **Fecha**: 21-04-2026
- **Decisión**: Se exponen dos helpers en `contexto.h/c`:
  - `bool registro_leer(t_cpu_context *ctx, const char *nombre, uint32_t *valor_out)`
  - `bool registro_escribir(t_cpu_context *ctx, const char *nombre, uint32_t valor)`
  Ambos usan una tabla interna `{nombre, offset, tamanio}` indexada por nombre. `registro_leer` extiende con cero los registros de 1 byte (AX/BX/CX/DX) a `uint32_t`. `registro_escribir` trunca a `uint8_t` cuando el registro es de 1 byte. Ambos devuelven `false` si el nombre no corresponde a un registro válido; en ese caso el ejecutor logea `log_error` y el proceso continúa (no es fatal para la CPU; el pseudocódigo con un registro inválido se considera un bug del programa de usuario). La comparación es **case-sensitive** (el pseudocódigo siempre usa mayúsculas según el enunciado).
- **Justificación**: Centralizar la resolución evita que cada ejecutor repita la cadena de `if/else` por nombre. El retorno booleano + `out-parameter` permite uniformar la interfaz independientemente del tamaño del registro (1 o 4 bytes) y evita proliferar funciones por tipo. La tabla por offset aprovecha el layout del struct `t_cpu_context` sin introducir casts inseguros (se usa `offsetof`).
- **Impacto**: `cpu/src/contexto.h`, `cpu/src/contexto.c`, todos los ejecutores de `SET`, `SUM`, `SUB`, `JNZ` y en el futuro `STDOUT`/`STDIN` (que resuelven registros indirectamente).
- **Estado**: Activa

---

### D-14 — Formato de OP_SYSCALL (CPU → Kernel Scheduler)
- **Fecha**: 21-04-2026
- **Decisión**: La CPU serializa cualquier syscall con un único opcode `OP_SYSCALL` (40) y el siguiente payload uniforme, independiente del tipo:
  - `uint32_t pid` — PID del proceso que ejecutó la syscall.
  - `uint32_t tipo_syscall` — valor del enum `t_tipo_syscall` definido en `cpu/src/execute.h` (ver tabla en `docs/planificacion-tp/contratos-integracion.md`).
  - `uint32_t cantidad_parametros` — número de parámetros que siguen.
  - Por cada parámetro: `{uint32_t length, length bytes}` via `buffer_agregar_string` (los parámetros viajan como strings sin interpretar, tal como los recibió el parser de `decode.c`; la conversión a numérico la hace el Scheduler según el `tipo_syscall`).

  La instrucción **EXIT** no usa `OP_SYSCALL` (ver **D-18**). El valor `SYSCALL_EXIT=9` permanece en el enum por compatibilidad de protocolo y documentación.

  Valores numéricos explícitos del enum `t_tipo_syscall` (no dependen del orden de `t_opcode`):
  | Constante | Valor | Parámetros esperados (strings) |
  |---|---|---|
  | `SYSCALL_MUTEX_CREATE` | 0 | `Nombre` |
  | `SYSCALL_MUTEX_LOCK`   | 1 | `Nombre` |
  | `SYSCALL_MUTEX_UNLOCK` | 2 | `Nombre` |
  | `SYSCALL_MEM_ALLOC`    | 3 | `IdSeg`, `Tamaño` |
  | `SYSCALL_MEM_FREE`     | 4 | `IdSeg` |
  | `SYSCALL_SLEEP`        | 5 | `Tiempo` (ms) |
  | `SYSCALL_STDOUT`       | 6 | `RegDir`, `RegTam` (nombres de registro, no valores) |
  | `SYSCALL_STDIN`        | 7 | `RegDir`, `RegTam` |
  | `SYSCALL_INIT_PROC`    | 8 | `Archivo`, `Prioridad` |
  | `SYSCALL_EXIT`         | 9 | reservado (no usado por la CPU para EXIT) |

  Antes de enviar `OP_SYSCALL`, la CPU persiste el contexto en Kernel Memory (`OP_ACTUALIZAR_CONTEXTO`) con el **PC ya incrementado** a la instrucción siguiente (coherente con reanudar tras atender la syscall). Ver **D-18** para el detalle de implementación compartida con `enviar_syscall` en `execute.c`.
- **Justificación**: Un único opcode + payload genérico simplifica el handler del Scheduler (un solo `switch` sobre `tipo_syscall`) y evita proliferar opcodes de red por cada variante. Pasar los parámetros como strings difiere la interpretación al Scheduler (que conoce el tipo), siendo consistente con D-13 (el parser de CPU no interpreta parámetros). Los valores numéricos explícitos desacoplan el protocolo de los números internos de `t_opcode`, permitiendo reordenar el enum de CPU sin romper compatibilidad. Para `STDOUT`/`STDIN`, **los nombres de registro** viajan (no los valores resueltos): el SDD §4.3.2 indica que "la CPU extrae la dirección lógica y el tamaño directamente de los registros indicados"; sin embargo, el contexto ya se habrá actualizado en Kernel Memory antes de la syscall (D-15), y el Scheduler puede pedírselos a Memory. **Para Checkpoint 2 se difiere esa resolución y se envían los nombres**; la alternativa (resolver en CPU y enviar los valores) se re-evaluará cuando se implemente STDIN/STDOUT end-to-end.
- **Impacto**: `cpu/src/execute.h`, `cpu/src/execute.c`, `cpu/src/memoria_contexto.c`, `docs/planificacion-tp/contratos-integracion.md`, Kernel Scheduler (handlers de `OP_SYSCALL`, `OP_PROCESO_FINALIZADO`).
- **Estado**: Activa (revisada 24-04-2026 — EXIT y persistencia previa a syscall)

---

### D-18 — INIT_PROC, EXIT y persistencia de contexto ante syscalls
- **Fecha**: 24-04-2026
- **Decisión**:
  - **INIT_PROC**: si `cantidad_parametros != 2`, se emite `log_error` y no se envía `OP_SYSCALL` (no se setea `debe_devolver_control`). Si hay dos parámetros, se envía `SYSCALL_INIT_PROC` con los strings `Archivo` y `Prioridad` tal cual el parser (SDD §4.3.2).
  - **EXIT**: se persiste el contexto con `OP_ACTUALIZAR_CONTEXTO` **sin** pre-incrementar el PC (el PC guardado es el de la línea `EXIT`). Luego la CPU envía `OP_PROCESO_FINALIZADO` con payload `{pid, FIN_SUCCESS}` (`FIN_SUCCESS = 0`, `t_motivo_finalizacion` en utils). Se setea `pc_modificado` y `debe_devolver_control` para salir del ciclo sin aplicar un segundo `PC+=1` en `main.c`.
  - **Resto de syscalls**: dentro de `enviar_syscall`, antes de armar `OP_SYSCALL`, se aplica el mismo criterio que el incremento post-Execute si `!pc_modificado`, se marca `pc_modificado`, y se llama a `actualizar_contexto` para cumplir SDD §4.3.2 y contratos §secuencia (“actualiza contexto en kernel_memory cada vez que devuelve el control por syscall”).
- **Justificación**: El contrato de integración §Motivos tipados exige `SUCCESS` como fin de proceso voluntario. `OP_PROCESO_FINALIZADO` transporta explícitamente ese motivo; el Scheduler puede distinguirlo de `FIN_EXIT` u otros sin sobrecargar el payload de `OP_SYSCALL`. La serialización de contexto replica el formato de `buffer_agregar_contexto` (utils) en `memoria_contexto.c` para no incluir `estructuras.h` junto a `contexto.h` (choque de `t_segmento`).
- **Impacto**: `cpu/src/execute.c`, `cpu/src/memoria_contexto.c`, `cpu/src/memoria_contexto.h`, Kernel Scheduler (debe aceptar `OP_PROCESO_FINALIZADO` tras `EXIT`), Kernel Memory (ya soporta `OP_ACTUALIZAR_CONTEXTO`).
- **Estado**: Activa

---

### D-19 — `obtener_contexto` al `OP_DISPATCH` (CPU → Kernel Memory)
- **Fecha**: 24-04-2026
- **Decisión**:
  - Tras leer `pid_actual` del `OP_DISPATCH`, la CPU llama a `obtener_contexto(pid_actual)` en `memoria_contexto.c`: envía `OP_OBTENER_CONTEXTO` (50) con payload `{uint32_t pid}`; espera respuesta con el **mismo opcode** y payload binario **idéntico** al wire de `actualizar_contexto` / `buffer_agregar_contexto` en utils (pid + PC + registros + `cant_seg` + por cada segmento `id`, `base`, tercer `uint32_t` almacenado como `limite` en `t_segmento` de la CPU).
  - Si `recibir_paquete` devuelve `NULL` o el opcode no es `OP_OBTENER_CONTEXTO`: `log_error` y `exit(EXIT_FAILURE)` (mismo criterio fatal que `fetch_instruccion`, D-12).
  - Si el `pid` en el payload difiere del pedido: `log_debug` y se usan los datos recibidos (Kernel Memory es autoridad del snapshot).
- **Justificación**: Cierra la restauración de contexto en el dispatch; deserialización espejo de `actualizar_contexto` sin incluir `estructuras.h` (D-18). Fallo fatal evita ejecutar con estado inconsistente ante Memory caído o protocolo roto.
- **Impacto**: `cpu/src/memoria_contexto.c`, `cpu/src/memoria_contexto.h`, `cpu/src/main.c`, `docs/planificacion-tp/contratos-integracion.md`, `cpu/tests/test_pipeline.c`.
- **Estado**: Activa

---

### D-15 — Contexto global de ejecución y flags de ciclo
- **Fecha**: 21-04-2026
- **Decisión**: Se agregan al módulo `globals` las siguientes variables globales, usadas durante la ejecución de un ciclo de instrucción:
  - `t_cpu_context *contexto_actual` — contexto del proceso que la CPU está ejecutando actualmente. NULL cuando no hay proceso cargado.
  - `uint32_t pid_actual` — PID del proceso en ejecución; mantenido separado porque `t_cpu_context` no lo incluye (D-04).
  - `bool pc_modificado` — flag que los ejecutores setean cuando modifican `PC` directamente (p. ej. `JNZ`), para que el bucle principal omita el incremento automático `PC += 1` (SDD §3 y §4).
  - `bool debe_devolver_control` — flag que los ejecutores de syscalls setean en `true` para que el bucle principal termine el ciclo y espere un nuevo `OP_DISPATCH` del Scheduler (SDD §4.3).

  D-13 ya anticipaba la globalización del contexto ("el contexto se hará global en el hito de gestión de contexto"). Esta decisión lo formaliza antes de tiempo porque los ejecutores lo requieren. La gestión de contexto con Kernel Memory usa `OP_OBTENER_CONTEXTO` al dispatch y `OP_ACTUALIZAR_CONTEXTO` al ceder control (D-19, D-18).

  **Revisión 24-04-2026:** el mock `contexto_crear()` en `OP_DISPATCH` fue reemplazado por `obtener_contexto(pid_actual)` (D-19).
- **Justificación**: Los ejecutores deben acceder al estado del proceso y sus efectos (modificación de PC, pedido de syscall) deben ser observables desde el bucle principal. La alternativa (pasar el contexto como parámetro y cambiar la firma del ejecutor a un struct de retorno) contradiría D-13, que fijó `typedef void (*ejecutor_t)(t_instruccion *)`. Globalizar es correcto porque **una sola CPU ejecuta un único proceso a la vez** (no hay concurrencia entre ejecutores); no introduce condiciones de carrera.
- **Impacto**: `cpu/src/globals.h`, `cpu/src/globals.c`, `cpu/src/main.c`, todos los ejecutores.
- **Estado**: Activa

---

### D-02 — Estrategia de detección de interrupciones (Check Interrupt)
- **Fecha**: 21-04-2026 (revisada 21-04-2026; recv inicial 24-04-2026 — CI-NOTA-1; cierre ante desync 24-04-2026 — CI-NOTA-2)
- **Decisión**: La CPU detecta interrupciones del Scheduler mediante un `recv` **no bloqueante** (`MSG_DONTWAIT`) sobre `fd_scheduler`, ejecutado al final de cada iteración del ciclo de instrucción (tras Fetch → Decode → Execute y el posible `PC += 1`). El flujo exacto es:
  1. `recv(fd_scheduler, &op, 4, MSG_DONTWAIT)` — no bloqueante. `retorno == 0` → `log_error` (peer FIN), `false`. `retorno < 0` y `errno` es `EAGAIN` o `EWOULDBLOCK` → no hay datos, `false` sin log. `retorno < 0` con otro `errno` → `log_error` con `strerror`, `false`.
  2. Si hay datos, leer `size` (4 bytes, `MSG_WAITALL`) y luego el payload (`MSG_WAITALL`). Si cualquiera de esos `recv` falla tras haber consumido el opcode (o el opcode vino incompleto con `MSG_DONTWAIT`), se **cierra** el socket del Scheduler y se asigna `fd_scheduler = -1` para no reutilizar un stream desalineado con `recibir_paquete` (CI-NOTA-2). `main.c` corta el ciclo interno con `fd_scheduler >= 0`.
  3. Validar opcode `OP_INTERRUMPIR`; cualquier otro logea `log_error` y retorna `false` **sin** cerrar el socket (el paquete leído era autocontenido y el stream sigue alineado).
  4. Leer `{pid, motivo}`. Si `pid != current_pid`, descartar con `log_debug` y retornar `false`.
  5. Si coincide: emitir `log_info "## Interrupción recibida"`, `actualizar_contexto(current_pid, contexto)` (CI-NOTA-3), enviar `OP_PROCESO_DESALOJADO {pid, motivo}`, retornar `true`.
  - **Firma**: `bool check_interrupt(int fd_kernel_scheduler, uint32_t current_pid, t_cpu_context *contexto)`. Recibe `fd` y `pid` como en la versión anterior; el puntero a contexto evita leer `contexto_actual` desde globals y permite testear la persistencia. `main.c` es el único responsable de setear `debe_devolver_control = true` al recibir `true`.
  - **No se usa `MSG_PEEK`**: se lee el opcode directamente con `MSG_DONTWAIT`, lo que simplifica el flujo (un solo recv no bloqueante) y evita la doble lectura que implicaba MSG_PEEK + `recibir_paquete`.
  - **El socket global `fd_scheduler` no se modifica a no-bloqueante**: el resto de las operaciones sobre ese socket (espera de `OP_DISPATCH` en el bucle externo) deben seguir siendo bloqueantes. Usar `MSG_DONTWAIT` por llamada en lugar de `fcntl(O_NONBLOCK)` garantiza esto.
  - **Motivos soportados** (enum `t_motivo_interrupcion` en `interrupt.h`, consistente con `docs/planificacion-tp/contratos-integracion.md §Motivos tipados`): `MOTIVO_FIN_QUANTUM=0`, `MOTIVO_DESALOJO_PRIORIDAD=1`, `MOTIVO_COMPACTACION=2`. La CPU no interpreta el motivo: lo reenvía tal cual en `OP_PROCESO_DESALOJADO`.
- **Justificación**: El SDD §4.4 exige que la detección **no bloquee el ciclo de instrucción**. `MSG_DONTWAIT` por llamada es preferible a `O_NONBLOCK` global (que rompería el `recv` bloqueante de `OP_DISPATCH`) y preferible a hilos (complejidad extra, sincronización, difícil de defender en coloquio). La firma con parámetros explícitos (`int fd`, `uint32_t pid`) es más limpia que acceder a globals dentro de la función, y permite que `main.c` sea el único responsable del estado del ciclo.
- **Impacto**: `cpu/src/interrupt.h`, `cpu/src/interrupt.c`, `cpu/src/main.c` (integración en el bucle), Kernel Scheduler (debe enviar `OP_INTERRUMPIR` con el formato definido en D-16 y recibir `OP_PROCESO_DESALOJADO`).
- **Estado**: Activa (CI-NOTA-1, CI-NOTA-2 y CI-NOTA-3 en `interrupt.c` + condición de bucle en `main.c`)

---

### D-16 — Formato de `OP_INTERRUMPIR` y `OP_PROCESO_DESALOJADO`
- **Fecha**: 21-04-2026
- **Decisión**:
  - **`OP_INTERRUMPIR`** (31) — Kernel Scheduler → CPU. Payload: `{uint32_t pid, uint32_t motivo}`. El `motivo` es un valor del enum `t_motivo_interrupcion` (ver D-02).
  - **`OP_PROCESO_DESALOJADO`** (41) — CPU → Kernel Scheduler. Payload: `{uint32_t pid, uint32_t motivo}`. La CPU reenvía el mismo `motivo` recibido en `OP_INTERRUMPIR`; no lo modifica ni lo traduce. El `pid` es el PID efectivamente desalojado (coincide con `pid_actual`; las interrupciones para PIDs distintos se descartan sin respuesta, D-02).
- **Justificación**: El enunciado y el SDD §4.4 especifican QUÉ información debe viajar (PID + motivo) pero no el formato binario. Usar `uint32_t` para el motivo en ambos sentidos simplifica el handshake con el Scheduler (un único enum compartido) y es consistente con D-14, donde los tipos de syscall también viajan como `uint32_t`. No incluir `origen` explícito porque el contexto del socket ya identifica al emisor. El `pid` se envía en la respuesta para que el Scheduler pueda validar la correspondencia con el dispatch previo (regla de contratos: "CPU que devuelve un pid distinto del que estaba ejecutando" es error reportable).
- **Impacto**: `cpu/src/interrupt.c`, `docs/planificacion-tp/contratos-integracion.md`, Kernel Scheduler (handlers de envío de `OP_INTERRUMPIR` y recepción de `OP_PROCESO_DESALOJADO`).
- **Estado**: Activa

---

### D-17 — `pc_modificado` al escribir el registro `PC` vía `registro_escribir`
- **Fecha**: 22-04-2026
- **Decisión**: En `registro_escribir`, si el nombre del registro es `"PC"`, se asigna `pc_modificado = true` (flag global D-15). `ejecutar_jnz` sigue seteando el flag explícitamente al tomar el salto.
- **Justificación**: El SDD §3 indica que si la instrucción modifica el PC se omite el incremento automático al final del ciclo. Las instrucciones `SET`, `SUM` y `SUB` delegan la escritura en `registro_escribir`; si el destino es `PC`, sin este marcado el bucle principal haría `PC+1` de más. Centralizar el flag en el helper evita omitir casos en ejecutores futuros que escriban `PC` por nombre.
- **Impacto**: `cpu/src/contexto.c` (incluye `globals.h` para el flag).
- **Estado**: Activa

---

### D-20 — Obtención de SEGMENT_MAX_SIZE desde Kernel Memory
- **Fecha**: 27-05-2026
- **Decisión**: La CPU obtiene `SEGMENT_MAX_SIZE` como primer campo (`uint32_t`) de la respuesta `OP_LISTA_STICKS` (54) que ya solicita al arranque (D-11). El payload actualizado de `OP_LISTA_STICKS` es: `{uint32_t segment_max_size, uint32_t cantidad, ...sticks}`. El valor se almacena en la global `segment_max_size` (`globals.h/c`) y es inmutable durante la ejecución de la CPU. `mmu_translate()` lo usa para calcular `num_segmento = dir_logica / segment_max_size` y `desplazamiento = dir_logica % segment_max_size`.
- **Justificación**: El SDD §5 especifica que `SEGMENT_MAX_SIZE` proviene del config de Kernel Memory, no de la CPU. Al incluirlo en `OP_LISTA_STICKS` se reutiliza el canal existente de "configuración de memoria al arranque" (D-11) sin agregar un opcode nuevo. El valor no cambia durante la ejecución (es de config), por lo que obtenerlo una vez al arranque es suficiente.
- **Impacto**: `cpu/src/globals.h/c`, `cpu/src/conexiones.c`, `cpu/src/mmu.h/c`, Kernel Memory (debe preponer `SEGMENT_MAX_SIZE` en respuesta de `OP_LISTA_STICKS`).
- **Estado**: Activa

---

### D-21 — Validación y notificación de SEG_FAULT
- **Fecha**: 27-05-2026
- **Decisión**:
  - **Validación**: la MMU expone `mmu_validar_acceso(dir_logica, tamanio)` como función de conveniencia que orquesta: (1) `mmu_translate` para obtener `num_segmento` y `desplazamiento`, (2) búsqueda del segmento en `contexto_actual->tabla_segmentos` por `id == num_segmento`, (3) chequeo `desplazamiento + tamanio > segmento->limite`. Si el segmento no se encuentra en la tabla, también se considera SEG_FAULT.
  - **Notificación al Kernel**: se reutiliza `OP_PROCESO_FINALIZADO` (42) con motivo `FIN_SEG_FAULT` (valor 1 de `t_motivo_finalizacion` en utils). El contexto se persiste con `actualizar_contexto` **sin** incrementar el PC (el PC queda apuntando a la instrucción que causó el fault, igual que EXIT). Se setean `pc_modificado = true` y `debe_devolver_control = true` para cortar el ciclo de instrucción.
  - **Building blocks**: `mmu_buscar_segmento(num_segmento, tabla_segmentos)` devuelve `t_segmento*` o NULL; `mmu_hay_segfault(desplazamiento, tamanio, segmento)` retorna `true` si hay violación de límite. Estas funciones reciben parámetros explícitos (sin globals) para facilitar testing. `mmu_notificar_segfault(dir_logica, tamanio)` centraliza la persistencia, notificación y flags.
  - **`OP_SEG_FAULT` (43)**: existe en `conexion.h` como opcode dedicado, pero se decide **no** usarlo en este momento. `OP_PROCESO_FINALIZADO` + `FIN_SEG_FAULT` es consistente con EXIT (`OP_PROCESO_FINALIZADO` + `FIN_SUCCESS`) y el Scheduler ya debe manejar `OP_PROCESO_FINALIZADO` con distintos motivos. Si el equipo del Scheduler prefiere `OP_SEG_FAULT`, se puede migrar cambiando solo `mmu_notificar_segfault` sin afectar los callers.
- **Justificación**: El SDD §5 y §5.1 especifican que la CPU debe detectar `desplazamiento + tamaño > límite` y devolver el proceso al Scheduler con motivo SEG_FAULT. Centralizar la lógica en la MMU (y no en cada executor) evita duplicación en los futuros `MOV_IN`, `MOV_OUT`, `COPY_MEM`, `STDOUT` y `STDIN`. No incluir `estructuras.h` en `mmu.c` (mismo criterio que D-18) requiere hardcodear `FIN_SEG_FAULT = 1` con comentario, o delegar a `memoria_contexto.c` que ya tiene el patrón.
- **Impacto**: `cpu/src/mmu.h/c`, `cpu/src/memoria_contexto.h/c`. Los ejecutores de instrucciones con MMU (hitos pendientes del Check 3) llamarán a `mmu_validar_acceso` antes de operar.
- **Estado**: Activa

---

### D-01-parcial — Identificación de módulo en el handshake (Checkpoint 1)
- **Fecha**: 13-04-2026
- **Decisión**: El handshake usa `handshake_enviar(fd, MODULO_CPU)` que envía el tipo de módulo (`uint32_t = 3`). El cpu_id (`argv[2]`) es solo para naming del log; no se envía en el handshake del Checkpoint 1. La forma en que el Scheduler y Memory distinguen múltiples instancias de CPU es una decisión pendiente de coordinación con esos equipos (ver D-01 completo a definir en Check 2).
- **Justificación**: El helper `handshake_enviar` de utils solo admite `t_modulo`. No se modifica utils en este checkpoint para no romper otros módulos.
- **Impacto**: `conexiones.c`, Kernel Scheduler, Kernel Memory.
- **Estado**: Activa (Checkpoint 1). El registro con `cpu_id` se implementará en Check 2 como mensaje post-handshake separado (`OP_REGISTRO_CPU`), sin modificar `handshake_enviar` de utils. Esto no bloquea el bucle de dispatch: la CPU puede quedar esperando `OP_DISPATCH` en `fd_scheduler` sin haber enviado el `cpu_id` todavía.

---

### D-06 — Lógica de split de operaciones entre múltiples Memory Sticks
- **Fecha**: 01-06-2026
- **Decisión**:
  - **Algoritmo de split**: dado un par `(dir_fisica_global, tamanio)`, la CPU itera mientras queden bytes por procesar: (1) busca en `lista_sticks` el stick cuyo rango `[base_global, base_global + tamanio_stick)` contiene `dir_actual`; (2) calcula `dir_local = dir_actual - stick->base_global`; (3) calcula `bytes_en_stick = min(bytes_restantes, stick->tamanio - dir_local)`; (4) emite una sub-petición `OP_LEER_FISICO` o `OP_ESCRIBIR_FISICO` al stick con `(dir_local, bytes_en_stick)`; (5) avanza `dir_actual += bytes_en_stick`, decrementa `bytes_restantes`. El loop termina cuando `bytes_restantes == 0`.
  - **Protocolo CPU ↔ Memory Stick**:
    - `OP_LEER_FISICO` (60) — request: `{uint32_t dir_local, uint32_t tamanio}`. Response: `OP_LEER_FISICO_OK` (62), payload de `tamanio` bytes leídos.
    - `OP_ESCRIBIR_FISICO` (61) — request: `{uint32_t dir_local, uint32_t tamanio, tamanio bytes de datos}`. Response: `OP_ESCRIBIR_FISICO_OK` (63), payload `{uint32_t resultado}` (MEM_OK=0 indica éxito).
  - **Interfaz pública**: `mmu_leer_fisico(dir_fisica_global, tamanio, datos_out)` y `mmu_escribir_fisico(dir_fisica_global, tamanio, datos)` encapsulan el split y presentan la operación como una lectura/escritura única al caller.
  - **`mmu_obtener_direccion_fisica`**: función que orquesta traducción lógica→física + validación SEG_FAULT en un solo paso, devolviendo la dirección física global `base_segmento + desplazamiento`. Reutiliza `mmu_translate`, `mmu_buscar_segmento` y `mmu_hay_segfault` internamente. Si hay SEG_FAULT, llama a `mmu_notificar_segfault` y retorna `false`.
  - **Orden de sub-peticiones**: secuencial, stick por stick, en orden ascendente de dirección física. No hay paralelismo entre sticks (un solo hilo de ejecución por CPU).
  - **Stick no encontrado**: si `buscar_stick_por_direccion` no encuentra un stick para `dir_actual`, se logea `log_error` y la función retorna `false`. El caller (executor de MOV_IN/MOV_OUT/COPY_MEM) decide cómo manejar el error (en la práctica, es un error irrecuperable de configuración: las direcciones asignadas por Kernel Memory deberían siempre caer en algún stick conectado).
  - **Stick desconectado (fd == -1)**: si el fd del stick es -1, se trata como error de comunicación y se retorna `false`.
- **Justificación**: El SDD §5.1 paso 6 indica que si la operación abarca múltiples sticks, se debe dividir en sub-peticiones. El enunciado §CPU MMU dice que "las direcciones físicas de los Memory Stick arrancan a partir del 0", confirmando que `dir_local` se calcula restando `base_global`. El algoritmo iterativo es la forma más directa de resolver el split y fácilmente verificable en coloquio. Los opcodes `OP_LEER_FISICO` (60) y `OP_ESCRIBIR_FISICO` (61) ya están definidos en `utils/src/conexion.h`. El formato request/response espeja el patrón de otros opcodes del TP (longitud explícita + datos).
- **Impacto**: `cpu/src/mmu.h`, `cpu/src/mmu.c`. Los ejecutores de `MOV_IN`, `MOV_OUT` y `COPY_MEM` (hitos pendientes) usarán estas funciones como building blocks.
- **Estado**: Activa

---

### D-03 — Mecanismo de hot-plug de Memory Sticks
- **Fecha**: 09-06-2026
- **Decisión**:
  - **Estrategia**: Kernel Memory envía `OP_NUEVO_STICK` (55) a cada CPU conectada cuando un nuevo Memory Stick se une al sistema. La CPU recibe la notificación de forma transparente (intercalada con las respuestas normales en `fd_memory`) y abre una conexión TCP al nuevo stick.
  - **Payload de `OP_NUEVO_STICK`**: `{stick_id (uint32_t), tamanio (uint32_t), ip (string length-prefixed), puerto (string length-prefixed)}`. Mismo formato que cada entrada en `OP_LISTA_STICKS` (D-11).
  - **CPU — wrapper `recibir_paquete_memory()`**: reemplaza todos los `recibir_paquete(fd_memory)` en `fetch.c` y `memoria_contexto.c`. Dentro de un loop, lee un paquete; si el opcode es `OP_NUEVO_STICK`, lo procesa (conecta al stick, agrega a `lista_sticks`, recalcula `base_global`) y lee de nuevo. Si el opcode es cualquier otro, lo retorna al caller. Así las notificaciones son transparentes para los callers existentes.
  - **CPU — `procesar_nuevo_stick(t_paquete*)`**: deserializa el payload, calcula `base_global = espacio_fisico_total`, intenta `conectar_a_servidor(ip, puerto)` + handshake + `OP_IDENTIFICACION`. Si la conexión falla, logea `log_error` y **no** agrega el stick (la dirección queda inalcanzable; operaciones que la referencien fallarán con error de stick no encontrado). Si la conexión tiene éxito, agrega `t_stick_info` a `lista_sticks`. En ambos casos, incrementa `espacio_fisico_total += tamanio` para preservar la coherencia del espacio de direcciones físico.
  - **CPU — `espacio_fisico_total`**: nueva global `uint32_t` en `globals.h/c`. Se inicializa al final de `conectar_sticks()` con la suma acumulada de todos los sticks (incluyendo los que fallaron al conectar). Se actualiza en `procesar_nuevo_stick` con cada notificación recibida.
  - **KM — mecanismo de envío**: el handler_cpu del Kernel Memory mantiene un contador local `ultimo_stick_conocido`, inicializado con `list_size(list_sticks_conectados)` al comienzo del handler. En cada iteración del loop (tras leer un request del CPU), compara con el tamaño actual de la lista bajo `mutex_list_sticks`; si hay sticks nuevos, envía un `OP_NUEVO_STICK` por cada uno antes de procesar el request. Esto garantiza que solo el thread handler escribe al socket del CPU (sin races de escritura concurrente).
  - **Timing**: las notificaciones se entregan entre pares request–response. Si el CPU no está leyendo de `fd_memory` (ej. bloqueado esperando `OP_DISPATCH`), la notificación queda en el buffer TCP y se procesa en el siguiente `recibir_paquete_memory()` (ej. al restaurar contexto en el próximo dispatch).
- **Justificación**: El SDD §2.3 y §7 D-03 exigen hot-plug sin reiniciar la CPU, coordinado con KM. El enfoque push (KM → CPU) es más eficiente que polling, y el wrapper transparente evita modificar la lógica de fetch/contexto. El mecanismo de contador local en el handler KM evita mutexes adicionales en el socket y races entre threads. El payload reutiliza el mismo formato de D-11 para consistencia.
- **Impacto**: `utils/src/conexion.h` (opcode 55), `cpu/src/globals.h/c`, `cpu/src/conexiones.h/c`, `cpu/src/fetch.c`, `cpu/src/memoria_contexto.c`, `kernel_memory/src/handler_cpu.c`.
- **Estado**: Activa

---

### D-22 — Tamaño de operación en MOV_IN y MOV_OUT
- **Fecha**: 04-06-2026
- **Decisión**: MOV_IN y MOV_OUT operan con un tamaño igual al ancho del registro indicado como parámetro: 1 byte para AX/BX/CX/DX, 4 bytes para EAX/EBX/ECX/EDX/SI/DI/PC. Se expone `registro_tamanio(nombre)` en `contexto.h/c` (extensión de D-09) para que los ejecutores no dupliquen la lógica de mapeo nombre→tamaño. MOV_IN lee desde la dirección lógica en SI; MOV_OUT escribe en la dirección lógica en DI. En ambos casos la operación es atómica desde el punto de vista del caller: el split multi-stick (D-06) es transparente. El valor leído/escrito se logea como entero decimal sin signo (`%u`) en el log obligatorio del SDD §6.
- **Justificación**: El enunciado dice "Lee el valor de memoria [...] y lo almacena en el Registro Datos" — el tamaño natural de la operación es el del registro destino/origen. La alternativa (siempre operar a 4 bytes) dejaría basura en registros de 1 byte o leería/escribiría de más. `registro_tamanio` centraliza la resolución evitando hardcodear tamaños en cada ejecutor.
- **Impacto**: `cpu/src/contexto.h/c`, `cpu/src/execute.h/c`, `cpu/src/decode.c` (dispatch table).
- **Estado**: Activa

---

### D-23 — Fix BUG-7: prevenir doble OP_DISPATCH post-compactación
- **Fecha**: 20-06-2026
- **Decisión**: Se corrige la causa raíz del doble OP_DISPATCH que ocurría cuando una syscall MEM_ALLOC disparaba compactación en Kernel Memory.
  - **Causa raíz**: durante `esperar_resultado_memoria_kernel`, el handler de OP_FIN_COMPACTACION llamaba `replanificar_cpu` que re-despachaba el PID excluido (READY→EXEC, OP_DISPATCH #1). Luego, al retornar `SCHED_SYSCALL_CONTINUA`, `reanudar_syscall_continua` enviaba un segundo OP_DISPATCH (#2). La CPU consumía #1 en su outer loop y #2 era capturado por `check_interrupt` como opcode inesperado.
  - **Fix scheduler** (`kernel_scheduler/src/conexiones.c`): en `conexiones_procesar_paquete_cpu`, antes de `scheduler_atender_syscall_con_recursos` se guarda la `dispatch_generation` del PCB. Después, si la generación cambió y el PCB está en EXEC (fue re-despachado durante compactación), se omite `reanudar_syscall_continua`.
  - **Fix defensivo CPU** (`cpu/src/interrupt.c`): en `check_interrupt`, si el opcode recibido es OP_DISPATCH, se loguea a nivel DEBUG como "re-dispatch post-compactación descartado" en vez de ERROR. Otros opcodes inesperados mantienen el ERROR log.
- **Justificación**: el doble dispatch es un efecto colateral del diseño donde compactación y MEM_ALLOC se procesan sincrónicamente en el mismo thread que atiende la CPU. El fix es mínimo y quirúrgico: solo se agrega una comparación de generación, sin cambiar el flujo principal.
- **Impacto**: `kernel_scheduler/src/conexiones.c`, `cpu/src/interrupt.c`.
- **Estado**: Activa
