# Revisión del 30 de diciembre: 0.65.1

Rama `g1-revision`, sale de `f5-sesion-nueva`. Sin funciones nuevas. Se ha repasado todo lo cambiado entre la 0.60 y la 0.65.0.

## Lo más importante

**Una sesión dañada podía abrirse vacía.** Si el archivo quedaba cortado justo tras un espacio o un `=` de su primera línea, Studio no lo notaba, lo abría como una sesión vacía y al cerrar guardaba encima. Ya lo nota siempre. Es también la causa del fallo de la prueba `cambio` del día 29: cortaba el archivo en un punto fijo, y lo que caía ahí cambiaba en cada sesión.

## Fallos corregidos, cada uno con su prueba

| Qué pasaba | Desde |
|---|---|
| Sesión dañada que se abría vacía | 0.18 |
| Una sesión antigua se abría a la frecuencia de la última que la cambió (44,1, por ejemplo). Ahora vuelve a la que tenías puesta | 0.65 |
| Una tarjeta que Studio elegía solo quedaba como elegida por ti | 0.65 |
| Una pista «Sin salida» se oía si el bus de llave al que enviaba pasaba a sonar mientras reproducías | 0.63 |
| Quitar un plugin VST3 y deshacer lo devolvía con ajustes viejos. También al quitar todos o borrar la pista | anterior |
| Deshacer el movimiento de un plugin no devolvía su carril de automatización | 0.63 |
| Un plugin con llave, al pasarlo al master, la conservaba sin poder usarla. Ahora se quita y lo dice | 0.63 |
| «Qué es cada audio» borraba una pista tuya en Mute si se quedaba sin clips. Ahora solo borra las naranjas que pone Studio | 0.62 |
| Montar versiones: si una fallaba, dejaba las otras a medias o decía que estaban copiadas | 0.62 |
| Pegar una pieza borraba enteros los textos que asomaban por el borde. Ahora los recorta | 0.62 |
| Con el mismo número interno, «Pegar pieza» podía pegar la pieza de otra sesión | 0.64 |
| Alt + rueda se juntaba en un solo deshacer con otra cosa hecha entre medias | 0.64 |
| «Mostrar todas las pistas» no valía para las ocultas solo en Mezcla | 0.63 |
| «Montar las demás versiones» no estaba en ningún menú. Ahora está en Edición | 0.62 |
| «Según el material…» congelaba la ventana con una carpeta grande | 0.65 |
| Con muchas pistas, la Mezcla cargaba la interfaz un 35 % más que la 0.60 | 0.63 |

He comprobado que estas pruebas fallan con el código anterior, salvo tres que no he podido comparar así: «Pegar pieza» en otra sesión, la lectura en segundo plano de «Según el material…» y la carga de la Mezcla, que se ha comparado midiendo. Otro arreglo va sin prueba propia: comparar dos audios largos leía el archivo entero en memoria y ahora lee 30 segundos.

## La prueba `cambio`

- Sin carga: 40 de 40. Mientras se compilaba: 40 de 40. Con el procesador saturado: 3 de 3, y paré al encontrar la causa.
- Ahora la prueba corta el archivo por cientos de sitios. Con el código anterior, 210 cortes pasaban por buenos. Ahora, ninguno.

## Combinaciones probadas juntas (batería `combina`)

Todas bien, sin fallos nuevos:

- Ranuras con huecos, duplicar, «Sin salida», pasar a estéreo, guardar, cerrar y abrir: mismos plugins en su sitio y mismo nivel.
- Copiar una pieza con vídeo, automatización y textos, deshacer, rehacer, guardar y abrir.
- Stems con pistas «Sin salida»: no entran, y a mano salen bien.
- Sesión a 44,1 con material a 48: mismo tono y duración, convertido o sin convertir.

## Sesión grande: 60 pistas y 500 clips (batería `grande`)

| | 0.60 | 0.65.0 | 0.65.1 |
|---|---|---|---|
| Abrir la sesión | 410 ms | 417 ms | 415 ms |
| Cada paso al desplazarse | 14 ms | 14 ms | 14 ms |
| Edición quieta, trabajo por segundo | 43 ms | 59 ms | 46 ms |
| Mezcla quieta, trabajo por segundo | 44 ms | 59 ms | 47 ms |

La columna 0.65.0 se midió con los demás arreglos ya puestos, antes de tocar la Mezcla. Son plugins de Studio y sin tarjeta: con plugins de otras marcas será distinto.

## Pruebas completas

Las 43 baterías pasan. En la pasada completa, `combina` (nueva) se cerró por un error de memoria. Era de la propia prueba, que guardaba un clip de una sesión ya cerrada, y no de Studio. Corregida: 24 de 24 repeticiones bien, cuando antes fallaba una de cada tres.

## Pendiente

- Nada de esto se ha probado a mano ni con tu tarjeta. **Prueba sobre todo** abrir una sesión a 44,1 y después una antigua: la tarjeta tiene que volver a la frecuencia que tenías.
- Deshacer en Mezcla el borrado de una pista con plugins de otras marcas: solo se ha probado con TxSound Smooth.
- La ventana de «Desde carpeta o zip» lee el formato durante medio segundo como mucho. Con un disco de red muy lento propone con lo que le haya dado tiempo a leer.
- «Pegar pieza» tras «Guardar sesión como» pide copiar la pieza otra vez.

## Decisiones tomadas sin preguntar

- La frecuencia de la tarjeta solo se devuelve si no la has cambiado tú después.
- Si una versión no se puede montar, no se monta ninguna: así deshacer es siempre un solo paso.
- El manual lleva un capítulo nuevo con los nombres en Pro Tools y Nuendo.
