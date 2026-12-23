# Perfiles de trabajo

Un perfil dice cómo trabaja cada uno: de momento, a qué pista va cada clip al importar un AAF. Studio trae uno, **General**. Los propios son carpetas en `Documentos\TxSound Studio\Perfiles`, una por perfil, y no van con el programa: son privados de cada equipo.

```
Documentos\TxSound Studio\Perfiles\
    Mi trabajo\
        perfil.json       lo escribes tú
        aprendido.json    lo escribe Studio con tus correcciones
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

El orden de la lista es el orden de las pistas nuevas.

## Cómo decide

1. Si ese nombre de clip ya se corrigió a mano, a la misma pista.
2. Las palabras de `nombres` en el nombre del clip.
3. Una palabra que se haya corregido hacia la misma pista en dos nombres distintos por lo menos.
4. Las palabras de `nombres` en el nombre de su pista del AAF.
5. Cómo suena.

Aprende al guardar la sesión: mira qué clips del reparto están ahora en otra pista. Para que olvide algo, se borra su línea de `aprendido.json`, o el archivo entero.
