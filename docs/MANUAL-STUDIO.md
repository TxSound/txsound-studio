# TxSound Studio: manual para alumnos

Versión 0.65.1. Cada capítulo son pasos cortos: hazlos en orden con el programa abierto. Las capturas y los pasos se han comprobado en el programa.

Las teclas son las de fábrica (perfil de Pro Tools). Se cambian en **Archivo > Ajustes > Atajos**. Si no sabes qué es algo, pasa el ratón por encima: la barra de abajo lo explica y dice cómo se llama en Pro Tools y en Nuendo.

1. [Empezar](#1-empezar) · 2. [Grabar](#2-grabar) · 3. [Editar](#3-editar) · 4. [Mezclar](#4-mezclar) · 5. [Vídeo](#5-vídeo) · 6. [AAF](#6-aaf) · 7. [Carpeta o zip](#7-carpeta-o-zip) · 8. [Connect](#8-connect) · 9. [Exportar](#9-exportar) · 10. [Si algo no va](#10-si-algo-no-va) · 11. [Cómo se llama en Pro Tools y Nuendo](#11-cómo-se-llama-en-pro-tools-y-nuendo)

## 1. Empezar

![Pantalla de inicio](manual/01-inicio.png)

1. Escribe un **nombre** para la sesión.
2. Elige una **plantilla**. Para un anuncio, «Spot o promo de TV» o «Cuña de radio». Debajo dice qué pistas trae y a qué sonoridad exporta.
3. Elige los **fps** (25 en España) y el **inicio**, en timecode o en compases. Con **Fecha delante**, el nombre empieza por el día de hoy (260105).
4. Mira el **sonido**: 48 kHz y 24 bits valen para casi todo. La **ley de panorama** déjala como está.
5. Pulsa **Crear sesión**.

**¿No sabes qué poner?** Pulsa **Según el material…** y elige los audios y vídeos, o su carpeta. Studio los lee y propone muestreo, bits y fps. No los importa.

Al abrir una sesión, tu tarjeta se pone a su frecuencia. Una sesión antigua, que no la guarda, usa la que tuvieras puesta.

![Sesión con la plantilla Spot o promo de TV](manual/02-sesion.png)

Arriba está el transporte. A la izquierda, las pistas. A la derecha, la línea de tiempo.

La primera vez:

- **Archivo > Ajustes > Audio:** elige tu tarjeta, con ASIO si lo tiene. Si un día está apagada, Studio lo dice: enciéndela y pulsa **Reintentar**.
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

**Pre-roll y post-roll.** Están en la barra de edición, cada uno con su duración.

- **Pre-roll:** oyes un poco antes de empezar a grabar, o antes del tramo elegido. Se graba desde el cursor.
- **Qué toman como referencia:** lo que tengas elegido (un tramo, un clip o un marcador de ciclo). Si has movido el cursor después, manda el cursor. Con el ciclo puesto, la zona.
- **Si no pueden actuar**, sale un aviso con el motivo: por ejemplo, que no hay nada antes del principio de la sesión.
- **Post-roll:** al acabar el pinchazo o el tramo, sigue sonando un poco y se para solo.

**La barra espaciadora** reproduce y para desde cualquier ventana de Studio, también la de un plugin. Si estás escribiendo un nombre, escribe un espacio.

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
7. **Traer audio:** arrastra el archivo a una pista, o **Archivo > Importar > Importar audio en la pista elegida**.

Para moverte: **Intro** vuelve al inicio, **Tab** salta al siguiente corte y **Ctrl+Alt+A** enseña toda la sesión.

**Varios audios a la vez:** si los sueltas en la sesión, Studio pregunta. Con **Cada uno en su pista, por el nombre**, «Kick» va a tu pista «Bombo» y «OH L» y «OH R», juntos a la de overheads. Revisa la tabla, cambia lo que esté mal y pulsa **Importar**. Todos empiezan en el mismo punto.

**Callar un clip:** clic derecho > **Mute de los clips elegidos**, o **Alt+M** (con el perfil de Pro Tools, Ctrl+M). Vale para varios a la vez y para un tramo. Se ven atenuados y con un altavoz tachado.

**El solo sigue al clip:** botón **Solo al clip**, en la barra de edición. Con una pista en solo, haz clic en un clip de otra: el solo pasa a esa, también reproduciendo.

**Ver los nombres enteros:** arrastra el borde derecho de las cabeceras. Doble clic lo ajusta al nombre más largo.

**Ganancia con la rueda:** pon el ratón sobre el clip y gira la rueda con **Alt**. Cada paso son 0,5 dB; con **Alt + Mayús**, 0,1. Si hay varios clips elegidos, cambian todos.

**Duplicar varias veces:** Ctrl+K. Di cuántas copias y qué separación, en segundos, cuadros o compases.

**Clic derecho en el clip** para más: «Nivelar voz» iguala las palabras, y «De-click» y «De-mouth click» quitan clics. El original se conserva.

### Quitar los silencios

1. Elige el clip y ve a **Audio > Detectar silencio…**
2. Mueve el **umbral**. Lo sombreado es lo que Studio toma por silencio.
3. Deja algo de **margen**, para no comerte el principio ni el final de las palabras.
4. **Separar** corta por ahí. **Borrar silencios** los quita. Lo demás no se mueve.

![Detectar silencio](manual/15-silencio.png)

### Sincronizar tomas

Para juntar dos grabaciones del **mismo sonido**: la cámara y la grabadora, o dos micros. No sirve para dos interpretaciones distintas.

1. Elige los clips con Ctrl + clic y ve a **Audio > Sincronizar tomas…**
2. Marca la que **manda**: es la que no se mueve. De entrada, la más larga.
3. Mira la tabla: cuánto se mueve cada una y con qué **seguridad**. Si no encaja, lo dice y no la toca.
4. Elige una fila y escúchala: **Las dos a la vez** o **Una en cada lado**. Prueba al principio y al final.
5. Pulsa **Mover el clip**. Un solo Ctrl+Z lo deshace.

![Sincronizar tomas](manual/17-sincronizar.png)

| Si la tabla dice… | Qué hacer |
|---|---|
| Seguridad **media** o **baja** | Escúchala antes. Puede ser música que se repite, mucho eco o una toma muy corta |
| **Deriva** en ppm | Los relojes van distintos y al final se separan. Marca **Corregir la deriva**: Studio hace una copia y el original no se toca |
| **A saltos** | Hay un corte o faltan cuadros. Divide el clip por donde dice y sincroniza cada parte |
| Polaridad **invertida** | Al sumarlas se restan. Marca **Dar la vuelta** |

**Con vídeo**, marca como principal la toma de la cámara: así el vídeo no se mueve. Si lo mueves, queda en el cuadro más cercano.

### Ajustar una música a una duración

La música de un anuncio de 30 segundos tiene que quedar en 20, con su principio y su final de verdad.

1. Elige el clip de música y ve a **Audio > Ajustar música a una duración…** Sin nada elegido, te pide un archivo: por ejemplo, el stem de música sin ducking de otra sesión.
2. Elige la **duración**: 20, 30, 15 u otra.
3. Mira las tres **propuestas**. En color, lo que se queda de la música; en gris, lo que se va.
4. Pulsa **Oír la unión**: repite desde dos segundos antes hasta dos después. Si no te convence, muévela con **Compás −1** y **Compás +1**, o elige otra propuesta.
5. Pulsa **Poner en la sesión**. Quedan clips normales, con su fundido cruzado. Un solo Ctrl+Z lo deshace.

![Ajustar música](manual/18-musica.png)

| Si pone… | Qué significa |
|---|---|
| **Estirar un +0,4 %** | Lo que falta para clavar la duración. El tono no cambia. Puedes quitarlo: acabará un poco antes |
| **Dudosa** | No hay un sitio bueno para unir. Escúchala entera antes de usarla |
| Aviso de **voz cantada** | Un corte puede partir una frase. Usa la versión instrumental si la tienes |

### Copiar una pieza entera

Una pieza es lo que hay dentro de un **marcador de ciclo**: todas las pistas, con su automatización, sus textos y su vídeo.

1. Pon el cursor dentro de la pieza.
2. **Duplicar la pieza del cursor más adelante** la copia en el primer sitio libre.
3. O **Copiar la pieza del cursor**, mueve el cursor y **Pegar la pieza en el cursor**. Si ahí ya hay algo, pregunta antes de quitarlo.

Un solo Ctrl+Z la quita entera. Se pega en la misma sesión de la que sale.

### Si un audio va a otra frecuencia

Suena bien igual, sin tocar nada. Studio te deja elegir: **dejarlo como está** o **convertir una copia**. El original no cambia. Para que no pregunte, está en Ajustes, en «Audio con otro formato».

## 4. Mezclar

Pulsa **Mezcla**, arriba a la derecha.

![Mezcla](manual/06-mezcla.png)

1. Empieza por la voz. Deja su fader cerca de 0 y coloca lo demás alrededor.
2. **Plugins:** clic en un hueco **A** a **E** y escribe parte del nombre. Studio ya trae Ecualizador, Compresor, Reverb, Delay, Chorus y Phaser. Puedes dejar huecos vacíos entre medias. **Arrastra** un plugin para moverlo a otro hueco o a otra pista; con **Alt**, lo copias. Se lleva sus ajustes y su automatización.
3. **Reverb compartida:** crea una pista FX (**Pista > Nueva pista > Nueva pista de efectos**), pon la reverb en ella y mándale señal con un **Envío**.
4. **Música que baja sola:** en las plantillas de TV, cuña, podcast, documental y programa ya está preparado con TxSound Ducker. Tiene que estar instalado.
5. **Grupos:** en Spot o promo de TV, cada pista va a su «Stem», dentro de la carpeta Stems. Mueve el fader del stem para subir o bajar todo ese grupo.
6. **Grabar y mezclar una banda** son dos plantillas. En la de mezcla, cada instrumento trae sus efectos con el fader abajo: para oír uno, súbelo.
7. **Mira el nivel** en el Master, en LUFS. El objetivo sale debajo.

### Stems que no van al Master

Las plantillas de TV traen la **música sin ducking**; documental y programa, además, el **M+E**: música, efectos y ambientes, sin voces. No suenan en la mezcla. Salen al exportar los stems, o solos si los marcas.

En la tira del M+E hay un botón para elegir si su música baja con la voz: **Sin ducking**, **Ducking: música** o **Ducking: todo**. No cambia el Master.

### Trabajar con las pistas

Elige varias con Ctrl + clic en el nombre. La que eliges en Edición queda elegida en Mezcla, y al revés.

| Quiero… | Cómo |
|---|---|
| Copiar una pista | **Pista > Duplicar las pistas elegidas**. O «sin clips»: solo plugins, envíos y salida |
| Que no suene, pero guardarla | En su salida, **Sin salida**. No suena ni en solo, no va en la mezcla ni en los stems. Se puede exportar sola |
| Pasarla a estéreo o a mono | **Pista > Convertir de mono a estéreo, o al revés** |
| Esconderla | **Pista > Ver y ocultar pistas > Lista de pistas**. **E** la quita de Edición y **M**, de Mezcla. Escondida, sigue sonando |
| Verlas todas otra vez | **Pista > Ver y ocultar pistas > Mostrar todas las pistas** |
| Apuntar algo en ella | Escribe en su **comentario**, debajo del nombre en Mezcla. Se oculta en **Ver > Comentarios en Mezcla**. Si la ventana es baja, no sale |

### Enlazar pistas

Para mover a la vez los dos overheads o toda la batería:

1. Elige las pistas con Ctrl + clic y ve a **Pista > Grupos enlazados > Enlazar las pistas elegidas (grupo)…**
2. Marca qué se enlaza: volumen, mute, solo, armar, selección y edición. El volumen conserva la diferencia entre ellas.
3. Cada pista del grupo lleva una **letra** en Edición y en Mezcla. Clic en ella para desactivar el grupo, cambiarlo o deshacerlo.

**Mover una sola** sin romper el grupo: hazlo con **Alt** pulsado. **Alt+Mayús+G** desactiva y activa todos los grupos.

### Solo escucha

Para oír algo mientras trabajas sin que se cuele en la entrega: una locución de referencia, por ejemplo. En la **salida** de la pista elige **Solo escucha**.

- Suena en tus altavoces y auriculares, con su volumen, su mute y su solo.
- No pasa por el Master, ni por sus medidores, ni sale en ninguna exportación.
- Por Connect no se envía. Si la persona que graba tiene que oírla, haz clic derecho en la salida y marca **Enviar también por Connect**.

### Un objetivo para cada pista

![Medidor con objetivo](manual/11-objetivo.png)

1. Clic derecho en el medidor de la pista y elige un **preajuste**: **Percusión** (pico, -10 dBFS), **Instrumentos** (RMS, -18 dBFS) o **Master** (LUFS, el de la sesión). También puedes elegir tú la **unidad** y el **objetivo**.
   Debajo del medidor siempre pone en qué mide (dBFS, RMS, LUFS…). Clic ahí para cambiarlo.
2. Una raya marca el objetivo en el medidor. El color cambia al llegar.
3. Pulsa **Ajustar al objetivo**. Studio mide la pista entera y mueve su **ganancia de entrada**, que va antes de los plugins. El fader no se toca. Verás la ganancia encima, por ejemplo «G +6.0».
4. Si no te gusta, **Ctrl + Z**.

**Varias a la vez:** clic en el nombre de una pista y Ctrl + clic en las demás. Lo que elijas en una vale para todas.

### Comparar con un tema acabado

![Referencia A](manual/12-referencia.png)

1. **Pista > Nueva pista > Nueva pista de referencia…** y elige el archivo. Caben tres: A, B y C.
2. En el **Control Room**, a la derecha, pulsa **A**. Oyes la referencia en el mismo punto. Pulsa **Mezcla** para volver.
3. **Igualar** pone la referencia al mismo volumen que tu mezcla, en LUFS. La primera vez tarda, porque mide las dos. Así no te engaña la que suena más fuerte.
4. Si cambias mucho la mezcla: clic derecho en la letra > **Medir otra vez la mezcla y la referencia**.

La referencia no se exporta ni se oye por Connect. Es solo para ti. Con **Mezcla** puesta no se oye nunca, aunque su medidor se mueva.

No es lo mismo que la **locución de referencia** que viene en un AAF o en un zip. Esa va a su pista, **Loc referencia**, que nace en **Sin salida**: la ves, pero no suena. Para oírla, elige una salida en Mezcla.

**Dim, Mono y Mute**, arriba, solo cambian tus altavoces. No afectan a lo que exportas. Pulsa Mono de vez en cuando: si algo desaparece, hay un problema de fase.

**Automatizar un volumen:** cambia el modo de la pista de «Lectura» a «Toque», reproduce y mueve el fader. Luego vuelve a «Lectura».

## 5. Vídeo

1. **Archivo > Importar > Importar vídeo**, o arrástralo a la sesión.
2. Si al moverte va a tirones, vuelve a importarlo y elige **convertirlo**. El original no se toca.
3. La imagen sale en la **Ventana de vídeo**. Doble clic: pantalla completa. Esc: salir.

![Pista de vídeo](manual/07-video.png)

- El clip de vídeo se mueve, corta y copia como los de audio.
- El botón **TC** de su pista escribe el timecode sobre la imagen.
- **Puede haber varios vídeos** en la misma sesión, cada uno en su TC. Al importar otro, elige colocarlo en su timecode, en el cursor o detrás del último. Los anteriores se quedan.

## 6. AAF

Un AAF es el montaje que sale de Premiere, Media Composer, Resolve o Pro Tools: los clips en su sitio, con sus fundidos y su volumen.

1. **Archivo > Importar > Importar AAF**, o arrástralo a la sesión.

![Importar AAF](manual/10-aaf.png)

2. **Reparto:** déjalo en automático. Studio pone cada clip en su pista por su nombre y por cómo suena. Si un estéreo viene en dos clips mono, L y R, los une.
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
   - Cada vídeo va con su AAF. Su audio va en una pista aparte, en Mute, porque ya viene en el AAF. Si el vídeo no tiene AAF, su audio suena en **Solo escucha**.
   - Los audios que ningún AAF usa quedan en pistas propias, en **silencio** y en color **naranja**. Escúchalos: a veces son totales doblados.
4. **Si trae el guion** (PDF, Word, LibreOffice, RTF o texto), sale una tabla con lo que Studio ha entendido: título, duraciones, versiones y qué es cada línea. Corrígela antes de seguir. Elige una o varias líneas y pulsa **T** (Totales), **L** (Locución) o **N** (no hablado). El próximo guion parecido saldrá mejor. Si vienen varios documentos, uno por duración o por versión, se juntan. Si uno no se puede leer, el resumen lo dice lo primero.

![La tabla del guion](manual/16-guion.png)

5. **Cada versión tiene su sitio**, con su marcador, aunque esté vacía. Primero va la duración más larga, con todas sus versiones. Cada pieza empieza en un segundo justo y hay 5 s entre una y otra. Si no hay guion, dilo en **Versiones**, al crear la sesión.
6. Lee el **resumen** del final. Dice qué ha entrado, dónde, y qué tienes que comprobar. También queda escrito en la carpeta de la sesión.

**Qué es cada audio.** En **Promo > Qué es cada audio, según el guion**, Studio escucha las voces en tu equipo y las compara con el guion. Hace falta el complemento de transcripción.

![Qué es cada audio](manual/17-audios.png)

1. Hay una fila por pista. Pulsa la flecha para ver sus clips. Lo dudoso sale arriba, en naranja.
2. Pulsa el triángulo de la izquierda, o la barra espaciadora, para oír uno.
3. Si algo está mal, elige una o varias filas y pulsa una tecla: **T** Totales, **V** Totales VO, **L** Locución, **R** referencia, **M** Música o **E** Efectos. Los clips cambian de pista.
4. **Unir L y R** y **Separar** arreglan un estéreo mal unido o sin unir.
5. Pulsa **Aceptar**: Studio recuerda tus correcciones para el próximo trabajo.

**La locución de referencia** la reconoce por lo que dice, en cualquier idioma, y la pone en una pista **Solo escucha**. Si está muy bien grabada, te avisa: puede ser la definitiva.

**Si solo viene el guion**, como en muchas cuñas, la sesión sale con una pieza por duración y versión y con sus textos puestos. Con **Promo > Traer Totales de otro trabajo…** marcas los stems de una pieza anterior y Studio busca en ellos las frases que pide el guion.

**Nombre de cada versión.** Sale de su frase del guion: «estreno el próximo sábado a las 24:00» es EST PX SAB 0000. Lo ves en una tabla antes de crear los marcadores; corrige ahí lo que quieras y Studio lo recuerda. El marcador queda como «30 EST PX SAB 0000». Las reglas (qué palabra se abrevia y cómo) están en `versiones.json`, en la carpeta de tu perfil.

**Repartir una locución grabada en un solo archivo.** Botón derecho en el clip > **Repartir locución grabada…** Studio la escucha en tu equipo, la compara con el guion y propone un sitio para cada frase: las de la pieza, sobre la locución de referencia; los cierres, en la pista de versiones («Loc versiones»). En naranja, lo que conviene mirar. Nada cambia hasta **Colocar**, y se deshace de una vez.

**Montar las demás versiones.** Termina la primera versión de cada duración y elige **Promo > Montar las demás versiones copiando la primera**. Después cambias solo lo distinto. Donde ya hay algo, no toca nada. Si hay pista de versiones con los demás cierres, cada copia lleva el suyo, desde donde empezaba el de la primera. Los de la pieza más larga valen para las demás. Si un cierre no cabe, no se corta: te lo dice.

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

6. **Incluir la cola:** alarga el archivo hasta que se apaga la reverb del final, con el máximo que elijas. Va activada en la sesión entera. En los marcadores de ciclo va apagada: ahí la duración tiene que ser exacta.
7. Pulsa **Exportar ahora**.

![Exportado](manual/09-exportado.png)

8. Lee el informe: duración, LUFS y pico real. Pulsa **Mostrar en carpeta** y **escucha el archivo entero** antes de enviarlo.

**Antes de exportar.** Debajo de la lista de archivos, en naranja, lo que conviene mirar: una pieza que no dura lo suyo o sin locución, una pista en Solo o en Mute, o stems que no van a sumar la mezcla. Solo avisa.

**Limpiar.** Deja la ventana como nueva: ni cola, ni piezas, ni pistas, ni tramo. No borra archivos.

**La lista de trabajos (cola).** Guarda varios trabajos y los exporta seguidos. **Quitar lo exportado** deja solo lo pendiente. **Vaciar cola** los quita todos; los archivos ya hechos se quedan.

Studio solo sube o baja el volumen: **no limita**. Si no llega a la sonoridad sin pasar del techo, lo dice. Entonces baja los picos en la mezcla, con un compresor o un limitador.

### Entrega completa

Para una promo con varias duraciones y versiones. Cada pieza tiene que estar en su marcador de ciclo.

1. **Promo > Entrega completa…** y elige la plantilla. «Entrega completa» es para TV. «Cuña de radio» saca las mezclas en WAV y en MP3, con el pico a −1 dBTP y sin mirar los LUFS.
2. Revisa el **nombre de la promo**. Es el que llevan los archivos; no hace falta que sea el de la sesión.
3. Revisa la lista. Sale una carpeta por duración:

| Carpeta | Qué lleva |
|---|---|
| MIXES | La mezcla de todas las versiones |
| STEMS | Los stems de la primera versión. Sumados, son su mezcla |
| TRACKS | Las pistas de la primera versión, con su nivel, y la pista de versiones |

4. A la derecha, el **nombre de entrega** de cada pista y cada stem. Con un guion solo (-), no se entrega.
5. Mira lo naranja y pulsa **Entregar**. Al acabar hay un zip, ya comprobado.
6. Súbelo tú donde siempre, pega el **enlace** y pulsa **Preparar el correo**. Se abre tu programa de correo con el texto escrito. Studio no envía ni sube nada.

**Guardar como…** deja en tu perfil las carpetas, los nombres, los formatos y el nivel. La locución de referencia, las llaves y las pistas vacías no salen nunca. La **pista de versiones** sale solo en la duración más larga; puedes quitarlo en la ventana.

**Escribir los nombres.** {fecha}, {promo}, {duracion}, {version} y {canal} también valen en Exportar, con **Insertar…**

## 10. Si algo no va

| Qué pasa | Mira esto |
|---|---|
| No se oye nada | La salida en Ajustes > Audio. Si hay una pista en **S**. **Mute** y el nivel de escucha, arriba |
| No entra el micro | Que la pista tenga entrada y la **R** en rojo |
| Una pista no suena ni en **S** | Que su salida no sea **Sin salida** |
| Dice que falta la tarjeta | Enciéndela y pulsa **Reintentar**. O sigue sin sonido: se puede editar igual |
| Al abrir, la tarjeta cambia de frecuencia | Es lo normal: va a la de la sesión. Si no puede, lo dice |
| Me oigo con retraso | Baja el búfer a 64 o 128 en Ajustes > Audio. O apaga el altavoz de la pista y escúchate por la tarjeta |
| Se oyen cortes al mezclar | Sube el búfer a 512 o 1024 |
| Se oye algo raro por una salida | Ajustes > Audio > **Comprobar salidas…**, con la sesión sonando. Dice si sale de Studio o viene de después |
| La voz suena el doble de fuerte | Que la **Llave** esté en **Solo llave**. Al abrir la sesión, Studio lo avisa y ofrece cambiarlo |
| La música no baja con la voz | Que TxSound Ducker esté instalado y puesto en la pista Música, con la «Llave» elegida |
| Falta audio en un AAF | «Buscar en una carpeta» al importar. Si no aparece, pide que lo exporten con el audio dentro |
| Se cerró sin guardar | Vuelve a abrir la sesión: ofrece recuperar los cambios. Si no, Archivo > Copias automáticas |

## 11. Cómo se llama en Pro Tools y Nuendo

| En Studio | En Pro Tools | En Nuendo |
|---|---|---|
| Muestreo y bits de grabación | Sample Rate / Bit Depth | Configuración del proyecto |
| Ley de panorama | Pan Depth | Ley de panorama estéreo |
| Pre-roll y post-roll | Pre-roll / Post-roll (Ctrl+K) | Pre-roll / Post-roll |
| Audio con otro formato | Importar audio > Convert | Preferencias > Edición > Audio |
| Ganancia de clip (Alt + rueda) | Clip Gain | Volumen del evento |
| Detectar silencio | Strip Silence (Ctrl+U) | Detectar silencios |
| Duplicar varias veces | Repeat (Alt+R) | Repetir |
| Huecos A a E de plugins | Inserts A a J | Inserciones |
| Duplicar pista | Duplicate Track | Duplicar pista |
| Sin salida | Output > No Output | Salida: sin bus |
| Lista de pistas, E y M | Tracks List | Pestaña Visibilidad |
| Marcador de ciclo (una pieza) | Selección guardada en un Memory Location | Marcador de ciclo |
| Copiar una pieza entera | Seleccionar todas las pistas y copiar | Rango en todas las pistas y copiar |
| Cola de exportación | Bounces guardados | Cola de exportación |
| Guion, qué es cada audio y montar versiones | No tiene equivalente directo | No tiene equivalente directo |
