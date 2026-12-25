# Qué probar el 30 de diciembre

## Resumen (25 de diciembre)

**Qué hay nuevo**

- **Medidores por pista (0.59.0):** clic derecho en el medidor de una pista, un grupo o el master: su unidad, su objetivo y tres preajustes. «Ajustar al objetivo» mide la pista y mueve su ganancia de entrada, nunca el fader.
- **Pistas de referencia (0.60.0):** hasta tres, A, B y C, con un selector en el Control Room. Se igualan en LUFS con la mezcla, y se puede quitar. No se exportan ni van por Connect.
- **Control Room y master:** ya caben los cinco plugins que se ven. Antes, en el Control Room solo entraban dos.
- **Connect:** la Locución oye a las dos Direcciones con el Connect de Studio, sin insertar plugins. Se cierra sola al grabar, y en el panel se puede dejar siempre abierta o cerrarla, con su nivel. Nadie se oye a sí mismo.
- **Carpeta o zip:** entra todo. Varios AAF seguidos con su marcador y su vídeo, los audios sin usar en silencio y en naranja, y un resumen al final.
- **Memoria:** lo del 24 a las 18:15 fue una prueba mía sin tope, no Studio. No hay fuga: `docs/MEMORIA-24-DICIEMBRE.md`.
- **Para clase:** `docs/MANUAL-STUDIO.md` y 21 fichas de plugins EDU en `docs/FICHAS-EDU`.
- **Aspecto de los plugins:** dos estilos de muestra en `docs/ASPECTO-PLUGINS`. No se ha cambiado ninguno.

**Qué instalar**

1. `Instaladores\studio\TxSound-Studio-Setup-0.60.0.exe`. La 0.58.0 está en `studio\anteriores`.
2. `Instaladores\connect\TxSound-Connect-Setup-0.9.0.exe`. Si algo va mal, la 0.8.0 está en `connect\anteriores`.
3. `Instaladores\hub\TxSound-Hub-Setup-0.1.8.exe`. Los anteriores llevan dentro un catálogo viejo y ya no encontrarían Studio.

**Qué probar primero**

1. **Connect con dos personas** (15 min). La Dirección habla en parada, al reproducir y al grabar: la Locución la oye en las dos primeras y no en la tercera. Cambia de proyecto sin colgar. Si no se la oye, mira la página de la Dirección: su micro empieza cerrado, en «Pulsar».
2. **Un zip de trabajo real** (10 min). Compara el resumen con lo que traía el zip. Fíjate en qué vídeo ha ido con cada AAF y en las pistas naranjas.
3. **Una mezcla real con objetivos** (10 min). Pon Percusión a la batería e Instrumentos al bajo, elige las dos y pulsa «Ajustar al objetivo». Mira que el nivel sea el que esperas de oído y que Ctrl + Z lo quite.
4. **Un tema acabado de referencia** (10 min). Cambia entre Mezcla y A reproduciendo: sin clics y al mismo volumen. Exporta después y comprueba que no sale.
5. Lo de siempre: el punto 1 de abajo.

**Qué ha quedado a medias**

- Los medidores y las referencias están probados con tonos, no con música. Falta tu oído, y ver cuánto tarda en medir una sesión larga: mide la sesión entera.
- Igualar no se repite solo. Si cambias mucho la mezcla, clic derecho en la letra > «Medir otra vez».
- Una sesión con esto, abierta en la 0.58.0 o anterior, pierde la ganancia de entrada, y la referencia sonaría en el master. No mezcles versiones.
- Connect está probado con tres navegadores en este PC y un tono por persona. Falta con personas, por internet y con micros. No se ha podido reproducir el fallo tal como te pasó: la 0.8.0 ya enviaba la Dirección a la Locución.
- Los zips de prueba son inventados. Falta uno real.
- El emparejado de vídeos cuyo nombre no coincide es por duración: lo pone y avisa.
- La pista de «Retorno» automática no se publica: ya no hace falta. Está solo en este PC, en la rama `d2-connect-retorno`.
- Los ejercicios de las fichas están escritos con los controles y rangos reales de cada plugin, pero no se han hecho en clase.
- El estilo de los plugins espera tu decisión. Mi recomendación es «Pizarra».

**Perfil privado:** comprobado. Solo aparece porque está tu carpeta en `Documentos\TxSound Studio\Perfiles`. El programa no lleva nada de él, y en un PC sin esa carpeta no sale. Ojo: una sesión repartida con ese perfil sí guarda su nombre.

**Ramas:** Studio, `d1-perfil-privado`, `d3-connect-n1`, `d4-importar-todo`, `d5-memoria`, `d6-manual`, `e1-medidores-por-pista`, `e2-pistas-de-referencia` y `e3-cierre`, que las lleva todas. Connect, `mezclas-n1`. Hub, `hub-catalogo-0.1.8`. Channel Strip, `muestra-aspecto`. Nada está en `main`.

---

# Lista completa

Por orden. Lo primero es lo que más conviene confirmar; si algo falla, apunta la versión y qué estabas haciendo.

## 0. Instalar (5 min)

1. `Instaladores\studio\TxSound-Studio-Setup-0.60.0.exe` y `Instaladores\connect\TxSound-Connect-Setup-0.9.0.exe`. Studio lleva dentro todas las anteriores.
2. `Instaladores\studio\TxSound-Studio-Transcripcion-Setup-1.0.0.exe`. Solo para transcribir. Se instala una vez.
3. `Instaladores\hub\TxSound-Hub-Setup-0.1.8.exe`.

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

## 5. Hub 0.1.8 (5 min)

1. La lista enseña las versiones actuales. El Hub instala desde la carpeta `Instaladores` de este equipo, también Studio 0.60.0, Connect 0.9.0 y el complemento de transcripción.
2. Entra en la página de licencia y mira que se ve entera, sin cortes.

## Decisiones tomadas, por si prefieres otra cosa

- Studio **nunca limita** al exportar: baja o sube la ganancia y avisa de lo que falta.
- La transcripción va en un **instalador aparte**, porque ocupa mucho y no todo el mundo la usa.
- Un AAF dañado se **lee hasta donde se puede**; si no hay nada fiable, se rechaza y lo dice.
- Si una sesión no se puede guardar al cambiar de proyecto, se abre la otra igualmente y **queda una copia**, que Studio ofrece recuperar.
- Nada está publicado ni mezclado en `main`. Las ramas son `c14-pista-de-textos`, `c15-niveles-de-exportacion` y `c16-revision` en Studio, y `hub-carpetas-0.1.6` en el Hub.

## Lo que no se ha podido probar aquí

Una tarjeta de sonido real, los programas que exportan los AAF, un enlace de Connect con otra persona y escuchar el resultado. Las pruebas automáticas usan una tarjeta simulada.
