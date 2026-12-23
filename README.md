# TxSound Studio

DAW gratuito de **TxSound** (GPLv3), pensado para piezas audiovisuales cortas (autopromos de TV, spots, piezas de redes): grabar, editar y mezclar con los mismos conceptos y nombres que Pro Tools, Nuendo y Cubase. Es gratis siempre: no hay edición de pago.

Estado, decisiones y pendientes: [`docs/ESTADO.md`](docs/ESTADO.md).

## Compilar (Windows)

En local, con CMake, Visual Studio 2022, el SDK de ASIO, FFmpeg LGPL e Inno Setup 6 (no se usa GitHub Actions):

```
powershell -ExecutionPolicy Bypass -File herramientas\compilar-studio.ps1
```

Compila `TxSound Studio.exe` y crea `TxSound-Studio-Setup-<versión>.exe`. A mano:

```
cmake -B build -A x64 -DASIO_SDK_DIR=<ruta al SDK de ASIO> -DTXSTUDIO_FFMPEG_DIR=<ruta a FFmpeg LGPL compartido>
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
| `installer` | Instalador Inno Setup (`TxSoundStudio.iss`) |
| `herramientas` | Guion de compilación local |
| `common` | Submódulo `txsound-common`: aspecto TxSound, logo, LUFS |

## Licencia

GPLv3 (ver `LICENSE`). Usa Tracktion Engine (GPLv3/comercial), JUCE (AGPLv3/comercial), el SDK de ASIO de Steinberg (GPLv3/propietaria), FFmpeg (LGPLv3, DLL sin modificar) y LibAAF (GPLv2 o posterior, en `third_party/libaaf`).
