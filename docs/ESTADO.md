# TxSound Studio — Estado del proyecto

Última actualización: 1 ene 2027 · Versión en curso: **0.76.0** (rama `m3-menus`) · Probadas: S1, S2, S2b (0.3.0), S8 y S2c (0.5.0, 21 dic 2026). **S2d Automatización** (0.6.0) y los bloques **imprescindible** (0.7.0), **edición** (0.8.0), **marcadores y exportación** (0.9.0) y **perfiles de atajos** (0.10.0): pendientes de prueba real. Con esto queda hecho todo lo pedido tras probar la 0.5.0 (lista en `ARRANQUE-STUDIO.txt`). Después, S3 vídeo.

## Tanda C (notas de la prueba de la 0.40.0): qué probar

Cada rama lleva dentro las anteriores: basta con instalar la última.

- **0.42.0, fallos.** Abrir tres ventanas de plugins, cerrar una y seguir trabajando en Edición y en el mezclador: las otras dos no se esconden. Cargar tus instrumentos habituales, cambiarlos por otro y cerrar la sesión; sobre todo FM8, Kontakt y Omnisphere. Asignar una orden a la ñ, a la ç y a Mayús + 7. En un insert: Básicos, VST3 y TxSound, y ordenar por tipo de efecto.
- **0.43.0, editor de canal.** En el mezclador, botón «e» de una tira (o Alt + Mayús + E). Añadir un Ecualizador a la música y, en «Comparar con…», elegir la Locución: se ven los dos espectros y, en rojo, dónde se tapan. Después, Ecualizador dinámico o Ducker con la Locución de llave: ver si se entiende quién baja a quién y cómo suena. Mover el pan nuevo, que ocupa todo el ancho de la tira. Con plugins VST en la pista, abrir su ventana desde el editor.
- **0.44.0, edición y pistas.** Arrastrar un clip hasta el borde de la ventana y dejar el ratón quieto: la vista sigue sola, también hacia abajo y con pistas y marcadores. Duplicar un clip o un tramo (Ctrl + D) y varias veces (Ctrl + K). «Guardar sesión como», en la misma carpeta y en otro disco: abrir después la original y ver que sigue como estaba. En vídeo, Alt + arrastrar sobre un clip marca un tramo: dividirlo, borrarlo, copiarlo y pegarlo. Importar un AAF eligiendo, en cada pista, una de las tuyas: lo que había antes y después tiene que seguir ahí. Crear una pista de instrumento, elegir el instrumento y tocar: tiene que sonar sin tocar nada más. Probarlo con tu teclado MIDI y con el de la pantalla (Alt + Mayús + K), y grabar unas notas. **Tu teclado MIDI de verdad no se ha podido probar aquí.**
- **0.45.0, grabación y escucha.** Cada pista de audio tiene un altavoz junto a la R (Mayús + I). En «Auto», con la pista armada, se oye al intérprete en parada y al grabar, y al reproducir solo lo grabado (antes se oían las dos cosas a la vez). «Entrada» lo deja siempre abierto; con clic derecho, «Sin escucha», si ya se oye por la tarjeta. Probar una toma con pinchazo y pre-roll: ahora se oye lo que había en la propia pista hasta el punto de entrada, que antes callaba. En Ajustes > Audio, cuántos segundos se guardan de antes de grabar (de 1 a 5). En los ajustes del talkback, «Talkback automático»: abierto en parada y reproduciendo, cerrado al grabar; usarlo con cascos.
- **0.46.0, Connect a nivel de Studio.** Botón «Connect» en el transporte y en la pantalla de inicio. «Conectar» una vez, por la mañana: el enlace, las cámaras y el guion se ponen en «Enlaces, guion, cámaras y vídeo…», y la conexión sigue viva al cerrar un proyecto y abrir otro. **No hay que insertar ya los plugins de Connect en la sesión**; en una sesión antigua que los lleve, el panel ofrece quitarlos. Con gente real: abrir un proyecto con una pista «Locución» o «LOC» (su voz entra sola en ella), armar, grabar, cerrar, abrir el siguiente y grabar otra vez sin que nadie reconecte. Comprobar que ella no se oye a sí misma con retraso, que tú la oyes en parada y al grabar, y que el fader y el mute de su pista mandan en tus monitores. Las Direcciones suenan solo en tus monitores: ni se graban ni se exportan. La tarjeta tiene que estar a 48 kHz. Solo se ha probado con una conexión simulada.
- **0.47.0, AAF con reparto automático.** Al importar, en «Reparto», elegir el perfil. Cada clip va a su pista por su nombre y por cómo suena, y los que no se pisan comparten pista. Con dos o tres AAF de trabajo: ver cuántos hay que mover a mano. Moverlos, guardar la sesión e importar otro parecido: tiene que haber aprendido. Un solo Ctrl + Z quita todo el reparto. Los perfiles se explican en `docs/PERFILES.md`. Una voz con música debajo se toma por música.
- **0.48.0, plantillas propias y proyecto desde una carpeta o un zip.** Archivo > Guardar como plantilla…: guarda pistas, plugins, salidas y objetivo de la sesión abierta, sin clips. Sale en la pantalla de inicio. «Desde carpeta o zip…» (o soltar la carpeta en esa pantalla): elegir una plantilla y ver que el AAF, el vídeo y los audios sueltos quedan en su sitio. En Exportar, «Plantillas…» guarda y recupera todos los ajustes de la exportación. Con un trabajo real: del zip a la sesión lista en un paso, y la exportación con la plantilla. Se explica en `docs/PERFILES.md`.
- **0.49.0, Reparar rehecho.** De-click y De-mouth click comparten ventana, en dos pestañas: arriba, dónde están los clics; debajo, el clic elegido de cerca, antes y después. En automático escucha la grabación y elige la sensibilidad. Hay preajustes de fábrica y se guardan los propios. «Nivelar voz» también tiene modo automático y preajustes. Con una locución real: dejarlo en automático y repasar «Solo lo que se quita»; no tienen que oírse trozos de palabra.
- **0.50.0, gestor de plugins.** Ajustes > Plugins: la lista entera, con buscador y una marca para usar o no cada uno. Uno sin marcar no sale en los menús ni se carga, tampoco en las sesiones que lo llevan (en el insert sale con ⊘ y sus ajustes se conservan). «Buscar plugins nuevos» mira cada uno en un proceso aparte: el que se cierra o no contesta en un minuto queda desactivado, y al acabar sale un aviso con su nombre. Probar: buscar todos, desactivar uno, volver a abrir una sesión que lo lleve y volver a activarlo.
- **0.51.0, procesado offline directo (F7).** Cadena de plugins y procesos por clip, guardada con él y editable siempre. Con un clip elegido, F7: añadir un plugin, «Reproducir en bucle» y mover un control. Se oye al momento, y al soltar se recalcula por detrás. Cerrar, guardar, abrir la sesión otro día, F7 en el mismo clip y cambiar algo. Márgenes antes y después, «Auto aplicar», «Fijar proceso» y «Oír como estaba». Favoritos en cuatro bancos de diez: el primero trae Norm −10, −14, −18, −23, −30 y −34 (LUFS integrados), Clear y una limpieza de voz; botón derecho para guardar los propios. También en el menú del clip. Con un tramo seleccionado, separa ese trozo. En directo no suenan De-click ni De-mouth click (se oyen al recalcular), y Normalizar usa la última medida. Hasta 30 minutos por clip.
- **0.52.0, −8 LUFS y miniaturas de vídeo.** Los mismos objetivos en Exportar, Normalizar, los favoritos del F7 y el master: −23, −18, −16, −14 y −8 (música urbana). El de la sesión se elige pulsando «Objetivo» en el master, y colorea los medidores. Miniaturas de la pista de vídeo: botón derecho en su cabecera, automáticas, siempre o nunca. En automático no se sacan mientras se graba y se quitan solas si ese vídeo cuesta demasiado (más de 0,3 s por imagen). Probar con un vídeo 4K o ProRes grande.
- **0.53.0, navegador de plugins con imagen.** Ventana > Navegador de plugins, o «Ver con imágenes…» en la lista de un insert. Cada plugin enseña su ventana en pequeño: la imagen se saca sola la primera vez que se abre. Filtros de efectos, instrumentos, TxSound y básicos, por fabricante y por tipo, y buscador. Doble clic lo pone en la pista elegida; arrastrándolo, en la pista en la que se suelte, en Edición o en Mezcla. Un instrumento soltado en una pista de audio crea la suya. Probar con plugins de varias marcas y mirar si alguna imagen sale vacía o cortada: botón derecho > «Sacar otra imagen la próxima vez que se abra».
- **0.54.0, navegador de medios.** Ventana > Navegador de medios. Se añaden carpetas de efectos, samples y músicas, y Studio las lee por detrás (la primera vez, con muchos archivos, tarda; después solo mira los cambios). Buscar por palabras del nombre o de la carpeta, sin tildes. Un clic lo reproduce por los monitores, sin pasar por el master. En la onda de abajo se recorta y se ponen fundidos, y se arrastra a la línea de tiempo o se pone en el cursor. A la sesión va una copia del archivo; el original no cambia. Probar con la librería de efectos completa, también en un disco de red, y escuchar mientras la sesión reproduce.
- **0.55.0, pista de textos.** Ventana > Pista de textos: frases a su TC que se ven sobre el vídeo cuando les toca, también en el que se envía por Connect. Cada tipo (Totales, Locución y los que se creen) tiene su color. Aviso de entrada configurable: barra que cruza la imagen, cuenta atrás o los dos, de 1 a 5 s antes. Se escriben en la pista (doble clic) o en Ventana > Textos, guion y transcripción.
  - **Guion:** se abre un PDF, un Word (.docx) o un texto, o se pega. Sus frases se colocan desde el cursor, o en su TC si la línea empieza por uno. Un PDF escaneado no lleva texto y lo dice.
  - **Transcripción:** en este equipo y sin internet, con whisper.cpp. Necesita un complemento que se instala una vez (`TxSound-Studio-Transcripcion-Setup-1.0.0.exe`). Va con la tarjeta gráfica si es NVIDIA y, si no, con el procesador. Se elige qué pistas se escuchan y con qué tipo entra cada una. Con guion, el texto sale del guion y la transcripción solo da los tiempos.
  - Probar: una sesión con vídeo, guion en PDF y dos pistas de voz; que la Locución lea los textos por Connect, y cómo quedan las frases con música debajo. Cancelar una transcripción a medias: se para al momento y los textos no cambian. Corregido: al cancelar salía un aviso «Unknown Error»; ahora solo lo dice la ventana, y si falla de verdad, avisa en español. Lo mismo en el procesado offline (F7).
  - **Pruebas:** ninguna se queda esperando una ventana (`Tests/Vigilante.h`): un aviso que nadie cierra se cierra solo y cuenta como fallo, y cada batería tiene un tope de 5 minutos (`TXS_LIMITE` lo cambia).
- **0.56.0, niveles de exportación.** Exportar > Nivel de la mezcla tiene tres modos: sonoridad con techo de pico real, solo pico real (ganancia hasta el techo, sin mirar los LUFS) y sin normalizar. Se guardan en las plantillas de exportación y en la cola; las de antes siguen valiendo. EBU R128 sigue en -23 LUFS / -1 dBTP.
  - Studio nunca limita al exportar. Si no se llega a la sonoridad sin pasar del techo, el archivo se queda en el techo y el informe dice cuántos dB faltan.
  - Se mide cada archivo ya escrito, también las pistas. En MP3 (nuevo: 320 y 192 kbps, hasta 48 kHz) el pico real es el del archivo ya descodificado. Se ve siempre y solo avisa por encima de 0 dBTP: entre -1 y 0 es correcto.
  - En el medidor del master se puede elegir «Sin objetivo»: el valor integrado deja de colorearse.
  - Probar: la misma mezcla en los tres modos y en MP3, comparada con otro medidor.
- **0.56.1, revisión.** Sin funciones nuevas: fallos encontrados repasando AAF, vídeo, grabación, exportación y Connect.
  - **AAF:** un archivo dañado o cortado podía cerrar Studio; también uno con un clip que apunta a un audio que no figura en él. Ahora se lee lo que se puede o se avisa en español. Detalle en `third_party/libaaf/CAMBIOS-TXSOUND.txt`.
  - **Exportar:** si el disco se llenaba al escribir los últimos datos, el archivo quedaba incompleto sin avisar. Ahora lo dice y no deja nada a medias.
  - **Cambiar de proyecto:** si la sesión no se podía guardar (disco lleno, archivo ocupado), los cambios se perdían. Ahora queda una copia y Studio ofrece recuperarla al abrirla.
  - **Avisos:** los del motor salían en inglés. Además, unos cincuenta avisos detenían el programa por dentro hasta pulsar OK, el mismo defecto de «Unknown Error»; ya no.
  - **Pruebas nuevas:** 240 AAF y 90 vídeos dañados, disco lleno en los cinco formatos, cambiar de proyecto grabando (también la voz de Connect) y una batería propia, `cambio`.
  - Probar: importar los AAF de trabajo de siempre y ver que entran igual que antes.
- **0.57.0, la Locución oye a la Dirección.** Con Connect 0.9.0. Panel de Connect > «Locución oye a Dirección»: «Sí, menos al grabar», «Siempre» o «No», con su nivel. Sin insertar plugins y sin cortarse al cambiar de proyecto. Quién oye a quién, y cómo se ha medido: `docs/CONNECT-QUIEN-OYE-A-QUIEN.md`.
  - Si se inserta a mano un plugin de Connect, avisa sin bloquear y ofrece abrir el panel.
  - Probar con gente real: que la Dirección ponga su micro en «Abierto» (entra en «Pulsar»), hablar en parada, grabar una toma mientras habla y comprobar que la Locución no la oye hasta parar.
- **0.58.0, importar un zip o una carpeta sin dejar nada fuera.** Inicio > «Desde carpeta o zip…».
  - Varios AAF: uno detrás de otro, con al menos 10 s entre ellos, cada uno con un marcador con su nombre y compartiendo las pistas de la plantilla.
  - Vídeos: cada uno con su AAF, por el que nombra el AAF, por el nombre y por la duración. Si hay duda, se pone y se avisa. Los que no son de ningún AAF van detrás, con su marcador y su audio.
  - Audios que ningún AAF usa: cada uno en su pista, con su nombre, al principio, en silencio y en naranja. Pueden ser Totales doblados.
  - Al acabar, un resumen dice qué ha entrado, qué hay que revisar y qué no va en la línea de tiempo (documentos, archivos dañados y otros). Queda entero en «Resumen de la importación.txt».
  - Si no viene ningún AAF, los audios se reparten como antes, por su carpeta y su timecode.
  - Probar con zips de trabajo reales: que cada vídeo quede con su AAF y que el resumen cuadre con lo que traía el zip.
- **Masterizador 1.2.0** (su repositorio, rama `siempre-midiendo`). Encargo del 29/12, bloque 6. Ya medía siempre que pasaba audio, pero al mover un mando pedía «Medir de nuevo»; ahora empieza sola al soltarlo. La automatización no la reinicia. El sonido no cambia.
- **0.75.0, manejo** (rama `m2-manejo`). ENCARGO-11, bloque B. Sale de la 0.73.2; la 0.74.0 (órdenes escritas) sigue aparte. Batería `manejo75`.
  - **Cerrar o cambiar de sesión con cambios:** Guardar, No guardar o Cancelar. «No guardar» deja el archivo como estaba y guarda lo de ahora en la última copia automática. Cerrar la sesión de Windows sigue guardando sin preguntar.
  - **Cursor:** se arrastra por su triángulo en la regla. En parada se mueve al momento; reproduciendo, salta al soltar. **Flechas arriba y abajo:** pista anterior y siguiente, con la vista detrás. Ningún perfil las usaba solas.
  - **Pistas nuevas:** debajo de la elegida y dentro de su carpeta. Si la elegida es una carpeta, detrás de lo que lleva dentro. Las que crea una importación siguen yendo al final.
  - **Intro y Esc** (`MainKey`): Intro pulsa el botón principal y Esc cancela. En lo que borra o sobrescribe, Intro cancela (`txs::danger`) o no hace nada (Exportar y Entrega con «sustituir» marcado).
  - **Panorama:** doble clic y se escribe (L30, R30, C, -30, 30). Al centro se vuelve con Alt + clic, que antes era el doble clic.
  - **Ctrl + A:** todos los clips; dentro de un texto, el texto.
  - **«Solo escucha»** en un insert del Master (clic derecho): suena, pero no entra en ninguna exportación ni entrega, y se avisa al exportar. Los medidores del Master sí lo incluyen, porque miden lo que suena. Parche `solo_escucha` en Tracktion.
  - **Textos sobre la imagen > Qué textos salen:** todo, solo la locución o solo los Totales.
  - **Atajos «Ableton Live»:** `docs/ATAJOS.md`.
  - **Sincronizar, «Micros de la misma toma»** (`SameTake`): un solo retardo de pocos milisegundos, sin deriva ni saltos. Se propone si los archivos duran lo mismo, van a la misma frecuencia y están puestos a la vez. Dice cuánto suma cada polaridad, deja oír las dos y la inversión se hace a mano. Probado con una caja inventada, no con una grabación real.
- **0.76.0, menús** (rama `m3-menus`). ENCARGO-11, bloque C. Sale de la 0.75.0. Batería `menus`.
  - Diez menús por lo que hace cada orden: Archivo, Edición, Audio, Pista, Mezcla, Transporte, Promo, Vídeo, Ver y Ayuda. Doce líneas como mucho; el resto, en submenús. Ninguna orden se pierde ni sale dos veces, y ningún atajo cambia. `docs/MENUS.md` dice dónde estaba cada una.
  - El reparto es una tabla, `Source/ui/Menus.cpp`. De ella salen la barra, los menús del botón derecho, la columna «Menú» de los atajos y las rutas del asistente guiado.
  - Promo se oculta en Archivo > Ajustes > Interfaz; sus órdenes siguen con su tecla.
  - Con el botón derecho sobre un marcador, «Copiar la pieza» y «Duplicar la pieza» son las de ese marcador, y por eso no dicen «del cursor» como en Promo.
  - Probar: buscar diez órdenes de uso diario sin mirar la tabla, y apuntar las que no estén donde las buscas.
- **0.73.2, fallos de la prueba** (rama `m1-notas`). ENCARGO-11, bloque A. Sale de la 0.73.1, no de las órdenes escritas (0.74.0). Batería `fallos11`.
  - **Plugins de la escucha:** sus ajustes solo se guardaban al activar o quitar uno y al cerrar la sesión; un cierre brusco se los llevaba. Ahora se guardan un segundo después del último cambio, al cerrar su ventana, cada cinco segundos con ella abierta y al cerrar, sin parar el audio (`Monitor.cpp`). Un plugin que nadie ha tocado no se vuelve a guardar: si no ha terminado de abrirse, no pisa lo bueno con sus valores de fábrica. Al cambiar de sesión, la vieja ya guardaba antes de que cargara la nueva.
  - **«Desde carpeta o zip»:** el reparto usaba siempre las pistas del perfil (Totales, Locución, Efectos, Música). Ahora, si la plantilla no es de promo, cada audio va a la pista de la plantilla que se llama como él, a la de su familia o a una nueva con su nombre. «Importar AAF» con un perfil elegido sigue igual.
  - **Ventanas:** `WindowMemory`. Se guarda el monitor en píxeles reales y la posición dentro de él, una para cada juego de monitores: si uno se apaga o se entra por escritorio remoto, no se pierde la posición buena, y al volver el monitor la ventana vuelve. Se recuerda qué ventanas estaban abiertas.
  - **Exportar > Plantillas** lista seis generales además de las del perfil. Entrega completa ya las mostraba todas.
  - **Stems:** quitado el aviso por llevar plugins en el Master. Al terminar la entrega se suman y se comparan con la mezcla de su versión, y se dice si suman igual o cuánto se apartan y dónde.
- **0.73.1, repaso de la entrega** (rama `l1-repaso`). ENCARGO-7, bloque B. Sin funciones nuevas. Pruebas: baterías `repaso` (20 trabajos inventados, del zip a la entrega, con ratón y teclado) y `pantallas` (todas las ventanas al 100, 125 y 150 % y en una pantalla pequeña), y `larga <minutos> <informe>`, que no va en la tanda normal.
  - **Exportar se quedaba esperando para siempre si a un clip le faltaba su archivo o no se podía leer**, y también si el archivo había faltado y ya había vuelto. Ahora dice qué clip es; si está en Mute, exporta; si ha vuelto, sale igual que antes. Parche `txsHopeless` en Tracktion. Lo encontró la prueba larga. Batería `archivos`.
  - **Cancelar una exportación o una escucha** podía dejar un archivo a medias que se tomaba por bueno.
  - **Un audio que faltaba y volvía seguía mudo al reproducir** hasta exportar o reiniciar (un disco que se desconecta y vuelve, u otro archivo en la misma ruta). Ahora suena en cuanto vuelve. Y **dos avisos a la vez sobre archivos de audio podían cerrar Studio de golpe**. Parche `txs_parche_tracktion_conocidos`. Los encontró la prueba larga.
  - **Una sesión con un nombre muy largo se creaba y luego no se podía guardar**: el temporal repetía el nombre y la ruta pasaba del límite de Windows. Ahora el temporal es corto (parche `temporal`). También lo encontró la prueba larga.
  - **«Sincronizar tomas» abierta al cerrar o cambiar de sesión** podía cerrar Studio de golpe. Lo encontró el detector de memoria de Visual Studio (`/fsanitize=address`), pasado por todas las baterías de interfaz.
  - **«Qué es cada audio» movía clips con la entrega abierta o exportando.** La locución podía salir en silencio y Studio decía que todo iba bien. Ahora espera a que se cierre la entrega, y lo movido o copiado a otra versión mientras escuchaba se queda donde está. La entrega comprueba además que han salido todos los archivos previstos; si falta uno, lo dice y no hace el zip.
  - **Stems a otra frecuencia que la mezcla:** no llevaban su ganancia. Corregido.
  - **La copia automática** podía guardar en Mute las pistas que la exportación calla mientras dura. Ya no copia en ese momento.
  - **Repartir locución:** cada trozo lleva su línea de ganancia, suena aunque el original estuviera en Mute y entra en una pista mono aunque sea estéreo.
  - **Pista de versiones:** «Música versión 2» o «TOT versión original» se tomaban por ella y no salían en la entrega.
  - **Pinchazo prestado a la grabación:** si Studio se cerraba de golpe grabando, la zona del usuario se perdía. Se recupera al abrir.
  - **Nombres y rutas demasiado largos para Windows:** se dice antes de crear o de entregar, y la ventana sigue abierta para corregirlo.
  - **Marcadores de ciclo puestos a mano:** si su nombre empieza por su duración («30 Estreno») y la miden, sirven para la entrega.
  - **Pantallas pequeñas:** las ventanas caben siempre, «Entregar» queda a la vista y la barra de Edición pasa a dos filas cuando no se lee.
- **0.73.0, entrega completa** (rama `k3-entrega`). ENCARGO-6, bloques C y D. Pruebas: batería `entrega`.
  - **Promo > Entrega completa…** (`Delivery`, `DeliveryPanel`): por duración, mezclas de todas las versiones y stems y pistas de la primera; zip comprobado al cerrarlo y borrador de correo. Plantillas en `Entregas\*.json` del perfil; de fábrica, «Entrega completa» y «Cuña de radio». Studio no envía ni sube nada.
  - Nombres con {fecha}, {promo}, {duracion} y {version}, también en Exportar. La promo se guarda aparte del nombre de la sesión. Tabla con el nombre de entrega de cada pista y stem; «-» no la entrega.
  - Los stems llevan la ganancia de la mezcla de su versión (normalización y master). Medido en el trabajo real: suman la mezcla a −116 dB. Las pistas, con su nivel.
  - La pista de versiones sale una vez, en la duración más larga, de principio de pieza a final de su último cierre. No entra en las mezclas aunque suene.
  - Medido con la copia del trabajo real: 35 archivos en 37 s, mismas carpetas que la entrega hecha a mano, duraciones exactas a la muestra, mezclas a −20,0 LUFS. A mano eran 35, los mismos.
  - Exportar: avisos de lo que no va a cuadrar antes de empezar y botón «Limpiar».
  - Inicio de la sesión en timecode o en compases; fecha delante como opción que se recuerda; onda rectificada. Studio no tiene menú Ver: está en **Ventana** y en la barra de Edición.
  - `Parameters::tracksToDo` no aparta pistas (`te::toBitSet` las marca todas): lo que no debe sonar se calla con Mute mientras dura la exportación, sin entrar en el deshacer.
- **0.72.0, versiones con su nombre y montaje** (rama `k2-versiones`). ENCARGO-6, bloque B. Pruebas: baterías `versiones`, `piezas`, `zip` y `guion`.
  - Nombre de cada versión sacado de su frase, con reglas en `versiones.json` del perfil; se corrige en una tabla y se aprende. El marcador lleva duración y versión; la promo se guarda aparte.
  - «Montar las demás versiones» cambia en cada copia el cierre por el suyo, emparejando con el guion o, sin transcripción, por el orden. No corta el que no cabe: lo dice.
  - «Repartir locución grabada…»: el corte lo decide el guion y lo afina el silencio más cercano, porque entre dos cierres puede no haber casi pausa.
  - Qué es cada audio: en el trabajo real, de 18 a 22 clips bien de 22; en los 36 inventados, igual que antes (1307 de 1433).
  - Medido en el trabajo real: 6 nombres de 6 en cada duración; 10 versiones montadas con su cierre; 170 de 175 clips en el mismo sitio (los otros cinco son cierres que se movieron a mano, hasta 0,53 s); la locución de un solo archivo, con los 5 cierres en orden y las frases a menos de 0,2 s en la pieza larga y de 0,5 s en la corta.
- **0.71.1, lo que falló en un trabajo real** (rama `k1-prueba-real`). ENCARGO-6, bloque A. Pruebas: baterías `real` y `salidas`.
  - **La llave sonaba en la mezcla.** Meter en una carpeta (o mover, sacar, duplicar y deshacer) ya no cambia «Solo llave», «Sin salida», «Solo escucha» ni la referencia. Al abrir una sesión en la que una llave suena, Studio lo dice y ofrece arreglarlo; nunca lo cambia solo.
  - **Salidas cambiadas al deshacer:** Tracktion guarda el destino de una pista por su número, que cambia al reordenar. Ahora guarda además cuál es (`txDest`). Las sesiones de antes se leen igual.
  - **Exportar:** si los stems pedidos no suman la mezcla, el informe lo dice y nombra la pista que sobra o falta.
  - **Plantillas propias:** la carpeta Stems nace con lo suyo dentro y la llave sigue en «Solo llave» y puesta en el Ducker.
  - **Zips** (`ZipIn`): nombres con tildes y eñes de Windows, Mac y 7-Zip. Un archivo que falla no para a los demás, y sale el primero en el resumen.
  - **Pre-roll y post-roll:** valen con un tramo, un clip, un marcador de ciclo o solo el cursor, al reproducir y al grabar, desde cualquier ventana. Si no pueden actuar, dicen por qué.
  - **Ventanas:** ninguna se queda delante de los demás programas, y recuerdan sitio y tamaño. En Ajustes > Audio nada se pisa. En Exportar, la lista atenuada ya no deja texto fantasma.
  - **Ruido raro por 1-2 con la escucha en 9-10:** no se ha podido reproducir (tarjeta simulada de 12 salidas, más de 60 cambios seguidos por pasada, comparado a la muestra). Se añade **Ajustes > Audio > Comprobar salidas…** (`OutputCheck`), que mide lo que sale por cada una, lo compara con la mezcla y guarda un registro.
  - **Guion:** «30» y «15» solos son duraciones; «LOC/GRAF:» es locución; las versiones salen de la lista que sigue a «VERSIONES» y valen para todas las duraciones.
- **0.71.0, música a medida** (rama `j3-musica-a-medida`). ENCARGO-5, bloque D. Qué probar y cifras: `docs/PRUEBAS-ZIP-Y-PLANTILLAS.md`.
  - **Análisis y propuestas** (`MusicFit`): tempo, pulsos, compás de 3 o de 4, armonía, timbre y nivel. Une solo de compás a compás, con uno a tres cortes, y conserva el principio y el final. Si no cabe ninguna unión de compases enteros, une a mitad de compás y lo marca como dudoso.
  - **Estiramiento** propio de hasta un 2 %, que solo repite o salta trozos cortos: el tono no cambia y las uniones caen a la muestra.
  - **En la sesión** (`MusicPlace`): una copia en su carpeta y clips normales con fundido cruzado. Si no cabe en su pista, va a otra de su familia.
  - **Voz cantada:** se detecta con el complemento de transcripción, solo si la música es un clip de la sesión.
  - **Corregido de la 0.69:** la tecla que se le pusiera a «Traer Totales de otro trabajo» no se guardaba en un perfil de atajos propio.
- **0.70.0, plantillas y la cola al exportar** (rama `j2-plantillas`). ENCARGO-5, bloques B y C. Qué probar: `docs/PRUEBAS-ZIP-Y-PLANTILLAS.md`.
  - **Siete plantillas** (`Templates`): spot o promo de TV, cuña, banda para grabar, mezcla musical, podcast, documental y programa. Las sesiones y las plantillas propias de antes se abren igual.
  - **Stems** (`Stems`): en su carpeta, que suma al master. Al exportar, la carpeta se abre en sus stems. «Música sin ducking» y «M+E» están en «Sin salida»: la música les llega por un envío antes del Ducker (`txBeforeInserts`), alineada a la muestra.
  - **M+E:** interruptor en su tira. «Ducking: todo» es una copia del Ducker de la música, puesta en el M+E.
  - **El Ducker va en el Stem Música**, no en la pista. Con el mismo material, el master sale como en la 0.69 (diferencia por debajo de −100 dB).
  - **Familias de pistas** (`TrackFamily`): «Música 2» y las que se creen de más salen por el mismo stem, también al importar un AAF o al repartir.
  - **La cola** (`Exporter`): se renderiza con sitio de sobra y se corta donde todo baja de −90 dBFS. Mezcla y stems, del mismo largo. Nunca entra en el clip siguiente. Los trabajos y plantillas de exportación de antes siguen exactos.
  - **Pruebas nuevas:** baterías `plantillas` (sumas, alineación, M+E) y `cola`.
- **0.69.0, zip y guion con material real** (rama `j1-zip-guion`). ENCARGO-5, bloque A. Qué probar: `docs/PRUEBAS-ZIP-Y-PLANTILLAS.md`.
  - **Guiones** .odt y .rtf (`ScriptText`), y varios documentos en un zip (`ScriptPlan::join`). El que no se puede leer sale lo primero en el resumen. Arreglado de paso: en un .docx, dos palabras en trozos distintos podían salir juntas.
  - **Reparto por pruebas que suman** (`Identify::decide`): nombre, guion, lo que dice, idioma, sonido, duración, vecinos de su pista y el otro AAF. La voz que dice la Locución es la referencia, en cualquier idioma. La letra de una canción no la saca de Música.
  - **Parejas L y R** en dos archivos mono (`PairUp`), después de escuchar los clips. Contrapeado: los clips alternos de un tipo van a una pista.
  - **Solo escucha** (`Listen`): salida que suena en los monitores y no pasa por el master ni se exporta. Entra en la cadena de escucha con un plugin interno por pista y una llave.
  - **Sitios:** la más larga primero, 5 s entre todas, cada una en un segundo justo del timecode. Una cola de menos de 4 s cabe en el hueco.
  - **Zip con solo el guion:** piezas, versiones y textos. **Traer Totales de otro trabajo** (`Fetch`).
  - **Medida:** `TxStudioEngineTests trabajos <voces> <salida> <cuantos> <primero>` inventa trabajos y cuenta aciertos. Con 36: 78,9 % antes, 91,2 % ahora. No va en las baterías: necesita voces sintéticas y la transcripción.
  - No había muestras reales: no se ha podido medir con material real.
- **0.68.1** (rama `h1-sincronizar`): la 0.68.0 con los arreglos de la 0.67.2.
- **0.68.0, sincronizar tomas** (rama `h1-sincronizar`). ENCARGO-3 del 30/12. Qué probar, precisión y casos en que falla: `docs/PRUEBAS-SINCRONIZAR.md`.
  - **Cálculo** (`SyncFinder`, sin interfaz ni sesión, para el alineador de fase): primero la forma de la energía en 7 bandas; después, correlación con el espectro blanqueado en muchos puntos, la recta que mejor los une (desfase y deriva) y el ajuste por debajo de la muestra. Da también polaridad, saltos, otros sitios donde encaja y seguridad.
  - **Clips** (`ClipSync`): dónde va cada uno, la copia con la deriva corregida (`.sinc`), lo que va con la toma (pistas enlazadas y su vídeo) y la escucha previa.
  - **Archivos a otra frecuencia que la sesión:** Tracktion los hace sonar dos muestras de archivo tarde (medido). Al sincronizar se descuenta. En el resto de Studio sigue igual que siempre.
  - **Ventana** (`SyncPanel`): todo por detrás, se puede cancelar y es un solo deshacer.
  - Baterías nuevas: `sincronizar` (motor, en cinco partes) y `sincroniza` (la ventana). `sincronizar limites` y `sincronizar medir` solo informan.
- **0.67.2, revisión de la base** (rama `i1-revision-base`). Sin funciones nuevas: lo anterior a la 0.61, repasado entero. Resumen para probar en `C:\TxSound\Documentacion\REVISION-GENERAL.md`.
  - **Guardar y cerrar.** Al salir, si la sesión no se puede guardar, Studio pregunta (antes se cerraba sin decirlo); si tampoco hay sitio para la copia automática, deja una sesión entera en «Documentos\TxSound Studio\Sesiones rescatadas». La copia automática que falla se reintenta aunque no haya cambios. Al guardar, la sesión nueva sustituye a la anterior de una vez (antes se borraba primero la anterior). «Guardar como» a una carpeta de otro nivel ya no pierde los audios de fuera de la sesión.
  - **Grabar.** Lo grabado al vuelo, con pinchazo o con pre-roll quedaba un búfer de la tarjeta antes que grabando desde parado (256 muestras: 5 ms). Ahora cae en el mismo sitio en los quince casos probados. Las tomas ya grabadas no se mueven. La grabación MIDI usa el reloj antiguo: sin tocar.
  - **Disco lleno o desconectado al grabar.** La toma se para, avisa y lo grabado queda en la pista (se repara la cabecera del WAV). Si no se pueden separar las vueltas de un ciclo, el clip se queda con la grabación entera.
  - **Cruces automáticos.** Al pasar un clip a otra pista sin moverlo en el tiempo, o al cambiar un fundido, el cruce con el clip de al lado podía sonar distinto hasta volver a abrir la sesión. Con dos clips que acaban a la vez dependía de un redondeo. Ahora, siempre como al abrirla.
  - **Sin fallos en lo repasado:** exportar es idéntico a lo que se oye (−135 dB de diferencia), duración a la muestra de 44,1 a 96 kHz, pico real, y TC y vídeo cuadro a cuadro en siete velocidades hasta 24 h.
  - **Apuntado, sin cambiar:** se pueden deshacer unos 30 pasos (más si son pequeños); el mute de pista no se deshace; exportar la sesión entera acaba en el último clip y corta las colas de reverb: para guardarlas, exportar un tramo.
  - Baterías nuevas: `sincro`, `azar` (con otro número detrás, otra tirada) y `exacto`.
- **0.67.1, revisión de la 0.67.0** (rama `g3-notas-mejoras`). Sin funciones nuevas.
  - **Importar un archivo con el mismo nombre y tamaño que otro de la sesión** usaba el que ya estaba, aunque el sonido fuera distinto: por ejemplo, la mezcla corregida de la misma duración. Ahora se compara el contenido. El fallo venía de antes de la 0.67. En una sesión donde haya pasado, hay que volver a importar el archivo.
  - **Archivos que no se pueden leer o copiar:** no se importaban y no se decía. Ahora sale un aviso con sus nombres.
  - **Importar por el nombre:** «Lead», «Loop», «Base» o «Acústica» no encontraban la pista que se llama igual.
- **0.67.0, notas de Chema: mejoras** (rama `g3-notas-mejoras`). ENCARGO-2 del 30/12, bloque B. Qué probar: `docs/PRUEBAS-NOTAS-30-DICIEMBRE.md`.
  - **Grupos enlazados** (`TrackGroups`): se guardan en la sesión (`TXGROUPS`) y en cada pista (`txGroups`). El volumen es relativo y se deshace de una vez. Una versión anterior abre la sesión y no hace caso de los grupos.
  - **Importar por el nombre** (`TrackMatch`, `TrackMatchPanel`): diccionario de instrumentos en español e inglés; L y R se unen si son mono y duran lo mismo, salvo que la sesión tenga una pista para cada lado.
  - **Mute de clip**, **solo que sigue al clip**, **comentarios** (`txComment`), **ancho de cabeceras**, **unidad a la vista en cada medidor** y **marcadores en el formato que se elija**.
  - **Ley de panorama:** −3 dB en las sesiones nuevas, también en las que salen de una carpeta o un zip. Las que ya existen no cambian.
  - En las cabeceras de Edición hay ahora un medidor por pista: el ancho de fábrica pasa de 210 a 228.
  - Batería `notas`: contador, medidores, referencias y las nueve mejoras.
- **0.66.0, notas de Chema: fallos** (rama `g2-notas-fallos`). ENCARGO-2 del 30/12, bloque A.
  - **Medidor de una pista mono:** solo se leía el lado izquierdo, detrás del panorama. Ahora se lee el lado que más suena y se descuenta el panorama (`PanLaw::beforePan`): marca lo que había antes, sin contar tampoco la ley de panorama. Igual en «Ajustar al objetivo» y en las controladoras (gancho `txsTrackLevels`). En las sesiones con ley de −3 dB, el medidor de las mono marca 3 dB más que en la 0.65: el sonido no cambia. En Edición no había medidor.
  - **Contador en compases:** se edita en el formato que se ve (`SessionTc::parseAs` y `formatAs`): 17, 17.3 o 17.3.480.
  - **«Las referencias siempre suenan»:** las pistas A, B y C callan con «Mezcla» puesta en los diez casos probados: reproducir, solo de otra, solo de ellas, ciclo, grabar, tras exportar, tras medirlas, con salida propia del Control Room, tras deshacer y al abrir. La que sonaba era **«Loc referencia»**: al repartir un AAF se creaba con salida al Master. Ahora nace en «Sin salida» (`WorkProfile::isGuide`). En las sesiones ya hechas no se cambia: hay que ponerla a mano.
  - Batería nueva: `notas`.
- **0.65.1, revisión** (rama `g1-revision`). Encargo del 30/12, mediodía. Sin funciones nuevas: fallos encontrados repasando de la 0.61 a la 0.65. Lista completa en `docs/REVISION-30-DICIEMBRE.md`.
  - **Sesión dañada que se abría vacía** y al cerrar se guardaba encima: `Autosave::isReadable` mira ahora también que el archivo esté cerrado. Era la causa del fallo suelto de `cambio`.
  - **Tarjeta:** una sesión sin frecuencia guardada vuelve a la que tenía puesta el usuario (`SoundCard::restoreRate`).
  - **Quitar plugins o borrar pistas:** antes de abrir el paso de deshacer hay que llamar a `TrackHelpers::keepSettings`; Tracktion suelta el plugin al cabo de un segundo y deshacer lo crea de nuevo desde la sesión.
  - **Mezcla:** `TrackHelpers::insertSlots` da las cinco ranuras de una pasada. En lo que se repite a menudo, no usar `insertAt` ranura a ranura.
  - Baterías nuevas: `revision`, `combina` y `grande` (60 pistas y 500 clips, con tiempos y topes).
  - Manual y ayuda al día hasta la 0.65.1. «Montar las demás versiones» ya está en el menú Edición.
  - Probar: abrir una sesión a 44,1 y después una antigua, con la tarjeta de verdad; quitar un plugin de otra marca, esperar unos segundos y deshacer.
- **0.65.0, sesión nueva** (rama `f5-sesion-nueva`). Encargo del 29/12, bloque 5.
  - **Al crear la sesión** se eligen muestreo (44,1 a 96 kHz), bits de grabación (24 o 32 flotante), fps, inicio y ley de panorama. «Según el material…» lee los audios y vídeos y propone muestreo, bits y fps. «Desde carpeta o zip…» lo propone solo con una carpeta; con un zip empieza en 48 kHz.
  - Al abrir una sesión que guarda su muestreo, la **tarjeta se pone a esa frecuencia**; si no puede, lo dice.
  - La **ley de panorama** solo cuenta en las pistas mono. Las sesiones antiguas no la guardan y suenan igual (0 dB en el centro).
  - Plantillas **Documental** y **Programa de TV**, sin ruta guiada.
  - Las 40 baterías pasan. Qué probar de todo el encargo: `docs/PRUEBAS-30-DICIEMBRE-TARDE.md`.
  - Probar: el cambio de frecuencia con la tarjeta de verdad, y grabar a 32 bits.
- **0.64.0, edición** (rama `f4-edicion`). Encargo del 29/12, bloque 3.
  - **Ganancia del clip con la rueda:** Alt + rueda sobre el clip, de 0,5 en 0,5 dB; Alt + Mayús + rueda, de 0,1. Si el clip es uno de los elegidos, a todos. Girar seguido es un solo deshacer. No choca con el desplazamiento (rueda y Mayús + rueda) ni con el zoom (Ctrl y Ctrl + Alt).
  - **Detectar silencio…** (menú Edición o clic derecho en el clip): umbral, duración mínima y margen antes y después, con los silencios sombreados en el clip. Separar o borrar. Los clips en bucle o al revés no se tocan.
  - **Duplicar varias veces** ya existía; ahora también pide la separación, en segundos, cuadros o compases (enteros), de final a principio o de principio a principio.
  - **Copiar una pieza completa:** clic derecho en un marcador de ciclo, o menú Edición con el cursor dentro. «Duplicar más adelante» la pone en el primer sitio libre; «Pegar en el cursor» avisa si allí ya hay algo. Lleva todas las pistas, automatización, textos, vídeo y su marcador.
- **0.63.0, mezcla y pistas** (rama `f3-mezcla-y-pistas`). Encargo del 29/12, bloque 2.
  - **Inserts con ranuras fijas:** se llena cualquiera y se dejan huecos; al quitar uno, los demás no se mueven. En Mezcla, arrastrar un plugin lo cambia de ranura o de pista; con Alt, lo copia. Lleva sus ajustes, su automatización y su llave; si en la pista nueva la llave formaría un bucle, se quita y se dice. En una ranura ocupada de la misma pista se cambian el sitio; en otra pista, empuja a los de abajo. Los del Control Room no se arrastran.
  - **Selección enlazada:** elegir una pista en Edición la marca en Mezcla y la trae a la vista, y al revés (clic en el fondo del canal o en su nombre). Una pista oculta en Edición no se puede elegir desde Mezcla.
  - **Duplicar pista,** con o sin clips: menú Pista o clic derecho. La copia queda detrás, sin entrada, sin armar y sin solo. Las carpetas no se duplican.
  - **«Sin salida»** en el selector de salida: no suena, tampoco en solo ni por sus envíos (salvo a un bus «Solo llave»), y se ve en rojo. La mezcla exportada no la lleva; marcada en la lista de pistas, se exporta sola. No entra en el botón Stems. Una versión anterior no conoce esta salida: ahí la pista sonaría por el master.
  - La **locución de referencia** de un zip va ahora a su pista «Sin salida», en lugar de en Mute.
  - **Ocultar solo en Edición o solo en Mezcla:** letras E y M en la lista de pistas, o clic derecho. Ocultar a secas sigue siendo en las dos.
  - **Convertir de mono a estéreo y al revés:** al pasar a mono se suman los clips estéreo, y al volver recuperan su estéreo. Avisa de los plugins que no admiten el formato.
  - Probar: arrastrar plugins de otras marcas entre pistas con la sesión sonando, y convertir una pista que lleve un plugin solo estéreo.
- **0.62.0, guion, zip y cola** (rama `f2-guion-y-zip`). Encargo del 29/12, bloque 4.
  - **El guion se lee por su estructura:** tablas y columnas de PDF y Word, encabezados, duraciones, versiones o cierres, y etiquetas. Antes de montar se enseña y se corrige, en varias líneas a la vez (T, L o N). Avisa si las versiones no cuadran entre duraciones. Lo corregido se aprende en `guiones.json` del perfil, solo en el equipo.
  - **Qué es cada audio** (menú Ventana; tras un zip con guion se abre solo). Transcribe en este equipo cada clip de voz y lo compara con el guion. Tabla con lo decidido, por qué y con qué seguridad; lo dudoso, delante. Cambiar el tipo mueve el clip. Sin transcripción o sin guion, sigue como antes y lo dice.
  - **Totales de la versión original:** si ya van mezclados bajo el doblaje, en Mute; si no, a -12 dB (`vo_db` en el perfil); en la duda, Mute y aviso. Los -12 dB son sobre el nivel del propio clip. La locución de referencia va en Mute hasta que exista «Sin salida».
  - **Colocación:** de la duración más larga a la más corta, con sitio para todas las versiones, 5 s entre ellas y un marcador de ciclo exacto en cada una. Sin guion se pregunta cuántas versiones hay.
  - **Editar > Montar las demás versiones:** copia la primera con pistas, automatización, textos y vídeo. No toca los sitios que ya tienen algo. La automatización del master no se copia.
  - **Plugins rotos:** al buscarlos o cargarlos ya no sale la ventana de Windows «Imagen incorrecta», ni en Studio ni en las pruebas; el error lo dice Studio. La búsqueda ya iba en otro proceso y con tiempo máximo. Al cargar uno en una sesión no se puede poner tiempo máximo, porque corre dentro de Studio.
  - **Cola de exportación:** «Vaciar cola» y «Quitar lo exportado».
  - Comprobado con la transcripción instalada y voces sintéticas en español e inglés: 8 audios de 8 bien, incluida una VO ya mezclada a -14 dB. Las 37 baterías pasan.
  - Sin comprobar: la carpeta de muestras que nombra el encargo no está en este PC.
  - Probar: un zip real con su guion, y mirar en la tabla cuántos audios salen bien.
- **0.61.0, fallos** (rama `f1-fallos`). Encargo del 29/12, bloque 1.
  - **Pre-roll y post-roll.** Dos botones en la barra de edición, cada uno con sus segundos; encendidos se ven, y también están en el menú Transporte. El pre-roll suena antes y graba justo desde el cursor, con pinchazo o sin él; con una selección, reproduce antes y después de ella, se para solo y el cursor vuelve. Con el cursor fuera de la selección se reproduce normal. En una sesión antigua, el pre-roll sigue valiendo solo para el pinchazo hasta que se pulse el botón, y no hay post-roll.
  - **Barra espaciadora en cualquier ventana**, también en las de plugins de otras marcas. No la coge cuando se escribe. Un plugin que dibuja sus propios campos de texto no avisa a Windows de que se está escribiendo: por eso, tras pulsar letras en su ventana, la barra es suya unos segundos (o hasta Intro o Esc). En el navegador de medios, escuchar pasa a Mayús + barra.
  - **Otra frecuencia de muestreo.** Un WAV de 44,1 kHz en una sesión a 48 ya conservaba duración y tono; ahora hay prueba. Al importar algo que no va a la frecuencia o a los bits de la sesión, avisa una vez y ofrece una copia convertida; el original no se toca, y se deshace junto con la importación. En Ajustes > Audio se puede dejar fijo. En vídeo, si los fps no son los de la sesión, una casilla convierte una copia, que dura lo mismo.
  - **Tarjeta que no está.** Si la elegida no se puede abrir, Studio lo dice y ofrece reintentar, elegir otra o seguir sin sonido. No pone otra ni olvida la elegida. Sin elección previa: el ASIO del fabricante, después Windows, y al final los ASIO genéricos y ASIO4ALL.
  - Baterías: 33 de 35 pasan con ctest; las otras dos, al repetirlas. `plugins` fallaba en ctest porque una ventana de Windows esperaba un clic: arreglado en la 0.62.0. `cambio` falló una vez de seis en «si la otra está dañada»; la causa se encontró en la 0.65.1: una sesión cortada tras un espacio o un «=» se daba por buena.
  - Probar: apagar la interfaz, abrir Studio, encenderla y pulsar Reintentar. La barra espaciadora con la ventana de varios plugins de otras marcas delante, y escribiendo el nombre de un preset en ellos.
- **0.60.0, pistas de referencia** (rama `e2-pistas-de-referencia`). Hasta tres, A, B y C. Pista > Nueva pista de referencia, o clic en una letra sin usar del Control Room, y se elige el archivo: entra entero, al principio de la sesión. También vale dar a una pista de audio la salida «Referencia A».
  - **Selector Mezcla / A / B / C** en el Control Room, con un fundido de 30 ms y en el mismo punto de la sesión. Otro clic en la misma letra vuelve a la mezcla. Al abrir una sesión se oye siempre la mezcla.
  - **Igualar:** la primera vez mide enteras la mezcla y la referencia, y pone esta con los mismos LUFS. Una floja no se sube más allá de 0 dBFS, y se ve «(tope)». Si cambia mucho la mezcla: clic derecho en la letra > Medir otra vez. No se vuelve a medir sola.
  - Llega a la escucha detrás de lo que se envía por Connect y antes de la corrección de sala. No pasa por el master, no alarga la exportación ni se puede exportar, no admite envíos ni se arma.
  - **Arreglado de paso:** el Control Room enseñaba cinco huecos, pero solo cabían dos plugins; en el master pasaba algo parecido. El límite era de Tracktion y contaba los internos.
  - Probar: con altavoces, que al cambiar no se note ningún clic, y con una sesión larga, cuánto tarda en medir. Ojo: en una versión anterior, una referencia se abriría como pista normal y sonaría en el master.
- **0.59.0, medidores por canal** (rama `e1-medidores-por-pista`). Clic derecho en el medidor de una pista, un grupo o el master: su unidad, su objetivo y tres preajustes (Percusión, pico -10 dBFS; Instrumentos, RMS -18 dBFS; Master, LUFS con el objetivo de la sesión). Una raya marca el objetivo y el color cambia al llegar. Se guarda en la sesión y en la plantilla. Con varias pistas elegidas vale para todas; ahora se eligen también en el mezclador, con clic y Ctrl + clic en su nombre.
  - **Ajustar al objetivo:** botón que solo sale en los canales con objetivo. Mide la pista entera como suena y mueve su ganancia de entrada, que va antes de los plugins. El fader no se toca y un Ctrl+Z lo quita. Con compresores vuelve a medir hasta llegar; si un limitador no deja, lo dice. Pico y PPM: el valor más alto. RMS, K y VU: la media sin los silencios. LUFS: la integrada.
  - La ganancia de entrada es un plugin interno (`engine/TrackGain`) que solo existe donde se usa: las sesiones de antes no llevan ninguno.
  - Probar con una batería y un bajo reales: que el nivel al que llega sea el que esperas de oído. Una sesión 0.59 abierta en una versión anterior pierde esa ganancia.
- **Manual, fichas y muestra de aspecto** (rama `d6-manual`, sin cambios en el programa). `docs/MANUAL-STUDIO.md` para alumnos, `docs/FICHAS-EDU` con una página por plugin EDU y `docs/ASPECTO-PLUGINS` con dos estilos de muestra. La batería `manual` hace los pasos del manual con el programa y saca sus capturas: `TxStudioUiTests manual <carpeta> [carpeta de ejemplo]`. Probar: seguir el manual con un alumno y apuntar dónde se atasca.
- **Memoria: qué pasó el 24/12 hacia las 18:15.** Fue una prueba, no una fuga de Studio. Está en `docs/MEMORIA-24-DICIEMBRE.md`. Prueba nueva, `memoria`: 80 cambios de proyecto, minuto y medio de reproducción con vídeo y 200 AAF leídos. No hay nada que probar.
- **Plugins TxSound: Bypass en su propia ventana y objetivo de −8 LUFS.** Rama `bypass` en cada repositorio. DeNoise, Ducker, FX, Medidor de Entrega, Pitch y Trigger, 1.4.0; Channel Strip, Módulos y Smooth, 1.3.0; EQ Cloner, EQ Gráfica, Masterizador y Rack, 1.1.0. Botón «Bypass» abajo a la izquierda: sale la entrada tal cual, con el mismo retraso y sin clic. Va aparte del bypass de la ranura del programa y se puede automatizar («Bypass del plugin»). Probar en Nuendo: que al ponerlo no salte ni se desplace el sonido, y abrir una sesión anterior con algún plugin en bypass. En el Masterizador y en el Medidor de Entrega, destino nuevo «Música urbana (−8)»; el Medidor lleva además «Cuña de radio (−18)». Si tienes tu propio `perfiles.json` en el Medidor, los nuevos no salen en él.

## Tanda A (notas de la prueba de Chema): qué probar

Cada rama lleva dentro las anteriores: basta con instalar la última.

- **0.35.0, pista de vídeo.** Importar dos versiones de una pieza: la segunda se propone detrás de la primera y su audio va a la misma pista. Moverlas, recortarlas por los bordes y ponerlas una encima de otra (clic derecho > «Versiones aquí» elige cuál se ve). Ctrl + clic en el clip de vídeo y en el de su audio, y moverlos juntos. En la cabecera, botón «TC»: timecode sobre la imagen; con clic derecho se elige cuál, dónde y de qué tamaño. Abrir también una sesión antigua con vídeo: tiene que verse igual que antes.
- **0.36.0, edición.** Copiar, cortar y pegar (Ctrl + C, X, V) uno o varios clips, un tramo de varias pistas y clips de vídeo; también de una sesión a otra. Pegar varias veces seguidas: cada copia va detrás de la anterior. Cortar hasta el cursor por el principio y por el final (teclas A y S con el perfil de Pro Tools; E y D con el de Nuendo): dime si son las que usas. Eliminar una pista con clips: tiene que preguntar.
- **0.37.0, pistas.** Ocultar pistas (clic derecho en la cabecera) y volver a verlas con el botón «Pistas», arriba a la izquierda. La pista de marcadores está siempre a la vista: doble clic en ella crea uno. Importar un archivo con una pista elegida: va a esa pista, en el cursor. Con varios archivos, pregunta.
- **0.38.0, TC.** Un clic en el contador, escribir a dónde ir e Intro: el TC entero o solo minutos y segundos (1:30). Importar un AAF cambiando el TC de inicio. Además, corrige un fallo raro que podía congelar Studio al parar una grabación: conviene no grabar ya con versiones anteriores.
- **0.39.0, lo que sonó antes de grabar.** Con la pista armada, hablar unos segundos, pulsar Grabar, seguir y parar. Después, tirar del borde izquierdo del clip: tiene que aparecer lo de antes, sin corte en la unión. Probarlo parado, reproduciendo y con pinchazo. Solo se ha probado con una tarjeta simulada. Además, al entrar a grabar mientras se reproduce, a veces se perdía el primer bloque de audio (unos 10 ms) y la toma quedaba adelantada eso mismo: corregido.
- **0.40.0, plugins.** Pulsar un insert y escribir parte del nombre de un plugin. Abrir tres o cuatro ventanas de plugins y trabajar con ellas y con el mezclador a la vez. Probar los seis básicos nuevos (Ecualizador, Compresor, Reverb, Delay, Chorus y Phaser) con voz y con música: cómo suenan y si se entiende cada control. Abrir una sesión anterior con básicos: tiene que sonar igual que antes.

## Tanda B: qué probar

Los instaladores están en `<base>\Instaladores` (`<base>` es la carpeta de TxSound, ahora `C:\TxSound`; se cambia con la variable `TXSOUND_BASE`, ver `herramientas\base.ps1`): una carpeta por producto con su última versión, y las demás en su subcarpeta `anteriores`. Lo mantiene `herramientas\ordenar-instaladores.ps1`. Nada está en `main`. Para dar licencias del EQ Cloner y del Masterizador hace falta la app «TxSound Licencias» nueva. Está solo en `Instaladores\licencias`, nunca junto a instaladores que se puedan repartir.

- **Asistente y Analizador en FX, Ducker, Trigger, Pitch y Medidor de Entrega (1.3.0).** Rama `asistente-analizador` en cada repositorio e instaladores en `fx`, `ducker`, `trigger`, `pitch` y `medidor-entrega`. En cada uno: pestaña «Asistente», elegir fuente y objetivo, «Aprender» con la pista sonando y ver si lo que propone se parece a lo que harías tú. Probar «Aplicar todo», «Comparar con mi ajuste» y el modo alumno. Abrir una sesión de la 1.2.0: tiene que sonar igual.
- **TxSound Rack 1.0.0 (nuevo, solo Pro).** Repositorio `txsound-rack`, instalador en `rack`. Añadir tres o cuatro módulos, arrastrarlos para cambiar el orden mientras suena, apagar uno y guardar la sesión. Carga los plugins TxSound Pro **instalados**, cada uno con su licencia; él no lleva ninguna. Probar que el Ducker recibe la llave desde Nuendo y desde Studio, y que la ventana crece y encoge bien al abrir el Asistente de un módulo. Automatiza 128 ajustes por módulo: a Channel Strip Pro, que tiene 240, no le llega.
- **TxSound EQ Cloner 1.0.0 (nuevo, EDU y Pro).** Repositorio `txsound-eq-cloner`, instaladores en `eq-cloner`. Dos tomas de la misma voz con micros distintos: medir una como referencia (archivo o entrada lateral), la otra como pista, y escuchar si se parecen sin sonar artificial.
- **TxSound Masterizador 1.0.0 (nuevo, EDU y Pro).** Repositorio `txsound-masterizador`, instaladores en `masterizador`. Con una promo, una cuña y una canción: elegir destino, reproducir entera, «Ajustar al objetivo» y comparar el resultado con tu medidor. Poner el nivel al que escuchas de verdad (medido con un sonómetro) y ver si lo que dice de los graves coincide con lo que oyes. Decir también si los objetivos −23, −18 y −14 llevan el techo que te piden (ahora, −1 dBTP en los tres).
- **Studio 0.41.0, Asistente guiado (S7).** Instalador en `studio`. En la pantalla de inicio, «Guíame paso a paso» (o F1). Hacer entera la ruta de spot de TV y la de grabar una canción. Mirar si los textos dicen lo que tú le dirías a un alumno, si el aro naranja señala siempre el sitio correcto y si los pasos se marcan solos al hacerlos. Hay plantilla nueva, «Cuña de radio», a −18 LUFS.

Reparto EDU/Pro de EQ Gráfica, EQ Cloner y Masterizador: `REPARTO-EDU-PRO.md` no los menciona, así que la tabla de su README es una propuesta.

## Tanda del 23 dic 2026: qué probar

- **Studio 0.34.0 y Connect 0.8.0, talkback y vídeo.** Hacen falta las dos versiones. Con «TxSound Connect Envío» en la sesión y alguien conectado: hablar con F6, con el botón y desde la controladora, y preguntar si te oyen y si baja lo demás. Abrir la ventana de vídeo y comprobar que la ven en Dirección y en Locución. Solo se ha probado con micros y páginas simulados.
- **Studio 0.33.0, importar AAF.** Un AAF real de Premiere, siguiendo `docs/PROBAR-AAF.md`: comparar tres puntos (principio, mitad y final), los fundidos y las ganancias. Solo se ha probado con los AAF de ejemplo de LibAAF.
- **Studio 0.32.0, LUFS de un clip mono.** Normalizar una locución mono a −23 en Studio y en Nuendo: el nivel del clip tiene que quedar igual. Con «Como suenan en la mezcla», 3 dB más bajo.
- **Plugins, reparto EDU/Pro (1.2.0; DeNoise 1.3.0; rama `reparto-edu-pro` en cada repositorio).** Instaladores en la carpeta de cada plugin.
  1. Abrir una sesión antigua con plugins TxSound: tiene que sonar igual que antes.
  2. En el EDU: franja fija arriba, ayudas escritas, Asistente y Analizador en los plugins que ya los tenían. En el Pro: sin ayudas escritas, con A/B y «Nivel igualado».
  3. Variantes del Channel Strip Pro: leer `docs/VARIANTES-PRO.md` del repositorio `txsound-channel-strip` y decidir nombres y cuáles sobran **antes de vender el Pro**.
  4. Smooth, DeNoise, Ducker, Medidor, Pitch y Trigger se abrían siempre a la mitad de su tamaño. Ya recuerdan el que se les da; en una sesión antigua hay que agrandarlos una última vez.
  5. El final de la demo solo se ha probado con licencias de prueba: el audio sale idéntico, bit a bit, antes y después, y la edición queda bloqueada.
- **TxSound EQ Gráfica 1.0.0 (nuevo).** 32 bandas, con Asistente, modo alumno y Analizador. Repositorio `TxSound-Spain/txsound-eq-grafica`, rama `eq-grafica`. Probarla con música y con una locución, y ver si lo que propone el Asistente se parece a lo que harías tú.

### Plugins: un cambio que conviene recordar

- **Trigger MIDI** es un plugin aparte, y el instalador EDU de Trigger ya no lo incluye.

## Resumen del 22 dic 2026: qué hay y qué probar

Nada de esto está en `main` ni instalado. Todo pasa sus pruebas automáticas; falta probarlo en real. Cada rama de Studio lleva dentro las anteriores: **basta con instalar la 0.31.0**. Conviene hacerlo aunque uses una anterior: la 0.30.0 y la 0.31.0 corrigen dos casos en los que el primer Ctrl+Z parecía no hacer nada (al mover un clip con el equipo cargado y al poco de poner uno nuevo).

### Qué probar, por prioridad

1. **Connect, ruido en la Locución (0.7.22).** La causa encontrada estaba en el plugin: la Locución y los Retornos competían por el mismo recurso. Con sesión real en Nuendo, abrir a la vez Locución y Dirección en el mismo PC y escuchar varios minutos. Es lo único que afecta a trabajos con clientes.
2. **Connect, copia de seguridad de la Locución (0.7.22).** Grabar unos minutos, cortar la conexión a mitad, volver a entrar y pulsar «Traer grabaciones de Locución». Alinear un tramo en el DAW por su TC. Hace falta Chrome o Edge. El navegador guarda las copias por dirección: con el enlace fijo se conservan; con un enlace que cambia, hay que traerlas antes de cerrar.
3. **Studio, tarjetas agregadas (0.22.0).** Solo se ha probado con tarjetas simuladas. Con dos tarjetas: comprobar entradas y salidas, medir el retardo con un cable y dejarlas sonando 20 o 30 minutos.
4. **Studio, salidas de Master y Control Room (0.23.0).** Master a 1-2 y Control Room a 9-10, con el Big Knob. Si el Control Room tiene su propio par, la claqueta suena solo ahí.
5. **Studio, vídeo (0.21.0).** Importar un vídeo de trabajo con TC, a pantalla completa en otro monitor, y comprobar la sincronía al reproducir y al mover el cursor. Probar la conversión a DNxHR.
6. **Studio, Nivelar voz (0.30.0).** Una locución con frases flojas y fuertes, con Promo y con Cuña. Ver si se le escapa alguna respiración o si marca una «s» o una «f». (Lo de medir los clips mono como suenan en la mezcla queda solo como opción desde la 0.32.0.)
7. **Studio, De-click y De-mouth click (0.31.0).** Una locución con ruidos de boca. «Solo lo que se quita» enseña si se cuela alguna consonante.
8. **Connect, guion (0.7.20 y 0.7.21).** Avanzar y retroceder desde el Estudio, y mirarlo en un móvil en vertical y en horizontal, con y sin vídeo.
9. **Studio, edición (0.24.0 a 0.27.0).** Varias pistas a la vez, mover clips en sincronía, canal en mono y zoom de la onda.
10. **Studio, medidores (0.28.0).** Comparar los LUFS y el K-14 con tu medidor habitual.
11. **Studio, grabación retrospectiva (0.29.0).** Poner 5 minutos y recuperar algo dicho sin grabar.
12. **Plugins, compensación de ganancia (1.1.0).** Con música y con voz, activarla y desactivarla: el volumen no debe saltar. En el Medidor de Entrega y el Ducker viene apagada; en los demás, encendida al insertarlos. Las sesiones ya guardadas se abren con ella apagada.
13. **DeNoise, Asistente y Analizador (1.2.0).** Una toma con ruido y otra con sala. Ver si la propuesta se parece a lo que harías tú.

### Todo lo hecho

| Qué | Versión y rama | Instalador (en `<base>\Instaladores`) |
| --- | --- | --- |
| Studio: vídeo | 0.21.0, `s3a-video` | `studio` |
| Studio: tarjetas agregadas | 0.22.0, `s3b-tarjetas-agregadas` | `studio` |
| Studio: salidas de Master y Control Room | 0.23.0, `s4a-salidas-master-cr` | `studio` |
| Studio: varias pistas a la vez | 0.24.0, `s4b-varias-pistas` | `studio` |
| Studio: mover clips en sincronía | 0.25.0, `s4c-mover-en-sincronia` | `studio` |
| Studio: canal en mono | 0.26.0, `s4d-canal-en-mono` | `studio` |
| Studio: zoom de la onda | 0.27.0, `s4e-zoom-de-onda` | `studio` |
| Studio: unidades de los medidores | 0.28.0, `s4f-medidores` | `studio` |
| Studio: grabación retrospectiva | 0.29.0, `s4g-retrospectiva` | `studio` |
| Studio: Nivelar voz | 0.30.0, `s5a-nivelar-voz` | `studio` |
| Studio: De-click y De-mouth click | 0.31.0, `s5b-reparar-clics` | `studio` |
| Ocho plugins: compensación de ganancia | 1.1.0, `compensacion-ganancia` | `anteriores` de cada plugin |
| DeNoise: Asistente y Analizador | 1.2.0, `asistente-analizador` | `denoise\anteriores` |
| Connect: ruido, guion (Locución y Dirección) y copia de seguridad | 0.7.19 a 0.7.22, `copia-locucion` la última | `connect` |

## Producto

| | |
| --- | --- |
| Nombre | **TxSound Studio** (marca TxSound) |
| Precio | **Gratis siempre**, GPLv3. Un único producto: sin ediciones (ni «Edu» ni «Pro») y sin licencia. En el Hub, solo «Gratis». EDU y Pro son cosa de los plugins |
| Plataforma | Windows primero (ASIO + WASAPI). Código preparado para macOS (sin dependencias de Windows fuera de JUCE) |
| Objetivo | Piezas audiovisuales cortas (autopromos de TV, spots, piezas de redes) de principio a fin: importar AAF y vídeo con timecode → grabar (también con TxSound Connect insertado) → editar tomas → procesar con la suite TxSound → exportar a Pro Tools/Nuendo. No es para cine ni series. Prioridad absoluta: fiabilidad |

## Decisiones

| Fecha | Decisión |
| --- | --- |
| 5 dic 2026 | Motor Tracktion Engine sobre JUCE 8, bajo GPLv3 |
| 5 dic 2026 | Dependencias fijadas: **Tracktion Engine v3.2.0** + **JUCE 8.0.6+** (commit `19edd538`, el que fija Tracktion 3.2.0) |
| 18 dic 2026 | Compilación en local (CMake + VS 2022 + SDK de ASIO, `herramientas\compilar-studio.ps1`) e instalador Inno Setup. Sin GitHub Actions (se quita el workflow) |
| 5 dic 2026 | ASIO con el SDK oficial de Steinberg 2.3.4 bajo GPLv3 (copia en GitHub `jcelerier/asio-2`, commit fijado) |
| 5 dic 2026 | Sesión = carpeta `Documentos\TxSound Studio\Sesiones\<nombre>\` con `<nombre>.txstudio`, `Audio\` y `Exportaciones\` (como una sesión de Pro Tools) |
| 5 dic 2026 | Pistas mono / estéreo; entradas físicas en mono por defecto y pares estéreo configurables (equivale a Setup > I/O de Pro Tools) |
| 5 dic 2026 | Inserts pre-fader, 5 por canal (A–E, como Pro Tools). Escaneo de VST3 fuera de proceso |
| 5 dic 2026 | El audio no se estira al cambiar el tempo (comportamiento por defecto de Pro Tools/Nuendo) |
| 5 dic 2026 | Exportación propia con normalización a sonoridad: render a 32 bits flotante → medida BS.1770 (LUFS integrados + true peak con sobremuestreo x4) → ganancia limitada por el techo dBTP → WAV 24 bits o 16 bits con dither TPDF → verificación del archivo final |
| 5 dic 2026 | Medición del master con una toma interna oculta al final de los inserts del master (compensa la ganancia del fader del master) |
| 18 dic 2026 | Studio gratis siempre: se quitan la edición Pro y la licencia (no hay código de producto `studio` en TxSound Licencias v2). Ejecutable `TxSound Studio.exe` |
| 18 dic 2026 | Submódulo `common` en `7816e30` (rama `edu-cabecera` de txsound-common, la misma que los plugins 1.0.3): licencias v2, logo nuevo en SVG, marca TxSound. Studio dibuja el logo desde el SVG común |
| 18 dic 2026 | Instalador: `{commonpf64}\TxSound\Studio`, acceso en Inicio y escritorio opcional. AppId `{F9F692A8-B7B7-47CF-9838-DD5675A7934A}` (lo usa el catálogo del Hub) |
| 18 dic 2026 | Plan por fases: S1 puesta al día · S2 timecode (sesión en TC, 00:00:00:00 por defecto e inicio configurable; colocar cada clip o pieza en el TC que se escriba; el vídeo y el AAF importados respetan su TC de origen; marcadores; ciclo ajustado a la selección de clips) · S2b mezcla para post (envíos a pistas de efectos, buses y grupos para stems, master y buses a cualquier salida de la interfaz) · S3 vídeo (FFmpeg dinámico, LGPL; sin el VideoComponent de JUCE) · S4 importar AAF (LibAAF, solo lectura) · S5 TxSound Connect como VST3 insertado (sin mezclar su código) · S6 exportación WAV BWF con TC (mezcla y stems; AAF de salida más adelante) · S7 asistente y pulido. Ninguna fase avanza sin prueba real de Chema |
| 18 dic 2026 | Ventanas para trabajar con varios monitores: Edición, Mezcla y Vídeo independientes, cada una en cualquier monitor y recordando posición y tamaño. El vídeo de S3, en su ventana y a pantalla completa en el monitor elegido, compatible con la gestión de vídeo de TxSound Connect (que envía la imagen a Dirección y Locución) |
| 18 dic 2026 | S8 Controladoras DAW adelantada antes de S3: Mackie Control (el de Tracktion) y HUI (propio), sin EUCON. Pensado para la Avid S3 de Chema vía EuControl en modo Mackie Control/HUI |
| 21 dic 2026 | La Avid S3 no se usa más para probar Studio: configurar EuControl para Studio (MIDI Setup 1-4 y Studio en Applications) dejó a Pro Tools y Nuendo sin reconocerla. Las controladoras se prueban con un emulador. La interfaz no nombra ningún modelo; EuControl solo sale en la ayuda, con el aviso de que puede interferir con EUCON |
| 21 dic 2026 | Studio abre solo los puertos MIDI de la controladora elegida (Tracktion los abría todos, y en Windows un puerto lo tiene un único programa) |
| 21 dic 2026 | Plan: S2c edición y grabación · **S2d automatización** (volumen, panorama, mute, envíos y parámetros de plugins; modos lectura, toque, enganche y escritura; también desde la controladora) antes de S3 · el **talkback** entra en S5, con Connect |

## Pendiente de decidir

- **JUCE 9 / Tracktion 3.5.** Tracktion Engine ya desarrolla la 3.5 sobre JUCE 9 (render con LUFS, multicanal, ARA generalizado). Al ser GPL, la licencia de JUCE (AGPLv3) no es problema. Propuesta: seguir en 3.2/JUCE 8 y migrar cuando Tracktion publique la etiqueta 3.5.

## Arquitectura

```
Source/
  Main.cpp                 Aplicación, ventana, proceso hijo de escaneo de plugins
  engine/
    StudioEngine           te::Engine + comportamientos (ventanas de plugin, progreso), sesión abierta, recientes
    Templates              Plantillas: pistas, grupos, carpetas, envíos y ducking (objetivo LUFS por plantilla)
    Autosave               Copias automáticas y recuperación tras un cierre inesperado
    ClipFormat             Clips mono en pistas estéreo y al revés; dos mono unidos como L y R
    TrackHelpers           Pistas mono/estéreo, entradas, armado, inserts
    MeterTapPlugin         Toma de medida del master: picos, LUFS M/S/I, correlación, cola para espectro
    Exporter               Exportación por piezas y canales en un solo pase, sonoridad, formatos y cola
    Timecode               TC SMPTE en C++ puro: 23,976 / 24 / 25 / 29,97 ND y DF / 30 / 50 fps, lectura de lo que se escribe
    SessionTimecode        fps e inicio de la sesión, TC <-> línea de tiempo, cambiar inicio manteniendo el TC, TC de origen BWF
  ui/
    MainComponent          Menús, comandos, alterna Edición / Mezcla, pantalla de inicio
    TransportBar           Transporte, contador compases/minutos, tempo, metrónomo, ciclo
    EditView               Regla, cabeceras, clips con forma de onda, herramienta inteligente
    MixerView              Tiras de canal (entrada, inserts A–E, pan, fader, medidor, R/S/M) y master con LUFS
    LevelMeter, PluginWindow (con editor genérico para los plugins internos), Dialogs, HelpBar
  edu/
    HelpCatalog            Ayuda contextual con equivalencias Pro Tools / Nuendo (Resources/help/es.json)
    Shortcuts              Perfiles de atajos: estilo Pro Tools y estilo Cubase/Nuendo
Tests/                     TimecodeTests (sin JUCE) y EngineTests (motor real): ctest --test-dir build -C Release
common/                    Submódulo txsound-common (aspecto, logo, LUFS)
installer/                 Instalador Inno Setup (TxSoundStudio.iss)
herramientas/              compilar-studio.ps1 (compilación local + instalador)
```

## Versiones

### 0.44.0 — Edición, pistas, Guardar como, AAF e instrumento (rama `c3-edicion-y-pistas`, 23 dic 2026)

- **Desplazar al arrastrar.** Al llevar un clip, un tramo, un borde, un marcador o una pista hasta el borde de la vista, esta se desplaza sola, más deprisa cuanto más lejos esté el ratón.
- **Duplicar.** Una vez (Ctrl + D) o las que se pidan (Ctrl + K), en un solo paso de deshacer. Sirve con clips, con tramos de varias pistas y con vídeo. No cambia lo que hubiera copiado.
- **Guardar sesión como** (Ctrl + Mayús + S). En la misma carpeta comparte el audio y no recarga nada. En otra carpeta o disco copia el audio y el vídeo. La sesión de antes se queda como estaba la última vez que se guardó.
- **Quitar todos los plugins** de las pistas elegidas: menú Pista, clic derecho en la cabecera o en la tira. El instrumento, los envíos y el fader se quedan.
- **Vídeo como audio.** Se seleccionan tramos, también junto con pistas de audio, y valen dividir, cortar hasta el cursor, copiar, pegar, duplicar y borrar.
- **AAF sobre pistas que ya existen.** Cada pista del AAF puede ir a una nueva, a una del proyecto o no importarse. En una del proyecto solo se sustituye lo que hay entre el primer clip que llega y el último. Su fader, su pan y sus plugins no se tocan; el nivel que traiga la pista del AAF pasa a los clips.
- **Pista de instrumento.** Nace armada y con todos los teclados MIDI: se elige el instrumento y suena. Botón con teclas en la cabecera y en la tira: en ámbar si falta algo, en verde cuando llegan notas; al pulsarlo salen los tres pasos. Al crear otra, la anterior se desarma. Teclado en pantalla (Alt + Mayús + K), que también se graba.
- **Clips MIDI a la vista.** Lo que se graba en una pista de instrumento se ve con sus notas y se edita como un clip: mover, recortar, dividir, copiar y duplicar. Todavía no hay editor de notas.
- **Fallo corregido: desarmar no siempre cortaba la escucha.** Si la sesión se abría con una pista ya armada, al quitarle la R se seguía oyendo su entrada. Pasaba también en las de audio. Es un fallo de Tracktion: lo corrige un parche en `herramientas/cmake`.
- Los puertos MIDI solo se abren si una pista los pide, y nunca el de la controladora.

### 0.43.0 — Editor de canal, Ecualizador dinámico y Ducker (rama `c2-editor-de-canal`, 23 dic 2026)

- **Editor de canal.** Una ventana con la tira de la pista a la izquierda y sus inserts en pestañas, cada una con su bypass. Se abre con el botón «e» de la tira, con Alt + Mayús + E, en el menú Ventana o con clic derecho en la cabecera de la pista. Con las flechas se pasa de pista. «+» enseña los básicos en tarjetas; los plugins VST se abren en su ventana.
- **Ecualizador.** Espectro en tiempo real detrás de la curva. «Comparar con…» pone encima el de otra pista y marca en rojo las zonas donde se tapan. Solo es para mirar: no cambia el sonido.
- **Ecualizador dinámico (nuevo básico).** Tres campanas que solo actúan cuando hace falta: por la llave de otra pista o, sin llave, por la propia señal. «Lo que mide» deja oír lo que lo dispara.
- **Ducker (nuevo básico).** Baja la pista mientras suena la llave, con espera y subida. Sin llave no hace nada, y lo dice. Los básicos pasan de seis a ocho.
- **Con llave,** el Ecualizador dinámico enseña los dos espectros, y el Compresor y el Ducker, el nivel de la llave junto a lo que bajan.
- **Pan** a todo el ancho de la tira, con el valor dentro.

### 0.42.0 — Ventanas de plugins, instrumentos, teclado español e inserts (rama `c1-fallos`, 23 dic 2026)

- **Ventanas de plugins.** Al cerrar una, Windows pasaba a la de Edición y la ponía encima de las demás. Ahora dependen de la ventana principal: van siempre delante de ella, no de otros programas, y se minimizan con ella.
- **Instrumentos VST.** Probados con 18 de este PC (`TxStudioUiTests instrumento "Nombre"`). Tres causas:
  - FM8 espera, al descargarse, a un hilo suyo que no acaba. La DLL de un VST3 ya no se descarga hasta salir de Studio (parche de JUCE en `herramientas/cmake`), y al salir el proceso se termina sin descargarlas, con todo ya guardado. Consecuencia: para actualizar un plugin que se haya usado hay que cerrar Studio, no basta con cerrar la sesión.
  - Kontakt 7 y Reaktor pueden tardar unos 20 s o más en cargar, y Studio no responde mientras tanto. Sale «Cargando…», y Windows ya no tapa la ventana con «No responde».
  - Omnisphere pregunta por su carpeta STEAM con un aviso de Windows que podía quedar detrás. Los avisos de los plugins pasan delante.
- **Cierre inesperado al cambiar de sesión.** La lista de marcadores (y las de pistas, Reparar y Nivelar voz) seguía guardando los clips de la sesión cerrada y los liberaba tarde, cuando ya no había sesión: memoria estropeada y cierre de golpe más tarde, en cualquier sitio. Es el del 23 de diciembre a las 17:57 con la 0.40.0. Ahora los sueltan antes (`SessionGuard`).
- **Teclado.** Las teclas de fuera del teclado americano salen con su nombre (Ñ, Ç, º, ¡), también en los menús, que además están ya en español. Las teclas americanas de los perfiles se adaptan al teclado puesto (`KeyboardLayout`); ver `docs/ATAJOS.md`. Mayús + 7 se guardaba como «/» y no funcionaba.
- **Inserts.** Categorías Todos, TxSound, VST3 y Básicos; orden por fabricante, tipo de efecto o nombre. Se recuerdan. El tipo sale de la categoría que declara cada plugin y, si solo dice «Fx», de su nombre. Los básicos no se habían quitado: quedaban debajo de todos los TxSound.

### 0.41.0 — Asistente guiado (rama `b5-asistente-guiado`, 23 dic 2026)

- **Cinco rutas:** spot de TV, cuña de radio, pódcast, grabar una canción y mezclar una canción. Empieza preguntando (qué material hay, quién graba, dónde se emite) y elige los pasos que tocan. Todo dentro de Studio, sin internet.
- **Cada paso** dice qué hacer y por qué, dónde está en el menú, su tecla en el perfil elegido y cómo se llama en Pro Tools y en Nuendo. Un aro naranja señala el control; «Enséñame dónde está en el menú» abre el menú con esa orden elegida. Cambia solo entre Edición y Mezcla, y encuentra la Mezcla aunque esté en otra ventana.
- **Se marca solo** al hacerlo: sesión creada, entrada elegida, pista armada, toma grabada, fundidos, inserts, llave, exportación… Lo que no se puede saber mirando la sesión lo decide el alumno con «Siguiente». Nunca hace el trabajo por él.
- **La plantilla y la sonoridad** salen de las respuestas: por ejemplo, un spot para internet se entrega a −14 LUFS.
- **Se guarda con la sesión:** al volver a abrirla sigue por donde iba.
- **Plantilla nueva,** «Cuña de radio»: locución, efectos y música que baja sola con la voz.
- Los textos están en `Resources/help/rutas.json` y se cambian sin tocar el código. Motor en `engine/Guide`, ventana en `ui/GuidePanel`. Pruebas: `TxStudioUiTests guia`, que recorre todas las rutas con todas las respuestas.

### 0.40.0 — Plugins: buscador, varias ventanas y básicos nuevos (rama `a6-plugins`, 23 dic 2026)

- **Buscador en los inserts:** al pulsar un insert se abre una lista con un campo para escribir parte del nombre o del fabricante (sin tildes ni mayúsculas). Flechas e Intro, o clic. Primero salen los TxSound, después los básicos de Studio y luego el resto, por fabricante. Al cambiar un plugin por otro, el de antes no se quita hasta que se elige el nuevo.
- **Varias ventanas de plugins a la vez:** cada una sale en un sitio libre, al lado de las que ya hay, y quedan por delante de Studio al volver a hacer clic en el mezclador o en la línea de tiempo. «Ventana > Cerrar las ventanas de plugins» las cierra todas.
- **Básicos nuevos, con sonido propio y el aspecto TxSound:** Ecualizador (cortes, dos estantes y tres bandas, con la curva y el espectro), Compresor (curva, reducción, llave, mezcla en paralelo), Reverb (habitación, sala y placa), Delay (al tempo, ping-pong, cinta), Chorus y Phaser. Llevan preajustes y ayuda en cada control, y todos los controles se automatizan.
- **Las sesiones anteriores no cambian:** los básicos de antes siguen cargando y sonando igual dentro de ellas; solo dejan de salir en la lista. Las plantillas nuevas usan la Reverb y el Delay nuevos.

### 0.39.0 — Lo que sonó antes de grabar (rama `a5-antes-de-grabar`, 23 dic 2026)

- **Como en Nuendo:** tras grabar, se tira del borde izquierdo del clip y aparece lo que entraba por esa pista antes de pulsar Grabar. También con clic derecho > «Mostrar lo que sonó antes».
- **Cuánto:** lo que diga la grabación retrospectiva en Ajustes > Audio (de fábrica, 1 minuto), menos un par de segundos, y como mucho 2 minutos.
- **La toma original no se toca.** Lo de antes se guarda al lado, en «(antes).wav» (unos 9 MB por minuto en mono). Solo si se pide se crea un archivo con las dos partes, y el clip pasa a usarlo. Un deshacer vuelve al original.
- **No está** al grabar en ciclo, ni después de reparar el clip o cambiarle la velocidad.
- **Corregido, de paso:** al pulsar Grabar mientras se reproduce, según el momento, el motor tiraba el primer bloque y dejaba la toma adelantada un bloque (10 ms con 480 muestras). Pasaba en versiones anteriores, más o menos la mitad de las veces. Comprobado muestra a muestra con la tarjeta simulada.

### 0.38.0 — Escribir el TC (rama `a4-tc`, 23 dic 2026)

- **Contador:** un solo clic para escribir. Intro lleva el cursor; Esc o clic fuera lo deja donde estaba.
- **Solo minutos y segundos:** «1:30». Si no se escribe la hora, es la de la sesión: en una que empieza en 10:00:00:00, va a 10:01:30:00. Con el contador en minutos valen también «90» y «1:30,5».
- Vale en todos los sitios donde se escribe un TC: contador, barra de información, marcadores y «Colocar en TC».
- **Importar AAF:** campo «TC de inicio», con el del AAF ya puesto. Sirve para colocar el montaje en otro TC o, en una sesión vacía, para que la sesión empiece en él. Debajo dice dónde empezará.
- **Arreglado, un congelado al parar una grabación.** Muy de vez en cuando, pulsar Parar mientras se grababa dejaba Studio colgado para siempre (fallo del motor, presente en todas las versiones anteriores). Hay una prueba que lo provoca. Lo ya grabado estaba en la carpeta Audio.

### 0.37.0 — Ver y ocultar pistas (rama `a3-pistas`, 23 dic 2026)

- **Botón «Pistas»**, arriba a la izquierda: lista de todas las pistas, para verlas, ocultarlas o buscarlas. Si hay alguna oculta, lo dice.
- **Una pista oculta sigue sonando** y se exporta. Tampoco se ve en el mezclador, como en Pro Tools. Se guarda en la sesión. Ocultar una carpeta oculta lo que lleva dentro.
- **Ocultar las elegidas, ver solo las elegidas o verlas todas:** clic derecho en la cabecera de una pista.
- **Pista de marcadores** siempre abierta, con su cabecera, aunque no haya ninguno. Doble clic en ella: un marcador ahí.
- **Importar audio** lo pone en la pista elegida, en el cursor, y lo adapta a su formato (mono o estéreo). Con varios archivos pregunta: uno detrás de otro en esa pista, o cada uno en una nueva. «Importar audio en pistas nuevas» sigue en el menú. Arrastrar desde Windows funciona como antes.

### 0.36.0 — Copiar, cortar y pegar (rama `a2-edicion`, 23 dic 2026)

- **Copiar, cortar y pegar** (Ctrl + C, X, V; también en el menú Edición y con clic derecho): clips de audio y de vídeo elegidos, o el tramo seleccionado en sus pistas. Copiar un tramo no divide los clips.
- **Dónde se pega:** en el cursor. Si la pista elegida es una de las de origen, cada clip va a la suya; si no, a la elegida y a las de debajo. El cursor pasa al final de lo pegado, como en Nuendo.
- **Lo que hubiera debajo se quita**, como en Pro Tools. Un solo deshacer lo devuelve.
- **Cada copia lleva** sus fundidos, ganancia, línea de ganancia, polaridad, tomas y audio sin reparar. La automatización va con el clip si está activado «La automatización sigue a los clips».
- **A otra sesión:** el audio se copia a su carpeta Audio.
- **Cortar hasta el cursor:** del inicio del clip al cursor, o del cursor al final. Actúa en los clips elegidos o, sin ninguno, en el de debajo del cursor en la pista elegida. Teclas: A y S (Pro Tools), E y D (Nuendo), Mayús + Alt + A y S (en todos).
- **Cursor al inicio o al final del clip:** Ctrl + Inicio y Ctrl + Fin; con el perfil de Nuendo, también L para el inicio.
- **Eliminar pistas con clips pide confirmación** y dice cuáles y cuántos clips. Las vacías se quitan sin preguntar.

### 0.35.0 — Pista de vídeo (rama `a1-pista-video`, 23 dic 2026)

- **Pista de vídeo** fija encima de las de audio, con miniaturas. Aparece con el primer vídeo; se oculta en Ventana > Pista de vídeo. Su altura se cambia arrastrando el borde.
- **Varios clips**, por ejemplo las versiones de una pieza. Se mueven, se recortan por los bordes, se dividen, se borran, se desplazan y se colocan en TC con las mismas órdenes que los de audio. Siempre caen en un cuadro de la sesión.
- **Solapados**, se ve el de arriba. Clic derecho > «Versiones aquí» elige otro; también se puede ocultar la imagen de un clip.
- **Con audio y vídeo elegidos a la vez** (Ctrl + clic), se mueven juntos y se deshacen en un paso.
- **Importar otra versión:** se propone detrás del último vídeo y su audio va a la pista de audio de los vídeos, si es del mismo formato y tiene libre ese tramo. Soltando el archivo en la pista, cae donde se suelta.
- **Al pasar de un clip a otro** la imagen no espera: el siguiente se abre antes de llegar (hasta cuatro archivos abiertos a la vez). Abrir un archivo lento ya no para la interfaz.
- **Timecode sobre la imagen:** botón «TC» en la cabecera, además del menú Ventana. El de la sesión, desde cero en cada clip o el de origen del archivo; arriba o abajo, y tres tamaños. A Connect se sigue enviando la imagen limpia.
- **Sesiones anteriores:** su vídeo pasa a ser un clip de la pista, en el mismo sitio. Una sesión guardada con la 0.35 y abierta con una versión anterior no enseña el vídeo.
- **Límite:** de un AAF con varios clips de vídeo se sigue enlazando solo el primero (LibAAF no da los demás).

### 0.34.0 — Connect dentro de Studio: talkback y vídeo (rama `s5c-talkback`, 23 dic 2026)

- **Hace falta TxSound Connect 0.8.0** (rama `talkback-studio`), insertado como VST3. No se mezcla su código: Studio llama a unas pocas funciones que el plugin ofrece (`src/api_studio.h` en Connect).
- **Hablar:** habla a la vez a Locución, Dirección y Dirección 2. Botón en el transporte (solo se ve con Connect en la sesión), tecla **F6** y un botón de la controladora, que se aprende pulsándolo (Mackie Control o HUI, con su luz).
- **Momentáneo o enclavado**, a elegir. Momentáneo: mientras se pulsa. Enclavado: una pulsación enciende y otra apaga.
- **Atenuación:** mientras hablas baja lo que oyen ellos y también tus monitores (−12 dB, ajustable), y vuelve al soltar.
- **El micro** es cualquier entrada de la tarjeta, con su ganancia y su medidor. No pasa por la sesión: ni se graba ni se exporta.
- **Vídeo:** la imagen de la ventana de vídeo va directa a Connect, aunque esté tapada o minimizada. Se quita en Ventana > «Enviar el vídeo por TxSound Connect».
- **Pruebas:** con un Connect simulado y con emuladores de controladora. En Connect, de extremo a extremo con páginas reales y micros simulados.

### 0.33.0 — Importar AAF (rama `s4a-aaf`, 23 dic 2026)

- **Archivo > Importar AAF…**, o arrastrar el `.aaf` a la Edición. Antes de importar enseña pistas, clips, duración, fps, TC de inicio y el audio que falta, con «Buscar en una carpeta…».
- **Qué trae:** cada clip en su TC, fundidos de entrada, de salida y cruzados con su curva, ganancia del clip (fija o con puntos), volumen de pista (fijo o automatizado), panorama fijo, mute y solo, marcadores, y el vídeo enlazado si viene.
- **Audio:** incrustado (se extrae a la carpeta de la sesión) o en archivos aparte. Las pistas 5.1 y 7.1 llegan como una mono por canal.
- **Un solo Ctrl+Z** quita toda la importación. El AAF no se modifica nunca. En `Audio\<nombre>\Informe del AAF.txt` queda todo lo que traía.
- **No se importa:** efectos y plugins, automatización del panorama ni cambios de velocidad (avisa). Si hay varios clips de vídeo, se enlaza el primero.
- **LibAAF** (GPL v2 o posterior) va en `third_party/libaaf`, solo de lectura. Su licencia está en el instalador.
- **Pruebas:** se compara cada clip con lo que declara el autor de los AAF de ejemplo de LibAAF (Premiere, Media Composer, Pro Tools y otros).
- **Qué probar:** `docs/PROBAR-AAF.md`.

### 0.32.0 — LUFS de un clip mono, como Nuendo (rama `s6a-lufs-mono-nuendo`, 23 dic 2026)

- Un clip mono se mide **por defecto como el archivo** (un canal, BS.1770), igual que Nuendo. La 0.30.0 y la 0.31.0 lo medían como suena en la mezcla, 3 dB más.
- **Como suena en la mezcla** queda como opción, en Normalizar y en Nivelar voz. Es un solo ajuste del programa: vale para Normalizar, el nivel del clip y Nivelar voz, para que el mismo objetivo dé lo mismo en los tres.
- Los clips estéreo y los medidores de pista no cambian. Lo ya normalizado, tampoco.
- **Qué probar:** normalizar la misma locución mono a −23 en Nuendo y en Studio y comparar.

### 0.31.0 — De-click y De-mouth click (rama `s5b-reparar-clics`, 22 dic 2026)

- Clic derecho en un clip, o en un tramo seleccionado > **Reparar**: **De-click** (chasquidos muy cortos: corte digital, cable, estática) y **De-mouth click** (ruidos de boca: saliva, labios).
- **No destructivo:** se escribe un archivo nuevo en Audio y el original queda intacto. Aplicar es un solo deshacer. **Reparar > Volver al audio sin reparar** recupera el original cuando quieras.
- El trozo se rehace a partir de lo que suena antes y después; no se silencia. Fuera de los clics no cambia ni una muestra. De-mouth click rehace solo los agudos, salvo en los silencios.
- Los clics salen en rojo en el clip: clic en uno para dejarlo; Alt + arrastrar para marcar otro. Botones para ir de uno a otro.
- **Escuchar:** reparado, como estaba o solo lo que se quita.
- Ajustes: sensibilidad y duración máxima. Con tomas, cambia solo la elegida. Un estéreo en pista mono se repara en estéreo.
- El archivo nuevo es una copia completa: ocupa lo mismo que el original, y con grabaciones muy largas la escucha tarda en prepararse.
- Comprobado con clics y ruidos de boca añadidos a voz sintética y a una grabación de voz humana, no con locuciones tuyas. En las pausas, los clics bajan más de 40 dB; dentro de una palabra fuerte el arreglo es menos exacto, pero queda por debajo de la voz.
- Corregido, y venía de antes: un segundo después de poner un clip nuevo, el primer Ctrl+Z podía parecer que no hacía nada. El ajuste del fundido automático entraba en el historial de deshacer.
- **Qué probar:** una locución con ruidos de boca; elegir «Solo lo que se quita» y ver si se cuela alguna «t» o «k»; aplicar, deshacer y volver al original.

### 0.30.0 — Nivelar voz (rama `s5a-nivelar-voz`, 22 dic 2026)

- Clic derecho en un clip de voz, o en un tramo seleccionado > **Nivelar voz…**. Iguala palabras y frases con puntos en la línea de ganancia y lleva el conjunto al objetivo: **Promo −23 LUFS**, **Cuña −18 LUFS** o valor libre.
- Ajustes: uniformidad, subida y bajada máximas, umbral por debajo del cual no se sube nada, rampa entre puntos y tope de pico de −1 dBFS (se puede quitar).
- **Vista previa real:** con la ventana abierta, el resultado ya se ve y se oye en el clip. Cancelar lo deja como estaba; Aplicar es un solo deshacer.
- **Respiraciones:** ruido sin tono, de 0,15 a 0,8 s, entre frases o antes de hablar. Dejarlas sin subir, bajarlas X dB o silenciarlas. En el clip salen en violeta: clic para desmarcar o marcar; Alt + arrastrar para marcar otra.
- **El audio no se corta ni se modifica:** todo son puntos de la línea de ganancia. Ahora los puntos se arrastran con el ratón y, con doble clic, se quita su tramo.
- Con varios clips, se nivelan juntos. Con un tramo seleccionado, solo cambia ese tramo.
- Corregido: a 44,1 kHz, las palabras y sílabas detectadas se desplazaban 0,14 s por minuto.
- Corregido, y venía de antes: con el equipo cargado, el primer Ctrl+Z después de mover un clip podía parecer que no hacía nada. Tracktion ordenaba la pista en un paso de deshacer aparte.
- **Ojo, cambia una medida** (desde la 0.32.0, solo como opción): los LUFS de un clip mono, en «Normalizar» y en el nivel del clip, cuentan ahora como suena en la mezcla, por los dos lados. Marcan 3 dB más que antes, así que «Normalizar» a −23 deja un clip mono 3 dB más bajo que hasta ahora. Lo ya normalizado no cambia.
- Comprobado con voz sintética, la voz de Windows y una grabación corta de voz humana; no con locuciones tuyas.
- **Qué probar:** una locución tuya con frases flojas y fuertes, con Promo y Cuña; ver si alguna respiración se le escapa o marca una «s» o una «f»; mover y borrar puntos después de aplicar.

### 0.29.0 — Grabación retrospectiva de 1 a 10 minutos (rama `s4g-retrospectiva`, 22 dic 2026)

- **Ajustes > Audio > Grabación retrospectiva**: de 1 a 10 minutos. Al lado se ve la memoria que ocupa con tus entradas. Al cambiarla, empieza de cero.
- La ayuda de abajo, al pasar por **Recuperar**, explica los pasos y dice cuántos minutos hay elegidos.
- **Qué probar:** poner 5 minutos, armar una pista, tocar o hablar más de un minuto sin grabar y pulsar Recuperar; probarlo con la sesión sonando y parada.

### 0.28.0 — Unidades de los medidores: RMS, K-System, LUFS, VU y PPM (rama `s4f-medidores`, 22 dic 2026)

- Clic derecho en un medidor > Unidades, o Ajustes > Medidores. Además de las de pico: **RMS** (300 ms), **K-20, K-14 y K-12**, **LUFS momentánea** (400 ms) y **a corto plazo** (3 s), **VU** (0 VU = −18 o −20 dBFS) y **PPM** (EBU tipo II y DIN tipo I).
- Valen para las pistas, el master y el Control Room. Cada unidad trae su escala. En K-System, VU y PPM, también sus zonas de color; en LUFS, el amarillo marca el objetivo de la sesión (±1 LU).
- En RMS y K-System, la raya blanca es el pico. La luz de tope avisa de los 0 dBFS en todas.
- Una pista mono lee en LUFS como si sonara por los dos lados.
- Comprobado con tonos y ráfagas contra BS.1770, IEC 60268-10 y 60268-17, a 44,1, 48 y 96 kHz.
- **Qué probar:** comparar los LUFS y el K-14 con tu medidor habitual en el mismo punto; ver si la escala se lee bien en los tres anchos.

### 0.27.0 — Zoom vertical de la forma de onda (rama `s4e-zoom-de-onda`, 22 dic 2026)

- Botón **Onda ×1** en la barra de edición (de ×0,5 a ×32), **Ctrl + Alt + rueda** o Ctrl + Alt + flechas. En el perfil de Pro Tools, también Ctrl + Alt + corchetes; en el de REAPER, Mayús + flechas.
- Solo cambia lo que se ve: ni el nivel del clip ni lo que suena. El botón queda encendido si la onda no está a su tamaño real. Se guarda con la sesión.
- **Qué probar:** subirlo hasta ver respiraciones y colas; comprobar que la ganancia del clip no cambia.

### 0.26.0 — Clip estéreo en pista mono: suma, solo L o solo R (rama `s4d-canal-en-mono`, 22 dic 2026)

- Clic derecho en el clip > **Canal en mono**: suma (L+R)/2, solo L o solo R. Se ve en el nombre del clip ([L+R], [L] o [R]).
- Vale para todos los clips elegidos y sus tomas, con un solo deshacer. El archivo original no se toca: se escribe otro mono en Audio.
- Se guarda en el clip: si pasa por una pista estéreo y vuelve, conserva lo elegido.
- **Qué probar:** un estéreo con cosas distintas en L y R; llevarlo a una pista mono, elegir L y R, y volver a la suma.

### 0.25.0 — Mover clips a otra pista sin que cambien de tiempo (rama `s4c-mover-en-sincronia`, 22 dic 2026)

- Al arrastrar un clip a otra pista con la **tecla Windows** (perfil de Pro Tools) o **Ctrl** (perfil de Cubase/Nuendo), se queda exactamente en su tiempo. La tecla se puede pulsar o soltar a mitad del arrastre.
- La tecla Windows vale con todos los perfiles y, usada así, no abre el menú Inicio.
- Con varios clips elegidos, todos conservan su sitio.
- **Qué probar:** con el perfil de Nuendo, Ctrl + arrastrar un clip dos pistas más abajo moviendo también el ratón en horizontal; lo mismo con la tecla Windows y el perfil de Pro Tools; comprobar que al soltarla no se abre Inicio.

### 0.24.0 — Varias pistas a la vez (rama `s4b-varias-pistas`, 22 dic 2026)

- **Ctrl + clic** añade o quita una pista de la selección; **Mayús + clic**, todas hasta esa.
- Con varias elegidas, cualquier cambio vale para todas: moverlas, altura, color, R, S, M, carpetas, tomas, automatización y borrar. **Alt + clic** en un botón: solo esa.
- Clic derecho > **Una carpeta nueva** mete dentro las elegidas.
- Todo con un solo deshacer.
- **Qué probar:** elegir tres pistas salteadas, moverlas juntas y cambiar su altura arrastrando el borde de una; armar o silenciar todas con un clic; Alt + clic en M de una sola.

### 0.23.0 — Salidas separadas de Master y Control Room (rama `s4a-salidas-master-cr`, 22 dic 2026)

- Une el vídeo (0.21.0) y las tarjetas agregadas (0.22.0).
- **Dos salidas**: la tira Master elige su par y la tira Control Room (antes «Escucha») el suyo, o «La del Master», que es lo de siempre. Con pares distintos suenan los dos a la vez y a la misma muestra, y se elige con un selector de monitores externo.
- El **master sale limpio**: tal como se exporta, sin inserts de sala, nivel, Dim, Mono, Mute ni claqueta. Todo eso va solo al Control Room.
- Si la salida elegida para el Control Room no está (otra tarjeta), la escucha vuelve al par del master y la tira lo dice.
- Es un ajuste del equipo, no de la sesión. Una pista puede salir directamente por el par del Control Room (una referencia, por ejemplo): sin inserts ni nivel de escucha.
- Corregido: al elegir una salida que estaba desactivada, Studio usaba un dispositivo que el motor acababa de rehacer.

### 0.22.0 — Tarjetas agregadas (rama `s3b-tarjetas-agregadas`, 22 dic 2026)

- **Varias tarjetas a la vez** (hasta 4, también de marcas distintas) como si fueran una: Archivo > Ajustes > Audio > «Tarjetas agregadas…». Dos Focusrite 2i2 = 4 entradas y 4 salidas. Para el motor es un tipo de dispositivo más, así que grabación, pistas y salidas funcionan igual.
- **WASAPI exclusivo**; la que no lo admite (o la tiene otro programa) se abre en **compartido**, y se avisa con el motivo. Si tampoco, se sigue con las demás y sus canales quedan en silencio. Sin la principal no hay reloj: Studio pasa a otra tarjeta.
- **Deriva de reloj**: la primera tarjeta manda. El reloj de cada una se mide con un lazo que quita el temblor de las llamadas, y un remuestreo de 48 coeficientes la sigue. La deriva no se acumula.
- **Asistente «Medir retardo…»**: un cable de salida a entrada. Paso 1, la principal consigo misma; por cada tarjeta más, salida de la principal a su entrada, y su salida a la entrada de la principal. Así se sabe por separado lo que tarda en grabar y en sonar. Vale para la frecuencia y el búfer con los que se mide: si cambian, avisa. El motor calla durante la medida.
- La ventana muestra el modo de cada tarjeta, su deriva en ppm, los cortes y si está medida.
- Límites: Windows distingue dos tarjetas iguales solo por el número que les pone («2- Focusrite…»); si se cambian de puerto USB puede cambiar. Con JUCE, cada tarjeta aporta una salida y una entrada de Windows (en una de muchas salidas, los pares que Windows enseña por separado se añaden como tarjetas aparte).
- Código: `ClockLink` (relojes, remuestreo y medida; sin nada de Windows), `AggregateDevice` (tarjeta y tipo) y `AggregatePanel` (ventana y asistente).
- **Pruebas**: motor 602 e interfaz 145, todas bien. Con tarjetas simuladas (relojes a ±75 y ±200 ppm, llamadas con temblor, una tarjeta que se para, cable simulado). Retardo estable en un minuto (menos de 1 muestra), residuo del remuestreo por debajo de -115 dB y, tras medir, alineadas a menos de 0,2 muestras. **Sin probar con tarjetas reales.**

### 0.21.0 — S3 Vídeo (rama `s3a-video`, 22 dic 2026)

- **Importar vídeo**: Archivo > Importar vídeo…, o arrastrándolo a la Edición. Se elige si convertirlo, si llevar su audio a pistas y dónde colocarlo (en su TC de origen, al principio, al principio haciendo que la sesión empiece en su TC, o en el cursor). Un vídeo por sesión. Todo, en un solo deshacer.
- **Convertir a un formato cómodo**: DNxHR SQ en MOV, como mucho 1920 x 1080, con todos los cuadros completos, a velocidad constante y con el TC de origen. Va a la carpeta «Vídeo» de la sesión; el original no se toca. Sin convertir, se usa el archivo donde está.
- **Audio del vídeo**: a WAV de 24 bits en la carpeta Audio, desde el primer cuadro de la imagen. Dos pistas mono seguidas (MXF de televisión) forman un par estéreo; con más de dos canales, se mezcla a estéreo.
- **Ventana de vídeo** (Ventana > Ventana de vídeo): en cualquier monitor y a pantalla completa en el que se elija (clic derecho, o doble clic en el que está); recuerda sitio, tamaño y pantalla completa. TC sobre la imagen, opcional.
- **Sincronía**: la imagen sale de la posición del motor de audio y descuenta el retraso de la tarjeta: se ve el cuadro que se está oyendo.
- Si la velocidad del vídeo no es la de la sesión, se avisa al importar.
- **Para Connect**: `VideoView::onFrame` entrega cada cuadro limpio (sin el TC sobreimpreso) con su timecode.
- **FFmpeg 8.1, LGPLv3, enlazado de forma dinámica**: compilación compartida de BtbN (la que enlaza ffmpeg.org), con versión y SHA-256 fijadas en `compilar-studio.ps1`. CMake rechaza una que no sea LGPL. El instalador lleva solo 5 DLL y `LICENCIA-FFMPEG.txt`. Solo `VideoFile.cpp` conoce FFmpeg; `Video.cpp` (sincronía y caché) no.
- **Pruebas**: motor 593 e interfaz 159, todas bien. Con vídeos que llevan el número de cuadro dibujado, en orden y a saltos (H.264, MPEG-4, MPEG-2 en MXF, VP9 y DNxHR). Cada ejecución de las pruebas usa ya su carpeta temporal: a la vez, unas borraban los archivos de otras.
- Corregido: al deshacer un cambio de inicio de sesión «manteniendo el timecode», los clips volvían a su sitio pero el inicio no, y cambiaban de TC.
- Se ha corregido un cierre ocasional de las pruebas de interfaz: usaban un clip ya destruido (al deshacer un cambio de pista, Tracktion lo destruye y crea otro). No afectaba a Studio.

### 0.20.0 — Clips mono y estéreo en cualquier pista (rama `s2u-clips-mono-estereo`, 22 dic 2026)

- **Dos clips mono a una pista estéreo**: seleccionados los dos (de dos pistas y solapados) y arrastrados juntos, se unen en un clip estéreo. El de la pista de arriba va a L y el de abajo a R, salvo que los nombres acaben en `.L`/`.R` (también `_L`, `-L` o ` L`). Mientras se arrastra se ve qué va a cada canal. Igual con dos archivos mono soltados desde el Explorador.
- Si ganancia, polaridad, línea de ganancia o fundidos son iguales en los dos, siguen editables; si no, van aplicados en el archivo nuevo (32 bits flotante, no recorta). Con distinta frecuencia de muestreo se usa la mayor. De los clips con tomas se une la elegida.
- **Mono en pista estéreo**: suena centrado, al mismo nivel, sin archivo nuevo.
- **Estéreo en pista mono**: suma (L+R)/2, el mismo criterio que la escucha y la exportación en mono. El archivo nuevo queda en `Audio\` (`nombre.mono.wav`, con su TC de origen) y se aprovecha si se repite. Al volver a una pista estéreo, el clip recupera su estéreo.
- Un archivo soltado sobre una pista va a esa pista, convertido si hace falta. Importar desde el menú sigue creando una pista nueva si el formato no coincide.
- La automatización de volumen y panorama de las dos pistas mono no pasa a la estéreo al unir.
- **Pruebas**: motor 563 e interfaz 141, todas bien; el sonido se compara muestra a muestra antes y después. Sin probar con tarjeta real.

### 0.19.2 — Versión del .exe (rama `s2t-version-exe`, 22 dic 2026)

- **`TxSound Studio.exe` decía 0.1.1** en Propiedades > Detalles desde el 18 de diciembre, aunque el instalador y la aplicación iban al día. JUCE solo rehacía ese recurso si cambiaba el icono; ahora también al cambiar la versión.
- El instalador lleva también su «Versión del archivo», que salía vacía.
- `compilar-studio.ps1` se para si la versión del .exe no coincide con la del instalador.
- Sin cambios en el funcionamiento de Studio.

### 0.19.1 — Ayuda y textos al día (rama `s2s-ayuda`, 22 dic 2026)

- **Ayudas que estaban escritas y no salían nunca**: clip, fundidos y fundido cruzado. Sobre la línea de tiempo, la barra inferior explica ahora lo que hay bajo el ratón (clip, fundido, cruzado, ganancia, tomas, automatización o vacío).
- **Ayuda nueva**: pantalla de inicio (nueva sesión, plantilla, carpeta, recientes), tomas, formato y carpeta de exportación, y cada pestaña de Ajustes.
- **Al día** con lo nuevo: solo llave, stems, ciclo con tomas, normalizar (pico, RMS o LUFS), mezcla en su ventana, copias automáticas. Corregidas las erratas (*selecciónado*, *aqui*, *metronomo*, *oir*…) y los mensajes sin tildes al crear sesiones. En el menú del clip, «Normalizar clip…» (decía siempre «pico a -1 dBFS»).
- Recientes: si una sesión ya no está, pone «No encontrada» en vez de 01/01/1970.
- **LEEME.txt** reescrito: se había quedado en la 0.4 y nombraba controladoras concretas.
- Prueba nueva que recorre Inicio, Edición y Mezcla: todo lo que se puede tocar tiene ayuda, existe y cabe en la barra.
- **Pruebas**: motor 530 e interfaz 133, todas bien. Sin probar con tarjeta real.

### 0.19.0 — Plantillas de sesión al día (rama `s2r-plantillas`, 22 dic 2026)

- **Spot de TV**: pistas Totales (estéreo), Locución (mono), Efectos y Música (estéreo); grupos *Stem Voces* (Totales y Locución), *Stem Efectos* y *Stem Música*; bus **Llave** (solo llave) con envíos de Locución y Totales, y **TxSound Ducker puesto en Música** escuchándolo. Sin tocar nada, la música baja 10 dB cuando hablan (preset de fábrica *Autopromo TV*). Exporta a -23 LUFS.
- **Podcast**: grupo *Voces* y el mismo ducking en la Música con los dos locutores.
- **Banda**: carpeta *Batería* y una *Reverb* por envío para la voz.
- **Mezcla musical**: carpetas *Batería* y *Voces* (que son también sus stems) y *Reverb* y *Delay* por envío, al 100 % de efecto.
- **Sin Ducker** (no instalado o Studio aún no ha buscado los plugins): la sesión se crea igual, con el bus hecho, y Studio explica cómo ponerlo. Si están el normal y el Pro, usa el normal, que es el que tienen los alumnos.
- La pantalla de inicio dice qué trae cada plantilla (pistas, carpetas, grupos, efectos y ducking), y en ventanas pequeñas se reordena para que quepa.
- **Pruebas**: motor 530 comprobaciones (con el Ducker instalado de verdad) e interfaz 126. Sin probar con tarjeta real.

### 0.18.1 — Tomas seguras (rama `s2q-tomas-seguras`, 22 dic 2026)

- **Grabar justo después de exportar** (fallo aislado del 21 dic): reproducido (1 de 60 con el PC cargado) y corregido. Era de Tracktion: al arrancar, durante un instante el cabezal no constaba ni «pendiente» ni «en marcha», y si el temporizador del transporte miraba justo ahí, paraba la grabación recién empezada. No tenía que ver con exportar: podía pasar en cualquier grabación. Ensanchando ese instante a propósito fallaban 40 de 40 con el mismo síntoma; corregido, 800 de 800 bien con carga.
- **Conectar un aparato MIDI a media toma borraba lo grabado** (hallado al investigar). Ahora el cambio espera a que termine la toma. Si lo que cambia es la tarjeta de sonido, la grabación se para y lo grabado se conserva.
- **Si no se puede crear el archivo** (disco lleno, carpeta sin permiso), Studio decía que grababa sin grabar nada. Ahora avisa y no empieza.
- Parche nuevo de Tracktion: `txs_parche_tracktion_tomas_seguras`.
- **Pruebas**: motor 487 comprobaciones e interfaz 124. Sin probar con tarjeta real.

### 0.18.0 — Autoguardado y recuperación (rama `s2p-autoguardado`, 22 dic 2026)

- **Copia automática cada 3 minutos** si hay cambios sin guardar. Va aparte, en `Copias de seguridad\` dentro de la carpeta de la sesión, con fecha y hora en el nombre: el archivo de la sesión no se toca hasta que se guarda. Se conservan las 20 últimas.
- **Si Studio se cierra mal**, al volver a abrirlo ofrece recuperar: *Recuperar los cambios* (lo guardado se aparta como una copia más), *Abrir la guardada* o *Ahora no* (volverá a preguntar). También pregunta al abrir esa sesión con doble clic o desde Recientes.
- **Sesión dañada** (corte de luz al guardar): antes se abría vacía y al cerrar se guardaba encima. Ahora no se abre ni se toca, y ofrece la última copia buena.
- **Archivo > Copias automáticas**: abrir cualquiera de las copias (como sesión aparte, sin pisar la actual), ver la carpeta y elegir cada cuánto se hacen (1, 3, 5, 10 o 15 minutos, o nunca). El ajuste es del equipo.
- No molesta: reproduciendo o grabando no se pregunta su estado a los plugins (se completa al parar) y exportando no se hace. Mover el cursor no cuenta como cambio. Si no puede escribir, avisa una sola vez.
- **Límite**: la toma que se esté grabando en el instante del corte no se recupera. Al parar cada grabación la sesión se guarda sola.
- `compilar-studio.ps1`: `-Paralelo` limita ahora de verdad los compiladores (JUCE usa `/MP`, uno por núcleo, y podía agotar la memoria con Pro Tools abierto).
- **Pruebas**: motor 481 comprobaciones e interfaz 124. Sin probar con tarjeta real.

### 0.17.0 — Llave desde varias fuentes (rama `s2o-llave-bus`, 22 dic 2026)

- **La llave puede ser un bus**: el menú de la llave (barra de la ventana del plugin o clic derecho en el insert) separa *Buses de llave*, *Pistas* y *Grupos y FX*. Un grupo ya podía ser llave; ahora se ve claro.
- **Salida «Solo llave»** para FX y grupos: el bus no suena en la mezcla ni en las exportaciones y solo sirve de llave. Su medidor sí se mueve. Puesto en solo, se oye (para escuchar la llave). No sale como stem. Las pistas de audio no pueden ser solo llave.
- **Nuevo bus de llave…** (al final del menú de la llave): nombre, pistas que le mandan señal (p. ej. Locución y Totales; envío a 0 dB, post o pre fader) y queda como llave del plugin. Un solo deshacer. Las pistas que formarían bucle no se ofrecen.
- Con solo en la Música, la llave le sigue llegando desde el bus aunque Locución y Totales no suenen.
- Por dentro: el bus sigue saliendo al master para estar en el grafo de Tracktion, y el enganche del solo (`Solo.cpp`) lo procesa siempre sin sonar. Sin parches nuevos en Tracktion. Propiedad `txKeyOnly` en la pista.
- **Pruebas**: motor 451 comprobaciones e interfaz 113. Sin probar con tarjeta real.

### 0.16.0 — Escala de interfaz (rama `s2n-escala`, 21 dic 2026)

- Tamaño de toda la interfaz: 100, 110, 125, 150, 175 o 200 %, en el menú Ventana o en Ajustes > Interfaz. Al momento, y se suma a la escala de pantalla de Windows. Crece todo: regla, nombres de clip, botones de pista, barra de Inicio/Final/Duración, menús y mezclador. Las ventanas de los plugins, no: lo decide cada plugin.
- Barra de ayuda con su propio tamaño de texto (cinco, hasta «Enorme (proyector)») y las equivalencias de Pro Tools y Nuendo debajo de la explicación. También con clic derecho en la barra.
- En una pantalla pequeña con mucha escala: las barras quitan rótulos, el mezclador esconde los últimos envíos e inserts (siguen sonando) antes que encoger el fader, y los cuadros que no caben llevan barras de desplazamiento.
- Arreglado: sin tarjeta de sonido abierta, el cursor volvía a su sitio al soltar el ratón. Ahora se puede editar igual, sin oírlo.
- Las pruebas de interfaz ya no abren la tarjeta real: con otro programa usándola, Windows podía no contestar y se quedaban colgadas.

### 0.15.0 — Icono de proyecto (rama `s2m-icono-sesion`, 21 dic 2026)

- Las sesiones (`.txstudio`) tienen icono propio en el Explorador y se abren con doble clic. Lo registra el instalador y lo quita al desinstalar. El icono sale de `installer/generar-icono-sesion.ps1`.
- Un solo Studio abierto a la vez: el doble clic en otra sesión la abre en la ventana que ya hay (guarda antes la actual). Si se está grabando o hay un cuadro abierto, no la cambia y lo dice. Dos Studio a la vez se peleaban por la tarjeta y podían pisar la misma sesión.

### 0.14.0 — Medidores de canal (rama `s2l-medidores`, 21 dic 2026)

- Tres anchos: estrecho (el de antes), ancho (el nuevo por defecto) y muy ancho. El canal crece lo que crece el medidor: el fader no se estrecha. Encima, el pico más alto en cifras; clic en el medidor: ponerlo a cero.
- Unidades: dBFS, dBu EBU (0 dBFS = +18), dBu SMPTE (0 dBFS = +24) o el cero en -20, -18, -14 o -12 dBFS. La lectura es siempre de pico de muestra: solo cambia dónde está el cero.
- Colores: cuatro paletas (una para daltonismo) o tres colores propios, con el nivel al que empieza cada zona, y transición suave o zonas sólidas.
- Clic derecho en cualquier medidor, o Ajustes > Medidores. Son del equipo, no de la sesión.

### 0.13.0 — Editor de atajos propios (rama `s2k-editor-atajos`, 21 dic 2026)

- Ajustes > Atajos: tabla con todas las funciones (buscador por función o por tecla). Doble clic o «Asignar tecla…» y pulsar la combinación. Si ya es de otra función, lo dice y pregunta antes de cambiarla.
- Los perfiles de fábrica no se modifican: el primer cambio crea una copia propia («Mi perfil»). También «Nuevo perfil…» copia el que esté elegido. Se pueden renombrar, eliminar y llevar a otro equipo (archivo `.txatajos`).
- Se guardan en los ajustes del equipo. Las órdenes que se añadan en versiones futuras tomarán en los perfiles propios la tecla del perfil original, si está libre.

### 0.12.0 — Colores en los marcadores (rama `s2j-color-marcadores`, 21 dic 2026)

- Color propio para cada marcador, simple o de ciclo: clic derecho en la regla > Color, o clic en su color en la ventana de Marcadores (con varias filas elegidas, en todas). Paleta de las pistas, «Otro color…» y «El de siempre». Se deshace y se guarda en la sesión.
- La ventana de Marcadores admite elegir varias filas; Eliminar las quita todas en un solo paso de deshacer.

### 0.11.0 — Ruta de escucha (rama `s2i-escucha`, 21 dic 2026)

- Tira **Escucha** en el mezclador, después del master: inserts propios (SoundID u otra corrección), nivel, Dim (-20 dB), Mono, Mute, medidor, salida y retraso de los inserts. Nivel y botones también en el transporte.
- No entra en exportaciones, stems ni congelaciones, y no cambia las medidas del master. Comprobado: la mezcla exportada es idéntica, muestra a muestra, con la escucha silenciada y con inserts puestos.
- Es del equipo, no de la sesión: plugins y nivel se guardan en los ajustes y valen para todas las sesiones. Si Studio se cierra mientras los carga, la vez siguiente arranca sin ellos y avisa.
- Pasa por la escucha lo que va al master y la claqueta. Las pistas con salida directa a otro par de la interfaz no pasan.
- En el código: `engine/Monitor` y el parche `txs_parche_tracktion_escucha` (los renders usan otro constructor de grafo, que no se toca).
- Perfiles de Reaper, FL Studio, Logic y Studio One revisados contra los manuales oficiales y corregidos: `docs/ATAJOS.md`.

### 0.10.0 — Perfiles de atajos (rama `s2h-atajos`, 21 dic 2026)

- Perfiles nuevos: **Reaper, FL Studio, Logic Pro y Studio One**, además de Pro Tools y Cubase / Nuendo (Ajustes > Atajos). En el de Logic, Comando es Ctrl y Opción es Alt.
- Las teclas de cada programa mandan sobre las comunes de Studio. Lo que un programa no trae asignado lleva una tecla propia, para que lo esencial esté en todos.
- Fuentes: manual en línea de FL Studio, ayuda de Logic 10.2.1 y listas de terceros para Reaper y Studio One. Lo que no salía en ellas es de memoria: Chema debe confirmarlo con los programas delante.
- En el perfil de Nuendo, los fundidos tienen tecla: Ctrl+Alt+I y Ctrl+Alt+O.
- Una prueba comprueba que ningún perfil repite teclas y que todos tienen lo esencial.

### 0.9.0 — Marcadores y exportación (rama `s2g-marcadores-exportacion`, 21 dic 2026)

- **Anotaciones** en los marcadores (varias líneas): se ven en la lista y al pasar el ratón; una hojita indica que hay nota.
- **Marcadores de ciclo** con nombre, inicio y final, en su propia franja de la regla: se crean arrastrando en un hueco o con Mayús+Insert (del tramo, los clips o la zona de ciclo); se ajustan por los bordes y se mueven por el centro. De un solo clip toman su nombre.
- **Ventana de marcadores**: tabla con inicio, final, nombre y anotación, filtro, editar y exportar. Doble clic lleva el cursor y, si es de ciclo, pone ahí la zona de ciclo.
- **Exportar** (`Exporter`, `ExportDialog`): piezas (sesión, selección, zona de ciclo o marcadores de ciclo) × lo que salga de cada una (mezcla, stems, pistas), con nombre por fichas, formato (WAV 16/24/32, AIFF, FLAC, OGG), frecuencia hasta 96 kHz, mono y carpeta. Vista previa de los nombres.
- **Cola** de trabajos guardada con la sesión. Un trabajo sigue a sus marcadores si se mueven o cambian de nombre.
- Mezcla y pistas salen **del mismo pase**: duran lo mismo y los stems sumados son la mezcla antes del master. Las pistas llevan inserts, fader y panorama, sin el master. La normalización solo afecta a la mezcla.
- Los WAV llevan su **timecode** (BWF). No se sustituye ningún archivo salvo que se marque. Al cancelar no queda nada a medias.
- **Dos correcciones en Tracktion** (parche `txs_parche_tracktion_muestra`): con plugins que retrasan, los primeros milisegundos de la mezcla exportada salían corridos; y todos los clips sonaban 2 muestras tarde. Ahora una pista sin tocar sale idéntica al archivo original.
- Sin MP3 (JUCE necesita un codificador externo).
- **Pruebas**: motor 408 comprobaciones e interfaz 77.

### 0.8.0 — Edición (rama `s2f-edicion`, 21 dic 2026)

- **Saltar de clip en clip** (Tab y Mayús+Tab; en el perfil de Nuendo también N y B): inicios y finales de la pista elegida.
- **Al cursor por el inicio** (Ctrl+L) **o por el final** (Ctrl+Alt+L), clips o tramo. Con un tramo se alinea el tramo, aunque empiece en vacío.
- **Entre pistas**: al arrastrar se ve el clip en la pista donde va a caer, ajustado a la rejilla, con una línea en su inicio. Varios a la vez; si alguno no cabe (mono/estéreo), se avisa en rojo y ninguno cambia de pista.
- **Zoom en la regla**: arrastrar hacia abajo acerca y hacia arriba aleja, sobre el punto pinchado. En horizontal sigue marcando el ciclo.
- **Altura de pista** arrastrando su borde inferior (con Ctrl, todas), en el menú de la pista o con Ctrl+↑/↓. **Ancho de canales** del mezclador arrastrando el borde de un canal; doble clic, el normal. Se guardan con la sesión.
- **Nuevas pistas** (Ctrl+Mayús+N en Pro Tools, T en Nuendo): varias de cualquier tipo a la vez, con nombre numerado. En el perfil de Pro Tools, Ctrl+Mayús+N ya no crea una pista mono directamente.
- **Metrónomo** junto al tempo.
- **Grabación retrospectiva** (botón Recuperar, Ctrl+Alt+R): el último minuto que ha entrado por las pistas armadas. Si sonaba la sesión, cae en su sitio; parado, en el cursor. No tapa ni recorta lo que hay. Tracktion solo la hacía con proyectos: nuevo parche en `ParcheTracktionStudio.cmake`.
- Corregido: en el perfil de Nuendo, la tecla `/` del teclado numérico (ciclo) chocaba con la selección por TC de la 0.7.0. Hay una prueba que impide teclas repetidas.
- **Pruebas**: motor 357 comprobaciones e interfaz 68. Sin probar con tarjeta real.

### 0.7.0 — Imprescindible (rama `s2e-imprescindible`, 21 dic 2026)

- **Llave (sidechain)**: cualquier pista puede ser la llave de un plugin con segunda entrada, o de un instrumento que escucha audio (Trigger MIDI). Se elige en la barra de arriba de la ventana del plugin o con clic derecho en el insert. Se toma después del fader; con la pista en mute sigue llegando. No se permiten bucles. Con solo, la llave se procesa sin sonar. Solo en pistas: en el master, todavía no.
- **Solo como en Pro Tools**: clic deja solo esa pista, Mayús + clic suma o quita, Ctrl (o Alt) + clic solo safe. Desde una controladora, cada S sigue sumando.
- **Onda en vivo** mientras se graba, también en ciclo (cada vuelta, la suya).
- **Selección por tiempo**: arrastrando en vacío (o con Alt sobre un clip), en una o varias pistas, o escribiendo el TC de inicio y final en la nueva fila de información. Borrar, mover, desplazar, dividir, ciclo a la selección, ganancia y polaridad actúan sobre el tramo; los clips se separan por los bordes solo al hacerlo.
- **Fila de información**: inicio, final, duración, nivel (pico y LUFS, con la ganancia del clip, antes de la pista), ganancia editable y polaridad (Ø). La polaridad es del clip: no modifica el archivo y suena igual al exportar.
- **Pruebas**: motor 344 comprobaciones (nuevo grupo `mezcla`, que usa los plugins TxSound instalados si los hay) e interfaz 48. Sin probar con tarjeta real.

### 0.6.0 — S2d Automatización (rama `s2d-automatizacion`, 21 dic 2026)

- **Qué se automatiza**: volumen, panorama, mute, envíos y parámetros de plugins, en cualquier pista; en el master, volumen y sus plugins (con modos, todavía sin carril).
- **Modos por pista**: Apagada, Lectura (por defecto), Toque (al soltar vuelve en 200 ms), Enganche (hasta parar) y Escritura (al parar pasa a Toque). Solo se escribe reproduciendo; cada pasada es un paso de deshacer. El grabador de automatización de Tracktion no se usa.
- **Carriles** (botón A o Ctrl+Mayús+A): clic pone un punto; arrastrar mueve un punto o la línea; Alt + arrastrar marca un tramo; doble clic o Alt + clic quita un punto. En el de mute se pintan los tramos callados.
- **Mute automatizable**: va antes de los envíos y del fader. El botón M normal sigue mandando siempre. Callada por la automatización, la M se ve a media luz.
- **Los clips se llevan su automatización** al moverlos (menú Automatización, se puede desactivar). Suspender toda la automatización, para comparar.
- **Controladoras** (Mackie Control y HUI): toque de fader, modos y mute, sobre la pista seleccionada; pulsar el modo encendido vuelve a Lectura. El fader con motor sigue la curva. Probado con superficies emuladas. Los modos HUI (zona 18) están contrastados con una referencia del protocolo; las notas Mackie 4A-4E, 50 y 51, no.
- **Corregido** (también pasaba en 0.5.0): al exportar, el motor en vivo podía mover los mismos plugins; deshacer un cambio de fader solo cambiaba lo guardado; Select en Mackie Control elige la pista.
- **Pruebas**: motor 304 comprobaciones (nuevo grupo `automatizacion`, reproduciendo con tarjeta simulada) e interfaz 38.

### 0.5.0 — S2c Edición y grabación (rama `s2c-edicion`, 21 dic 2026)

- **Línea de ganancia del clip** (Ctrl+Mayús+G): al señalar se marca la palabra o la sílaba y se arrastra arriba o abajo. Mayús: el otro nivel; Alt + arrastrar: tramo a mano; Ctrl: ajuste fino; doble clic: 0 dB. Con ella activa el clip se mueve desde la barra del nombre. De -60 a +18 dB, rampas de 10 ms. Va en el archivo (mover, recortar o dividir no la descoloca) y suena igual al exportar. Las sílabas se detectan por el nivel de la voz, sin reconocimiento de habla: son **aproximadas**.
- **Grabación**: Sustituir o Mezclar; pinchazo in/out con pre-roll sobre la zona de la regla; pinchazo al vuelo (Grabar entra y sale sin parar); en ciclo, cada vuelta es una toma del mismo clip. Las tomas se ven en carriles y se eligen con un clic. En ciclo siempre se apilan tomas. Límites del motor: pinchazo de 0,5 s y ciclo de 2 s como mínimo.
- **Mover** clips al cursor, inicio, final o marcador (clic derecho > Mover); varios seleccionados se mueven en bloque. **Rejilla** por frames, segundos, compases o tiempos (pulsar Ctrl ya arrastrando la ignora; Ctrl + clic sigue siendo selección múltiple). **Desplazar** paso a paso: Ctrl + flechas los clips, flechas el cursor.
- **Carpetas de enrutamiento**: un grupo que además agrupa y pliega sus pistas; lo que se mete dentro sale por él. **Reordenar** arrastrando la cabecera; en la franja central de una carpeta, entra en ella.
- **Solo**: se suman; Ctrl + clic exclusivo, Alt + clic solo safe; encadenado por el enrutamiento (suenan los grupos y FX por los que pasa la pista, y las pistas que alimentan un grupo en solo).
- **Color de clip** independiente del de la pista.
- **Puertos MIDI**: solo se abren los de la controladora elegida. Si otro programa los tiene, sale un único aviso (antes, uno por puerto).
- Corregido: abrir una sesión pasada por línea de comandos (doble clic en `.txstudio`) y un carácter extraño que podía salir en el contador de minutos.
- **Pruebas**: motor 247 comprobaciones (`base`, `edicion`, `grabacion`; la grabación, con una tarjeta de sonido simulada) y `TxStudioUiTests`, 25 con la ventana completa y el ratón simulado. Sin probar con tarjeta real ni voz real.

### 0.4.4 — Cierre de las controladoras (rama `s8-controladoras`, 21 dic 2026)

- Con la S3 se comprobó que faders, solo, mute y pan funcionan y que el 0 dB calibra; la escala intermedia iba mal y en modo Mackie no llega a +12.
- **Asistente de calibración**: se saltan las marcas a las que el fader no llega y el tope es el máximo real de la controladora.
- **Curva por defecto** para Mackie Control estándar. Es una estimación razonable: no está comprobada con una Mackie física.
- Pruebas con un emulador de Mackie Control y HUI (sin hardware).

### 0.4.3 — Escala de fader calibrada por puntos (rama `s8-controladoras`, 20 dic 2026)

- Prueba de 0.4.2 con la S3: pan, nombres y bancos bien; 0 dB bien tras calibrar, pero el resto de la escala muy desplazado. El registro no permite deducir la curva de EuControl: por MIDI solo llega la posición (14 bits, en pasos de 16), nunca el dB que marca la S3.
- **Asistente de calibración** (Ajustes > Controladoras > «Calibrar escala...»): el fader 1 de la controladora en cada marca de su escala (+12, +6, 0, -5, -10, -20, -30, -40, -60 y abajo del todo), «Siguiente» en cada una. Studio guarda la posición MIDI de cada marca (`txCtlCurve` en los ajustes del equipo) e interpola en dB en los dos sentidos (fader físico a Studio y Studio al motor); el tramo de abajo del todo, en posición. Por encima de +6 dB (máximo de Studio) se queda en +6. Comprueba que cada marca quede más abajo que la anterior. Durante la calibración el fader 1 no mueve la pista 1. «De fábrica» vuelve a la escala de un punto (0 dB al 81 %), que sustituye al «Calibrar con el fader 1» de 0.4.2.

### 0.4.2 — Mackie Control con la Avid S3 (rama `s8-controladoras`, 20 dic 2026)

Tras la primera prueba real (EuControl «MIDI Setup»: puertos 1-4 para TxSound Studio): faders de entrada, solo y mute funcionaban; pantallas con el texto de bienvenida, faders abajo al conectar, escala desplazada unos 5 dB y encoders sin efecto. Lo que mostró el registro y lo corregido:

- **`StudioMackie`** (subclase del MackieMCU de Tracktion) sustituye al MCU de Tracktion; el extensor XT sigue siendo el de Tracktion, colgado de este.
- **Sesión en la controladora**: Tracktion solo pasa la sesión a las controladoras activas en ese momento; los puertos MIDI se abren después, así que la superficie se quedaba sin sesión (la entrada funcionaba porque va por otro camino) y nunca enviaba nombres, faders ni panoramicos. Ahora se le pasa en cuanto está activa (comprobación cada 0,5 s).
- **Presentación de la superficie**: EuControl envía `F0 00 00 66 14 01 …` por los dos puertos (también por el del extensor, con 14). Al recibirlo se olvida lo enviado y se manda todo el estado de los 16 canales.
- **Escala de fader**: la de Tracktion pone 0 dB al 74 % del recorrido. Conversión por tramos con el 0 dB de la superficie en el **81 %** por defecto (estimado de la prueba: 0 dB de Studio se veía como unos -5 dB en la S3), extremos iguales. **Calibrable**: Ajustes > Controladoras > «Calibrar con el fader 1» (fader 1 de la S3 en su 0 dB). Entrada en 14 bits completos (Tracktion dividía entre 0x3F70).
- **Pantallas**: nombres arriba, panoramico abajo (`<C>`, `L50`, `R25`), al conectar, al cambiar de banco y al mover el pan.
- **Encoders**: en el registro no llegó ningún mensaje de V-Pot (B0 10-17): EuControl no los enviaba. Studio enciende ahora la luz de asignación **Pan** estándar (nota 2A; Tracktion usaba 28, que en Mackie es Track) y el botón Pan (2A) deja los V-Pots en panoramico (Tracktion lo trataba como plugins). Pendiente de confirmar en la S3.
- **Fallo al cerrar Studio con una sesión abierta** (también en 0.4.0-0.4.1): la sesión se destruía antes de que la interfaz soltase sus pistas. Ahora la interfaz se vacía antes.
- El registro MIDI conserva el de la vez anterior (`controladora-midi-anterior.txt`).

### 0.4.1 — Diagnóstico de controladoras (rama `s8-controladoras`, 20 dic 2026)

- Prueba con la Avid S3: no respondía. Causa en EuControl, no en Studio: el botón «+» de la pestaña Applications solo añade la aplicación al filtro de foco (`AppFocusFilter` en `EuControl.cfg`); la emulación Mackie se configura en el menú del icono de EuControl, **«MIDI Setup...»** (ventana «EuControl - MIDI Port Setup»: grupos de puertos 1-4, 5-8…, columna «Mackie Application or MIDI CC», «Apply and Restart»), que arranca el ayudante `ExMackieControl.exe`. En este equipo nunca se había hecho; una consulta Mackie enviada a mano por EuMidi1/EuMidi2 no obtuvo respuesta.
- **Registro MIDI** (Ajustes > Controladoras): todo lo que entra y sale por los puertos de la controladora, con hora, en `Documentos\TxSound Studio\Registros\controladora-midi.txt` (sin medidores; máx. 20 MB). Necesita un enganche mínimo en Tracktion (`txsControlSurfaceMidiLog`), que `herramientas/cmake/ParcheTracktionMidi.cmake` aplica al configurar sobre la copia descargada; si no se puede, Studio compila sin registro.
- **Consulta de dispositivo Mackie** (`F0 00 00 66 14 00 F7`, y `15` para el extensor) al activar la controladora: una Mackie contesta y Tracktion le reenvía todo el estado.
- **Reconectar**: reinicia la controladora activa y le envía el estado (pantallas, faders, luces).

### 0.4.0 — S8 Controladoras DAW, adelantada (rama `s8-controladoras`, 18 dic 2026)

- **Mackie Control (MCU)**: el de Tracktion Engine (`MackieMCU`), con **extensor XT** opcional para los canales 9-16 (una Avid S3 de 16 faders en EuControl usa dos puertos). Del MCU de Tracktion funciona además lo que ya trae (pantallas, V-Pots, etc.).
- **HUI**: Tracktion no lo trae; `HuiSurface` lo implementa sobre su `ControlSurface` (tabla del protocolo HUI de ingeniería inversa: ping 90 00 00 cada segundo; botones zona/puerto b0 0f/2f; luces b0 0c/2c; faders de 14 bits b0 0z/2z; V-Pots b0 4p; anillos b0 1y; medidores a0; nombres de 4 letras por SysEx). Un banco de 8 canales.
- **Alcance** (los dos protocolos): faders (con toque), panorámicos (V-Pot; en HUI pulsarlo lo centra), solo, mute, rec, select, bancos de 8 y canal a canal, transporte (play, stop, grabar, rebobinar, avanzar, ciclo; en HUI también al inicio/final). Sin EUCON. En la controladora van todas las pistas (audio, instrumento, FX y grupos) en su orden.
- **Ajustes > Controladoras**: protocolo (Ninguna / Mackie Control / HUI), entrada y salida MIDI y, en Mackie Control, el extensor XT. Se aplica al momento y se recuerda (ajustes del equipo `txCtl*`). Estado: puerto no conectado, sin salida (faders sin motor), activa. Botón para volver a buscar puertos.
- **Integración**: la interfaz de Tracktion conoce la sesión abierta (transporte, rec y selección desde la controladora); al activar una controladora con la sesión abierta se le pasa la sesión. El botón SELECT selecciona la pista también en pantalla. Al terminar una grabación (también desde la controladora) la sesión se guarda.
- **Pruebas de motor**: 105 comprobaciones (nuevas: HUI y MCU recibiendo MIDI como desde la superficie: faders, mute, solo, select, V-Pot, bancos, ciclo, stop; lo que se envía a la HUI: ping, fader motorizado, luces, nombres; ajustes y extensor XT). Las pruebas ya no abren la tarjeta de sonido ni los puertos MIDI (no los necesitan; abrirlos sin bucle de mensajes colgaba la prueba en este equipo).

### 0.3.1 — Pulido tras probar 0.3.0 (rama `s2c-pulido`, 18 dic 2026)

- **Zoom** (teclado y menú): se centra en los clips seleccionados o, si no hay ninguno, en el cursor. Ctrl+rueda sigue centrando donde está el ratón.
- **Color de pista**: clic derecho en la cabecera (o en la tira del mezclador) > Color de pista: 16 colores o «Otro color…»; se puede deshacer. Se ve en la cabecera (franja ancha y tinte), en el carril, en los clips (barra del nombre en el color de la pista y cuerpo tintado) y en la tira del mezclador (franja superior y nombre). Las pistas nuevas reciben un color de la paleta, alternando tonos.
- **Mezcla en ventana aparte** (Ventana > Mezcla en ventana aparte, Ctrl+Mayús+M): la Mezcla va en su propia ventana, en cualquier monitor; se recuerda entre sesiones, igual que su monitor, posición y tamaño. La ventana principal (Edición) también recuerda los suyos. Con la Mezcla aparte, «Alternar edición / mezcla» salta de una ventana a otra. Cerrar la ventana de Mezcla la devuelve a la principal. Los atajos funcionan en las dos.
- **Buses entre sí**: FX y grupos también tienen envíos (un grupo a la reverb, una FX a otra); una FX puede salir a un grupo y un grupo a otro. Las conexiones que formarían un bucle (por salida o por envío, a cualquier número de pasos) se marcan «(bucle)» y, si se eligen, se avisa y no se cambia nada.
- **Nota de Tracktion**: silenciar un grupo silencia también lo que entra en él, envíos incluidos (bajar su fader no).
- **Diseño de ventanas (4 monitores)**: Edición, Mezcla y, en S3, Vídeo son ventanas independientes que recuerdan monitor, posición y tamaño (`FloatingWindow`, clave `txWindow.<id>` en los ajustes del equipo; si el monitor ya no está, se abre en el principal). En S3 el vídeo irá en su ventana, con pantalla completa en el monitor elegido, y debe encajar con la gestión de vídeo de TxSound Connect para que Connect envíe esa misma imagen a Dirección y Locución.
- Pruebas de motor: 82 comprobaciones (nuevas: buses entre sí, bucles a varios pasos, render grupo → grupo, grupo → FX, FX → grupo y FX → FX, color de pistas nuevas).

### 0.3.0 — S2b Mezcla para post (rama `s2b-mezcla-post`, 18 dic 2026)

Incluye todo S2. Módulo `engine/Routing` (pruebas en `Tests/EngineTests.cpp`, con renders reales).

- **Pistas FX** (Pista > Nueva pista de efectos): reciben envíos. Por dentro, pista de audio sin entrada con un `AuxReturnPlugin` de Tracktion en su propio bus aux (0–31), delante de los inserts.
- **Pistas de grupo** (Pista > Nueva pista de grupo): bus de submezcla para stems (diálogo, música, efectos). Las pistas le llegan eligiendo el grupo como salida (`TrackOutput::setOutputToTrack`). Un grupo puede salir a otro grupo; no se permiten bucles (`feedsInto`).
- **Envíos**: 4 por pista en el mezclador (destino y nivel en dB). `AuxSendPlugin` post-fader por defecto (detrás del fader); se pueden pasar a pre-fader (delante del fader, después de los inserts), silenciar o quitar. Menú «Nueva pista FX y enviar a ella».
- **Decisión:** solo las pistas de audio e instrumento llevan envíos (las FX y los grupos no): así la mezcla no puede formar bucles. Una reverb del diálogo se mete en su stem sacando la pista FX al grupo DIA.
- **Salidas**: cada pista, FX o grupo sale al master, a un grupo o directamente a cualquier par de salidas de la interfaz (sin pasar por el master). El **master** puede salir por cualquier par (es la salida por defecto de Tracktion: ajuste del equipo, no de la sesión). Al abrir una sesión en un equipo sin esa salida, la pista pasa al master.
- Las cabeceras muestran el tipo (FX, GRUPO, INSTRUMENTO); FX y grupos no tienen botón de grabar ni entrada, y no aceptan clips. Al borrar una FX se quitan los envíos que iban a ella; al borrar un grupo, sus pistas vuelven al master.
- Exportar mezcla incluye todo (también lo que sale directo a una salida de la interfaz). La exportación de stems por grupo llega en S6.
- Pruebas: tipos, buses aux, envíos pre/post, salidas sin bucles, borrado, guardar/abrir y cinco renders (grupo, grupo silenciado, fader a -inf con envío post y pre, FX silenciada).

### 0.2.0 — S2 Timecode (rama `s2-timecode`, 18 dic 2026; entra en el instalador 0.3.0)

- Sesión en TC: fps a elegir al crearla (23,976, 24, **25 por defecto**, 29,97 ND y DF, 30, 50) e inicio **00:00:00:00 por defecto**. Se cambian después en Archivo > Timecode de la sesión, eligiendo si los clips mantienen su TC o su sitio; si un clip quedaría antes del inicio, no se cambia nada.
- Contador en TC (o compases, o minutos:segundos; clic derecho o Ventana). Doble clic en el contador o Transporte > Ir a un TC: se escribe un TC y el cursor va allí. Se admite `HH:MM:SS:FF` o solo cifras alineadas por la derecha, como en Pro Tools (`1000` = 10 s).
- Regla con el mismo formato que el contador; en TC las marcas caen en cuadros enteros.
- **Colocar en TC** (Edición > Colocar clip en TC…, o clic derecho en el clip): el inicio o el final del clip va al TC escrito; varios clips se mueven juntos. Al arrastrar en modo TC los clips se ajustan a cuadros enteros. El clip seleccionado muestra su TC de inicio.
- **TC de origen**: un WAV con marca de tiempo BWF se puede colocar en su TC de origen (clic derecho en el clip). Es la misma base que usarán el vídeo (S3) y el AAF (S4).
- **Marcadores** (añadido tras la prueba de S1): franja encima de la regla. Insert o Transporte > Nuevo marcador en el cursor; clic para ir, arrastrar para mover (a cuadros), doble clic para renombrar, clic derecho para mover a un TC o eliminar. Ventana > Marcadores: lista con su TC (como Memory Locations). Marcador anterior/siguiente en Transporte. Anclados al tiempo: no se mueven si cambia el tempo.
- **Ciclo a la selección**: el ciclo va exactamente del inicio del primer clip seleccionado al final del último (Mayús o Ctrl + clic para seleccionar varios). Transporte > Ciclo a la selección de clips, clic derecho en el clip, o P en el perfil Cubase/Nuendo.
- **Audio anclado al tiempo**: los clips de audio ya no siguen los compases, así que cambiar el tempo no mueve una locución de su TC (Tracktion los anclaba a compases). Se corrige también al abrir sesiones anteriores.
- **Normalizar clip** (Edición > Normalizar clip…): por pico (dBFS), RMS (dBFS) o sonoridad integrada (LUFS, EBU R128), con valor objetivo. Al cambiar de tipo propone -1 dBFS, -20 dBFS o -23 LUFS; recuerda el último ajuste (preferencias del programa). Solo cambia la ganancia de clip. Avisa si un clip pasaría de 0 dBFS o si es demasiado corto para medir LUFS (< 0,4 s). Medida en `engine/Normalize`, con pruebas.
- **La vista sigue al cursor en los saltos**: al ir a un TC, a un marcador, al inicio… si el cursor queda fuera de la vista, la vista se centra en él (también reproduciendo y en el modo sin desplazamiento).
- **Desplazamiento al reproducir**: pasar página, cursor estacionario (el cursor fijo en el centro y la línea de tiempo pasando por debajo, como el scroll continuo de Pro Tools) o ninguno. Ventana > Desplazamiento, o Ctrl+Mayús+F para alternar (F en el perfil Cubase/Nuendo); aviso breve en pantalla. Se recuerda (preferencias del programa). La vista se actualiza a 60 Hz.
- Plantillas: Spot de TV, Voz y Podcast en TC; Banda y Mezcla musical en compases.
- Pruebas automáticas: timecode (drop-frame incluido) y motor real (colocar, cambiar inicio, BWF, guardar y abrir).

Pendiente de probar en real: todo lo anterior con audio de verdad, en especial colocar una locución en un TC y comprobarlo reproduciendo.

### 0.1.1 — S1 Puesta al día (rama `s1-puesta-al-dia`, 18 dic 2026)

- Fader con tapa y escala, escala en medidores, carpeta de sesión, atajos para teclado español, pista de instrumento (ya en `main`).
- Gratis siempre: fuera la edición Pro, la licencia y el menú Ayuda > Licencia. Nombre único «TxSound Studio».
- `common` actualizado (licencias v2, logo nuevo, marca TxSound). Logo nuevo en la pantalla de inicio y en el icono.
- Compilación local con ASIO e instalador `TxSound-Studio-Setup-<versión>.exe`. Sin GitHub Actions.
- Studio en el catálogo del Hub (rama `hub-fase1`), como producto gratuito sin licencia.

**Probada y aprobada por Chema (18 dic 2026).** Sus observaciones de frames, regla en TC e ir a un TC ya están en S2; marcadores y ciclo a la selección se añaden a S2; envíos, buses, grupos y salidas van a la nueva fase S2b.

### 0.1.0 — primera entrega

Hecho y probado en Linux (compilación + interfaz bajo Xvfb, sin interfaz de audio):

- Pantalla de inicio: nueva sesión desde plantilla, sesiones recientes, abrir.
- Pistas mono/estéreo, nombre editable, R/S/M, selección.
- Importar audio (copia a la carpeta Audio de la sesión) y arrastrar archivos a la línea de tiempo.
- Edición: mover (también entre pistas del mismo formato), recortar bordes, fundidos con asas, fundidos cruzados automáticos al solapar, dividir en el cursor, eliminar, normalizar clip (pico −1 dBFS), ganancia de clip, deshacer/rehacer.
- Regla con compases, zona de ciclo arrastrando, desplazamiento automático, zoom (Ctrl+rueda / atajos).
- Grabación con metrónomo en pistas armadas (monitorización automática), tomas en `Audio\`.
- Mezclador: entrada por pista, 5 inserts (VST3 agrupados por fabricante, TxSound primero, y 6 básicos incluidos), pan, fader en dB, medidor de picos con retención y clip, R/S/M; master con inserts, fader, picos, LUFS M/S/I (clic en I para reiniciar), objetivo de la plantilla y correlación.
- Exportar mezcla WAV 24/16 bits, 44,1/48 kHz, normalización a LUFS con techo dBTP y informe de verificación (probado: −16,5 → −16,0 LUFS).
- Ajustes: audio (ASIO/WASAPI, búfer), entradas mono/estéreo, escaneo de plugins, perfil de atajos.
- Ayuda contextual en la barra inferior con equivalencias Pro Tools / Nuendo; Ayuda > Atajos.

Pendiente de probar en Windows: ASIO real, grabación, latencia, carga de los VST3 TxSound y de terceros, ventanas de plugin.

### Propuesta anterior (5 dic; queda por detrás del plan S1–S7)

- **0.2** Envíos a buses (aux) y pistas de bus, automatización de volumen y pan (lectura/escritura + dibujo), panel de medición con espectro (analizador de txsound-common) y goniómetro, MP3 (libmp3lame.dll), rejilla/ajuste a compases, instalador Inno Setup.
- **0.3** Audios de práctica: multipistas del profesor con mezcla de referencia y comparación A/B con ajuste de sonoridad; nombres de plugins internos en castellano.
- **0.4** Modo guiado: ejercicios paso a paso que comprueban acciones (crear pista, armar, grabar, cortar, fundido, insertar EQ, exportar a −23 LUFS…).
- **Más adelante** macOS.

## Cómo se prueba

1. `herramientas\compilar-studio.ps1` compila en este PC y deja el instalador en `<base>\Instaladores\studio`.
2. Chema lo prueba en real y da el visto bueno antes de pasar a la fase siguiente.

