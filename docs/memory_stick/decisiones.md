# Memory Stick — Decisiones de Diseño

## Decisiones Arquitectónicas

### 1. Threading: Un thread por CPU

**Decisión:** Crear un nuevo thread para cada CPU que se conecta.

**Justificación:**
- Permite atender múltiples CPUs simultáneamente
- Simula comportamiento real de sistemas multiprocesador
- Evita que una CPU bloqueada por IO paralice otras

**Alternativa rechazada:** Usar un único thread con multiplexing (select/poll)
- Más complejo de implementar
- Menos realista

### 2. Mutex para protección de memoria

**Decisión:** Evaluar necesidad según cantidad de CPUs concurrentes.

**Posibilidades:**
- **Sin mutex:** Si se espera bajo contention (1-2 CPUs)
- **Con mutex:** Si se espera alto contention (3+ CPUs escritoras)

**Recomendación actual:** Sin mutex (simplifica implementación CP1)

### 3. Identidad de CPU

**Decisión:** Usar socket file descriptor como ID temporal.

**Formato:** `"## CPU <FD_SOCKET> Conectada"`
- Ejemplo: `"## CPU 6 Conectada"`

**Limitación:** El FD es volátil (reutilizable)

**Mejora futura:** En CP2, Kernel Memory enviará ID real de CPU post-handshake.

### 4. Manejo de errores de dirección inválida

**Decisión:** Loguear error y descartar operación (NO responder con error).

**Justificación:**
- Kernel Memory debe garantizar direcciones válidas
- CPU nunca debería solicitar direcciones inválidas
- Si ocurre, es indicativo de bug en Kernel Memory

**Alternativa:** Responder con paquete de error
- Más defensivo pero más complejo

### 5. Latencia de acceso

**Configuración:** `MEMORY_DELAY=1500` ms por defecto

**Justificación:**
- Simula latencia realista de RAM (~100-200 ns → escalado a ms)
- Permite observar comportamiento de planificación en CP2

**Valores sugeridos:**
- Desarrollo/debug: 100-500 ms
- Pruebas: 1000-2000 ms
- Estrés: 3000-5000 ms

---

## Decisiones de Implementación

### 1. Uso de malloc para memoria simulada

**Decisión:** `malloc()` en heap del proceso SWAP.

**Ventajas:**
- Simple
- Portable
- No requiere privilegios especiales

**Desventajas:**
- Limitado por memoria disponible
- No simula fallo real de RAM llena

**Alternativa:** Archivo memory-mapped (`mmap`)
- Mejor simulación pero más complejo

### 2. Gestión de threads

**Decisión:** `pthread_detach()` para auto-limpieza.

```c
pthread_create(&thread, NULL, atender_cpu, arg);
pthread_detach(&thread);  // Thread se auto-destruye al terminar
```

**Ventajas:**
- No necesitamos hacer `pthread_join()`
- Simplifica código del loop principal

**Desventajas:**
- No podemos esperar a finalización de threads en shutdown

### 3. Recepción de paquetes

**Decisión:** Usar `recibir_paquete()` de utils en cada thread.

**Flujo por thread:**

```c
while (1) {
    t_paquete *paq = recibir_paquete(fd_cliente);
    if (paq == NULL) break;  // Cliente desconectó
    
    // Procesar
    
    paquete_destruir(paq);
}
```

---

## Decisiones Pendientes (Completar durante CP2)

- [ ] ¿Usar mutex `pthread_mutex_t`? (evaluar contention real)
- [ ] ¿Estrategia de sincronización más sofisticada? (read-write locks, semáforos)
- [ ] ¿Máximo número de CPUs concurrentes?
- [ ] ¿Timeout para operaciones de lectura/escritura?
- [ ] ¿Qué hacer si malloc falla durante ejecución? (reasignar, avisar, terminar)

