# IO — Decisiones de Diseño

## Decisiones Arquitectónicas

### 1. Cliente puro: Sin servidor

**Decisión:** IO solo se conecta al Kernel Scheduler. NO abre servidor.

**Justificación:**
- IO no interactúa directamente con CPUs ni con Memoria
- El Kernel Scheduler oficia de intermediario para todas las peticiones de IO
- Simplifica sincronización (sin threading)
- Reduce superficie de ataque y errores de conexión

**Implicación:** El Kernel Scheduler es quien decide qué Proceso manda a qué IO y cuándo.

### 2. Un proceso por tipo de IO

**Decisión:** Cada instancia del módulo IO maneja un único tipo (STDIN, STDOUT o SLEEP) definido por parámetro al arranque.

**Justificación:**
- El enunciado define la ejecución como `./bin/io [Archivo Config] [Tipo]`
- Permite levantar múltiples instancias del mismo tipo si el sistema las necesita
- Cada instancia es independiente y tiene su propia conexión al Scheduler
- Simplifica la lógica: no hay que multiplexar tipos dentro del mismo proceso

**Implicación:** Si se requieren 3 STDINs en paralelo, se levantan 3 procesos IO de tipo STDIN.

### 3. Operación secuencial (bloqueante)

**Decisión:** Un único thread (el main) procesa las peticiones del Scheduler una por una.

**Ventajas:**
- Sin race conditions
- Sin necesidad de locks
- Más simple de debuggear
- Consistente con el modelo de "el Proceso está bloqueado en esta IO"

**Desventajas:**
- Mientras IO está atendiendo un pedido, los siguientes esperan en el socket
- No es un problema real: el Kernel Scheduler bloquea al Proceso hasta que la IO termina

**Justificación:** Una IO real (teclado/pantalla/timer) es inherentemente secuencial desde la perspectiva de un Proceso.

### 4. Identificación post-handshake

**Decisión:** Después del handshake estándar (`MODULO_IO`), IO envía un paquete `OP_IDENTIFICACION` con el tipo (STDIN/STDOUT/SLEEP) como string.

**Justificación:**
- El handshake base solo identifica el tipo de módulo, no la sub-variante
- El Scheduler necesita saber a qué cola asociar este fd (cola de STDIN, de STDOUT o de SLEEP)
- Mantiene el protocolo de handshake genérico y reutilizable

**Protocolo:**
```
1. IO → Scheduler: handshake(MODULO_IO)
2. Scheduler → IO: OP_HANDSHAKE_OK
3. IO → Scheduler: OP_IDENTIFICACION + string del tipo
4. IO queda a la espera de pedidos OP_EJECUTAR_IO
```

---

## Decisiones de Implementación

### 1. STDIN: lectura carácter a carácter con truncado y relleno

**Decisión:** Leer de `stdin` con `getchar()` en loop hasta ENTER o EOF.

**Comportamiento exacto (según enunciado):**
- Si el input es **mayor** que el tamaño pedido: cortar a la cantidad de bytes solicitada (pero seguir consumiendo hasta ENTER para no ensuciar la próxima lectura)
- Si el input es **menor**: rellenar el resto con `'\0'` hasta alcanzar el tamaño

**Alternativa evaluada:** Usar `fgets()`.
**Descartada porque:** No distingue bien entre "se terminó la línea" y "se llenó el buffer" sin lógica extra, y habría que reimplementar el consumo del sobrante.

**Implementación:** `calloc()` del buffer exacto (ya queda rellenado con `\0`) y un loop de `getchar()` que solo guarda mientras `leidos < cantidad`.

### 2. STDOUT: impresión por pantalla y log

**Decisión:** Imprimir con `printf` + `fflush(stdout)`, y además loguear con `log_info`.

**Justificación:**
- El enunciado exige imprimir "por pantalla y en el archivo de Log"
- `fflush` garantiza que el usuario vea el output en tiempo real aunque stdout esté con buffer de línea
- El log permite auditar la ejecución posterior

### 3. SLEEP: usleep con conversión ms → μs

**Decisión:** Usar `usleep(milisegundos * 1000)`.

**Justificación explícita del enunciado:** "Tener en cuenta que la función usleep() espera microsegundos."

**Cast:** `(useconds_t) milisegundos * 1000` para evitar overflow en `useconds_t`.

### 4. Despacho por enum, no por string

**Decisión:** Guardar el tipo de IO tanto como string (para enviarlo al Scheduler) como con el enum `t_tipo_io` de `utils/estructuras.h` (para switch interno).

**Justificación:**
- El string se usa una sola vez (al enviar OP_IDENTIFICACION)
- El enum se usa en cada pedido recibido (switch de despacho)
- Hacer `strcmp` en cada pedido sería ineficiente y propenso a errores de tipeo
- El enum está compartido cross-módulo, no es una duplicación

### 5. Manejo de desconexión

**Decisión (CP2):** Terminar el loop y liberar recursos si `recibir_paquete` retorna NULL.

**Justificación:**
- IO sin Kernel Scheduler no tiene razón de existir
- No se implementa reconexión automática (no lo pide el enunciado)
- La salida es limpia: cierra el socket y libera globals

**Revisión futura:** Si se necesitara reconexión, habría que cambiar a un loop externo que reintente la conexión inicial.

### 6. Separación por característica en archivos

**Decisión:** Main solo orquesta; cada responsabilidad vive en su archivo propio.

| Archivo | Responsabilidad única |
|---|---|
| `main.c` | Orquestación (configuración → globals → conexión → loop) |
| `configuracion.c/h` | Lectura de `io.config` |
| `globals.c/h` | Logger, tipo_io, parseo del argv |
| `conexion_scheduler.c/h` | Conexión, handshake, loop de recepción |
| `operaciones_io.c/h` | STDIN, STDOUT, SLEEP |

**Justificación:** Facilita testing unitario futuro, reduce merge conflicts con el equipo, y mantiene el main legible para alguien que nunca vio el módulo.

---

## Decisiones de Configuración

### 1. Valores por defecto

**io.config:**
```ini
LOG_LEVEL=INFO
IP_KERNEL_SCHEDULER=127.0.0.1
PUERTO_KERNEL_SCHEDULER=8003
```

### 2. Campos mínimos del enunciado

El enunciado no detalla explícitamente los campos del config de IO, pero IO solo se comunica con el Kernel Scheduler, por lo que los campos mínimos son:
- `LOG_LEVEL` (común a todos los módulos, requerido para `log_level_from_string`)
- `IP_KERNEL_SCHEDULER` (destino de la conexión)
- `PUERTO_KERNEL_SCHEDULER` (destino de la conexión)

**No se agregan** campos extra (tipo de IO, timeouts, etc.) porque no los pide el enunciado y violaría el principio "ni más ni menos del enunciado".

### 3. Tipo por argv, no por config

**Decisión:** El tipo (STDIN/STDOUT/SLEEP) se recibe como segundo argumento, no en el config.

**Justificación:** Lo especifica el enunciado: `./bin/io [Archivo Config] [Tipo]`.

---

## Decisiones de Logging

### 1. Logs obligatorios del enunciado

Cableados en código exactamente como pide el enunciado:

| Log | Archivo | Contexto |
|---|---|---|
| `## Conectado a Kernel Scheduler` | `conexion_scheduler.c` | Tras handshake exitoso |
| `## PID: <PID> - Inicio de IO` | `operaciones_io.c` | Al recibir cada pedido |
| `## PID: <PID> - Fin de IO` | `operaciones_io.c` | Al terminar cada pedido |
| `## PID: <PID> - Ingrese <N> caracteres:` | `operaciones_io.c` | Solo STDIN |
| `## PID: <PID> - <CONTENIDO>` | `operaciones_io.c` | Solo STDOUT |

### 2. Logs de depuración

```
[INFO] IO [STDIN] Inicializando...
[WARNING] Kernel Scheduler desconectado
[WARNING] Operacion desconocida recibida del Scheduler: <codigo>
```

### 3. Logs de errores

```
[ERROR] No se pudo conectar al Kernel Scheduler en 127.0.0.1:4444
[ERROR] Handshake con Kernel Scheduler fallido
[ERROR] ## PID: <PID> - No se pudo reservar buffer de <N> bytes
```

---

## Contrato con Kernel Scheduler (Protocolo)

### Pedido: `OP_EJECUTAR_IO` (Scheduler → IO)

Formato del payload según el tipo de IO de esta instancia:

| Tipo | Contenido del payload |
|---|---|
| STDIN | `uint32_t pid` + `uint32_t cantidad` (bytes a leer) |
| STDOUT | `uint32_t pid` + `string contenido` (bytes a imprimir) |
| SLEEP | `uint32_t pid` + `uint32_t milisegundos` |

### Respuesta: `OP_IO_FINALIZADA` (IO → Scheduler)

| Tipo | Contenido del payload |
|---|---|
| STDIN | `uint32_t pid` + `cantidad` bytes leídos (truncado/rellenado con `\0`) |
| STDOUT | `uint32_t pid` |
| SLEEP | `uint32_t pid` |

---

## Comparación con otros módulos

| Aspecto | IO | SWAP | Memory Stick |
|---|---|---|---|
| **Rol** | Interfaz de entrada/salida | Almacenamiento secundario | Memoria RAM |
| **Servidor** | No | No | Sí (para CPUs) |
| **Threading** | Single-thread | Single-thread | Multi-thread |
| **Se conecta a** | Kernel Scheduler | Kernel Memory | Kernel Memory + CPUs |
| **Acceso** | stdin/stdout/timer | Número de bloque | Dirección física |
| **Clientes** | Scheduler | Solo KM | CPUs + KM |
| **Cantidad de instancias** | 1+ por tipo | 1 en el sistema | 1+ |

---

## Decisiones Pendientes (Completar durante CP3+)

- [ ] ¿Timeout para operaciones STDIN? (si el usuario tarda demasiado, ¿qué hace IO?)
- [ ] ¿Reconexión automática al Scheduler?
- [ ] ¿Soporte para cancelar una IO en curso? (si el Proceso es finalizado mientras hace STDIN)
- [ ] ¿Logging opcional del contenido STDIN recibido?

