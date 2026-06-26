# Documentacion del TP

Este directorio concentra la documentacion util para implementar, probar y operar Plug & Pray.

## Fuente de verdad

La fuente de verdad del proyecto es:

1. [`EnunciadoTP.md`](./EnunciadoTP.md): contrato oficial del trabajo practico.
2. [`pruebas/`](./pruebas/): pruebas manuales/CI, comandos, resultados esperados, VMs y ejecuciones preliminares.

[`planificacion-tp/`](./planificacion-tp/) queda como guia auxiliar derivada del enunciado. Sirve para orientar arquitectura y contratos, pero no reemplaza al enunciado ni a la validacion documentada en pruebas.

## Lectura recomendada

1. [`EnunciadoTP.md`](./EnunciadoTP.md): contrato oficial del trabajo practico.
2. [`pruebas/README.md`](./pruebas/README.md): guia de pruebas manuales, CI y ejecucion en VMs.
3. [`planificacion-tp/README.md`](./planificacion-tp/README.md): resumen auxiliar de arquitectura, contratos entre modulos y alcance por checkpoint.

## Estructura

| Ruta | Contenido | Estado |
| --- | --- | --- |
| [`EnunciadoTP.md`](./EnunciadoTP.md) | Enunciado oficial del trabajo practico. | Fuente de verdad funcional. |
| [`pruebas/`](./pruebas/) | Comandos, resultados esperados, red/VMs y ejecuciones preliminares. | Principal para validacion. |
| [`planificacion-tp/`](./planificacion-tp/) | Diseno transversal, contratos de integracion y resumen por modulo. | Guia auxiliar derivada del enunciado. |

## Criterio de limpieza aplicado

- La carpeta vacia `docs/kernel_scheduler/` se elimino.
- La carpeta `docs/PRUEBAS/` se normalizo a `docs/pruebas/`.
- Las carpetas historicas por modulo se eliminaron para reducir ruido documental.
- La informacion operativa nueva se concentro en `docs/pruebas/` para que no quede dispersa.
