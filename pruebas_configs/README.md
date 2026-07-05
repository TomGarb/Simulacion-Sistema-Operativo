# Guía de Ejecución de Pruebas Finales (Plug & Pray)

Esta carpeta contiene las configuraciones específicas preparadas para cada una de las pruebas finales del Trabajo Práctico, parametrizadas de acuerdo a lo requerido por la cátedra.

## Alcance de estas configuraciones

Las carpetas `pruebas_configs/<prueba>/` son la fuente de configuración para las pruebas finales. Los archivos `.config` que viven en la raíz de cada módulo (`cpu/cpu.config`, `kernel_memory/kernel_memory.config`, etc.) quedan como defaults/base de desarrollo y no reemplazan a estas configuraciones por prueba.

Los valores funcionales de cada prueba (algoritmos, delays, tamaños, puertos, `SEGMENT_MAX_SIZE`, cantidad de Memory Sticks y `LOG_LEVEL`) están fijados para coincidir con `docs/pruebas/PRUEBAS FINALES.md`. No los cambies para "acomodar" una corrida: si una prueba falla, primero revisá ejecución, orden de arranque, scripts `.prc` e IPs.

## Ejecución local vs VMs

Por defecto, estas configuraciones están preparadas para una ejecución local en una sola máquina usando `127.0.0.1`.

Para correr en VMs o máquinas distintas, antes de levantar los módulos hay que reemplazar las IPs por direcciones alcanzables dentro de la red del laboratorio:

- `IP_KERNEL_MEMORY`: IP real donde corre `kernel_memory`.
- `IP_KERNEL_SCHEDULER`: IP real donde corre `kernel_scheduler`.
- `IP_ESCUCHA`: IP que publica cada `memory_stick` para que `cpu` y `kernel_memory` puedan conectarse. No debe quedar en `127.0.0.1` si esos módulos corren en otra máquina.

Podés usar el helper:

```bash
bash scripts/patch-test-ips.sh \
  --test 4_PRUEBA_PMP \
  --kernel-memory-ip 192.168.0.10 \
  --kernel-scheduler-ip 192.168.0.11 \
  --memory-stick-ip 192.168.0.12
```

Si todos los módulos corren en la misma VM pero no querés usar loopback:

```bash
bash scripts/patch-test-ips.sh --test 1_PRUEBA_BASE --all-same-ip 192.168.0.10
```

## Compilación previa
Asegúrate de compilar todo el proyecto antes de correr las pruebas:
```bash
make clean && make all
```

---

## 1. PRUEBA BASE

### Para script `PLANI_PRE_0.prc`

Ejecutar los siguientes comandos en diferentes pestañas de terminal en el orden recomendado:

1. **Kernel Memory:**
   ```bash
   ./kernel_memory/bin/kernel_memory pruebas_configs/1_PRUEBA_BASE/kernel_memory.config
   ```
2. **Swap:**
   ```bash
   ./swap/bin/swap pruebas_configs/1_PRUEBA_BASE/swap.config
   ```
3. **Memory Stick (Tamaño 256):**
   ```bash
   ./memory_stick/bin/memory_stick pruebas_configs/1_PRUEBA_BASE/memory_stick_1.config 256
   ```
4. **Kernel Scheduler:**
   ```bash
   ./kernel_scheduler/bin/kernel_scheduler pruebas_configs/1_PRUEBA_BASE/kernel_scheduler.config PLANI_PRE_0.prc
   ```
5. **IO SLEEP:**
   ```bash
   ./io/bin/io pruebas_configs/1_PRUEBA_BASE/io.config SLEEP
   ```
6. **CPU 0:**
   ```bash
   ./cpu/bin/cpu pruebas_configs/1_PRUEBA_BASE/cpu.config 0
   ```

### Para script `MEMORIA_PRE_0.prc`
Reiniciar los módulos limpiamente y correr con los mismos comandos, excepto Scheduler e IOs adicionales:

* **Kernel Scheduler:**
  ```bash
  ./kernel_scheduler/bin/kernel_scheduler pruebas_configs/1_PRUEBA_BASE/kernel_scheduler.config MEMORIA_PRE_0.prc
  ```
* **IO STDIN:**
  ```bash
  ./io/bin/io pruebas_configs/1_PRUEBA_BASE/io.config STDIN
  ```
* **IO STDOUT:**
  ```bash
  ./io/bin/io pruebas_configs/1_PRUEBA_BASE/io.config STDOUT
  ```

---

## 2. PRUEBA PLANIFICACIÓN CORTO PLAZO (PCP)

Ejecutar en orden:

1. **Kernel Memory:**
   ```bash
   ./kernel_memory/bin/kernel_memory pruebas_configs/2_PRUEBA_PCP/kernel_memory.config
   ```
2. **Swap:**
   ```bash
   ./swap/bin/swap pruebas_configs/2_PRUEBA_PCP/swap.config
   ```
3. **Memory Stick (Tamaño 256):**
   ```bash
   ./memory_stick/bin/memory_stick pruebas_configs/2_PRUEBA_PCP/memory_stick_1.config 256
   ```
4. **Kernel Scheduler:**
   ```bash
   ./kernel_scheduler/bin/kernel_scheduler pruebas_configs/2_PRUEBA_PCP/kernel_scheduler.config PCP.prc
   ```
5. **IO SLEEP:**
   ```bash
   ./io/bin/io pruebas_configs/2_PRUEBA_PCP/io.config SLEEP
   ```
6. **CPU 0:**
   ```bash
   ./cpu/bin/cpu pruebas_configs/2_PRUEBA_PCP/cpu.config 0
   ```

---

## 3. PRUEBA MEMORIA (BEST vs WORST)

### Corrida 1: Estrategia BEST
Levanta 4 Memory Sticks con sus respectivos tamaños definidos en sus configuraciones:

1. **Kernel Memory:**
   ```bash
   ./kernel_memory/bin/kernel_memory pruebas_configs/3_PRUEBA_MEMORIA_BEST/kernel_memory.config
   ```
2. **Swap:**
   ```bash
   ./swap/bin/swap pruebas_configs/3_PRUEBA_MEMORIA_BEST/swap.config
   ```
3. **Memory Stick 1 (Tamaño 16):**
   ```bash
   ./memory_stick/bin/memory_stick pruebas_configs/3_PRUEBA_MEMORIA_BEST/memory_stick_1.config 16
   ```
4. **Memory Stick 2 (Tamaño 32):**
   ```bash
   ./memory_stick/bin/memory_stick pruebas_configs/3_PRUEBA_MEMORIA_BEST/memory_stick_2.config 32
   ```
5. **Memory Stick 3 (Tamaño 64):**
   ```bash
   ./memory_stick/bin/memory_stick pruebas_configs/3_PRUEBA_MEMORIA_BEST/memory_stick_3.config 64
   ```
6. **Memory Stick 4 (Tamaño 128):**
   ```bash
   ./memory_stick/bin/memory_stick pruebas_configs/3_PRUEBA_MEMORIA_BEST/memory_stick_4.config 128
   ```
7. **Kernel Scheduler:**
   ```bash
   ./kernel_scheduler/bin/kernel_scheduler pruebas_configs/3_PRUEBA_MEMORIA_BEST/kernel_scheduler.config PLANI_MEM.prc
   ```
8. **CPU 0:**
   ```bash
   ./cpu/bin/cpu pruebas_configs/3_PRUEBA_MEMORIA_BEST/cpu.config 0
   ```

### Corrida 2: Estrategia WORST
Reiniciar limpiamente y ejecutar exactamente los mismos comandos pero utilizando la ruta de la carpeta `3_PRUEBA_MEMORIA_WORST/`:

1. **Kernel Memory:**
   ```bash
   ./kernel_memory/bin/kernel_memory pruebas_configs/3_PRUEBA_MEMORIA_WORST/kernel_memory.config
   ```
2. **Swap:**
   ```bash
   ./swap/bin/swap pruebas_configs/3_PRUEBA_MEMORIA_WORST/swap.config
   ```
3. **Memory Sticks (16, 32, 64, 128):**
   ```bash
   ./memory_stick/bin/memory_stick pruebas_configs/3_PRUEBA_MEMORIA_WORST/memory_stick_1.config 16
   ./memory_stick/bin/memory_stick pruebas_configs/3_PRUEBA_MEMORIA_WORST/memory_stick_2.config 32
   ./memory_stick/bin/memory_stick pruebas_configs/3_PRUEBA_MEMORIA_WORST/memory_stick_3.config 64
   ./memory_stick/bin/memory_stick pruebas_configs/3_PRUEBA_MEMORIA_WORST/memory_stick_4.config 128
   ```
4. **Kernel Scheduler:**
   ```bash
   ./kernel_scheduler/bin/kernel_scheduler pruebas_configs/3_PRUEBA_MEMORIA_WORST/kernel_scheduler.config PLANI_MEM.prc
   ```
5. **CPU 0:**
   ```bash
   ./cpu/bin/cpu pruebas_configs/3_PRUEBA_MEMORIA_WORST/cpu.config 0
   ```

---

## 4. PRUEBA PLANIFICACIÓN MEDIANO PLAZO (PMP)

Levanta 4 Memory Sticks con sus respectivos tamaños:

1. **Kernel Memory:**
   ```bash
   ./kernel_memory/bin/kernel_memory pruebas_configs/4_PRUEBA_PMP/kernel_memory.config
   ```
2. **Swap:**
   ```bash
   ./swap/bin/swap pruebas_configs/4_PRUEBA_PMP/swap.config
   ```
3. **Memory Stick 1 (Tamaño 16):**
   ```bash
   ./memory_stick/bin/memory_stick pruebas_configs/4_PRUEBA_PMP/memory_stick_1.config 16
   ```
4. **Memory Stick 2 (Tamaño 16):**
   ```bash
   ./memory_stick/bin/memory_stick pruebas_configs/4_PRUEBA_PMP/memory_stick_2.config 16
   ```
5. **Memory Stick 3 (Tamaño 32):**
   ```bash
   ./memory_stick/bin/memory_stick pruebas_configs/4_PRUEBA_PMP/memory_stick_3.config 32
   ```
6. **Memory Stick 4 (Tamaño 64):**
   ```bash
   ./memory_stick/bin/memory_stick pruebas_configs/4_PRUEBA_PMP/memory_stick_4.config 64
   ```
7. **Kernel Scheduler:**
   ```bash
   ./kernel_scheduler/bin/kernel_scheduler pruebas_configs/4_PRUEBA_PMP/kernel_scheduler.config PMP.prc
   ```
8. **IO SLEEP:**
   ```bash
   ./io/bin/io pruebas_configs/4_PRUEBA_PMP/io.config SLEEP
   ```
9. **IO STDIN:**
   ```bash
   ./io/bin/io pruebas_configs/4_PRUEBA_PMP/io.config STDIN
   ```
10. **IO STDOUT:**
    ```bash
    ./io/bin/io pruebas_configs/4_PRUEBA_PMP/io.config STDOUT
    ```
11. **CPU 0:**
    ```bash
    ./cpu/bin/cpu pruebas_configs/4_PRUEBA_PMP/cpu.config 0
    ```

*Nota:* Ingresa textos de 16 caracteres ante cada solicitud de STDIN (ej. `AAAABBBBCCCCDDDD`, `1111222233334444`).

---

## 5. PRUEBA HERENCIA DE PRIORIDADES (PHP)

Levanta 2 Memory Sticks de 16 bytes cada una:

1. **Kernel Memory:**
   ```bash
   ./kernel_memory/bin/kernel_memory pruebas_configs/5_PRUEBA_PHP/kernel_memory.config
   ```
2. **Swap:**
   ```bash
   ./swap/bin/swap pruebas_configs/5_PRUEBA_PHP/swap.config
   ```
3. **Memory Stick 1 (Tamaño 16):**
   ```bash
   ./memory_stick/bin/memory_stick pruebas_configs/5_PRUEBA_PHP/memory_stick_1.config 16
   ```
4. **Memory Stick 2 (Tamaño 16):**
   ```bash
   ./memory_stick/bin/memory_stick pruebas_configs/5_PRUEBA_PHP/memory_stick_2.config 16
   ```
5. **Kernel Scheduler:**
   ```bash
   ./kernel_scheduler/bin/kernel_scheduler pruebas_configs/5_PRUEBA_PHP/kernel_scheduler.config PHP.prc
   ```
6. **IO SLEEP:**
   ```bash
   ./io/bin/io pruebas_configs/5_PRUEBA_PHP/io.config SLEEP
   ```
7. **CPU 0:**
   ```bash
   ./cpu/bin/cpu pruebas_configs/5_PRUEBA_PHP/cpu.config 0
   ```
