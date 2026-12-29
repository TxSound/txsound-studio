# Perfiles de trabajo

Un perfil dice cómo trabaja cada uno: a qué pista va cada clip al importar un AAF, de qué plantillas parte y cómo exporta. Studio trae uno, **General**. Los propios son carpetas en `Documentos\TxSound Studio\Perfiles`, una por perfil, y no van con el programa: son privados de cada equipo.

```
Documentos\TxSound Studio\Perfiles\
    Mi trabajo\
        perfil.json       lo escribes tú
        aprendido.json    lo escribe Studio con tus correcciones
        guiones.json      formatos de guion, aprendidos de lo que corriges
        Plantillas\       plantillas de proyecto (Archivo > Guardar como plantilla…)
        Exportaciones\    plantillas de exportación (Exportar > Plantillas…)
```

## perfil.json

```json
{
  "version": 1,
  "reparto": [
    { "pista": "Entrevistas", "nombres": ["entrevista*", "tot"], "color": "#e8a33d" },
    { "pista": "Narrador", "tipo": "voz", "nombres": ["narra*", "voz en off"] },
    { "pista": "Ambientes", "tipo": "efectos", "nombres": ["amb*", "fx"] },
    { "pista": "Bandas", "tipo": "musica", "nombres": ["mus*"] }
  ]
}
```

- **pista**: el nombre de la pista en la sesión. Si ya existe y hay sitio, se usa; si no, se crea. Nunca se borra nada.
- **nombres**: palabras que la señalan, en el nombre del clip o en el de su pista del AAF. Sin distinguir acentos ni mayúsculas, y sin contar los números. Con `*` al final vale el principio de la palabra. Si casan varias, gana la más larga: «voz en off» antes que «voz».
- **tipo**: `voz`, `musica` o `efectos`. La primera pista de cada tipo recibe los clips que solo se conocen por cómo suenan.
- **color**: opcional.
- **vo_db** (fuera de `reparto`): a cuántos dB por debajo del doblaje entran los Totales de la versión original. Si no está, −12.

El orden de la lista es el orden de las pistas nuevas.

## Cómo decide

1. Si ese nombre de clip ya se corrigió a mano, a la misma pista.
2. Las palabras de `nombres` en el nombre del clip.
3. Una palabra que se haya corregido hacia la misma pista en dos nombres distintos por lo menos.
4. Las palabras de `nombres` en el nombre de su pista del AAF.
5. Cómo suena.

Aprende al guardar la sesión: mira qué clips del reparto están ahora en otra pista. Para que olvide algo, se borra su línea de `aprendido.json`, o el archivo entero.

## Formatos de guion

El guion se lee por su estructura: tablas, columnas, encabezados, duraciones y etiquetas. Antes de montar nada se enseña lo entendido y se puede corregir. Lo corregido se guarda en `guiones.json`, y el siguiente guion con las mismas etiquetas sale bien solo. Una única línea corregida no crea una regla. Para olvidarlo todo, se borra el archivo.

## Plantillas de proyecto

Son sesiones normales sin clips, marcadores, vídeo ni automatización: quedan las pistas, sus colores, los plugins con sus ajustes, las salidas, los envíos y el objetivo de sonoridad. Se guardan con Archivo > Guardar como plantilla… y salen en la pantalla de inicio.

«Desde carpeta o zip…» crea una sesión con una plantilla y mete dentro todo lo que haya en la carpeta. Los AAF van uno detrás de otro, de la duración más larga a la más corta, con el reparto del perfil, un marcador con su nombre y su vídeo. Cada duración reserva sitio para todas sus versiones, con 5 segundos entre una y otra y un marcador de ciclo exacto en cada una. Los audios que ningún AAF usa quedan en pistas propias, en silencio y en color de aviso; si no hay ningún AAF, cada audio va a la pista que le toque por su nombre o por cómo suena. Al terminar, un resumen dice qué ha entrado, dónde y qué revisar. El zip se descomprime en la carpeta de la sesión y no se modifica.

## Plantillas de exportación

Cada una es un `.json` con una lista de `trabajos`, uno por cada archivo o grupo de archivos que se exporta. Lo normal es guardarlas desde Exportar > Plantillas…, pero se pueden escribir a mano:

```json
{
  "version": 1,
  "trabajos": [
    { "piezas": "marcadores", "mezcla": true, "pistas": [], "formato": "wav", "bits": 24, "frecuencia": 48000,
      "carpeta": "Exportaciones", "normalizar": true, "lufs": -23, "pico": -1 }
  ]
}
```

| Campo | Valor |
| --- | --- |
| `piezas` | `sesion`, o `marcadores`: una pieza por cada marcador de ciclo |
| `mezcla`, `pistas` | si sale la mezcla y qué pistas sueltas, por su nombre |
| `formato`, `bits`, `frecuencia`, `mono` | el archivo |
| `carpeta`, `nombre`, `sustituir` | dónde se guarda (dentro de la sesión, o una ruta entera), cómo se llama y si se pisa el anterior |
| `normalizar`, `lufs`, `pico` | nivel de entrega: LUFS integrados y dBTP |

Lo que no se ponga vale lo de siempre: la sesión entera, la mezcla, WAV de 24 bits a 48 kHz en Exportaciones.
