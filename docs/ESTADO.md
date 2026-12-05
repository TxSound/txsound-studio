# TxSound Studio — Estado del proyecto

Última actualización: 5 dic 2026 · Versión en curso: **0.1.0** (primera entrega)

## Producto

| | |
| --- | --- |
| Nombre | **TxSound Studio** (marca TX Sound) |
| Edición gratuita | **TxSound Studio Edu** — alumnos, GPLv3, licencia de regalo con código de producto `studio` |
| Edición de pago | **TxSound Studio** (Pro) — mismo motor, más adelante |
| Plataforma | Windows primero (ASIO + WASAPI). Código preparado para macOS (sin dependencias de Windows fuera de JUCE) |
| Objetivo | DAW sencillo y guiado para aprender con los conceptos y nombres de Pro Tools / Nuendo / Cubase. No sustituye a Nuendo en posproducción broadcast |

## Decisiones

| Fecha | Decisión |
| --- | --- |
| 5 dic 2026 | Motor Tracktion Engine sobre JUCE 8. Edu bajo GPLv3; licencia comercial de Tracktion solo cuando haya ventas de la Pro |
| 5 dic 2026 | Dependencias fijadas: **Tracktion Engine v3.2.0** + **JUCE 8.0.6+** (commit `19edd538`, el que fija Tracktion 3.2.0) |
| 5 dic 2026 | Compilación en GitHub Actions (`windows-latest`), como el Channel Strip. Repo recomendado **público**: cumple la GPL y los minutos de Actions son gratis |
| 5 dic 2026 | ASIO con el SDK oficial de Steinberg 2.3.4 bajo GPLv3 (copia en GitHub `jcelerier/asio-2`, commit fijado). La Pro necesitará la licencia propietaria de ASIO (gratuita, firmada con Steinberg) |
| 5 dic 2026 | Sesión = carpeta `Documentos\TxSound Studio\Sesiones\<nombre>\` con `<nombre>.txstudio`, `Audio\` y `Exportaciones\` (como una sesión de Pro Tools) |
| 5 dic 2026 | Pistas mono / estéreo; entradas físicas en mono por defecto y pares estéreo configurables (equivale a Setup > I/O de Pro Tools) |
| 5 dic 2026 | Inserts pre-fader, 5 por canal (A–E, como Pro Tools). Escaneo de VST3 fuera de proceso |
| 5 dic 2026 | El audio no se estira al cambiar el tempo (comportamiento por defecto de Pro Tools/Nuendo) |
| 5 dic 2026 | Exportación propia con normalización a sonoridad: render a 32 bits flotante → medida BS.1770 (LUFS integrados + true peak con sobremuestreo x4) → ganancia limitada por el techo dBTP → WAV 24 bits o 16 bits con dither TPDF → verificación del archivo final |
| 5 dic 2026 | Medición del master con una toma interna oculta al final de los inserts del master (compensa la ganancia del fader del master) |

## Pendiente de decidir

- **JUCE 9 / Tracktion 3.5.** Tracktion Engine ya desarrolla la 3.5 sobre JUCE 9 (render con LUFS, multicanal, ARA generalizado). Para la Edu (GPL) JUCE va bajo AGPLv3, así que da igual la licencia; para la Pro habría que revisar las condiciones de JUCE 9. Propuesta: seguir en 3.2/JUCE 8 hasta la 0.3 y migrar cuando Tracktion publique la etiqueta 3.5.
- **Licencias.** El código de `txsound-common` usa RSA-2048 con hasta 2 equipos (no Ed25519). Confirmar si se cambia el sistema o se corrige la documentación. En la Edu la licencia es de cortesía (GPL): no protege nada.

## Arquitectura

```
Source/
  Main.cpp                 Aplicación, ventana, proceso hijo de escaneo de plugins
  engine/
    StudioEngine           te::Engine + comportamientos (ventanas de plugin, progreso), sesión abierta, recientes
    Templates              Plantillas: vacía, voz, podcast, banda, mezcla musical, spot de TV (objetivo LUFS por plantilla)
    TrackHelpers           Pistas mono/estéreo, entradas, armado, inserts
    MeterTapPlugin         Toma de medida del master: picos, LUFS M/S/I, correlación, cola para espectro
    LoudnessExport         Exportación con normalización a sonoridad y verificación
    Licence.h              Licencia "studio" (txsound-common)
  ui/
    MainComponent          Menús, comandos, alterna Edición / Mezcla, pantalla de inicio
    TransportBar           Transporte, contador compases/minutos, tempo, metrónomo, ciclo
    EditView               Regla, cabeceras, clips con forma de onda, herramienta inteligente
    MixerView              Tiras de canal (entrada, inserts A–E, pan, fader, medidor, R/S/M) y master con LUFS
    LevelMeter, PluginWindow (con editor genérico para los plugins internos), Dialogs, HelpBar
  edu/
    HelpCatalog            Ayuda contextual con equivalencias Pro Tools / Nuendo (Resources/help/es.json)
    Shortcuts              Perfiles de atajos: estilo Pro Tools y estilo Cubase/Nuendo
common/                    Submódulo txsound-common (aspecto, LUFS, licencias)
```

## Versiones

### 0.1.0 — primera entrega (en curso)

Hecho y probado en Linux (compilación + interfaz bajo Xvfb, sin interfaz de audio):

- Pantalla de inicio: nueva sesión desde plantilla, sesiones recientes, abrir.
- Pistas mono/estéreo, nombre editable, R/S/M, selección.
- Importar audio (copia a la carpeta Audio de la sesión) y arrastrar archivos a la línea de tiempo.
- Edición: mover (también entre pistas del mismo formato), recortar bordes, fundidos con asas, fundidos cruzados automáticos al solapar, dividir en el cursor, eliminar, normalizar clip (pico −1 dBFS), ganancia de clip, deshacer/rehacer.
- Regla con compases, zona de ciclo arrastrando, desplazamiento automático, zoom (Ctrl+rueda / atajos).
- Grabación con metrónomo en pistas armadas (monitorización automática), tomas en `Audio\`.
- Mezclador: entrada por pista, 5 inserts (VST3 agrupados por fabricante, TxSound primero, y 6 básicos incluidos), pan, fader en dB, medidor de picos con retención y clip, R/S/M; master con inserts, fader, picos, LUFS M/S/I (clic en I para reiniciar), objetivo de la plantilla y correlación.
- Exportar mezcla WAV 24/16 bits, 44,1/48 kHz, normalización a LUFS con techo dBTP y informe de verificación (probado: −16,5 → −16,0 LUFS).
- Ajustes: audio (ASIO/WASAPI, búfer), entradas mono/estéreo, escaneo de plugins, perfil de atajos.
- Ayuda contextual en la barra inferior con equivalencias Pro Tools / Nuendo; Ayuda > Atajos.

Pendiente de probar en Windows: ASIO real, grabación, latencia, carga de los VST3 TxSound y de terceros, ventanas de plugin.

### Próximas entregas (propuesta)

- **0.2** Envíos a buses (aux) y pistas de bus, automatización de volumen y pan (lectura/escritura + dibujo), panel de medición con espectro (analizador de txsound-common) y goniómetro, MP3 (libmp3lame.dll), rejilla/ajuste a compases, instalador Inno Setup.
- **0.3** Audios de práctica: multipistas del profesor con mezcla de referencia y comparación A/B con ajuste de sonoridad; nombres de plugins internos en castellano.
- **0.4** Modo guiado: ejercicios paso a paso que comprueban acciones (crear pista, armar, grabar, cortar, fundido, insertar EQ, exportar a −23 LUFS…).
- **Más adelante** TxSound Connect integrado (clases a distancia y locución remota), edición Pro, macOS.

## Cómo se prueba

1. Push a `main` → GitHub Actions compila y publica el artefacto `TxSound-Studio-Edu-Windows` (zip con el .exe, LEEME y licencias).
2. Chema lo prueba en su PC con Windows y manda capturas.
