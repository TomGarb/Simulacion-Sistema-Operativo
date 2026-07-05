# Guía de Ejecución de Pruebas Finales (Plug & Pray)

Esta carpeta contiene las configuraciones específicas preparadas para cada una de las pruebas finales del Trabajo Práctico, parametrizadas de acuerdo a lo requerido por la cátedra.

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
