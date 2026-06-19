# Kernel Memory — Hitos de Desarrollo

## Checkpoint 1: Inicialización Básica y Protocolo Cliente-Servidor (18/04/2026)

### Objetivos Completados
- [x] Módulo base Kernel Memory compilable y ejecutable aisladamente sin segmentation faults.
- [x] Levantar y aplicar la lectura del archivo de configuración `kernel_memory.config`.
- [x] Apertura de puerto TCP para recibir servidores ("El Servidor Padre").
- [x] Identificación exitosa del tráfico de los distintos módulos: Kernel Scheduler, CPU(s), Swap, Memory Stick(s).
- [x] Capacidad de Kernel Memory de inicializar diccionarios nulos asíncronos y estar listo para atender peticiones de CPU de manera multi-hilos.
- [x] Lógica de Handshaking particularizada.

### Implementación Primaria
- [x] Creación asíncrona de procesos `OP_CREAR_PROCESO` que lea el script de pseudo-codigo y reserve las estructuras puras y blandas en RAM local de este módulo.
- [x] Respuestas válidas a `OP_OBTENER_CONTEXTO` y `OP_ACTUALIZAR_CONTEXTO` desde CPU.
- [x] Operación base `OP_OBTENER_INSTRUCCION` que demuestre la inclusión de un retardo artificial (`usleep(INSTRUCTION_DELAY)`) antes de disparar el script parseado hacia los hilos procesadores emulados.

### Prueba de Log-Trace Realizada (Métricas)
- ✅ El socket del Kernel Scheduler se enlaza con persistencia.
- ✅ Los logs obligatorios como creacion de hilo (`"## PID: X - Proceso Creado"`) y de entrega de peticiones demuestran traza viva tras mandar pruebas de CPU locales.

---

## Checkpoint 2: Planificación y Mocks de Memoria (25/04/2026)

### Objetivos Completados
- [x] **Serialización de Contexto Expandida:** Negociación y aplicación del empaquetado de la *Tabla de Segmentos* (lista dinámica de estructuras base-límite) dentro del envío a CPU a través de la librería compartida utils (`buffer_agregar_contexto`).
- [x] **Mocks de Planificación CP2:** Respuestas ficticias controladas ante `OP_LEER_MEMORIA`, `OP_ESCRIBIR_MEMORIA` y segmentación retornando `MEM_OK` para evitar interrupción del flujo simulado del Scheduler en Checkpoint 2.
- [x] **Mock de Espacio Libre:** Simulación de la respuesta a encuestas de balanceo retornando un valor constante de memoria disponible.

### Objetivos Resueltos en CP3
- [x] Incorporación final de la recolección de MS: Kernel Memory responde `OP_OBTENER_STICKS` con `SEGMENT_MAX_SIZE` y la lista de Memory Sticks conectados.
- [x] Definición funcional de `ALLOCATION_STRATEGY` y tabla de huecos libres para la asignación real a segmentos físicos.

### Resuelto para Entrega Final
- [x] Interfaz operativa con módulo de `SWAP` para suspensión/des-suspensión provista por Scheduler.

---

## Checkpoint 3: CPU Completa y Memoria (20/06/2026)

### Objetivos Completados
- [x] **Esquema de memoria principal completo:** modelado del espacio físico global contiguo como concatenación de los Memory Sticks, con ampliación incremental al conectarse cada stick (`administracion_memoria_ampliar`).
- [x] **Administración de espacio libre:** lista de huecos (`list_huecos_libres`) con inserción ordenada y consolidación automática de huecos adyacentes al liberar segmentos.
- [x] **Algoritmos de selección de huecos:** implementación de Best Fit y Worst Fit según `ALLOCATION_STRATEGY`.
- [x] **Creación real de segmentos (`OP_CREAR_SEGMENTO`):** validación contra `SEGMENT_MAX_SIZE`, asignación de base global y alta en la tabla del proceso; respuestas `MEM_OK`, `MEM_REQUIERE_COMPACTACION`, `MEM_OUT_OF_MEMORY` y `MEM_ERROR`.
- [x] **Eliminación real de segmentos (`OP_ELIMINAR_SEGMENTO`):** baja de la tabla y liberación con consolidación de huecos.
- [x] **Lectura y escritura reales (`OP_LEER_MEMORIA` / `OP_ESCRIBIR_MEMORIA`):** traducción lógica → física por segmentación, validación de Segmentation Fault y reparto de la operación entre los Memory Sticks involucrados (`OP_LEER_FISICO` / `OP_ESCRIBIR_FISICO`).
- [x] **Contrato real con Memory Stick:** Kernel Memory usa el servidor publicado por cada Memory Stick para operar sobre direcciones físicas locales y recibe confirmación en escrituras.
- [x] **Contrato CPU-Kernel Memory para sticks:** `OP_LISTA_STICKS` informa `SEGMENT_MAX_SIZE` y luego la lista de Memory Sticks, para que la CPU inicialice su MMU.
- [x] **Finalización de Proceso:** `OP_FINALIZAR_PROCESO` libera todos los segmentos del PID y reincorpora sus espacios a la lista de huecos.
- [x] **Espacio libre real:** `OP_MEMORIA_DISPONIBLE` reporta la suma real de los huecos, reemplazando el valor fijo del CP2.

### Validación Realizada
- ✅ Tests unitarios de `administracion_memoria`: fusión de huecos al ampliar, asignación correcta de bases con Best Fit y Worst Fit, actualización del espacio libre, consolidación al eliminar, detección de `MEM_REQUIERE_COMPACTACION` ante fragmentación externa y `MEM_OUT_OF_MEMORY`.
- ✅ Tests unitarios de finalización/liberación de segmentos por PID.
- ✅ Test de lectura/escritura real cruzando dos Memory Sticks mediante servidores fake por socket (`OP_ESCRIBIR_FISICO` / `OP_LEER_FISICO`).
- ✅ Compilación limpia del módulo completo con `-Wall` sin warnings.

### Entrega Final Implementada
- [x] Rutina de compactación (reordenar segmentos al inicio de la memoria tras el desalojo de CPUs, con `COMPACTION_DELAY`).
- [x] Suspensión / des-suspensión de procesos contra SWAP, con bloques asignados por segmento.
- [x] Notificación al Scheduler de memoria ampliada y de corrupción ante desconexión de un Memory Stick.
- [x] Propagación de `MEM_SEG_FAULT` al Scheduler para finalizar con motivo `SEG_FAULT`.

### Validación Adicional
- ✅ Tests unitarios de compactación preservando bytes y actualizando bases.
- ✅ Tests unitarios de suspensión/des-suspensión contra SWAP fake.
- ✅ Validación de configuración obligatoria (`SEGMENT_MAX_SIZE > 0`, `ALLOCATION_STRATEGY=BEST|WORST`).

---

## Tareas Extra Por Fase

### Limpieza de Código y Normativas ISO / C
- [x] Uso extensivo de las colecciones Commons UTN para evitar código `stdlib.h` hardcodeado (ej, uso de `dictionary_get()`, `list_add()`, `buffer_crear()`).
- [x] Limpieza de strings duplicados previendo memory leaks en los parseos de buffers binarios `t_paquetes` y liberación estricta mediante `paquete_destruir()`.
- [ ] Correr Valgrind con tests completos donde las dependencias y estructuras de Contextos tengan su `contexto_destruir()` disparado efectivamente siempre.
