# Conexión a VMs con PuTTY

Para conectarte a las VMs desde Windows usando PuTTY:

## 1. Configuración de PuTTY

En el panel principal "Host Name (or IP address)" coloca la IP de la VM a la que te quieras conectar:

| VM a conectar | Rol en el TP | IP de Ejemplo |
| :--- | :--- | :--- |
| **PC1** | Coordinación (`kernel_scheduler`, `cpu`, `io`) | `192.168.1.101` |
| **PC2** | Memoria (`kernel_memory`, `swap`) | `192.168.1.102` |
| **PC3** | Hardware (`memory_stick`) | `192.168.1.103` |

### Parámetros Generales:
* **Port**: `22`
* **Connection type**: `SSH`

Presiona **Open** para iniciar la sesión.

---

## 2. Credenciales por Defecto
Una vez abierta la terminal, ingresa las credenciales de la cátedra:
* **login as**: `utnso`
* **password**: `utnso`

---

## 3. Guardar Sesión (Recomendado)
Para no re-escribir las IPs cada vez:
1. Coloca la IP en **Host Name**.
2. En **Saved Sessions** escribe un nombre identificatorio (ej: `Scheduler`, `Memory`, `Stick`).
3. Presiona **Save**.
4. La próxima vez solo haz doble click sobre la sesión guardada.