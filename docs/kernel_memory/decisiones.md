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

## Decisiones Pendientes y Futuras Modificaciones (Para los Checkpoints 2/3)

1. Falta definir en que momento ocurre la compactación de las tablas de segmentos.
2. Algoritmia para la selección de bloque al asignar con base en la variable de configuracion de estrategias `ALLOCATION_STRATEGY`.
3. Gestión del Handshake en la desconexión / recambio de Memory Sticks en vivo.
