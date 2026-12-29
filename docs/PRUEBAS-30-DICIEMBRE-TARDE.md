# Qué probar el 30 de diciembre por la tarde

Encargo del 29 de diciembre: están hechos los seis bloques. Pasan las 40 baterías de pruebas de Studio y las del Masterizador, pero todo eso es automático, sin abrir Studio a mano y sin tu tarjeta de sonido. Lo de abajo es lo que solo puedes confirmar tú.

## Qué instalar

1. `Instaladores\studio\TxSound-Studio-Setup-0.65.0.exe`. Lleva todo lo de Studio. Las anteriores están en `studio\anteriores`.
2. `Instaladores\masterizador\TxSound-Masterizador-Setup-1.2.0.exe` o el Pro, el que uses.

**Antes de empezar, haz una copia de cualquier sesión que importe.** Una sesión guardada con la 0.65 y abierta en una versión anterior no entiende «Sin salida»: esa pista sonaría.

## Pruebas (unos 28 minutos)

1. **Una sesión tuya de antes** (3 min). Ábrela: tiene que sonar igual, con los mismos plugins en su sitio.
2. **Barra espaciadora y pre-roll** (3 min). Abre la ventana de un plugin de otra marca y pulsa la barra: tiene que reproducir y parar. Enciende el pre-roll en la barra de edición y graba.
3. **Tarjeta apagada** (3 min). Con la interfaz apagada, abre Studio. Enciéndela y pulsa Reintentar.
4. **Un zip real con su guion** (7 min). Revisa la tabla del guion antes de aceptar. Después mira en «Qué es cada audio» cuántos han salido bien. Es lo que más me interesa saber: solo lo he probado con voces sintéticas.
5. **Mezcla** (4 min). En una pista, pon un plugin en la ranura D y deja vacías las otras. Arrástralo a otra pista; repite con Alt para copiarlo. Pon una pista en «Sin salida» y mira que no suene ni en solo.
6. **Edición** (4 min). Alt + rueda sobre un clip cambia su ganancia. Con una locución elegida, abre Editar > Detectar silencio y mueve el umbral. Clic derecho en un marcador de ciclo > «Duplicar la pieza más adelante».
7. **Sesión nueva** (3 min). En la pantalla de inicio, pulsa «Según el material…» y elige una carpeta. Crea la sesión a 44,1 kHz y mira que la tarjeta cambie.
8. **Masterizador** (1 min). Reproduce y mueve un mando: la medida tiene que volver a empezar sola al soltarlo.

## Qué está hecho

**Fallos (0.61.0).** Pre-roll y post-roll, barra espaciadora en todas las ventanas, archivos a otra frecuencia de muestreo y aviso cuando la tarjeta no está.

**Guion, zip y exportación (0.62.0).** El guion se lee por su estructura y se puede corregir antes de montar. Cada audio se transcribe y se compara con el guion. Hay sitio y marcador para todas las versiones. La cola de exportación se puede vaciar.

**Mezcla y pistas (0.63.0).** Ranuras fijas, arrastrar plugins, selección enlazada, duplicar pistas con o sin clips, «Sin salida», ocultar en una sola vista (letras E y M de la lista de pistas) y convertir entre mono y estéreo.

**Edición (0.64.0).** Ganancia con la rueda (Alt, de 0,5 dB; Alt + Mayús, de 0,1), detectar silencio, copias con separación y copiar piezas completas.

**Sesión nueva (0.65.0).** Muestreo, bits de grabación, fps y ley de panorama al crearla, propuesta según el material, y plantillas Documental y Programa de TV.

**Masterizador (1.2.0).** Ya medía siempre que pasaba audio, pero al mover un mando pedía pulsar «Medir de nuevo». Ahora la medida empieza sola al soltar el mando. El sonido no cambia.

## Decisiones que he tomado sin preguntarte

- **Rueda para la ganancia:** Alt + rueda, porque Ctrl es el zoom y Mayús el desplazamiento.
- **Ranura ocupada:** en la misma pista, los dos plugins se cambian el sitio; en otra pista, empuja a los de abajo.
- **Ley de panorama:** solo cuenta en las pistas mono. La que sale puesta es la de siempre.
- **Duplicar una pista de referencia:** la copia sale «Sin salida», para que no se cuele en la mezcla.
- **Zip:** la sesión empieza a 48 kHz, porque el material no se puede leer hasta sacarlo. Si no coincide, lo dice al acabar.
- **Medida del Masterizador:** la automatización no la reinicia; solo tu mano.

## Qué no está hecho o falta comprobar

- No se ha abierto Studio a mano ni con una tarjeta de verdad: faltan el cambio de frecuencia y la grabación a 32 bits.
- La carpeta de muestras que nombra el encargo no está en este PC, así que la lectura del guion no se ha probado con material real.
- Arrastrar plugins de otras marcas entre pistas con la sesión sonando no se ha probado.
- Al cargar un plugin roto en una sesión no hay tiempo máximo, porque corre dentro de Studio. Al buscarlos sí: 60 segundos.
- La prueba `cambio` falló una vez el día 29 y no encontré la causa. Desde entonces ha pasado siempre.

## Ramas

Studio: `f1-fallos`, `f2-guion-y-zip`, `f3-mezcla-y-pistas`, `f4-edicion` y `f5-sesion-nueva`, que las lleva todas. Masterizador: `siempre-midiendo`. Nada está en `main`.
