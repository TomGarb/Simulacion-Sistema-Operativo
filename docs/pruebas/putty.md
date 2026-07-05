# Conexion a VMs con PuTTY

Guia minima para conectarse a las VMs desde Windows usando PuTTY durante las pruebas finales.

---

## 1. Sesiones recomendadas

En el panel principal **Host Name (or IP address)** coloca la IP de la VM:

| Sesion PuTTY | Rol en el TP | IP de ejemplo |
| :--- | :--- | :--- |
| `PC1-Scheduler-CPU-IO` | `kernel_scheduler`, `cpu`, `io` | `192.168.1.101` |
| `PC2-Memory-Swap` | `kernel_memory`, `swap` | `192.168.1.102` |
| `PC3-Memory-Sticks` | `memory_stick` | `192.168.1.103` |

Parametros generales:

- **Port:** `22`
- **Connection type:** `SSH`

Presiona **Open** para iniciar la sesion.

---

## 2. Credenciales por defecto

Credenciales usuales de la VM de catedra:

```text
login as: utnso
password: utnso
```

Si la VM del laboratorio cambia credenciales, usar las indicadas por el ayudante.

---

## 3. Guardar sesiones

Para no perder tiempo en los 10 minutos de preparacion:

1. Escribi la IP en **Host Name**.
2. En **Saved Sessions** escribi un nombre claro: `PC1-Scheduler-CPU-IO`, `PC2-Memory-Swap`, `PC3-Memory-Sticks`.
3. Presiona **Save**.
4. La proxima vez abris con doble click.

---

## 4. Terminales necesarias por prueba

Abri varias terminales PuTTY por VM segun la prueba:

| Prueba | PC1 | PC2 | PC3 |
| --- | --- | --- | --- |
| Base | Scheduler, CPU, IO SLEEP, y para memoria tambien STDIN/STDOUT | Kernel Memory, Swap | 1 Memory Stick |
| PCP | Scheduler, CPU, IO SLEEP | Kernel Memory, Swap | 1 Memory Stick |
| Memoria | Scheduler, CPU | Kernel Memory, Swap | 4 Memory Sticks |
| PMP | Scheduler, CPU, IO SLEEP, STDIN, STDOUT | Kernel Memory, Swap | 4 Memory Sticks |
| PHP | Scheduler, CPU, IO SLEEP | Kernel Memory, Swap | 2 Memory Sticks |

No improvises ventanas en el momento. Deja sesiones guardadas. La evaluacion se pierde por boludeces operativas tanto como por bugs de codigo.
