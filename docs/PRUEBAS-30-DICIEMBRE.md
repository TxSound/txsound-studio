# Qué probar el 30 de diciembre

Por orden. Lo primero es lo que más conviene confirmar; si algo falla, apunta la versión y qué estabas haciendo.

## 0. Instalar (5 min)

1. `Instaladores\studio\TxSound-Studio-Setup-0.56.1.exe`. Lleva dentro la 0.55.0 y la 0.56.0: basta con esta.
2. `Instaladores\studio\TxSound-Studio-Transcripcion-Setup-1.0.0.exe`. Solo para transcribir. Se instala una vez.
3. `Instaladores\hub\TxSound-Hub-Setup-0.1.6.exe`.

Haz las pruebas con una **copia** de una sesión de trabajo, no con la original.

## 1. Lo de siempre sigue igual (10 min)

1. Abre la copia de la sesión, reproduce, graba una toma corta, guarda y vuelve a abrir.
2. Importa dos o tres **AAF de trabajo**. Tienen que entrar igual que antes: clips, fundidos, ganancias y marcadores. Es lo más importante de la 0.56.1, porque se ha reforzado la lectura.

## 2. Cambiar de proyecto (10 min)

1. Con Connect abierto y la voz entrando, pasa de un proyecto a otro. La conexión no se corta.
2. Empieza a grabar y, sin parar, abre otro proyecto. Al volver, la toma está en el primero y en el segundo no ha entrado nada.
3. Con vídeo en la sesión: al cerrarla, por Connect se ve negro; al abrir otra, su vídeo.

## 3. Exportar: niveles y MP3 (15 min)

En **Exportar > Nivel de la mezcla**, exporta la misma mezcla en los tres modos y compárala con otro medidor:

1. **Sonoridad con techo de pico real**, por ejemplo −23 LUFS / −1 dBTP. Si no llega sin pasar del techo, se queda en el techo y el informe dice cuántos dB faltan. Studio no limita.
2. **Solo pico real:** sube hasta el techo sin mirar los LUFS.
3. **Sin normalizar:** sale tal cual.
4. **MP3 a 320 kbps:** el pico real que se ve es el del archivo ya descodificado. Solo avisa por encima de 0 dBTP.

## 4. Textos, guion y transcripción (20 min)

1. **Ventana > Pista de textos.** Escribe dos frases sobre un vídeo y prueba el aviso de entrada: barra, cuenta atrás y los dos.
2. **Ventana > Textos, guion y transcripción.** Abre un guion en PDF o Word y coloca sus frases.
3. Transcribe una pista de voz. **Cancela** a medias: se para al momento y no sale ningún aviso. Después déjala terminar.
4. Con Connect: que quien graba lea los textos desde su sitio.

## 5. Hub 0.1.6 (5 min)

1. La lista enseña las versiones actuales. El Hub instala desde la carpeta `Instaladores` de este equipo, también Studio 0.56.1 y el complemento de transcripción.
2. Entra en la página de licencia y mira que se ve entera, sin cortes.

## Decisiones tomadas, por si prefieres otra cosa

- Studio **nunca limita** al exportar: baja o sube la ganancia y avisa de lo que falta.
- La transcripción va en un **instalador aparte**, porque ocupa mucho y no todo el mundo la usa.
- Un AAF dañado se **lee hasta donde se puede**; si no hay nada fiable, se rechaza y lo dice.
- Si una sesión no se puede guardar al cambiar de proyecto, se abre la otra igualmente y **queda una copia**, que Studio ofrece recuperar.
- Nada está publicado ni mezclado en `main`. Las ramas son `c14-pista-de-textos`, `c15-niveles-de-exportacion` y `c16-revision` en Studio, y `hub-carpetas-0.1.6` en el Hub.

## Lo que no se ha podido probar aquí

Una tarjeta de sonido real, los programas que exportan los AAF, un enlace de Connect con otra persona y escuchar el resultado. Las pruebas automáticas usan una tarjeta simulada.
