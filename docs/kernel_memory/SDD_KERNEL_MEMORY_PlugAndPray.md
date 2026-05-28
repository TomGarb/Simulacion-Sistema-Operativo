
# PLUG & PRAY — Software Design Document
## Módulo: Kernel Memory
**Cátedra de Sistemas Operativos — 1C2026**
Versión 1.0 | Basado en enunciado Plug & Pray

---

## Leyenda de especificidad

| Etiqueta | Significado |
|---|---|
| `ESPECIFICADO` | Comportamiento definido por el enunciado. Implementación **NO negociable**. |
| `A DEFINIR` | El enunciado indica QUÉ hacer pero no CÓMO. El grupo debe tomar decisiones de diseño y defenderlas en el coloquio. |
| `ATENCIÓN` | Punto crítico que puede causar fallas de integración o desaprobación si se omite. |

---

## 1. Introducción

### 1.1 Propósito del documento

Este Software Design Document (SDD) describe en detalle el diseño e implementación del módulo **Kernel Memory** del trabajo práctico Plug & Pray. Kernel Memory es el encargado principal de administrar las estructuras lógicas de la memoria de los procesos, proveer contexto a las CPUs, manejar las tablas de segmentos y coordinar con el almacenamiento secundario (SWAP) y físico (Memory Sticks).

### 1.2 Alcance

El módulo Kernel Memory es responsable de:
- Levantar un servidor para que se conecten los módulos clientes: Kernel Scheduler, CPU, Memory Sticks y SWAP.
- Atender la creación y finalización de procesos solicitados por el Kernel Scheduler.
- Leer y almacenar los scripts de pseudo-código correspondientes a los procesos creados.
- Proveer instrucciones correspondientes a un Program Counter determinado cuando lo requiere la CPU.
- Proveer y actualizar los contextos de ejecución a las CPUs.
- Recibir las conexiones de SWAP y de distintos Memory Sticks y mantener la conformación del subsistema de memoria.

### 1.3 Clasificación

Kernel Memory es el **cerebro administrativo** de la memoria. A diferencia de un Memory Stick que es puramente almacenamiento físico simulado en RAM, el Kernel Memory mantiene las estructuras como tablas de segmentos, contextos de procesos y lista de procesos bajo ejecución y sus scripts.

---

## 2. Rol en la Arquitectura del Sistema

### 2.1 Dependencias de conexión

Kernel Memory actúa estrictamente como **Servidor** principal dentro del subsistema de memoria para el resto de los módulos. 

| Módulo Conectado | Tipo de comunicación | Propósito |
|---|---|---|
| Kernel Scheduler | Cliente TCP de KM | Solicitar creación y finalización de procesos. |
| CPU | Cliente TCP de KM | Solicitar contexto, devolver contexto y pedir instrucciones. Solicitar el listado de Sticks. |
| Memory Stick | Cliente TCP de KM | Presentar su tamaño, IP y puerto para ser parte del pool de memoria. |
| SWAP | Cliente TCP de KM | Identificarse y recibir operaciones de paginación/almacenamiento. |

### 2.2 Topología de red

```
       Kernel Scheduler          CPU 1 ... CPU N
             (Cliente)           (Cliente)
                 ↘                  ↙
                Kernel Memory (Servidor)
                  Puerto 8001
                 ↙                  ↘
           SWAP                      Memory Stick(s)
        (Cliente)                      (Cliente)
```

### 2.3 Ejecución del módulo

- **`ESPECIFICADO`** — Parámetro de arranque: `./bin/kernel_memory <Archivo Config>`

**Ejemplo:**
```bash
./bin/kernel_memory kernel_memory.config
```

### 2.4 Secuencia de inicio

1. Leer el archivo de configuración con variables de ambiente (ej. `PUERTO_ESCUCHA`, `LOG_LEVEL`).
2. Inicializar el logger propio del módulo.
3. Inicializar las estructuras de datos globales (diccionarios para contextos, scripts, tablas de segmentos y lista de sticks).
4. Levantar el socket servidor en `PUERTO_ESCUCHA`.
5. Bucle de `aceptar_cliente`: por cada nueva conexión, lanzar un hilo individual.
6. En el hilo, aguardar un identificador (`handshake_recibir`) y según sea, ser ruteado a `handler_scheduler`, `handler_cpu` o procesar presentacion de SWAP/MemorySticks.

---

## 3. Manejo de Estructuras Administrativas

### 3.1 Diccionarios Globales (Estructuras en Memoria del SO)

Kernel Memory implementa el almacenamiento de información usando diccionarios proporcionados por `commons/collections/dictionary.h`, utilizando el `PID` convertido a string como *key*. 

- **Diccionario de Contextos (`dic_contextos`)**: Mapea el identificador único del proceso con la estructura que guarda sus `Registros CPU`. La CPU puede leerlo (`OP_OBTENER_CONTEXTO`) o actualizarlo tras la finalización de cuantum/interrupciones (`OP_ACTUALIZAR_CONTEXTO`).
- **Diccionario de Scripts (`dic_archivos_scripts`)**: Mapea el `PID` a una lista (`t_list`) de cadenas que representan cada instrucción del archivo parseado.
- **Diccionario de Tablas de Segmentos (`dic_tablas_segmentos`)**: Mapea el PID a su correspondiente listado de descriptores de segmentos (`t_segmento`: `id`, `base`, `tamanio`). Constituye la **fuente de verdad** de la asignación física de cada proceso: la `base` de cada segmento es una dirección física global sobre la memoria distribuida en los sticks, y es la que se utiliza para la traducción lógica → física en lecturas y escrituras.
- **Lista de Memory Sticks (`list_sticks_conectados`)**: (No por PID) Guarda el detalle (`t_stick_km_info`) de cada Memory Stick con sus metadatos de red y tamaño, útil para pasar esta información a la MMU de la CPU de forma asincrónica.
- **Lista de Huecos Libres (`list_huecos_libres`)**: (No por PID) Lista de estructuras `t_hueco` (`base`, `tamanio`) que modela el espacio físico global libre. Se mantiene ordenada por base ascendente y se consolida automáticamente al liberar segmentos. Es la base de la administración de espacio libre y de la selección de huecos.

### 3.2 Manejo de Creación de Procesos 

Cuando el Scheduler envía `OP_CREAR_PROCESO`:
1. Se lee el `PID` y el path relativo del script.
2. Concatenación: Path absoluto se forma combinando `SCRIPTS_BASEPATH` y el path relativo.
3. Se intenta abrir el `.script`. Las instrucciones se guardan línea por línea limpiando saltos de línea (`\r\n`).
4. Se crea un `t_contexto` virgen asignado al `PID` en `dic_contextos`.
5. Se inicializa el listado de tabla de segmentos para el PID en `dic_tablas_segmentos`.

### 3.3 Finalización de Procesos (`OP_FINALIZAR_PROCESO`)

Al recibir esta operación desde el Scheduler:
1. Se extrae el diccionario y listado de scripts usando el `PID`.
2. Ocurre destrucción de la información particular en RAM de Kernel Memory y de las tablas de segmentos.

---

## 4. Obtención de Instrucciones de CPU

- **Operación**: `OP_OBTENER_INSTRUCCION`
- **Entrada**: `PID`, `PC`
- **Condición**: Un retardo forzado de simulación dictado por `INSTRUCTION_DELAY`.
- **Proceso**: Accede y retorna el índice `PC` dentro del `dic_archivos_scripts` para ese PID. Retorna `"EXIT"` predeterminado en caso fuera de bordes y se emite alerta al logger.

---

## 5. Administración de Memoria de Usuario

Esta sección describe la administración real de la memoria de usuario (`CP3`), que reemplaza los *mocks* utilizados en el Checkpoint 2.

### 5.1 Esquema de memoria física

- **`A DEFINIR`** — Se adoptó un esquema de **espacio físico global contiguo**. La memoria total es la concatenación de los Memory Sticks en su orden de conexión: el primer stick ocupa el rango `[0, t0)`, el segundo `[t0, t0 + t1)`, y así sucesivamente. La `base` de cada segmento es una dirección sobre este espacio global, no relativa a un stick particular.
- Al conectarse un nuevo Memory Stick, su tamaño amplía el espacio físico total y se incorpora como espacio libre al final del mismo (`administracion_memoria_ampliar`), fusionándose con el último hueco si resultara contiguo.
- **`ATENCIÓN`** — Las direcciones físicas de cada Memory Stick arrancan en 0. La traducción de una dirección física global a la dirección local de un stick (`global → (stick, offset)`) es responsabilidad exclusiva del Kernel Memory.

### 5.2 Administración de espacio libre y selección de huecos

- El espacio libre se modela con `list_huecos_libres` (lista de `t_hueco` ordenada por base). Al eliminar un segmento se reincorpora su espacio y se consolidan los huecos adyacentes en una sola pasada.
- **`ESPECIFICADO`** — La selección de hueco para un nuevo segmento se realiza según `ALLOCATION_STRATEGY`:
  - **BEST**: se elige el hueco más chico que satisface el tamaño solicitado.
  - **WORST**: se elige el hueco más grande disponible.
- El espacio libre total reportado al Scheduler (`OP_MEMORIA_DISPONIBLE`) es la suma real de todos los huecos.

### 5.3 Creación y eliminación de segmentos

- **Creación (`OP_CREAR_SEGMENTO`)**: recibe `PID`, `id_segmento` y `tamanio`. Valida contra `SEGMENT_MAX_SIZE`, selecciona el hueco según la estrategia, asigna la base global y da de alta el segmento en la tabla del proceso. Devuelve al Scheduler un `t_resultado_memoria`:
  - `MEM_OK`: segmento creado.
  - `MEM_REQUIERE_COMPACTACION`: hay espacio libre total suficiente pero **no contiguo** en un único hueco.
  - `MEM_OUT_OF_MEMORY`: no hay espacio libre total suficiente.
  - `MEM_ERROR`: el tamaño excede `SEGMENT_MAX_SIZE` u otro error.
- **Eliminación (`OP_ELIMINAR_SEGMENTO`)**: recibe `PID` e `id_segmento`, quita la entrada de la tabla y libera su espacio consolidando huecos.
- **Finalización (`OP_FINALIZAR_PROCESO`)**: además de destruir contexto y script, libera todos los segmentos del PID y reincorpora sus espacios como huecos libres. Esto evita perder memoria física cuando el Scheduler finaliza un proceso.

### 5.4 Lectura y escritura de datos

- **`ESPECIFICADO`** — Tanto `OP_LEER_MEMORIA` como `OP_ESCRIBIR_MEMORIA` reciben una dirección lógica y un tamaño (la escritura, además, los bytes a escribir). El Scheduler oficia de intermediario entre la IO (STDOUT/STDIN) y el Kernel Memory.
- **Traducción lógica → física**: siguiendo el esquema de segmentación del enunciado:
  - `num_segmento = dir_logica / SEGMENT_MAX_SIZE`
  - `desplazamiento = dir_logica % SEGMENT_MAX_SIZE`
  - `dir_fisica = base_del_segmento + desplazamiento`
- **`ATENCIÓN`** — Si `desplazamiento + tamaño` excede el límite del segmento, la traducción se considera inválida (Segmentation Fault) y se informa el error al Scheduler.
- **Reparto entre sticks**: una petición puede abarcar más de un Memory Stick. El Kernel Memory divide el pedido según los sticks involucrados, traduciendo la dirección global a la dirección local de cada uno, y consolida el resultado para que la operación se considere única.

### 5.5 Contrato con el módulo Memory Stick

El Kernel Memory registra el tamaño, IP y puerto publicados por cada Memory Stick. Para las operaciones físicas abre una conexión al servidor del stick correspondiente y usa direcciones locales a ese stick. Los payloads son:

| Operación | Payload enviado | Respuesta |
|---|---|---|
| `OP_ESCRIBIR_FISICO` | `[uint32 dir_local][uint32 tamanio][tamanio bytes]` | `[uint32 resultado]` |
| `OP_LEER_FISICO` | `[uint32 dir_local][uint32 tamanio]` | `[tamanio bytes]` |

### 5.6 Alcance CP3

En CP3 la compactación todavía no se ejecuta. Cuando la memoria libre total alcanza pero está fragmentada, `OP_CREAR_SEGMENTO` responde `MEM_REQUIERE_COMPACTACION` y deja el caso preparado para la entrega final.

La suspensión/des-suspensión contra SWAP también queda fuera de CP3. SWAP se identifica y reporta sus tamaños, pero Kernel Memory no mueve segmentos a SWAP en este checkpoint.

---

## 6. Listado de Conexiones Memory Stick y SWAP

### 6.1 Memory Stick
1. El módulo MS se identifica.
2. Manda tamaño y datos IP:Puerto donde escucha un servidor del MS.
3. El servidor le otorga un `stick_id` secuencial y lo encola.
4. Su tamaño amplía el espacio físico total y se incorpora como espacio libre al final del esquema de huecos (`administracion_memoria_ampliar`).
5. Cuando un CPU lo solicita (`OP_OBTENER_STICKS`), KM envía primero `SEGMENT_MAX_SIZE` y luego el reporte consolidado con todos los MS para que la MMU pueda traducir direcciones lógicas y conformar el pool completo de memoria.

> **`A DEFINIR` (etapa final):** la notificación al Kernel Scheduler de que se dispone de más memoria al conectarse un stick, y la notificación de corrupción ante su desconexión, quedan pendientes para las entregas finales.

### 6.2 SWAP
1. Un módulo particular se identifica de modo Cliente (SWAP).
2. Reporta sus delimitaciones (`swap_block_size`, `swap_total_size`).
3. El file descriptor del proceso SWAP reside en Kernel Memory para luego dirigir peticiones de Store/Load Page.

---

## 7. Logs Obligatorios

**Trazabilidad Principal:**
- Creación de procesos: `"## PID: <PID> - Proceso Creado"`
- Envío de instrucciones: `"## PID: <PID> - Obtener instruccion: <PC> - Instruccion: <INSTR>"`
- Creación de segmento: `"## PID: <PID> - Segmento Creado <ID_SEGMENTO> - Tamaño: <TAMAÑO_SEGMENTO>"`
- Escritura / lectura en espacio de usuario: `"## PID: <PID> - <Escritura/Lectura> - Dir. Física: <DIRECCIÓN_FÍSICA> - Tamaño: <TAMAÑO>"`
- Conexión de componentes (Scheduler, CPU, Sticks de X bytes, SWAP).

---

## 8. Decisiones de Diseño Iniciales e Imprescindibles

- **Lecturas Completas**: El script se vuelca entero en RAM al iniciar el proceso, para evitar accesos engorrosos de I/O a disco durante la obtención de instrucción en un delay en cada fetch de la CPU.
- **Mutexes Individuales**: Se han establecido Mutex separados para: `mutex_dic_contextos`, `mutex_dic_archivos_scripts`, `mutex_dic_tablas_segmentos`, `mutex_list_huecos_libres` y `mutex_list_sticks` para permitir concurrencia de acceso alta sin lockear el Kernel entero.
- **Separación por característica**: La administración de memoria física se encapsula en `administracion_memoria` (huecos, segmentos, Best/Worst Fit) y la traducción y reparto entre sticks en `traduccion_memoria`, manteniendo los handlers (`handler_scheduler`, `handler_cpu`) acotados al ruteo de operaciones.
- **Compactación diferida**: Ante fragmentación externa (espacio libre total suficiente pero no contiguo), la creación de segmento responde `MEM_REQUIERE_COMPACTACION` en lugar de fallar, dejando preparado el contrato con el Scheduler para la implementación de la compactación en las entregas finales.

---

## 9. Relación con Planificación del TP

| Checkpoint | Requisitos |
|---|---|
| **CP1** | Conexión cliente-servidor para Kernel Scheduler, scripts parseados, provisión de pseudo-código. Conexión de SWAP al sistema base. |
| **CP2** | Creación/finalización de procesos, serialización de contexto con tabla de segmentos hacia CPU, y *mocks* de lectura/escritura/segmento devolviendo `MEM_OK` con espacio libre fijo. |
| **CP3** | Esquema de memoria principal completo (espacio físico global sobre los sticks), administración de espacio libre (huecos + Best/Worst Fit), creación/eliminación real de segmentos, y lectura/escritura reales sobre los Memory Sticks con traducción lógica → física y reparto entre sticks. |
| **Entregas finales** | Compactación, suspensión/des-suspensión contra SWAP, notificación de memoria ampliada y de corrupción al Scheduler, y desconexión de Memory Sticks en vivo. |
