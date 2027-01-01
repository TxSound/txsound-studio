# Perfiles de atajos: revisión contra los manuales oficiales

Revisión del 21 de diciembre de 2026. Pro Tools y Cubase / Nuendo los comprueba Chema con los programas delante. Reaper, FL Studio,
Logic Pro y Studio One se han contrastado tecla a tecla con la documentación que publica cada fabricante.

| Perfil | Documento |
|---|---|
| Reaper | ReaperUserGuide786c.pdf (reaper.fm/userguide.php) |
| FL Studio | Manual en línea, página «Shortcuts» (image-line.com) |
| Logic Pro | Guía de Apple, versión actual: Global Commands, Main Window Tracks, Main Window Tracks and Various Editors, Various Windows; Comando+B, en la página de bounce |
| Studio One | Manual en línea 8.2 (fenderstudiopromanual.fender.com: el programa se llama ahora Fender Studio Pro) |
| Ableton Live | Manual en línea de Live 12, «Live Keyboard Shortcuts» (ableton.com) |

En `Source/edu/Shortcuts.cpp`, la primera parte de cada perfil es lo que sale en su manual. La segunda son teclas de Studio.

## Ableton Live (0.75)

Contrastado con el capítulo de atajos del manual de Live 12 (ableton.com), teclas de Windows. Solo están las órdenes que existen en Studio.

| En Live | En Studio | Diferencia |
|---|---|---|
| Ctrl+Mayús+T, pista MIDI | Pista de instrumento | |
| Ctrl+Alt+T, pista de retorno | Pista de efectos | |
| Ctrl+T, pista de audio | Pista mono | Live no distingue mono de estéreo |
| 0, desactivar la selección | Silenciar clips | |
| W, ajustar el ancho | Ver toda la sesión | |
| Ctrl+4, ajustar a la cuadrícula | Rejilla | |
| M, teclado MIDI del ordenador | Teclado MIDI | |

**Sin equivalente en Studio:** vista Sesión, escenas y clips en bucle (Tab, Ctrl+I); modo dibujo (B); Warp y marcadores de Warp; cuantizar (Ctrl+U); consolidar (Ctrl+J); capturar MIDI (Ctrl+Mayús+C); congelar pista; cuadrícula más fina o más ancha (Ctrl+1, Ctrl+2); tresillos (Ctrl+3); mapas MIDI y de teclas (Ctrl+M, Ctrl+K); racks y macros; Hot-Swap (Q); acordes y herramientas del editor MIDI.

**Distinto a propósito:** Mover el clip al cursor va en Ctrl+Mayús+L, porque Ctrl+L es el ciclo. Ctrl+K (en Live, mapa de teclas) repite el clip varias veces, y Ctrl+M (mapa MIDI) queda libre: Studio no tiene esos mapas. Las órdenes que Live no tiene llevan teclas de Studio: marcadores, fundidos, pinchazo, importar y selección por timecode.

## Teclas de Studio (el manual no trae ninguna o no la publica)

- **Reaper:** metrónomo (el manual dice que no tiene tecla de fábrica), fundidos, normalizar, quitar solos, nuevas pistas, importar,
  retrospectiva, ciclo a la selección, pinchazo, selección por TC; Mayús+B y Mayús+N repiten `[` y `]`, incómodas en teclado español.
- **FL Studio:** ciclo, nuevas pistas, importar, retrospectiva, fundidos, ciclo a la selección, pinchazo, selección por TC; Mayús+B y Mayús+N.
- **Logic Pro:** fundidos, pinchazo (la suya lleva la tecla Control del Mac, que en Windows no existe), selección por TC; `/` del numérico repite `/`.
- **Studio One:** volver al inicio, importar, retrospectiva, fundidos, selección por TC (su manual no publica una lista completa de teclas).

- **Todos (0.36):** cortar hasta el cursor, Mayús+Alt+A (desde el inicio) y Mayús+Alt+S (hasta el final); cursor al inicio y al final del clip,
  Ctrl+Inicio y Ctrl+Fin. Además, con el perfil de Pro Tools A y S (Trim Start / End to Insertion, con Keyboard Focus) y con el de Cubase / Nuendo
  E, D y L. Las de estos dos perfiles las confirma Chema con los programas delante.

- **Todos (0.41):** F1 abre y cierra el Asistente guiado.

- **Todos (0.43):** Alt + Mayús + E abre y cierra el editor de canal.

- **Todos (0.44):** Ctrl+D duplica y Ctrl+K duplica varias veces (en Nuendo, las suyas; con el perfil de Pro Tools, además, Alt+R, su Repeat).
  Ctrl+Mayús+S, Guardar sesión como. Alt+Mayús+K, teclado MIDI en pantalla.

- **Todos (0.45):** Mayús + I pone la pista elegida en «Entrada» (se oye siempre lo que entra) o la devuelve a «Auto».
- **Todos (0.51):** F7 abre el procesado offline directo del clip elegido.

- **Todos (0.67):** Alt + M, mute de los clips elegidos (la de Cubase y Nuendo); Alt + Mayús + G activa y desactiva los grupos enlazados.
  Con el perfil de Pro Tools, además, Ctrl + M (Mute Clips) y Ctrl + G (nuevo grupo con las pistas elegidas).

## Teclado español (0.42)

Los manuales dan teclas del teclado americano. Studio mira qué teclado hay puesto en Windows y las adapta:

1. Si el teclado tiene esa tecla, igual. Si el carácter va con Mayús, se añade: la `/` de Logic es Mayús + 7.
2. Si va con AltGr, o no está, se usa la tecla que ocupa el mismo sitio: Ctrl + `]` de Pro Tools es Ctrl + `+`.
3. Un acento suelto (´ `) espera a la letra siguiente y no sirve sin Ctrl o Alt: esa tecla se quita, y queda la otra que tenga la orden.
4. Si la tecla resultante ya la usa otra orden, manda la que ya estaba.

## Corregido al revisar (respecto a la 0.10.0)

- Reaper: Inicio vuelve al principio (era Ctrl+Inicio); Re Pág y Av Pág cambian la altura de las pistas; Ctrl+Av Pág ve toda la sesión;
  Ctrl+P abre los ajustes. Se quitan `,` y `.` para desplazar clips: en Reaper mueven la selección de tiempo.
- Logic: la rejilla es Comando+G (era G); importar, Comando+I; quitar solos, Opción+S; ventana de mezcla, Comando+2; también Comando+E para exportar.
- Studio One: Mayús+E y Mayús+W cambian la altura de las pistas.
