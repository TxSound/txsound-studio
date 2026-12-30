# Sincronizar tomas (0.68.0): qué probar en 10 minutos

Instalador: `C:\TxSound\Instaladores\studio\en-pruebas\TxSound-Studio-Setup-0.68.0.exe`. Lleva dentro toda la 0.67.1. Los de la 0.67.0 y la 0.67.1 están en `Instaladores\studio`, para que los pruebes antes.

Hace falta una toma que tengas grabada dos veces: cámara y grabadora, o dos micros. Trabaja en una copia de la sesión.

1. **Lo básico** (3 min). Elige los dos clips con Ctrl + clic y ve a **Edición > Sincronizar tomas…** Mira la fila de la cámara y pulsa **Las dos a la vez** al principio, en la mitad y al final. Pulsa **Mover el clip** y después Ctrl + Z.
2. **Una toma larga** (3 min). Con 20 minutos o más, mira la columna **Deriva**. Si sale algo, marca **Corregir la deriva**, aplica y escucha el final.
3. **Un trozo suelto** (1 min). Corta un pedazo del centro, llévalo lejos y sincronízalo con la toma entera.
4. **Dos que no tienen nada que ver** (1 min). Tiene que decir «no encaja» y no moverlas.
5. **Con vídeo** (1 min). Marca la cámara como la que manda: el vídeo se queda quieto. Repite marcando la grabadora: el vídeo va con el sonido de la cámara.
6. **Cancelar** (1 min). Ciérrala mientras calcula. No tiene que quedarse parada ni mover nada.

**Lo que más me interesa saber:** en qué grabaciones tuyas dice seguridad **alta** y no encaja, o dice que no encaja cuando sí. Hasta ahora solo se ha probado con sonidos inventados.

## Precisión conseguida

| Caso | Error |
|---|---|
| Mismo sonido, desfase de menos de una muestra a varios minutos | 0,001 muestras |
| 44,1 kHz contra 48 kHz | 0,001 muestras en el cálculo; 0,03 en lo que suena |
| Ruido tan fuerte como la voz | 0,04 muestras |
| Otro micro y otra sala | 1,2 muestras (el retraso del propio micro) |
| Deriva de 10 a 200 ppm en una hora | 0,001 ppm; al final de la hora, 0,003 muestras |
| Cortes de 2,5 ms, 40 ms y 8 s | los detecta y dice dónde |

Dos archivos estéreo de una hora tardan unos 20 s en calcularse. La copia corregida, unos 28 s.

## Cuándo falla

- **Mucho eco.** Si el micro está tan lejos que el eco suena más que la voz directa, puede equivocarse hasta 29 ms. En una de cada diez pruebas lo hizo **con seguridad alta**. Es el caso en el que hay que escuchar siempre.
- **Tomas muy cortas.** Con menos de 2 s, unas 3 de cada 10 dicen «no encaja» aunque encajen. Con otro micro y otra sala hacen falta unos 4 s. En las pruebas, ninguna de estas fue a un sitio equivocado.
- **Ruido muy por encima de la voz.** Bien hasta 14 dB por encima; con 20 dB, encuentra la mitad.
- **Música programada que se repite igual.** No se puede saber qué compás es: propone el más cercano a donde está, con seguridad **baja**, y no lo marca.

## Decisiones que he tomado sin preguntarte

- Solo salen marcadas las de seguridad **alta** o **media**. Las de seguridad baja y las que van a saltos hay que marcarlas a mano.
- La deriva y la polaridad se avisan, pero no se corrigen si no lo marcas.
- El vídeo solo puede ir a cuadros enteros: puede quedar hasta medio cuadro separado del sonido.
- Si se corrige la deriva de una toma con pistas enlazadas, las enlazadas se mueven, pero no se corrigen. Lo dice al terminar.
- Si un clip tuviera que empezar antes del principio de la sesión, se recorta por delante y lo dice.
- La copia corregida va a la carpeta de audio de la sesión, con `.sinc` en el nombre.
- Sin tecla propia: está en el menú Edición y en el botón derecho del clip. Se le puede dar una en Ajustes.

## Sin comprobar

- Grabaciones reales y cámaras de verdad.
- La escucha previa por tu tarjeta.
- No he abierto Studio a mano: las pruebas usan el programa de verdad, pero sin pantalla ni tarjeta.
