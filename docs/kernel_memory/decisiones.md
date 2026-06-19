# Kernel Memory — Decisiones de Diseño

## Decisiones Arquitectónicas

### 1. Servidor Multihilo Multiplexado

**Decisión:** Kernel Memory actúa como un servidor multihilo que atiende de forma independiente y asíncrona a cada nuevo cliente (CPU, Kernel Scheduler, Swap, Memory Sticks) que se conecta.

**Justificación:**
- Kernel Memory es el centro administrativo de las comunicaciones. Debe ser capaz de enviar y recibir peticiones a varios clientes (por ejemplo, atender fetch de instrucciones de varias CPUs en paralelo mientras recibe solicitudes de creaciones de procesos desde el Scheduler). Un único hilo de atención llevaría a bloqueos considerables en el sistema emulado (frenando el sistema de planificacion).

### 2. Gestión Paralela de Recurso

**Decisión:** Se instauraron múltiples de mutex semánticamente disjuntos (`mutex_dic_contextos`, `mutex_dic_archivos_scripts`, `mutex_dic_tablas_segmentos`, `mutex_list_sticks`).

**Justificación:**
- Esto propicia nivel alto de concurrencia de read/write. Por ejemplo, que el Scheduler elimine las estructuras de un proceso finalizado X (adquiriendo los locks de diccionarios brevemente) no impide a la CPU leer el archivo de instrucciones de un proceso Y si logra ejecutar justo luego de que Scheduler desocupe la zona crítica del de script. Permite la no detención a gran escala.

### 3. Carga temprana en RAM del Script de un Proceso (Eager Loading)

**Decisión:** Cuando un proceso inicia (a través de `OP_CREAR_PROCESO` notificado por el Kernel Scheduler), se abre su archivo script y sus líneas se leen y almacenan en listas por completo dentro del espacio de RAM del módulo Kernel Memory (`dic_archivos_scripts`).

**Ventajas:**
- No depende de I/O en la petición `OP_OBTENER_INSTRUCCION` lo cual ocurrirá frecuentemente por la CPU.
- El tiempo de I/O ocurre solamente al inicio (cuando aún la penalidad en la performance de ejecución no duele).
- Facilita retornar instruccion indicando el indice `PC` exacto, como pedir en la n-ésima posición de una lista.

**Contraste / Alternativas:**
- Lectura perezosa (Lazy loading): Leer línea a línea abriendo un descriptor. Podría saturar los file descriptor máximos permitidos en Linux cuando se tiene alto grado de multiprogramación y agrega un call al sistema operativo host por cada instrucción emulada de la CPU emulada.

---

## Decisiones de Implementación

### 1. Manejo de Scripts (Clean Newlines)

Al hacer `fgets()`, se realiza la limpieza del salto de línea de la cadena extraída (`buffer[strcspn(buffer, "\r\n")] = 0;`).
Esta pequeña decisión implementativa asegura que cuando la instrucción se retorna hacia la CPU (para que, por ejemplo, haga un string match contra "SET"), no falle la compración de strings producida por sub-caracteres colados de Unix/Windows escondidos en los scripts de prueba.

### 2. Gestión de Desconexión de CPU/Scheduler

**Decisión:** Si algún módulo primario como CPU o el Kernel Scheduler interrumpe el socket de forma intempestiva (por ejemplo `recibir_paquete` tira a nulo o da excepcion), Kernel Memory solamente notifica el cierre con alerta local (Ej. `"CPU desconectada"`) y se cierra el respectivo thread de atención asíncrono en lugar de apagar (panick logic) todo el proceso `kernel_memory`.

**Justificación:**
- Las CPUs pueden caer debido a algún test unitario sin deshabilitar por completo al Kernel OS.  El sistema puede seguir en pie respondiendo si tiene otras CPUs encendidas.

### 3. Identificación Flexible del Contexto con Identificadores String

Todos los diccionarios utilizan el `PID` convertido a matriz de caracteres de 16 Bytes (C-string) (`sprintf(str_pid, "%u", pid)`) porque a nivel de la librería "commons" proporcionada, los `dictionary_put` y `dictionary_get` únicamente admiten punteros de character simple limitando el hash lookup nativo y rápido que se podría hacer si usaran uint32_t directo.

### 4. Generación Default al no Encontrar Contexto para CPU ('Lazy Create')

Se implementó una decisión reactiva en la operación `OP_OBTENER_CONTEXTO`.
Cuando una unidad de CPU conectada le pida el contexto pero por algún motivo este no se encontrase (esté nulo), la lógica de memoria no rompe la ejecución si no que lo inicializa de fabrica con `contexto_crear` vacío en el spot de momento y transmite una copia de ello, destruyendo el transitorio. Funciona como un safe-guard/salva-vidas de la simulación.

### 5. Serialización Dinámica de Tablas en Contexto

**Decisión:** Durante el Checkpoint 2, para suplir el requisito del equipo de CPU de adjuntar la Tabla de Segmentos en el Contexto (`t_contexto`), se optó por serializar al vuelo la cantidad de elementos seguidos de `id`, `base` y `tamanio` iterativamente usando el buffer nativo de la utils.

**Justificación:**
- Empaqueta estructuras de tamaño arbitrario asegurando independencia de endianness al enviar la lista completa en una petición singular `OP_OBTENER_CONTEXTO` sin overhead de llamadas secundarias TCP hacia el KM.
- Para mitigar seg-faults subyacentes frente a arrays extensos cargados por `buffer_agregar()`, se instituyó un cálculo minucioso del tope de memoria que requiere la tabla previo instanciar el dynamic buffer.

---

## Decisiones del Checkpoint 3 (Administración de Memoria Real)

### 1. Espacio Físico Global Contiguo

**Decisión:** La memoria de usuario se modela como un único espacio físico global que resulta de concatenar los Memory Sticks en su orden de conexión. La `base` de cada segmento es una dirección sobre ese espacio global, y la traducción a la dirección local de cada stick (que arranca en 0) se realiza recién al momento de leer o escribir.

**Justificación:**
- El enunciado describe la memoria total como la suma de los sticks añadidos "al final" y contempla operaciones que "abarcan más de un Memory Stick". Un espacio global lineal es el modelo natural para eso.
- Mantiene los contratos con el resto de los módulos intactos: el Scheduler nunca ve direcciones físicas ni huecos, solo el tamaño libre total y eventos (compactación, corrupción). El diseño del Scheduler no se ve afectado por esta elección.

### 2. Lista de Huecos con Consolidación Automática

**Decisión:** El espacio libre se administra con `list_huecos_libres` (lista de `t_hueco` ordenada por base). Al liberar un segmento, su espacio se reinserta y se fusiona con los huecos contiguos en una sola pasada.

**Justificación:**
- La consolidación inmediata reduce la fragmentación externa y posterga la necesidad de compactación.
- Mantener la lista ordenada simplifica tanto la fusión como un eventual algoritmo de compactación futuro.

### 3. Selección de Hueco según `ALLOCATION_STRATEGY`

**Decisión:** La creación de segmento recorre los huecos y elige el candidato según la configuración: BEST toma el hueco más chico suficiente, WORST el más grande.

### 4. Compactación Diferida vía `MEM_REQUIERE_COMPACTACION`

**Decisión:** Cuando hay espacio libre total suficiente pero no contiguo, la creación de segmento responde `MEM_REQUIERE_COMPACTACION` en lugar de `MEM_OUT_OF_MEMORY`.

**Justificación:**
- Dejó correctamente definido el contrato con el Scheduler desde CP3 y permitió implementar la rutina de compactación sin cambiar el protocolo.

### 5. Tabla de Segmentos como Fuente de Verdad

**Decisión:** La asignación física vive en `dic_tablas_segmentos` (tabla por PID con `id`, `base`, `tamanio`). El contexto que se envía a la CPU se sincroniza desde esa tabla en cada `OP_OBTENER_CONTEXTO`.

**Justificación:**
- Evita inconsistencias entre la copia que tiene la CPU y la asignación real administrada por el Kernel Memory.

### 6. Reparto de Lecturas/Escrituras entre Sticks

**Decisión:** Una operación de lectura o escritura cuya dirección física global cruza el límite entre dos o más sticks se divide en tramos, cada uno dirigido al stick correspondiente con su dirección local, y luego se consolida como una única operación.

### 7. Conexión Operativa Kernel Memory → Memory Stick

**Decisión:** La conexión inicial del Memory Stick con Kernel Memory se usa como canal de presentación/control. Para leer y escribir datos físicos, Kernel Memory abre una conexión contra el servidor publicado por el Memory Stick y envía `OP_LEER_FISICO` / `OP_ESCRIBIR_FISICO`.

**Justificación:**
- El Memory Stick es quien expone el servidor que atiende operaciones físicas.
- Mantiene la dirección física local del stick aislada del resto del sistema: Scheduler y CPU siguen trabajando con direcciones lógicas o tablas de segmentos.

### 8. `OP_LISTA_STICKS` incluye `SEGMENT_MAX_SIZE`

**Decisión:** La respuesta a `OP_OBTENER_STICKS` envía primero `SEGMENT_MAX_SIZE`, luego la cantidad de sticks y finalmente los metadatos de cada stick.

**Justificación:**
- La CPU necesita `SEGMENT_MAX_SIZE` para su MMU antes de ejecutar instrucciones que acceden memoria.
- Evita duplicar configuración de segmentación en el módulo CPU.

### 9. Liberación de memoria al finalizar Proceso

**Decisión:** `OP_FINALIZAR_PROCESO` libera todos los segmentos asociados al PID antes de destruir la tabla del proceso.

**Justificación:**
- El enunciado exige liberar todos los segmentos y estructuras asociadas.
- Si se destruye la tabla sin reinsertar sus segmentos como huecos, la memoria física queda perdida para futuros procesos.

---

## Decisiones de Entrega Final

1. **Compactación coordinada:** cuando `OP_CREAR_SEGMENTO` devuelve internamente `MEM_REQUIERE_COMPACTACION`, Kernel Memory notifica `OP_PEDIDO_COMPACTACION`, espera `OP_CONFIRMAR_DESALOJO_COMPACTACION`, ejecuta la compactación, notifica `OP_FIN_COMPACTACION` y reintenta la creación del segmento.
2. **Best/Worst Fit:** la selección de hueco queda validada por `ALLOCATION_STRATEGY`, que solo acepta `BEST` o `WORST`.
3. **Memory Stick desconectado:** ante desconexión del canal de control o falla del canal operativo de un stick, Kernel Memory notifica `OP_CORRUPCION_MEMORIA` al Scheduler.
4. **Memoria ampliada:** al conectarse un nuevo Memory Stick, Kernel Memory amplía huecos y notifica `OP_MEMORIA_DISPONIBLE`.
5. **SWAP administrado en Kernel Memory:** los bloques libres y la metadata `PID -> segmento -> bloques` viven en Kernel Memory. SWAP solo persiste bloques completos y no decide asignaciones.
6. **Segmentation Fault:** una traducción lógica fuera del límite del segmento retorna `MEM_SEG_FAULT`; Scheduler lo mapea al motivo de finalización `SEG_FAULT`.
