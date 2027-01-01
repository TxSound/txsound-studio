# Los menus de Studio (0.76)

Desde la 0.76 las órdenes se reparten por lo que hacen. Ninguna se ha quitado y ningún atajo ha cambiado. Cada menú enseña doce líneas como mucho; el resto, en submenús. El menú Promo se oculta en Archivo > Ajustes > Interfaz.

El reparto está en una sola tabla, `Source/ui/Menus.cpp`. De ella salen la barra, los menús del botón derecho, las rutas del asistente guiado y la columna «Menú» de los atajos.

| Orden | Antes | Ahora |
|---|---|---|
| Nueva sesión… | Archivo | Archivo |
| Abrir sesión… | Archivo | Archivo |
| Guardar sesión | Archivo | Archivo |
| Guardar sesión como… | Archivo | Archivo |
| Guardar como plantilla… | Archivo | Archivo |
| Cerrar sesión | Archivo | Archivo |
| Importar audio en la pista elegida… | Archivo | Archivo > Importar |
| Importar audio en pistas nuevas… | Archivo | Archivo > Importar |
| Importar vídeo… | Archivo | Archivo > Importar |
| Importar AAF… | Archivo | Archivo > Importar |
| Exportar… | Archivo | Archivo |
| Timecode de la sesión (fps e inicio)… | Archivo | Archivo |
| Ajustes (audio, plugins, atajos)… | Archivo | Archivo |
| Deshacer | Edición | Edición |
| Rehacer | Edición | Edición |
| Copiar | Edición | Edición |
| Cortar | Edición | Edición |
| Pegar en el cursor | Edición | Edición |
| Duplicar | Edición | Edición |
| Duplicar varias veces… | Edición | Edición |
| Eliminar clip o tramo | Edición | Edición |
| Seleccionar todo | Edición | Edición > Seleccionar |
| Escribir la selección (TC de inicio y final) | Edición | Edición > Seleccionar |
| Dividir en el cursor | Edición | Edición > Dividir y recortar |
| Cortar desde el inicio del clip hasta el cursor | Edición | Edición > Dividir y recortar |
| Cortar desde el cursor hasta el final del clip | Edición | Edición > Dividir y recortar |
| Fundido de entrada hasta el cursor | Edición | Edición > Fundidos |
| Fundido de salida desde el cursor | Edición | Edición > Fundidos |
| Colocar clip en TC… | Edición | Edición > Mover |
| Mover clips al cursor (su inicio) | Edición | Edición > Mover |
| Mover clips al cursor (su final) | Edición | Edición > Mover |
| Mover clips al inicio de la sesión | Edición | Edición > Mover |
| Mover clips al final (tras el último clip) | Edición | Edición > Mover |
| Desplazar clips a la izquierda | Edición | Edición > Mover |
| Desplazar clips a la derecha | Edición | Edición > Mover |
| Rejilla | Edición | Edición > Mover |
| Normalizar clip… | Edición | Audio |
| Nivelar voz… | Edición | Audio |
| Línea de ganancia de clip | Edición | Audio |
| De-click… | Edición | Audio |
| De-mouth click… | Edición | Audio |
| Volver al audio sin reparar | Edición | Audio |
| Procesado offline directo… | Edición | Audio |
| Detectar silencio… | Edición | Audio |
| Sincronizar tomas… | Edición | Audio |
| Ajustar música a una duración… | Edición | Audio |
| Invertir la polaridad | Edición | Audio |
| Mute de los clips elegidos | Edición | Audio |
| Nuevas pistas… | Pista | Pista |
| Nueva pista mono | Pista | Pista > Nueva pista |
| Nueva pista estéreo | Pista | Pista > Nueva pista |
| Nueva pista de instrumento | Pista | Pista > Nueva pista |
| Nueva pista de efectos (FX) | Pista | Pista > Nueva pista |
| Nueva pista de grupo (bus para stems) | Pista | Pista > Nueva pista |
| Nueva carpeta de pistas (con su bus) | Pista | Pista > Nueva pista |
| Nueva pista de referencia… | Pista | Pista > Nueva pista |
| Duplicar las pistas elegidas | Pista | Pista |
| Duplicar las pistas elegidas, sin clips | Pista | Pista |
| Convertir de mono a estéreo, o al revés | Pista | Pista |
| Pista de arriba | Pista | Pista > Ir a otra pista |
| Pista de abajo | Pista | Pista > Ir a otra pista |
| Enlazar las pistas elegidas (grupo)… | Pista | Pista > Grupos enlazados |
| Activar o desactivar los grupos enlazados | Pista | Pista > Grupos enlazados |
| Lista de pistas (ver y ocultar)… | Pista | Pista > Ver y ocultar pistas |
| Ocultar las pistas elegidas | Pista | Pista > Ver y ocultar pistas |
| Mostrar todas las pistas | Pista | Pista > Ver y ocultar pistas |
| Escuchar siempre la entrada de las pistas elegidas | Pista | Pista |
| Quitar todos los plugins de las pistas elegidas | Pista | Pista |
| Eliminar las pistas seleccionadas | Pista | Pista |
| Ver la automatización de la pista | Automatización | Mezcla |
| La automatización sigue a los clips al moverlos | Automatización | Mezcla |
| Suspender toda la automatización | Automatización | Mezcla |
| Quitar todos los solos | Pista | Mezcla |
| El solo sigue al clip | Edición | Mezcla |
| Escucha: atenuar 20 dB (Dim) | Transporte | Mezcla |
| Escucha: mono | Transporte | Mezcla |
| Escucha: silencio | Transporte | Mezcla |
| Editor de canal | Ventana | Mezcla |
| Reproducir / Parar | Transporte | Transporte |
| Grabar | Transporte | Transporte |
| Volver al inicio | Transporte | Transporte |
| Ir a un TC… | Transporte | Transporte |
| Ciclo | Transporte | Transporte |
| Ciclo a la selección de clips | Transporte | Transporte |
| Recuperar lo último que ha entrado (grabación retrospectiva) | Transporte | Transporte > Grabación |
| Pinchazo in/out | Transporte | Transporte > Grabación |
| Pre-roll: oír antes de grabar o del tramo elegido | Transporte | Transporte > Grabación |
| Post-roll: oír después del pinchazo o del tramo elegido | Transporte | Transporte > Grabación |
| Metrónomo | Transporte | Transporte > Grabación |
| Desplazar el cursor a la izquierda | Transporte | Transporte > Mover el cursor |
| Desplazar el cursor a la derecha | Transporte | Transporte > Mover el cursor |
| Cursor al inicio del clip | Edición | Transporte > Mover el cursor |
| Cursor al final del clip | Edición | Transporte > Mover el cursor |
| Ir al anterior inicio o final de clip | Edición | Transporte > Mover el cursor |
| Ir al siguiente inicio o final de clip | Edición | Transporte > Mover el cursor |
| Nuevo marcador en el cursor | Transporte | Transporte > Marcadores |
| Nuevo marcador de ciclo de la selección | Transporte | Transporte > Marcadores |
| Ir al marcador anterior | Transporte | Transporte > Marcadores |
| Ir al marcador siguiente | Transporte | Transporte > Marcadores |
| Marcadores… | Ventana | Transporte > Marcadores |
| Conexión con Locución y Dirección (Connect)… | Transporte | Transporte |
| Hablar con la locución (talkback de Connect) | Transporte | Transporte |
| Proyecto desde carpeta o zip… | Archivo | Promo |
| Qué es cada audio, según el guion | Ventana | Promo |
| Copiar la pieza del cursor (marcador de ciclo) | Edición | Promo |
| Pegar la pieza en el cursor | Edición | Promo |
| Duplicar la pieza del cursor más adelante | Edición | Promo |
| Montar las demás versiones copiando la primera | Edición | Promo |
| Repartir locución grabada… | Edición | Promo |
| Traer Totales de otro trabajo… | Edición | Promo |
| Entrega completa… | Archivo | Promo |
| Pista de vídeo | Ventana | Vídeo |
| Ventana de vídeo | Ventana | Vídeo |
| Timecode sobre el vídeo | Ventana | Vídeo |
| Enviar el vídeo por TxSound Connect | Ventana | Vídeo |
| Pista de textos | Ventana | Vídeo |
| Textos, guion y transcripción | Ventana | Vídeo |
| Alternar edición / mezcla | Ventana | Ver |
| Mezcla en ventana aparte | Ventana | Ver |
| Comentarios en Mezcla | Ventana | Ver |
| Navegador de plugins | Ventana | Ver > Ventanas |
| Navegador de medios | Ventana | Ver > Ventanas |
| Teclado MIDI en pantalla | Ventana | Ver > Ventanas |
| Cerrar las ventanas de plugins | Ventana | Ver > Ventanas |
| Acercar | Ventana | Ver > Zoom |
| Alejar | Ventana | Ver > Zoom |
| Ver toda la sesión | Ventana | Ver > Zoom |
| Pistas más altas | Ventana | Ver > Zoom |
| Pistas más bajas | Ventana | Ver > Zoom |
| Onda más alta (solo la vista) | Ventana | Ver > Onda |
| Onda más baja (solo la vista) | Ventana | Ver > Onda |
| Onda a su tamaño real | Ventana | Ver > Onda |
| Onda rectificada (solo la vista) | Ventana | Ver > Onda |
| Contador y regla en timecode | Ventana | Ver > Contador y regla |
| Contador y regla en compases | Ventana | Ver > Contador y regla |
| Contador y regla en minutos y segundos | Ventana | Ver > Contador y regla |
| Desplazamiento: pasar página | Ventana | Ver > Desplazamiento |
| Desplazamiento: cursor estacionario (centrado) | Ventana | Ver > Desplazamiento |
| Desplazamiento: ninguno | Ventana | Ver > Desplazamiento |
| Cambiar el modo de desplazamiento | Solo por teclado | Ver > Desplazamiento |
| Asistente guiado | Ayuda | Ayuda |
| Atajos de teclado… | Ayuda | Ayuda |
| Acerca de… | Ayuda | Ayuda |
| Copias automáticas | Archivo | Archivo |
| Modo de automatización (pista, y todas) | Automatización | Mezcla |
| Ajustes del talkback… | Transporte | Transporte |
| Tamaño de la interfaz, texto de la barra de ayuda | Ventana | Ver |

Con el botón derecho sobre un marcador, las órdenes de pieza valen para ese marcador. Las de un clip o una pista siguen el orden y los nombres de la barra; debajo va lo que solo está allí (color, fundidos con curva, favoritos…).
