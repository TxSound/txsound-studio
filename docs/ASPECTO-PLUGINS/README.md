# Aspecto de los plugins: muestra con dos estilos nuevos

Es solo una muestra, hecha con una copia del Channel Strip 1.3.0. **No se ha cambiado ningún plugin ni ningún instalador.** Los controles, su sitio y sus textos son los mismos: solo cambia el dibujo. Los dos estilos son propios y no copian ningún aparato ni marca.

## Papel

Claro, plano, con esquinas rectas. Los mandos son una esfera con una regla de rayas alrededor. Se lee bien con mucha luz, en clase o proyectado.

![Papel, compresor](papel-compresor.png)

[Previo](papel-previo.png) · [Ecualizador](papel-ecualizador.png) · [Multibanda](papel-multibanda.png)

## Pizarra

Oscuro mate, azul gris con amarillo. Los mandos llevan un collar de puntos que se encienden. Descansa la vista con poca luz y se distingue mejor lo que está encendido.

![Pizarra, compresor](pizarra-compresor.png)

[Previo](pizarra-previo.png) · [Ecualizador](pizarra-ecualizador.png) · [Multibanda](pizarra-multibanda.png)

## El actual, para comparar

![Actual, compresor](actual-compresor.png)

[Previo](actual-previo.png) · [Ecualizador](actual-ecualizador.png) · [Multibanda](actual-multibanda.png)

## Cuánto trabajo es aplicarlo a todos

El dibujo de mandos, botones, paneles y vúmetros es común a todos los plugins (`txsound-common`). Cambiándolo una vez, cambia en todos.

| Parte | Qué hay que hacer | Tamaño |
|---|---|---|
| Común | Pasar los estilos de la muestra a limpio, con las ventanas de licencia, «Acerca de» y Analizador, que la muestra no enseña | Lo más grande, una sola vez |
| Channel Strip y Módulos | Está casi hecho en la muestra: 11 colores sueltos | Pequeño |
| Medidor de entrega | 10 colores sueltos y sus gráficas | Mediano |
| EQ Gráfica, Smooth, Masterizador | 5 o 6 colores sueltos y gráficas propias | Mediano |
| Trigger, DeNoise, Pitch, EQ Cloner | De 2 a 4 colores sueltos | Pequeño |
| Ducker, FX, Rack | Ningún color suelto. Revisar sus gráficas | Pequeño |
| Hub | 2 colores sueltos | Pequeño |
| Studio | No usa el dibujo común. Tiene 177 colores propios | Aparte, y grande |

**Estimación, sin contar Studio:** unas 2 o 3 horas mías. Más o menos la mitad es compilar y sacar otra vez los instaladores, EDU y Pro. Después hace falta que lo mires tú plugin por plugin, sobre todo si se elige Papel: en un fondo claro se notan más los fallos de contraste.

**Recomendación:** Pizarra para todos. Es el cambio más seguro, porque los plugins siguen siendo oscuros, y encaja con Studio. Papel puede venir después como opción para clase.

Lo que falta en la muestra: solo se han dibujado estas cuatro vistas, no se ha probado con la ventana ampliada y los tres colores del multibanda siguen siendo los de ahora.
