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

### Objetivos Pendientes (Transición a CP3)
- [ ] Incorporación final de la recolección de MS: Logística operativa de reenvío de métricas a la CPU con `OP_OBTENER_STICKS`.
- [ ] Definición funcional de `ALLOCATION_STRATEGY` y tabla de huecos libres para la asignación real a segmentos físicos.
- [ ] Interfaz operativa con módulo de `SWAP` para swap in / swap out provisto por Scheduler.

---

## Checkpoint 3: Sistema Total e Integración Full (02/05/2026)

### Objetivos Claves
- [ ] Estabilidad inquebrantable a pesar de fallas en CPU u otros subcomponentes.
- [ ] Resolución veloz de demoras o deadlock en `OP_ACTUALIZAR_CONTEXTO`.
- [ ] Manejo correcto de la compactación total del ambiente inter-MS por parte del Kernel Memory si surge fragmentación externa al punto de no encontrar segmentos contiguos para las lógicas operativas.
- [ ] Ejecutar el `script` general de Plu&Pray sin que Kernel Memory produzca memory leaks masivos sobre recursos del entorno de Linux Host.

---

## Tareas Extra Por Fase

### Limpieza de Código y Normativas ISO / C
- [x] Uso extensivo de las colecciones Commons UTN para evitar código `stdlib.h` hardcodeado (ej, uso de `dictionary_get()`, `list_add()`, `buffer_crear()`).
- [x] Limpieza de strings duplicados previendo memory leaks en los parseos de buffers binarios `t_paquetes` y liberación estricta mediante `paquete_destruir()`.
- [ ] Correr Valgrind con tests completos donde las dependencias y estructuras de Contextos tengan su `contexto_destruir()` disparado efectivamente siempre.
