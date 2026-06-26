# Planificacion del TP Plug & Pray

## Objetivo
Este paquete documental resume la planificacion del TP 1C2026 a partir del enunciado. El foco es orientar responsabilidades, contratos entre modulos, criterios de calidad y una trazabilidad clara con los checkpoints oficiales.

Estos documentos son una guia auxiliar: la fuente de verdad sigue siendo [`../EnunciadoTP.md`](../EnunciadoTP.md) y la validacion documentada en [`../pruebas/`](../pruebas/).

## Como usar esta documentacion
1. Leer [`arquitectura-general.md`](./arquitectura-general.md) para entender el sistema completo.
2. Leer [`contratos-integracion.md`](./contratos-integracion.md) antes de definir sockets, opcodes y serializacion.
3. Usar cada archivo de `modulos/` como resumen auxiliar del comportamiento esperado de cada binario.
4. Mantener toda logica reutilizable en `utils/` y evitar duplicar conectividad, empaquetado, logging, config y estructuras comunes.

## Mapa de documentos
- [`arquitectura-general.md`](./arquitectura-general.md): arquitectura global, ciclos principales, criterios transversales y roadmap por checkpoint.
- [`contratos-integracion.md`](./contratos-integracion.md): mensajes, ownership de datos, handshakes y eventos asincronicos.
- [`modulos/kernel_scheduler.md`](./modulos/kernel_scheduler.md): planificacion, mutex, IO y orquestacion general.
- [`modulos/kernel_memory.md`](./modulos/kernel_memory.md): memoria principal, contextos, segmentacion, compactacion y swap.
- [`modulos/cpu.md`](./modulos/cpu.md): ciclo de instruccion, MMU, syscalls e interrupciones.
- [`modulos/memory_stick.md`](./modulos/memory_stick.md): memoria fisica simulada por stick.
- [`modulos/io.md`](./modulos/io.md): dispositivos `STDIN`, `STDOUT` y `SLEEP`.
- [`modulos/swap.md`](./modulos/swap.md): almacenamiento en archivo por bloques.

## Principios de diseno
- El sistema se trata como distribuido: cada modulo puede correr en otra maquina y debe tolerar reconexiones segun el enunciado.
- `Kernel Scheduler` decide la vida del Proceso; `Kernel Memory` es dueno del estado de memoria; `CPU` solo ejecuta e interpreta; `IO`, `Memory Stick` y `SWAP` son proveedores de servicio.
- Todo log obligatorio debe salir en `INFO` y quedar persistido en archivo.
- Las configuraciones deben permitir relanzar un modulo sin recompilar.
- La implementacion debe priorizar cohesion alta, bajo acoplamiento y un solo punto de verdad por responsabilidad.

## Cobertura por checkpoint
| Hito | Alcance esperado |
| --- | --- |
| Checkpoint 1 | Conexion inicial entre todos los modulos y base comun en `utils/`. |
| Checkpoint 2 | Scheduler con FIFO/RR, IO completo, mutex sin herencia, CPU completa sin memoria real, Kernel Memory con respuestas mock para memoria. |
| Checkpoint 3 | CPU completa, Kernel Memory con memoria principal real y `Memory Stick` completo, Scheduler con herencia y planificacion completa. |
| Entrega final | Integracion total con suspension, swap, compactacion, reconexiones y manejo integral de errores. |

## Convenciones compartidas
- `Proceso` se refiere al proceso simulado del TP; `modulo` se refiere al proceso real de Linux que corre el binario.
- Cada operacion asociada a un Proceso debe viajar con `pid`.
- Los nombres de estados, motivos de salida y tipos de IO deben definirse como enums compartidos.
- Las pruebas deben cubrir modulo aislado, contrato punto a punto e integracion de flujos completos.
