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
- **Diccionario de Tablas de Segmentos (`dic_tablas_segmentos`)**: (Soporte en código) Mapeará el PID a su correspondiente listado de descriptores de segmentos para su traducción a memoria física distribuida en sticks.
- **Lista de Memory Sticks (`list_sticks_conectados`)**: (No por PID) Guarda el detalle (`t_stick_km_info`) de cada Memory Stick con sus metadatos de red y tamaño, útil para pasar esta información a la MMU de la CPU de forma asincrónica.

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

## 5. Listado de Conexiones Memory Stick y SWAP

### 5.1 Memory Stick
1. El módulo MS se identifica.
2. Manda tamaño y datos IP:Puerto donde escucha un servidor del MS.
3. El servidor le otorga un `stick_id` secuencial y lo encola.
4. Cuando un CPU lo solicita (`OP_OBTENER_STICKS`), KM envía este reporte consolidado con todos los MS para que las MMUs conformen el pool completo de memoria para Segmentación distribuida.

### 5.2 SWAP
1. Un módulo particular se identifica de modo Cliente (SWAP).
2. Reporta sus delimitaciones (`swap_block_size`, `swap_total_size`).
3. El file descriptor del proceso SWAP reside en Kernel Memory para luego dirigir peticiones de Store/Load Page.

---

## 6. Logs Obligatorios

**Trazabilidad Principal:**
- Creación de procesos: `"## PID: <PID> - Proceso Creado"`
- Envío de instrucciones: `"## PID: <PID> - Obtener instruccion: <PC> - Instruccion: <INSTR>"`
- Conexión de componentes (Scheduler, CPU, Sticks de X bytes, SWAP).

---

## 7. Decisiones de Diseño Iniciales e Imprescindibles

- **Lecturas Completas**: El script se vuelca entero en RAM al iniciar el proceso, para evitar accesos engorrosos de I/O a disco durante la obtención de instrucción en un delay en cada fetch de la CPU.
- **Mutexes Individuales**: Se han establecido Mutex separados para: `mutex_dic_contextos`, `mutex_dic_archivos_scripts`, `mutex_dic_tablas_segmentos` y `mutex_list_sticks_conectados` para permitir concurrencia de acceso alta sin lockear el Kernel entero.

---

## 8. Relación con Planificación del TP

| Checkpoint | Requisitos |
|---|---|
| **CP1** | Conexión a cliente-servidor para Kernel Scheduler, Scripts parsiados, Provisión de pseudo-código. Conexión de SWAP al sistema base. |
| **CP2** | Tráfico de Paginación. Mantenimiento del Pool de Segmentación en conjunto a CPU |
| **CP3** | Flujo completo integrando el algoritmo final |
