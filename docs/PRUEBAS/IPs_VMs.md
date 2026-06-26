# Plug & Pray - Configuración de Red para Pruebas en VM

Este documento detalla la distribución de módulos en un entorno de red de Máquinas Virtuales (VM) y comandos rápidos para cambiar IPs usando `sed`.

---

## 1. Configuración de Red

Asumiendo una arquitectura de red con 3 PCs / VMs virtuales:

| Rol de la PC | Módulo(s) a Ejecutar | Ejemplo de IP de la VM |
| :--- | :--- | :--- |
| **PC1 (Coordinación)** | `kernel_scheduler`, `cpu`, `io` (SLEEP, STDIN, STDOUT) | `192.168.1.101` |
| **PC2 (Memoria)** | `kernel_memory`, `swap` | `192.168.1.102` |
| **PC3 (Hardware)** | `memory_stick` | `192.168.1.103` |

---

## 2. Compilación (En cada PC)

Ejecuta desde la raíz del proyecto para compilar todo o limpiar el compilado viejo:

```bash
# Limpiar binarios y objetos anteriores
make clean

# Compilar todos los módulos (compila utils primero de manera automática)
make all
```

---

## 3. Scripts de Reemplazo de IPs Rápido (`sed`)

Para no editar cada archivo a mano, ejecuta los siguientes comandos según corresponda en cada máquina virtual antes de iniciar las pruebas:

### **En PC1 (Coordinación - IP: 192.168.1.101)**
Ejecutar en la raíz para que el Scheduler y la CPU apunten al módulo Kernel Memory en la PC2:

```bash
# Modificar CPU para apuntar al Scheduler local (PC1) y a la Memoria (PC2)
sed -i 's/IP_KERNEL_SCHEDULER=127\.0\.0\.1/IP_KERNEL_SCHEDULER=192.168.1.101/g' cpu/*.config
sed -i 's/IP_KERNEL_MEMORY=127\.0\.0\.1/IP_KERNEL_MEMORY=192.168.1.102/g' cpu/*.config

# Modificar IO para apuntar al Scheduler local (PC1)
sed -i 's/IP_KERNEL_SCHEDULER=127\.0\.0\.1/IP_KERNEL_SCHEDULER=192.168.1.101/g' io/*.config

# Modificar Scheduler para apuntar a la Memoria (PC2)
sed -i 's/IP_KERNEL_MEMORY=127\.0\.0\.1/IP_KERNEL_MEMORY=192.168.1.102/g' kernel_scheduler/*.config
```

### **En PC2 (Memoria - IP: 192.168.1.102)**
El archivo `swap.config` debe apuntar al Kernel Memory local:

```bash
sed -i 's/IP_KERNEL_MEMORY=127\.0\.0\.1/IP_KERNEL_MEMORY=192.168.1.102/g' swap/*.config
```

### **En PC3 (Hardware - IP: 192.168.1.103)**
El archivo `memory_stick.config` debe apuntar a la IP de la Memoria (PC2):

```bash
sed -i 's/IP_KERNEL_MEMORY=127\.0\.0\.1/IP_KERNEL_MEMORY=192.168.1.102/g' memory_stick/*.config
```

---

## 4. Verificar IPs Modificadas

Para asegurarte de que las variables de IP quedaron bien configuradas:

```bash
grep -r "IP_" */*.config
```
