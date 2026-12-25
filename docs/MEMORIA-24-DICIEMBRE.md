# Qué dejó el PC sin memoria el 24 de diciembre

**Fue una prueba, no Studio en uso.** A las 18:15 se leían AAF dañados a propósito con un programa de pruebas (`banco.exe`), varios a la vez y sin tope de memoria. Windows avisó de falta de memoria a las 18:17, 18:19 y 18:22, y a las 18:22:11 ese programa se cerró con error.

Se juntaron tres cosas:

1. **La prueba no tenía tope.** El lector de AAF de entonces, con ciertos archivos dañados, pedía memoria sin parar. Era un fallo real de lectura, y la 0.56.1 lo corrigió.
2. **El PC ya iba cargado.** Unos minutos después de parar la prueba seguían comprometidos 26 de los 32,5 GB. Los programas abiertos que más usaban eran SoundID Reference (3 GB), los dos servidores de Waves (2,2 GB) y el navegador.
3. **Hay poco margen de Windows.** El archivo de paginación era de unos 2 GB. Sin él, cuando se llena la memoria física no queda reserva.

El registro de Windows no dice cuánto usó la prueba en su peor momento: solo nombra los cuatro programas mayores en cada aviso.

## Se ha medido si Studio tiene una fuga

| Prueba (Studio 0.58.0) | Memoria a mitad | Al final |
|---|---|---|
| Abrir y cerrar 80 veces un proyecto con audio y vídeo | 118 MB | 119 MB |
| Reproducir minuto y medio con vídeo y medidores | 136 MB | 136 MB |
| Leer 200 AAF seguidos | 129 MB | 129 MB |

- Las 18 baterías del motor, de cuatro en cuatro: el PC pasa de 8,3 a 8,5 GB y vuelve a 8,2 GB al acabar. Ningún proceso de prueba pasó de 61 MB.
- 400 AAF dañados con el lector actual, hechos con el mismo generador de aquel día: el que más usó, 24 MB. Ninguno se cerró ni se colgó.

**No hay fuga que corregir.** No se ha medido una jornada entera de trabajo con plugins de otras marcas: su memoria depende de cada plugin.

## Lo que ha cambiado

- Prueba nueva, `TxStudioUiTests memoria`, que falla si la memoria crece al repetir lo mismo.
- Los AAF dañados se leen con tope de memoria y de tiempo.

**Recomendación, solo si vuelve a pasar:** dejar que Windows gestione el tamaño del archivo de paginación. No se ha tocado.
