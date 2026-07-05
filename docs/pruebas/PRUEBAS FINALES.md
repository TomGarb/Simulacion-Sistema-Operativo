***Plug & Pray***

***Documento de pruebas Finales***

![][image1]  
*Your TP ran into a final test and needs to pass. We’re just collecting some tests info.*

Cátedra de Sistemas Operativos

Trabajo práctico Cuatrimestral

\-1C2026 \-  
Versión 1.0

# **Índice** {#índice}

[**Índice	2**](#índice)

[**Versión de Cambios	3**](#versión-de-cambios)

[**Criterios de Evaluación	4**](#criterios-de-evaluación)

[**Aclaraciones	4**](#aclaraciones)

[**Prueba Base	5**](#prueba-base)

[Procedimiento	5](#procedimiento)

[Resultados Esperados	5](#resultados-esperados)

[Configuración del sistema	5](#configuración-del-sistema)

[**Prueba Planificación Corto Plazo	6**](#prueba-planificación-corto-plazo)

[Procedimiento	6](#procedimiento-1)

[Resultados Esperados	6](#resultados-esperados-1)

[Configuración del sistema	6](#configuración-del-sistema-1)

[**Prueba Memoria	6**](#prueba-memoria)

[Procedimiento	7](#procedimiento-2)

[Resultados Esperados	7](#resultados-esperados-2)

[Configuración del sistema	7](#configuración-del-sistema-2)

[**Prueba Planificación Mediano Plazo	8**](#prueba-planificación-mediano-plazo)

[Procedimiento	8](#procedimiento-3)

[Resultados Esperados	8](#resultados-esperados-3)

[Configuración del sistema	8](#configuración-del-sistema-3)

[**Prueba Herencia de Prioridades	9**](#prueba-herencia-de-prioridades)

[Procedimiento	9](#procedimiento-4)

[Resultados Esperados	9](#resultados-esperados-4)

[Configuración del sistema	9](#configuración-del-sistema-4)

[**Prueba Estabilidad General	10**](#prueba-estabilidad-general)

[Procedimiento	10](#procedimiento-5)

[Resultados Esperados	10](#resultados-esperados-5)

# 

# **Versión de Cambios** {#versión-de-cambios}

*v1.0 (05/07/2026) Publicación Inicial de Pruebas Finales*

# **Criterios de Evaluación** {#criterios-de-evaluación}

Los grupos deberán concurrir al laboratorio habiendo corrido las pruebas y siendo conscientes de que las mismas funcionan en un entorno distribuido, es decir, **si el trabajo práctico no puede correr en más de una máquina el mismo no se evaluará**.

Al momento de realizar la evaluación los alumnos dispondrán de un máximo de **10 minutos[^1]** para configurar el ambiente en las computadoras del laboratorio y validar que las conexiones se encuentren funcionando mediante la ejecución de una prueba indicada por el ayudante, caso contrario se considerará que el grupo no se encuentra en condiciones de ser evaluado.

Los grupos contarán con **una única instancia de evaluación por fecha**, es decir, que ante un error no resoluble en el momento, se considerará que el grupo no puede continuar la evaluación y por lo tanto esa entrega se encuentra **desaprobada**, teniendo que presentarse en las siguientes si las hubiera.

# **Aclaraciones** {#aclaraciones}

La cátedra se reserva el derecho de modificar alguna o todas las pruebas, durante cada entrega o entre una entrega y otra, tanto en su procedimiento como en su configuración o scripts. En caso de hacerlo, las pruebas resultantes respetarán el enunciado del trabajo práctico y mantendrán el mismo criterio de evaluación pedagógica que las pruebas originales. 

Todos los scripts para realizar las pruebas que se enumeran en este documento se encuentran subidos al repositorio: [plug-n-pray-pruebas](http://faq.utnso.com.ar/plug-n-pray-pruebas-repo)

Dentro de las configuraciones propuestas en cada prueba puede haber casos de algunos procesos que no tengan su respectiva configuración, ya que contendrían valores que no afectan al resultado de la prueba en sí.

Los datos de los config que no son provistos en el documento de pruebas es porque dependen de la computadora o del desarrollo de los alumnos (por ejemplo IPs, Puertos o Paths), la configuración del log\_level siempre deberá estar en **INFO** y en aquellos procesos cuyo config solo tenga LOG\_LEVEL no se incluyen en el detalle.

Para el caso de los Memory Stick, el tamaño se encontrará entre paréntesis al lado de cada título de config, por ejemplo: *MemoryStick\_1.config (128)*

Será responsabilidad del grupo verificar las dependencias requeridas para la compilación, y en caso de requerir bibliotecas provistas por la cátedra, descargarlas e instalarlas en la vm.

**Está totalmente prohibido subir archivos binarios o ejecutables al repositorio**.

Además de ejecutar cada caso de prueba, se debe validar que los resultados obtenidos sean los esperados según los conceptos vistos en la materia y el enunciado del trabajo práctico.

# **Prueba Base** {#prueba-base}

## **Procedimiento** {#procedimiento}

1. Iniciar los módulos de IO, Kernel Memory, Kernel Scheduler, SWAP y 1 CPU.  
   1. Kernel Scheduler deberá iniciar con el script PLANI\_PRE\_0.prc.  
2. Esperar la finalización de los procesos.  
3. Repetir los dos pasos previos, utilizando esta vez el script MEMORIA\_PRE\_0.prc.

## **Resultados Esperados** {#resultados-esperados}

* Todos los módulos han iniciado y se han conectado exitosamente de acuerdo al diagrama de conectividad del enunciado  
* Todos los programas han iniciado y se han comportado según indican sus instrucciones exitosamente  
* Los procesos finalizan de acuerdo a las diversas condiciones.

## **Configuración del sistema** {#configuración-del-sistema}

| *KernelScheduler.config* | *KernelMemory.config* |
| :---- | :---- |
| LOG\_LEVEL\=INFO PLANIFICATION\_ALGORITHM\=CMN QUEUES\_ALGORITHMS\=\[FIFO,RR,FIFO,RR\] RR\_QUANTUM\=600 QUEUE\_PREEMPTION\=TRUE SUSPENSION\_TIMEOUT\=60000 | SEGMENT\_MAX\_SIZE\=256 ALLOCATION\_STRATEGY\=BEST INSTRUCTION\_DELAY\=250 COMPACTION\_DELAY\=30000 |
| *MemoryStick\_1.config (256)* |  |
| MEMORY\_DELAY\=1500 |  |

# 

# **Prueba Planificación Corto Plazo** {#prueba-planificación-corto-plazo}

## **Procedimiento** {#procedimiento-1}

1. Iniciar los módulos de IO, Kernel Memory, Kernel Scheduler, SWAP y 1 CPU.  
   1. Kernel Scheduler deberá iniciar con el script PCP.prc  
2. Esperar la finalización de los procesos.

## **Resultados Esperados** {#resultados-esperados-1}

* Los procesos se desalojan de acuerdo a las prioridades establecidas.

## **Configuración del sistema** {#configuración-del-sistema-1}

| *KernelScheduler.config* | *KernelMemory.config* |
| :---- | :---- |
| LOG\_LEVEL\=INFO PLANIFICATION\_ALGORITHM\=CMN QUEUES\_ALGORITHMS\=\[FIFO,RR,RR,RR\] RR\_QUANTUM\=1500 QUEUE\_PREEMPTION\=TRUE SUSPENSION\_TIMEOUT\=35000 | SEGMENT\_MAX\_SIZE\=256 ALLOCATION\_STRATEGY\=BEST INSTRUCTION\_DELAY\=500 COMPACTION\_DELAY\=30000 |
| *MemoryStick\_1.config (256)* |  |
| MEMORY\_DELAY\=1500 |  |

# **Prueba Memoria** {#prueba-memoria}

## **Procedimiento** {#procedimiento-2}

1. Iniciar los módulos de IO, Kernel Memory, Kernel Scheduler, SWAP y 1 CPU.  
   1. Kernel Scheduler deberá iniciar con el script PLANI\_MEM.prc  
2. Esperar la finalización de los procesos.  
3. Reiniciar la prueba cambiando el valor de configuración de Kernel Memory ALLOCATION\_STRATEGY por WORST.  
4. Esperar la finalización de los procesos.

## **Resultados Esperados** {#resultados-esperados-2}

* En una de las 2 estrategias de asignación de huecos libres se compacta la memoria.  
* Los valores leídos de la memoria luego de compactar son los mismos que al momento de escribirlos.

## **Configuración del sistema** {#configuración-del-sistema-2}

| *KernelScheduler.config* | *KernelMemory.config* |
| :---- | :---- |
| LOG\_LEVEL\=INFO PLANIFICATION\_ALGORITHM\=RR RR\_QUANTUM\=1500 QUEUE\_PREEMPTION\=TRUE SUSPENSION\_TIMEOUT\=35000 | SEGMENT\_MAX\_SIZE\=128 ALLOCATION\_STRATEGY\=BEST INSTRUCTION\_DELAY\=500 COMPACTION\_DELAY\=30000 |
| *MemoryStick\_1.config (16)* | *MemoryStick\_2.config (32)* |
| MEMORY\_DELAY\=1500 | MEMORY\_DELAY\=1500 |
| *MemoryStick\_1.config (64)* | *MemoryStick\_2.config (128)* |
| MEMORY\_DELAY\=1500 | MEMORY\_DELAY\=1500 |

# **Prueba Planificación Mediano Plazo** {#prueba-planificación-mediano-plazo}

## **Procedimiento** {#procedimiento-3}

1. Iniciar los módulos de IO, Kernel Memory, Kernel Scheduler, SWAP y 1 CPU.  
   1. Kernel Scheduler deberá iniciar con el script PMP.prc  
2. Ante cada petición de STDIN, ingresar un texto.  
3. Esperar la finalización de los procesos.

## **Resultados Esperados** {#resultados-esperados-3}

* Los procesos se desbloquean de acuerdo a lo indicado en el enunciado.

## **Configuración del sistema** {#configuración-del-sistema-3}

| *KernelScheduler.config* | *KernelMemory.config* |
| :---- | :---- |
| LOG\_LEVEL\=INFO PLANIFICATION\_ALGORITHM\=CMN QUEUES\_ALGORITHMS\=\[FIFO,FIFO,FIFO,FIFO\] RR\_QUANTUM\=1500 QUEUE\_PREEMPTION\=TRUE SUSPENSION\_TIMEOUT\=10000 | SEGMENT\_MAX\_SIZE\=128 ALLOCATION\_STRATEGY\=BEST INSTRUCTION\_DELAY\=500 COMPACTION\_DELAY\=30000 |
| *MemoryStick\_1.config (16)* | *MemoryStick\_2.config (16)* |
| MEMORY\_DELAY\=1500 | MEMORY\_DELAY\=1500 |
| *MemoryStick\_1.config (32)* | *MemoryStick\_2.config (64)* |
| MEMORY\_DELAY\=1500 | MEMORY\_DELAY\=1500 |

# **Prueba Herencia de Prioridades** {#prueba-herencia-de-prioridades}

## **Procedimiento** {#procedimiento-4}

1. Iniciar los módulos de IO, Kernel Memory, Kernel Scheduler, SWAP y 1 CPU.  
   1. Kernel Scheduler deberá iniciar con el script PHP.prc  
2. Esperar a que solo queden los procesos creados a partir del script PHP\_3.prc

## **Resultados Esperados** {#resultados-esperados-4}

Se puede observar correctamente los cambios de prioridades temporales.

## **Configuración del sistema** {#configuración-del-sistema-4}

| *KernelScheduler.config* | *KernelMemory.config* |
| :---- | :---- |
| LOG\_LEVEL\=INFO PLANIFICATION\_ALGORITHM\=CMN QUEUES\_ALGORITHMS\=\[FIFO,FIFO,FIFO,FIFO,FIFO,FIFO\] RR\_QUANTUM\=1500 QUEUE\_PREEMPTION\=TRUE SUSPENSION\_TIMEOUT\=10000 | SEGMENT\_MAX\_SIZE\=128 ALLOCATION\_STRATEGY\=BEST INSTRUCTION\_DELAY\=500 COMPACTION\_DELAY\=30000 |
| *MemoryStick\_1.config (16)* | *MemoryStick\_2.config (16)* |
| MEMORY\_DELAY\=1500 | MEMORY\_DELAY\=1500 |

# 

# **Prueba Estabilidad General** {#prueba-estabilidad-general}

## **Procedimiento** {#procedimiento-5}

1. Iniciar los módulos indicados por el ayudante evaluador con las configuraciones indicadas.  
2. Esperar las indicaciones del ayudante evaluador.

## **Resultados Esperados** {#resultados-esperados-5}

No se observan esperas activas ni memory leaks.

[^1]:  Recomendamos leer la [Guía de Deploy](https://docs.utnso.com.ar/guias/herramientas/deploy)
