# TxSound Connect: quién oye a quién

## Cómo estaba (Studio 0.56.1 y Connect 0.8.0)

Studio envía a Connect solo el master. Las voces de las personas no pasan por la sesión: las mezcla Connect, que prepara una mezcla distinta para cada una (`senderLoop`, en `session.cpp`) con el programa, las voces de **los demás** y el talkback.

| Quién escucha | Programa (master) | Locución | Dirección | Dirección 2 | Talkback |
|---|---|---|---|---|---|
| **Locución** | sí | no | sí, siempre | sí, siempre | sí |
| **Dirección** | sí | sí, en directo | no | sí | sí |
| **Dirección 2** | sí | sí, en directo | sí | no | sí |
| **Estudio (tus monitores)** | sí | sí, por su pista | sí | sí | no |

Las mezclas ya eran N-1: nadie se oye a sí mismo. Faltaba esto:

- La Dirección llegaba a la Locución **también mientras se grababa**, sin forma de cerrarla.
- No tenía nivel propio ni mando en Studio.

**Si la Locución no oye a la Dirección, mira primero la página de la Dirección.** Entra en modo «Pulsar»: su micro está cerrado hasta que pulsa el botón de hablar o elige «Abierto». Si entró con «Solo escuchar», no tiene micro. En las pruebas, con el micro abierto, la Locución la oye siempre.

## Cómo queda (Studio 0.57.0 y Connect 0.9.0)

La tabla es la misma, con un mando nuevo en el panel de Connect, **«Locución oye a Dirección»**:

| Opción | En parada | Reproduciendo | Grabando |
|---|---|---|---|
| **Sí, menos al grabar** (de entrada) | abierta | abierta | cerrada |
| **Siempre** | abierta | abierta | abierta |
| **No** | cerrada | cerrada | cerrada |

- Al lado está su nivel, que solo cambia lo que oye la Locución. Vale para las dos Direcciones.
- El talkback le llega siempre, también con la Dirección cerrada.
- No se inserta ningún plugin. Es la misma conexión al cerrar un proyecto y abrir otro.
- Nada de esto se graba ni se exporta.
- Con Connect 0.8.0 todo sigue como antes, y el panel avisa de que hay que actualizar para tener el mando.
- Si insertas a mano un plugin de Connect, un aviso que no bloquea lo explica y ofrece abrir el panel.

## La pista de «Retorno» automática

Se ha dejado en su rama (`d2-connect-retorno`), sin publicar. En las pruebas no creaba eco ni sonido doble, pero ya no aporta nada: pone un plugin en cada sesión para algo que la conexión de Studio hace sin él.

## Cómo se ha probado

Studio y el plugin Connect de verdad, con tres navegadores y un tono distinto por persona: programa 440 Hz, Locución 700, Dirección 1000, Dirección 2 1300 y talkback 1900. Se mide qué tonos oye cada uno sin sesión, en parada, al reproducir, al grabar, al cambiar de proyecto grabando y en las tres opciones. Se comprueba también qué queda en la toma y en la exportación. El talkback se mide con el banco de Connect, no con el micro de Studio.

Para repetirlo, desde `txsound-connect\codigo`:

    pwsh -File pruebas\probar.ps1 -Caso n1
    pwsh -File pruebas\probar.ps1 -Caso studio -Studio <ruta de TxStudioUiTests.exe>

Todo se ha hecho en este PC, sin internet por medio. Falta probarlo con personas y equipos reales.
