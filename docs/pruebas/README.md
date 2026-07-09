# Pruebas

Esta carpeta concentra la documentacion para validar el TP contra las pruebas finales Plug & Pray, despliegue en VMs y conexion desde Windows.

## Documento principal

| Documento | Uso |
| --- | --- |
| [`PRUEBAS FINALES.md`](./PRUEBAS%20FINALES.md) | Fuente principal de catedra para la evaluacion final. |
| [`resultados-esperados.md`](./resultados-esperados.md) | Guia operativa prueba por prueba: que levantar, que configurar y que observar en logs. |
| [`diagnostico-pruebas-finales.md`](./diagnostico-pruebas-finales.md) | Diagnostico de red flags observado al correr las pruebas finales con logs y timestamps. |
| [`auditoria-hardcode-logs.md`](./auditoria-hardcode-logs.md) | Revision de hardcode, logs y acoplamientos ambientales en codigo/configs. |
| [`red-vms.md`](./red-vms.md) | Distribucion de modulos por VM y ajustes de IP/puertos para correr distribuido. |
| [`putty.md`](./putty.md) | Sesiones SSH recomendadas desde Windows con PuTTY. |

## Regla de uso

Desde ahora, las pruebas finales mandan. Los documentos historicos/preliminares solo sirven como referencia si no contradicen `PRUEBAS FINALES.md`.

## Repositorio de scripts de catedra

Las pruebas manuales esperan tener disponible el repositorio hermano:

```text
../plug-n-pray-pruebas
```

Si esta en otra ubicacion, ajustar `SCRIPTS_BASEPATH` en `kernel_memory/*.config`.
