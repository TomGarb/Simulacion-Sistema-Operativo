# Red para pruebas finales en VMs

Distribucion sugerida de modulos en VMs y comandos rapidos para ajustar IPs usando `sed`.

> Objetivo real: que el TP funcione distribuido. La catedra avisa que si no corre en mas de una maquina, no se evalua.

---

## 1. Distribucion recomendada

| Rol de la PC | Modulo(s) a ejecutar | Ejemplo de IP |
| :--- | :--- | :--- |
| **PC1 (Coordinacion)** | `kernel_scheduler`, `cpu`, `io` (`SLEEP`, `STDIN`, `STDOUT`) | `192.168.1.101` |
| **PC2 (Memoria)** | `kernel_memory`, `swap` | `192.168.1.102` |
| **PC3 (Hardware)** | uno o mas procesos `memory_stick` | `192.168.1.103` |

Para pruebas finales, PC3 debe poder levantar varios Memory Sticks en simultaneo:

| Prueba | Memory Sticks requeridos |
| --- | --- |
| Base | `256` |
| Planificacion Corto Plazo | `256` |
| Memoria | `16`, `32`, `64`, `128` |
| Planificacion Mediano Plazo | `16`, `16`, `32`, `64` |
| Herencia de Prioridades | `16`, `16` |

Cada Memory Stick necesita puerto propio en su config. Ejemplo: `ms_1.config`, `ms_2.config`, `ms_3.config`, `ms_4.config`.

---

## 2. Preparacion previa en cada PC

Desde la raiz del proyecto, antes de la evaluacion, asegurarse de tener binarios y dependencias listas. El agente no ejecuta builds por regla del repo; esto es una guia para la preparacion humana del ambiente.

```bash
# Dependencia de catedra si no esta instalada
bash scripts/ci/install-deps.sh

# Compilacion manual previa, si corresponde
make clean
make all
```

No subas binarios ni ejecutables al repo.

---

## 3. Variables de red que tienen que quedar coherentes

### PC1 - Coordinacion (`192.168.1.101`)

CPU debe apuntar al Scheduler local y a Kernel Memory en PC2:

```bash
sed -i 's/IP_KERNEL_SCHEDULER=.*/IP_KERNEL_SCHEDULER=192.168.1.101/g' cpu/*.config
sed -i 's/IP_KERNEL_MEMORY=.*/IP_KERNEL_MEMORY=192.168.1.102/g' cpu/*.config
```

IO debe apuntar al Scheduler local:

```bash
sed -i 's/IP_KERNEL_SCHEDULER=.*/IP_KERNEL_SCHEDULER=192.168.1.101/g' io/*.config
```

Kernel Scheduler debe apuntar a Kernel Memory en PC2:

```bash
sed -i 's/IP_KERNEL_MEMORY=.*/IP_KERNEL_MEMORY=192.168.1.102/g' kernel_scheduler/*.config
```

### PC2 - Memoria (`192.168.1.102`)

Swap debe apuntar al Kernel Memory local:

```bash
sed -i 's/IP_KERNEL_MEMORY=.*/IP_KERNEL_MEMORY=192.168.1.102/g' swap/*.config
```

Kernel Memory debe escuchar en una IP/puerto accesible desde PC1 y PC3. Si el config usa solo `PUERTO_ESCUCHA`, validar firewall/puerto abierto.

### PC3 - Hardware (`192.168.1.103`)

Cada Memory Stick debe apuntar a Kernel Memory en PC2:

```bash
sed -i 's/IP_KERNEL_MEMORY=.*/IP_KERNEL_MEMORY=192.168.1.102/g' memory_stick/*.config
```

Si vas a levantar varios sticks, duplica configs y cambia `PUERTO_ESCUCHA`:

```text
memory_stick/ms_1.config -> PUERTO_ESCUCHA=8101
memory_stick/ms_2.config -> PUERTO_ESCUCHA=8102
memory_stick/ms_3.config -> PUERTO_ESCUCHA=8103
memory_stick/ms_4.config -> PUERTO_ESCUCHA=8104
```

---

## 4. Orden de arranque distribuido

1. PC2: Kernel Memory.
2. PC2: Swap.
3. PC3: todos los Memory Sticks requeridos por la prueba.
4. PC1: Kernel Scheduler con el script inicial de la prueba.
5. PC1: IOs requeridas (`SLEEP`, `STDIN`, `STDOUT`).
6. PC1: CPU(s) al final.

La CPU va al final porque al arrancar consulta Kernel Memory y se conecta a los Memory Sticks disponibles.

---

## 5. Verificacion rapida de red

```bash
grep -r "IP_" */*.config
ss -ltnp | grep -E '800|810|PUERTO'
ping 192.168.1.101
ping 192.168.1.102
ping 192.168.1.103
```

Si no conecta, NO toques codigo todavia. Primero revis IP, puerto, firewall, orden de arranque y que no haya un proceso viejo ocupando el puerto.
