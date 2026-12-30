# Tus notas de la 0.65.0: qué probar en 15 minutos

Están hechas las doce notas. Los tres fallos van en la 0.66.0 y las nueve mejoras, en la 0.67.0, que lo lleva todo.

**Instala** `Instaladores\studio\TxSound-Studio-Setup-0.67.0.exe`. Antes, haz una copia de cualquier sesión que importe.

Las pruebas han sido automáticas, con una tarjeta de sonido simulada. No he abierto Studio a mano. Lo de abajo es lo que solo puedes confirmar tú.

## Pruebas

1. **Una sesión tuya de antes** (2 min). Tiene que sonar igual. Si es de las creadas con la ley de −3 dB, los medidores de las pistas mono marcan ahora 3 dB más que en la 0.65: el sonido no ha cambiado, solo la lectura.
2. **Medidor y contador** (1 min). En una pista mono, lleva el panorama a la derecha del todo: el medidor marca lo mismo. Pon el contador en compases, haz clic y escribe `17.3`.
3. **Referencias** (2 min). Carga una en A y reproduce con **Mezcla** elegida: no se oye. Prueba también con otra pista en solo.
4. **Importar por el nombre** (3 min). En una sesión con tus pistas de batería, suelta los archivos de una grabación real y elige **Cada uno en su pista, por el nombre**. Cuenta cuántos hay que corregir en la tabla: es lo que más me interesa saber.
5. **Grupos** (3 min). Elige los dos OH con Ctrl + clic y ve a **Pista > Enlazar las pistas elegidas (grupo)…** Mueve un fader; repítelo con **Alt**. Mueve y recorta un clip. Si tienes la controladora a mano, mueve también un fader en ella.
6. **Solo al clip** (1 min). Botón a la derecha de la barra de edición. Con una pista en solo y reproduciendo, haz clic en clips de otras pistas. Escucha si hay algún corte o chasquido.
7. **Mute de clip** (1 min). Elige varios clips y pulsa **Alt + M** (Ctrl + M con el perfil de Pro Tools).
8. **Cabeceras, comentarios y medidores** (1 min). Arrastra el borde de las cabeceras y haz doble clic en él. Escribe un comentario en Mezcla. Haz clic en «dBFS», debajo de un medidor.
9. **Marcadores** (1 min). Abre la lista y cambia **Tiempo en**.

## Qué pasaba con las referencias

**Las pistas A, B y C no se oían.** Con **Mezcla** elegida han estado en silencio en los diez casos probados, entre ellos solo, grabación, ciclo, abrir una sesión y después de exportar.

**Sí se oía otra: «Loc referencia»**, la pista que Studio crea al repartir un AAF. Nacía con salida al Master. Con el zip ya iba en «Sin salida»; con un AAF suelto, no. Ahora nace siempre en **Sin salida**.

En las sesiones que ya tienes no la he tocado. Si en alguna suena, ponla tú en **Sin salida**.

Si después de esto sigues oyendo una referencia, dime en qué sesión y con qué pasos: sería otra causa.

## Decisiones que he tomado sin preguntarte

- **Tecla del mute de clip:** Alt + M en todos los perfiles, que es la de Nuendo. En el de Pro Tools vale además Ctrl + M.
- **Mover una sola pista de un grupo:** Alt, tanto en los faders como en los botones.
- **Grupos y panorama:** el panorama no se enlaza, porque no estaba en tu lista.
- **OH L y OH R:** van juntos a una pista estéreo. Si tu sesión tiene una pista para cada lado, cada archivo va a la suya.
- **Comentarios en Edición:** solo salen si la pista es alta. En Mezcla se esconden solos si la ventana es baja, para no comerse el fader.
- **Cabeceras:** son 18 puntos más anchas de fábrica, para que quepa el medidor que llevan ahora.
- **Ley de panorama:** −3 dB también en las sesiones que salen de una carpeta o un zip.
- **Plantillas:** no he cambiado sus pistas; las decides tú.

## Qué falta comprobar

- Una tarjeta de sonido de verdad y las controladoras (EuControl, Mackie y HUI) con grupos.
- El importador con nombres de grabaciones reales. Solo lo he probado con nombres inventados por mí.
- Las teclas de Pro Tools y de Nuendo, con los programas delante.

## Ramas

`g1-revision` (0.65.1), `g2-notas-fallos` (0.66.0) y `g3-notas-mejoras` (0.67.0), que las lleva todas. Nada está en `main`.
