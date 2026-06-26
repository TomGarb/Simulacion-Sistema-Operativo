# Pruebas

Esta carpeta concentra la documentacion para validar el TP en tres niveles: pruebas manuales de catedra, pruebas automatizadas del repo y despliegue en VMs.

## Documentos

| Documento | Uso |
| --- | --- |
| [`ejecucion-manual.md`](./ejecucion-manual.md) | Orden de arranque manual para las pruebas preliminares de planificacion y memoria. |
| [`resultados-esperados.md`](./resultados-esperados.md) | Que se espera observar en logs para pruebas preliminares y scripts de CI. |
| [`resultados-preliminares-2026-06-20.md`](./resultados-preliminares-2026-06-20.md) | Resultado historico de una ejecucion manual completa. |
| [`red-vms.md`](./red-vms.md) | Distribucion sugerida de modulos por VM y comandos para ajustar IPs. |
| [`putty.md`](./putty.md) | Conexion SSH a VMs desde Windows con PuTTY. |

## Pruebas automatizadas principales

Desde la raiz del repositorio:

```bash
make ci-check
make ci-cp2
make ci-cp3
make ci-plug-n-pray
```

`make ci-full` agrupa unitarias, smoke, integracion CP2/CP3, analisis estatico advisory y Plug-n-Pray.

## Repositorio de scripts de catedra

Las pruebas manuales esperan tener disponible el repositorio hermano:

```text
../plug-n-pray-pruebas
```

Si esta en otra ubicacion, ajustar `SCRIPTS_BASEPATH` en `kernel_memory/*.config` o exportar `PLUG_TESTS_DIR` al ejecutar `scripts/ci/plug-n-pray.sh`.
