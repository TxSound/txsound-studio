# Zip, plantillas y música a medida (0.69 a 0.71): qué probar en 15 minutos

Instalador: `C:\TxSound\Instaladores\studio\en-pruebas\TxSound-Studio-Setup-0.71.0.exe`. Lleva dentro la 0.69.0, la 0.70.0 y también «Sincronizar tomas». Al lado están la 0.69.0 y la 0.70.0, por si algo falla y quieres saber desde cuándo.

Trabaja con copias. No he abierto Studio a mano ni he usado material real: todo se ha probado con sonidos inventados y una tarjeta simulada.

1. **Un zip de verdad** (4 min). Inicio > **Desde carpeta o zip…**, con un trabajo que ya tengas entregado. Al acabar, abre **Ventana > Qué es cada audio, según el guion** y cuenta cuántos clips están en la pista equivocada. Mira sobre todo la música, los efectos y las parejas L y R.
2. **La locución de referencia** (1 min). Tiene que oírse en los monitores y no salir en la mezcla ni en los stems al exportar.
3. **Plantilla de TV** (3 min). Crea una sesión con «Promo de TV - nombres cortos», que ya está en tu perfil, o con «Spot o promo de TV». Pon una voz y una música. La música baja con la voz. Exporta los stems: en «Stem Música sin ducking» no baja.
4. **El M+E** (1 min). Con la plantilla «Documental» o «Programa de TV», cambia el botón de la tira «Stem M+E» y expórtalo. No lleva ninguna voz.
5. **La cola** (1 min). Pon una reverb larga en la última voz y exporta la sesión entera: la reverb termina. Exporta un marcador de ciclo: dura exacto.
6. **Música de 30 a 20** (5 min). Elige un clip de música y ve a **Edición > Ajustar música a una duración…** Pulsa **Oír la unión** en las tres propuestas. Prueba una música con batería, una sin ella y una cantada.

**Lo que más me ayuda saber:** qué clips del zip caen en la pista equivocada, y en qué músicas dice seguridad **alta** y la unión se nota.

## Cifras del zip

36 trabajos inventados, con voces sintéticas. No había muestras reales para medir.

| | Antes (0.68.1) | Ahora |
|---|---|---|
| Clips en su pista | 78,9 % | 91,2 % |
| Totales | 77,1 % | 100 % |
| Locución de referencia | 30,6 % | 100 % |
| Música | 85,6 % | 87,1 % |
| Efectos | 86,2 % | 86,2 % |
| Parejas L y R unidas | 0 de 372 | 355 de 372, ninguna mal |
| Seguridad alta y equivocado | 77 de 320 | 0 de 821 |

**Lo que sigue fallando:** ambientes graves y continuos que toma por música, y algunas músicas que toma por efectos.

## Cifras de la música a medida

48 músicas inventadas, de 72 a 168 pulsos por minuto, de 3 y de 4, con y sin cambio de tonalidad, a cuatro duraciones: 192 casos y 728 uniones.

| | |
|---|---|
| Uniones que caen en su compás | 660 de 728 (90,7 %) |
| Las otras 68 | No cabía ninguna de compás entero. Todas salen como **dudosas** |
| Uniones que cambian de tonalidad | 9 de 660. Todas en músicas que cambian de tono |
| Con seguridad **alta** | 121 propuestas, ninguna mal |
| La primera propuesta, bien | 172 de 192 |
| Duración final | Exacta a la muestra |

**No te fíes del todo de estas cifras:** una música inventada se repite igual y tiene el pulso clavado. Con música tocada por personas irá peor. No mide si la unión suena bien: eso solo lo dice el oído.

**Falla más** al pasar a 15 s, donde casi no hay sitio para elegir, y en temas de más de 160 pulsos, que a veces cuenta a la mitad de velocidad.

## Decisiones que he tomado sin preguntarte

- **Nombres de los stems:** en las plantillas se llaman «Stem Música», «Stem Efectos»… Dos pistas no pueden llamarse igual sin confundirse al importar.
- **Sonido directo**, en el documental, va con los diálogos: puede llevar voces, y el M+E no debe llevar ninguna.
- **La cola** para a −90 dB o a los 10 s, lo que llegue antes. Nunca entra en el clip siguiente. Tus plantillas de exportación de antes siguen cortando donde cortaban.
- **La cuña** no lleva carpeta de stems: son cinco pistas.
- **Voz cantada:** la busca con el complemento de transcripción, y solo si la música es un clip de la sesión, no un archivo de fuera.
