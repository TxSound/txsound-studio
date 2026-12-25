# TxSound Studio: manual para alumnos

Versión 0.60.0. Cada capítulo son pasos cortos: hazlos en orden con el programa abierto. Las capturas y los pasos se han comprobado en el programa.

Las teclas son las de fábrica (perfil de Pro Tools). Se cambian en **Archivo > Ajustes > Atajos**. Si no sabes qué es algo, pasa el ratón por encima: la barra de abajo lo explica y dice cómo se llama en Pro Tools y en Nuendo.

1. [Empezar](#1-empezar) · 2. [Grabar](#2-grabar) · 3. [Editar](#3-editar) · 4. [Mezclar](#4-mezclar) · 5. [Vídeo](#5-vídeo) · 6. [AAF](#6-aaf) · 7. [Carpeta o zip](#7-carpeta-o-zip) · 8. [Connect](#8-connect) · 9. [Exportar](#9-exportar) · 10. [Si algo no va](#10-si-algo-no-va)

## 1. Empezar

![Pantalla de inicio](manual/01-inicio.png)

1. Escribe un **nombre** para la sesión.
2. Elige una **plantilla**. Para un anuncio, «Spot de TV». Debajo dice qué pistas trae y a qué sonoridad exporta.
3. Elige la **frecuencia** (25 fps en España) y el **TC de inicio**.
4. Pulsa **Crear sesión**.

![Sesión con la plantilla Spot de TV](manual/02-sesion.png)

Arriba está el transporte. A la izquierda, las pistas. A la derecha, la línea de tiempo.

La primera vez:

- **Archivo > Ajustes > Audio:** elige tu tarjeta, con ASIO si lo tiene.
- **Archivo > Ajustes > Plugins:** pulsa «Buscar plugins nuevos».

**Guardar:** Ctrl+S. Todo va a la carpeta de la sesión: las grabaciones en `Audio` y lo exportado en `Exportaciones`.

## 2. Grabar

1. En la pista **Locución**, elige la entrada de tu micro. Está arriba del canal, en la vista **Mezcla**.
2. Pulsa **R** en la pista. Se pone roja: está armada y oyes el micro.
3. Habla y ajusta la ganancia en tu tarjeta. Busca picos de unos −12 dBFS.
4. Pulsa **Grabar** (F12 o Ctrl+Espacio).

![Grabando](manual/03-grabando.png)

5. Para con la **barra espaciadora**. La toma queda en la pista y la sesión se guarda sola.
6. Quita la **R** para oír lo grabado.

![La toma](manual/04-toma.png)

**Otras formas de grabar**

| Quiero… | Cómo |
|---|---|
| Repetir una frase | Marca la zona en la regla, activa **Pinchazo in/out** y graba. Empieza un poco antes, lo que diga **Pre-roll** |
| Entrar al vuelo | Reproduce y pulsa Grabar mientras suena. Otra vez, para salir |
| Hacer varias tomas seguidas | Activa **Ciclo** y graba. Cada vuelta es una toma. Clic derecho en el clip para elegir |
| Rescatar algo que no estabas grabando | Con la pista armada, **Recuperar** |

## 3. Editar

Editar un clip **no cambia el archivo**. Ctrl+Z deshace.

![Editar](manual/05-editar.png)

1. **Mover:** arrastra el clip.
2. **Recortar:** arrastra un borde. O pon el cursor y pulsa **A** (corta desde el inicio hasta el cursor) o **S** (desde el cursor hasta el final).
3. **Dividir:** pon el cursor y pulsa **B**.
4. **Fundidos:** arrastra las esquinas de arriba del clip. O pon el cursor y pulsa **D** (entrada) o **G** (salida).
5. **Subir o bajar una palabra:** activa **Ganancia de clip**, señala la palabra y arrastra arriba o abajo.
6. **Borrar:** Suprimir. **Duplicar:** Ctrl+D.
7. **Traer audio:** arrastra el archivo a una pista, o **Archivo > Importar audio en la pista elegida**.

Para moverte: **Intro** vuelve al inicio, **Tab** salta al siguiente corte y **Ctrl+Alt+A** enseña toda la sesión.

**Clic derecho en el clip** para más: «Nivelar voz» iguala las palabras, y «De-click» y «De-mouth click» quitan clics. El original se conserva.

## 4. Mezclar

Pulsa **Mezcla**, arriba a la derecha.

![Mezcla](manual/06-mezcla.png)

1. Empieza por la voz. Deja su fader cerca de 0 y coloca lo demás alrededor.
2. **Plugins:** clic en un hueco **A** a **E** y escribe parte del nombre. Studio ya trae Ecualizador, Compresor, Reverb, Delay, Chorus y Phaser.
3. **Reverb compartida:** crea una pista FX (**Pista > Nueva pista de efectos**), pon la reverb en ella y mándale señal con un **Envío**.
4. **Música que baja sola:** en las plantillas Spot de TV, Podcast y Cuña ya está preparado con TxSound Ducker. Tiene que estar instalado.
5. **Grupos:** en Spot de TV, cada pista va a su «Stem». Mueve el fader del stem para subir o bajar todo ese grupo.
6. **Mira el nivel** en el Master, en LUFS. El objetivo sale debajo.

### Un objetivo para cada pista

![Medidor con objetivo](manual/11-objetivo.png)

1. Clic derecho en el medidor de la pista y elige un **preajuste**: **Percusión** (pico, -10 dBFS), **Instrumentos** (RMS, -18 dBFS) o **Master** (LUFS, el de la sesión). También puedes elegir tú la **unidad** y el **objetivo**.
2. Una raya marca el objetivo en el medidor. El color cambia al llegar.
3. Pulsa **Ajustar al objetivo**. Studio mide la pista entera y mueve su **ganancia de entrada**, que va antes de los plugins. El fader no se toca. Verás la ganancia encima, por ejemplo «G +6.0».
4. Si no te gusta, **Ctrl + Z**.

**Varias a la vez:** clic en el nombre de una pista y Ctrl + clic en las demás. Lo que elijas en una vale para todas.

### Comparar con un tema acabado

![Referencia A](manual/12-referencia.png)

1. **Pista > Nueva pista de referencia…** y elige el archivo. Caben tres: A, B y C.
2. En el **Control Room**, a la derecha, pulsa **A**. Oyes la referencia en el mismo punto. Pulsa **Mezcla** para volver.
3. **Igualar** pone la referencia al mismo volumen que tu mezcla, en LUFS. La primera vez tarda, porque mide las dos. Así no te engaña la que suena más fuerte.
4. Si cambias mucho la mezcla: clic derecho en la letra > **Medir otra vez la mezcla y la referencia**.

La referencia no se exporta ni se oye por Connect. Es solo para ti.

**Dim, Mono y Mute**, arriba, solo cambian tus altavoces. No afectan a lo que exportas. Pulsa Mono de vez en cuando: si algo desaparece, hay un problema de fase.

**Automatizar un volumen:** cambia el modo de la pista de «Lectura» a «Toque», reproduce y mueve el fader. Luego vuelve a «Lectura».

## 5. Vídeo

1. **Archivo > Importar vídeo**, o arrástralo a la sesión.
2. Si al moverte va a tirones, vuelve a importarlo y elige **convertirlo**. El original no se toca.
3. La imagen sale en la **Ventana de vídeo**. Doble clic: pantalla completa. Esc: salir.

![Pista de vídeo](manual/07-video.png)

- El clip de vídeo se mueve, corta y copia como los de audio.
- El botón **TC** de su pista escribe el timecode sobre la imagen.
- **Puede haber varios vídeos** en la misma sesión, cada uno en su TC. Al importar otro, elige colocarlo en su timecode, en el cursor o detrás del último. Los anteriores se quedan.

## 6. AAF

Un AAF es el montaje que sale de Premiere, Media Composer, Resolve o Pro Tools: los clips en su sitio, con sus fundidos y su volumen.

1. **Archivo > Importar AAF**, o arrástralo a la sesión.

![Importar AAF](manual/10-aaf.png)

2. **Reparto:** déjalo en automático. Studio pone cada clip en su pista por su nombre y por cómo suena.
3. Si faltan audios, pulsa **Buscar en una carpeta**.
4. **Colocar:** elige dónde empieza.
5. Pulsa **Importar** y revisa las pistas. Lo que esté mal, muévelo: Studio aprende al guardar.

**Puedes importar varios AAF** en la misma sesión, cada uno en su TC. No borra nada de lo que hubiera, y un solo Deshacer quita el último.

## 7. Carpeta o zip

Para cuando te llega todo junto: AAF, vídeos y audios.

1. En la pantalla de inicio, **Desde carpeta o zip**. O arrastra la carpeta o el zip.

![Proyecto desde un zip](manual/11-zip.png)

2. Revisa el nombre y la plantilla, y pulsa **Crear**.

![Dos AAF con sus vídeos](manual/12-zip-dentro.png)

3. **No se queda nada fuera:**
   - Los AAF van uno detrás de otro, cada uno con un marcador con su nombre.
   - Cada vídeo va con su AAF.
   - Los audios que ningún AAF usa quedan en pistas propias, en **silencio** y en color **naranja**. Escúchalos: a veces son totales doblados.
4. Lee el **resumen** del final. Dice qué ha entrado, dónde, y qué tienes que comprobar. También queda escrito en la carpeta de la sesión.

## 8. Connect

Sirve para grabar a una locución que está en otro sitio, con una o dos personas dirigiendo. Hace falta tener instalado **TxSound Connect**. No hay que poner ningún plugin en la sesión.

1. Pulsa **Connect**, en el transporte, y luego **Conectar**.
2. En **Enlaces, guion, cámaras y vídeo** copia el enlace de cada persona y mándaselo. Lo abren en su navegador.

![El panel de Connect](manual/14-connect-panel.png)

3. En **Su voz entra en**, elige la pista de la locución.
4. Arma esa pista (**R**) y graba como siempre.

![Connect abierto, con tres personas](manual/13-connect.png)

| Quién | Qué oye |
|---|---|
| Locución | El programa, a la dirección y a ti cuando pulsas «Hablar» |
| Dirección | El programa, la locución en directo, la otra dirección y a ti |

- **Hablar** (F6): tu micro les llega a todos. No se graba.
- **Locución oye a Dirección:** de entrada, sí, menos mientras se graba. Puedes dejarlo siempre o cerrarlo.
- Si la locución no oye a la dirección, la dirección tiene que pulsar el botón de hablar de su página, o elegir «Abierto».
- Todos con **cascos**. Con altavoces hay eco.
- Puedes cambiar de proyecto sin que se corte.

## 9. Exportar

1. **Archivo > Exportar** (Ctrl+Alt+B).

![Exportar](manual/08-exportar.png)

2. **Qué piezas:** toda la sesión, un tramo o los marcadores de ciclo. Con un marcador de ciclo por pieza, salen todas de una vez.
3. **Qué sale de cada una:** la mezcla, los stems o las pistas.
4. **Formato:** WAV de 24 bits a 48 kHz para entregar. MP3 para enseñar.
5. **Nivel de la mezcla:** «Sonoridad + techo de pico real», con la norma de tu destino.

| Destino | Sonoridad |
|---|---|
| Televisión | −23 LUFS |
| Cuña de radio | −18 LUFS |
| Pódcast | −16 LUFS |
| Plataformas de música | −14 LUFS |

6. Pulsa **Exportar ahora**.

![Exportado](manual/09-exportado.png)

7. Lee el informe: duración, LUFS y pico real. Pulsa **Mostrar en carpeta** y **escucha el archivo entero** antes de enviarlo.

Studio solo sube o baja el volumen: **no limita**. Si no llega a la sonoridad sin pasar del techo, lo dice. Entonces baja los picos en la mezcla, con un compresor o un limitador.

## 10. Si algo no va

| Qué pasa | Mira esto |
|---|---|
| No se oye nada | La salida en Ajustes > Audio. Si hay una pista en **S**. **Mute** y el nivel de escucha, arriba |
| No entra el micro | Que la pista tenga entrada y la **R** en rojo |
| Me oigo con retraso | Baja el búfer a 64 o 128 en Ajustes > Audio. O apaga el altavoz de la pista y escúchate por la tarjeta |
| Se oyen cortes al mezclar | Sube el búfer a 512 o 1024 |
| La música no baja con la voz | Que TxSound Ducker esté instalado y puesto en la pista Música, con la «Llave» elegida |
| Falta audio en un AAF | «Buscar en una carpeta» al importar. Si no aparece, pide que lo exporten con el audio dentro |
| Se cerró sin guardar | Vuelve a abrir la sesión: ofrece recuperar los cambios. Si no, Archivo > Copias automáticas |
