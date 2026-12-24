use strict; use utf8; require "$ENV{T}/doclib.pl";
entry("0.56.0","c15-niveles-de-exportacion","0.55.0","- **0.56.0, niveles de exportación.** Exportar > Nivel de la mezcla tiene tres modos: sonoridad con techo de pico real, solo pico real (ganancia hasta el techo, sin mirar los LUFS) y sin normalizar. Se guardan en las plantillas de exportación y en la cola; las de antes siguen valiendo. EBU R128 sigue en -23 LUFS / -1 dBTP.
  - Studio nunca limita al exportar. Si no se llega a la sonoridad sin pasar del techo, el archivo se queda en el techo y el informe dice cuántos dB faltan.
  - Se mide cada archivo ya escrito, también las pistas. En MP3 (nuevo: 320 y 192 kbps, hasta 48 kHz) el pico real es el del archivo ya descodificado. Se ve siempre y solo avisa por encima de 0 dBTP: entre -1 y 0 es correcto.
  - En el medidor del master se puede elegir «Sin objetivo»: el valor integrado deja de colorearse.
  - Probar: la misma mezcla en los tres modos y en MP3, comparada con otro medidor.");
