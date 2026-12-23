# Probar la importación de AAF con un AAF real de Premiere

Studio 0.33.0. El AAF no se modifica nunca, y la importación entera se quita con un solo Ctrl+Z.

## 1. Exportar desde Premiere

1. Abre la secuencia y elige **Archivo > Exportar > AAF**.
2. Ajustes recomendados:
   - **Mezclar vídeo** (*Mixdown Video*): desactivado. Exporta el vídeo aparte, con la misma duración y el mismo TC.
   - **Dividir en mono** (*Breakout to Mono*): **desactivado**. Así las pistas estéreo llegan como estéreo.
   - **Frecuencia de muestreo**: 48000. **Bits**: 24.
   - **Archivos**: **Incrustar audio** (*Embed Audio*), para que todo vaya en un solo archivo. Si pasa de 2 GB, *Separate Audio*.
   - **Formato**: Broadcast Wave.
   - **Recortar archivos de audio** (*Trim Audio Files*) con **manipuladores** (*handles*) de 2 a 5 s, para poder alargar los clips.
3. Quita antes los clips anidados y las secuencias multicámara: el AAF no los describe bien en ningún programa.

## 2. Importar en Studio

1. Crea una sesión nueva y vacía.
2. **Archivo > Importar AAF…**, o arrastra el `.aaf` a la Edición.
3. Mira el resumen: pistas, clips, duración, fps y TC de inicio. Si falta audio, **Buscar en una carpeta…**.
4. Con la sesión vacía, deja la primera opción: *En su TC, y que la sesión empiece en…*
5. Importa después el vídeo (**Archivo > Importar vídeo…**), si no venía enlazado. Si lleva TC, cae en su sitio.

## 3. Qué comprobar

| Qué | Cómo |
|---|---|
| Sincronía | Compara tres puntos con Premiere: principio, mitad y final. Mismo TC y mismo cuadro |
| Fundidos | Uno de entrada, uno de salida y un cruzado de cada tipo (ganancia constante, potencia constante, exponencial) |
| Ganancia del clip | Un clip con ganancia fija y otro con puntos: los puntos salen en la línea de ganancia |
| Volumen y panorama de pista | Una pista con el fader a -6 dB y otra con automatización |
| Estéreo y mono | Una pista de cada tipo, y un clip con el canal derecho en mono |
| Audio de vídeo | Un clip cuyo audio venga de un MP4 o un MXF, con el audio sin incrustar |

## 4. Lo que no se importa

- Efectos y plugins de Premiere (EQ, reverb, Lumetri...), y la automatización del panorama.
- Cambios de velocidad: el clip suena a velocidad normal. Aplícalos en Premiere antes (*Procesar y reemplazar*).
- Más de un clip de vídeo: se enlaza el primero. Por eso conviene exportar el vídeo en un solo archivo.
- Las pistas 5.1 y 7.1 llegan como una pista mono por canal.

## 5. Si algo no cuadra

En la carpeta de la sesión, `Audio\<nombre del AAF>\Informe del AAF.txt` dice todo lo que traía el archivo: cada clip con
su TC, sus fundidos, sus archivos y los avisos de la lectura. Con ese informe y una captura de Premiere basta para
encontrar el fallo; no hace falta el AAF ni el audio.

Desde una ventana de comandos se puede leer un AAF sin abrir Studio:

    TxStudioEngineTests aaf "C:\ruta\secuencia.aaf" "C:\carpeta del audio"

## Pruebas automáticas

`TxStudioEngineTests aaf` usa diez AAF de ejemplo de LibAAF (Premiere, Media Composer y Pro Tools), copiados en
`Tests/datos/aaf`, y compara cada clip con lo que declara su autor. Con la carpeta `test` de LibAAF como argumento, los usa todos:

    TxStudioEngineTests aaf "W:\CLAUDE\TxSound\libaaf\origen\test"
