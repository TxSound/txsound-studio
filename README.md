# TxSound Studio

DAW de aprendizaje de **TX Sound**: sencillo y guiado, con los mismos conceptos y nombres que Pro Tools, Nuendo y Cubase.

- **TxSound Studio Edu**: gratuita para alumnos, GPLv3.
- **TxSound Studio** (Pro): de pago, mismo motor (licencia comercial de Tracktion cuando haya ventas).

Estado, decisiones y pendientes: [`docs/ESTADO.md`](docs/ESTADO.md).

## Compilar

Windows (lo hace GitHub Actions en cada push a `main`; el ejecutable queda como artefacto):

```
cmake -B build -A x64 -DASIO_SDK_DIR=<ruta al SDK de ASIO>
cmake --build build --config Release --target TxStudio
```

Con copias locales de las dependencias: `-DJUCE_DIR=... -DTRACKTION_DIR=...`.
Linux (comprobación de compilación): `cmake -G Ninja -B build -DCMAKE_BUILD_TYPE=Release`.

## Estructura

| Carpeta | Contenido |
| --- | --- |
| `Source/engine` | Motor y sesión (`StudioEngine`), plantillas, pistas y entradas, exportación con LUFS, toma de medida del master |
| `Source/ui` | Ventana principal, transporte, ventana de edición, mezclador, medidores, diálogos |
| `Source/edu` | Ayuda contextual (equivalencias Pro Tools / Nuendo) y perfiles de atajos |
| `Resources/help/es.json` | Textos de ayuda (se editan sin tocar el código) |
| `common` | Submódulo `txsound-common`: aspecto TxSound, LUFS, licencias |

## Licencia

GPLv3 (ver `LICENSE`). Usa Tracktion Engine (GPLv3/comercial), JUCE (AGPLv3/comercial) y el SDK de ASIO de Steinberg (GPLv3/propietaria).
