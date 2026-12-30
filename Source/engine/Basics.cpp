#include "Basics.h"
#include "ui/Text.h"

using tx::T;

namespace txs
{

using Param = BasicPlugin::Param;

const char* BasicEq::xmlTypeName = "txeq";
const char* BasicCompressor::xmlTypeName = "txcomp";
const char* BasicDynamicEq::xmlTypeName = "txdyneq";
const char* BasicDucker::xmlTypeName = "txduck";
const char* BasicReverb::xmlTypeName = "txreverb";
const char* BasicDelay::xmlTypeName = "txdelay";
const char* BasicChorus::xmlTypeName = "txchorus";
const char* BasicPhaser::xmlTypeName = "txphaser";

//==============================================================================
//  Controles
//==============================================================================
const BasicPlugin::Info& BasicEq::description()
{
    static const Info i { BasicEq::xmlTypeName, "Ecualizador",
        "Corrige o da carácter al sonido por zonas de frecuencia. Arrastra los puntos de la curva: a los lados cambia la frecuencia y arriba o abajo, la ganancia. La rueda del ratón cambia la anchura.", "Fx|EQ",
        {
            { "lowCut",       "Corte de graves",  20, 1000, 20, 120, "Hz", 0, nullptr, "Quita lo que queda por debajo: golpes, ruido de sala, popeo. En una voz, entre 70 y 120 Hz. A 20 Hz está apagado." },
            { "lowCutSlope",  "Pendiente",        0, 1, 0, 0, "", 0, "12 dB|24 dB", "Cuánto cae por octava el corte de graves. 24 dB quita más y se nota más." },
            { "lowFreq",      "Graves",           30, 600, 100, 130, "Hz", 0, nullptr, "Frecuencia del estante de graves: sube o baja todo lo que hay por debajo." },
            { "lowGain",      "Ganancia",         -18, 18, 0, 0, "dB", 1, nullptr, "Cuánto suben o bajan los graves. Doble clic: 0 dB." },
            { "freq1",        "Banda 1",          30, 18000, 250, 700, "Hz", 0, nullptr, "Frecuencia central de la banda 1. De 200 a 400 Hz está el «barro» de una voz." },
            { "gain1",        "Ganancia",         -18, 18, 0, 0, "dB", 1, nullptr, "Cuánto sube o baja la banda 1. Para corregir, mejor quitar que añadir." },
            { "q1",           "Anchura (Q)",      0.3f, 12, 1, 1.5f, "", 2, nullptr, "Anchura de la banda 1. Q alto: estrecha, para quitar una resonancia. Q bajo: ancha y más natural." },
            { "freq2",        "Banda 2",          30, 18000, 1000, 1200, "Hz", 0, nullptr, "Frecuencia central de la banda 2. De 800 Hz a 1,5 kHz está lo nasal." },
            { "gain2",        "Ganancia",         -18, 18, 0, 0, "dB", 1, nullptr, "Cuánto sube o baja la banda 2." },
            { "q2",           "Anchura (Q)",      0.3f, 12, 1, 1.5f, "", 2, nullptr, "Anchura de la banda 2. Q alto: estrecha. Q bajo: ancha." },
            { "freq3",        "Banda 3",          30, 18000, 4000, 2500, "Hz", 0, nullptr, "Frecuencia central de la banda 3. De 2 a 5 kHz está la presencia: lo que hace que se entienda." },
            { "gain3",        "Ganancia",         -18, 18, 0, 0, "dB", 1, nullptr, "Cuánto sube o baja la banda 3." },
            { "q3",           "Anchura (Q)",      0.3f, 12, 1, 1.5f, "", 2, nullptr, "Anchura de la banda 3. Q alto: estrecha. Q bajo: ancha." },
            { "highFreq",     "Agudos",           1500, 18000, 10000, 6500, "Hz", 0, nullptr, "Frecuencia del estante de agudos: sube o baja todo lo que hay por encima." },
            { "highGain",     "Ganancia",         -18, 18, 0, 0, "dB", 1, nullptr, "Cuánto suben o bajan los agudos. Un poco por encima de 10 kHz da aire." },
            { "highCut",      "Corte de agudos",  1000, 20000, 20000, 8000, "Hz", 0, nullptr, "Quita lo que queda por encima: soplido, brillo de más. A 20 kHz está apagado." },
            { "highCutSlope", "Pendiente",        0, 1, 0, 0, "", 0, "12 dB|24 dB", "Cuánto cae por octava el corte de agudos." },
            { "output",       "Salida",           -18, 18, 0, 0, "dB", 1, nullptr, "Nivel final. Compensa lo que has subido o bajado, para comparar con y sin el ecualizador al mismo volumen." },
        },
        {
            { "Plano", {} },
            { "Locución clara", { { "lowCut", 80 }, { "freq1", 280 }, { "gain1", -2.5f }, { "q1", 1.1f }, { "freq3", 3800 }, { "gain3", 2 }, { "q3", 0.8f }, { "highFreq", 11000 }, { "highGain", 1.5f } } },
            { "Voz cantada", { { "lowCut", 90 }, { "freq1", 320 }, { "gain1", -2 }, { "freq3", 5000 }, { "gain3", 1.5f }, { "q3", 0.7f }, { "highFreq", 12000 }, { "highGain", 2.5f } } },
            { "Hueco para la voz (música)", { { "freq2", 1800 }, { "gain2", -3 }, { "q2", 0.6f } } },
            { "Teléfono", { { "lowCut", 350 }, { "lowCutSlope", 1 }, { "freq2", 1600 }, { "gain2", 5 }, { "q2", 0.9f }, { "highCut", 3200 }, { "highCutSlope", 1 } } },
            { "Radio antigua", { { "lowCut", 250 }, { "lowCutSlope", 1 }, { "freq2", 1200 }, { "gain2", 4 }, { "q2", 0.7f }, { "highCut", 4800 }, { "highCutSlope", 1 } } },
        } };
    return i;
}

const BasicPlugin::Info& BasicCompressor::description()
{
    static const Info i { BasicCompressor::xmlTypeName, "Compresor",
        "Baja lo que pasa del umbral, para que lo fuerte y lo flojo queden más parejos. A la izquierda, la curva de entrada y salida; a la derecha, lo que está bajando ahora.", "Fx|Dynamics",
        {
            { "threshold", "Umbral",       -60, 0, -18, 0, "dB", 1, nullptr, "A partir de qué nivel empieza a bajar. Bájalo hasta que la reducción marque de 3 a 6 dB en lo más fuerte." },
            { "ratio",     "Ratio",        1, 20, 3, 4, ":1", 1, nullptr, "Cuánto baja. A 3:1, de cada 3 dB que se pasa del umbral queda 1. De 2 a 4 para voz; 10 o más, casi un limitador." },
            { "attack",    "Ataque",       0.1f, 200, 10, 12, "ms", 1, nullptr, "Cuánto tarda en bajar. Corto: sujeta las consonantes y los golpes. Largo: los deja pasar y conserva la pegada." },
            { "release",   "Relajación",   5, 2000, 120, 180, "ms", 0, nullptr, "Cuánto tarda en volver. Muy corta: se oye bombear. Muy larga: baja también lo flojo que viene detrás." },
            { "knee",      "Rodilla",      0, 24, 6, 0, "dB", 0, nullptr, "Lo gradual que es la entrada alrededor del umbral. A 0 entra de golpe; con más, se nota menos." },
            { "makeup",    "Ganancia",     -12, 24, 0, 0, "dB", 1, nullptr, "Sube el resultado para recuperar el volumen que se ha quitado." },
            { "auto",      "Compensar",    0, 1, 0, 0, "", 0, "Manual|Auto", "Auto: sube solo una parte de lo que se quita, según el umbral y el ratio. La ganancia se suma a eso." },
            { "keyLowCut", "Graves fuera", 20, 500, 20, 90, "Hz", 0, nullptr, "Quita graves solo a lo que mide el compresor, no a lo que se oye. Así un golpe o una nota grave no hace bajar todo lo demás. A 20 Hz está apagado." },
            { "mix",       "Mezcla",       0, 100, 100, 0, "%", 0, nullptr, "Cuánto se oye comprimido. Menos de 100: compresión en paralelo, con la señal original debajo." },
        },
        {
            { "Suave", {} },
            { "Locución", { { "threshold", -22 }, { "ratio", 3 }, { "attack", 6 }, { "release", 110 }, { "knee", 8 }, { "makeup", 4 }, { "keyLowCut", 80 } } },
            { "Voz cantada", { { "threshold", -20 }, { "ratio", 4 }, { "attack", 12 }, { "release", 150 }, { "knee", 6 }, { "makeup", 4 }, { "keyLowCut", 90 } } },
            { "Pegamento de grupo", { { "threshold", -14 }, { "ratio", 2 }, { "attack", 30 }, { "release", 250 }, { "knee", 10 }, { "makeup", 1.5f }, { "keyLowCut", 100 } } },
            { "Bajar la música con la voz (con llave)", { { "threshold", -36 }, { "ratio", 3 }, { "attack", 40 }, { "release", 450 }, { "knee", 10 } } },
            { "Batería en paralelo", { { "threshold", -30 }, { "ratio", 8 }, { "attack", 3 }, { "release", 90 }, { "knee", 4 }, { "makeup", 10 }, { "mix", 40 } } },
            { "Paralelo, muy comprimido", { { "threshold", -32 }, { "ratio", 10 }, { "attack", 5 }, { "release", 120 }, { "knee", 4 }, { "makeup", 8 }, { "mix", 100 } } },
        } };
    return i;
}

const BasicPlugin::Info& BasicDynamicEq::description()
{
    static const Info i { BasicDynamicEq::xmlTypeName, "Ecualizador dinámico",
        "Baja o sube una zona solo cuando hace falta. Sin llave, se fija en su propia pista: una resonancia o una «s». Con llave, en otra: la música se aparta de la voz solo en las frecuencias donde se tapan.", "Fx|EQ",
        {
            { "freq1",      "Banda 1",       30, 18000, 250, 700, "Hz", 0, nullptr, "Frecuencia central de la banda 1. Es la zona que se mide y la que se mueve." },
            { "q1",         "Anchura (Q)",   0.3f, 12, 1, 1.5f, "", 2, nullptr, "Anchura de la banda 1. Q alto: estrecha. Q bajo: ancha." },
            { "threshold1", "Umbral",        -70, 0, -30, 0, "dB", 1, nullptr, "A partir de qué nivel empieza a moverse la banda 1. En la gráfica de la derecha, la barra tiene que pasar de la raya." },
            { "amount1",    "Movimiento",    -18, 18, 0, 0, "dB", 1, nullptr, "Lo máximo que baja (o sube) la banda 1. A 0 está apagada." },
            { "freq2",      "Banda 2",       30, 18000, 1800, 1200, "Hz", 0, nullptr, "Frecuencia central de la banda 2. De 1 a 4 kHz está lo que hace que se entienda una voz." },
            { "q2",         "Anchura (Q)",   0.3f, 12, 1, 1.5f, "", 2, nullptr, "Anchura de la banda 2. Q alto: estrecha. Q bajo: ancha." },
            { "threshold2", "Umbral",        -70, 0, -30, 0, "dB", 1, nullptr, "A partir de qué nivel empieza a moverse la banda 2." },
            { "amount2",    "Movimiento",    -18, 18, 0, 0, "dB", 1, nullptr, "Lo máximo que baja (o sube) la banda 2. A 0 está apagada." },
            { "freq3",      "Banda 3",       30, 18000, 6000, 2500, "Hz", 0, nullptr, "Frecuencia central de la banda 3. Las «s» de una voz están entre 5 y 9 kHz." },
            { "q3",         "Anchura (Q)",   0.3f, 12, 1, 1.5f, "", 2, nullptr, "Anchura de la banda 3. Q alto: estrecha. Q bajo: ancha." },
            { "threshold3", "Umbral",        -70, 0, -30, 0, "dB", 1, nullptr, "A partir de qué nivel empieza a moverse la banda 3." },
            { "amount3",    "Movimiento",    -18, 18, 0, 0, "dB", 1, nullptr, "Lo máximo que baja (o sube) la banda 3. A 0 está apagada." },
            { "attack",     "Ataque",        1, 200, 15, 20, "ms", 0, nullptr, "Cuánto tarda en moverse. Corto para las «s»; de 20 a 50 ms para apartar una música." },
            { "release",    "Relajación",    20, 2000, 180, 250, "ms", 0, nullptr, "Cuánto tarda en volver. Con música y voz, de 200 a 500 ms: que no se oiga el vaivén." },
            { "listen",     "Escuchar",      0, 1, 0, 0, "", 0, "Resultado|Lo que mide", "«Lo que mide»: se oye solo lo que hace moverse a las bandas. Sirve para encontrar la zona; luego hay que volver a «Resultado»." },
            { "output",     "Salida",        -18, 18, 0, 0, "dB", 1, nullptr, "Nivel final." },
        },
        {
            { "Sin mover nada", {} },
            { "Apartar la música de la voz (con llave)", { { "freq1", 350 }, { "q1", 0.7f }, { "threshold1", -42 }, { "amount1", -2.5f }, { "freq2", 1800 }, { "q2", 0.5f }, { "threshold2", -45 }, { "amount2", -6 }, { "freq3", 4000 }, { "q3", 0.7f }, { "threshold3", -48 }, { "amount3", -4 }, { "attack", 30 }, { "release", 350 } } },
            { "Suavizar las «s»", { { "freq3", 6800 }, { "q3", 1.4f }, { "threshold3", -34 }, { "amount3", -7 }, { "attack", 2 }, { "release", 60 } } },
            { "Quitar barro solo cuando aparece", { { "freq1", 280 }, { "q1", 1.2f }, { "threshold1", -26 }, { "amount1", -5 }, { "attack", 20 }, { "release", 200 } } },
            { "Voz que chilla al subir", { { "freq2", 3000 }, { "q2", 1.3f }, { "threshold2", -28 }, { "amount2", -5 }, { "attack", 8 }, { "release", 140 } } },
        } };
    return i;
}

const BasicPlugin::Info& BasicDucker::description()
{
    static const Info i { BasicDucker::xmlTypeName, "Ducker",
        "Baja esta pista mientras suena otra, que hace de llave: la música bajo la locución. Elige la llave arriba. A la izquierda se ven los dos sonidos a la vez y dónde se tapan.", "Fx|Dynamics",
        {
            { "threshold", "Umbral",       -70, 0, -36, 0, "dB", 1, nullptr, "Nivel de la llave a partir del cual baja esta pista. Que la locución lo pase y el ruido de fondo, no." },
            { "amount",    "Cuánto baja",  0, 36, 9, 10, "dB", 1, nullptr, "Lo que baja mientras suena la llave. Promo: de 6 a 10 dB. Cuña con mucha música: de 10 a 14." },
            { "attack",    "Bajada",       5, 1000, 60, 90, "ms", 0, nullptr, "Cuánto tarda en bajar del todo. Muy corta se oye el golpe; muy larga tapa la primera palabra." },
            { "hold",      "Espera",       0, 2000, 250, 350, "ms", 0, nullptr, "Lo que aguanta abajo cuando calla la llave. Con 200 o 300 ms la música no sube entre palabras." },
            { "release",   "Subida",       50, 4000, 500, 700, "ms", 0, nullptr, "Cuánto tarda en volver. Lenta suena natural; rápida mantiene la energía." },
            { "keyLowCut", "Graves fuera", 20, 500, 80, 90, "Hz", 0, nullptr, "Quita graves solo a lo que se mide de la llave. Un golpe de micro no baja la música. A 20 Hz está apagado." },
        },
        {
            { "Locución sobre música", {} },
            { "Promo con energía", { { "threshold", -34 }, { "amount", 7 }, { "attack", 40 }, { "hold", 150 }, { "release", 280 } } },
            { "Cuña de radio", { { "threshold", -38 }, { "amount", 12 }, { "attack", 50 }, { "hold", 300 }, { "release", 450 } } },
            { "Pódcast, muy suave", { { "threshold", -40 }, { "amount", 14 }, { "attack", 250 }, { "hold", 700 }, { "release", 1500 } } },
            { "Bajo con el bombo", { { "threshold", -24 }, { "amount", 5 }, { "attack", 5 }, { "hold", 20 }, { "release", 120 }, { "keyLowCut", 20 } } },
        } };
    return i;
}

const BasicPlugin::Info& BasicReverb::description()
{
    static const Info i { BasicReverb::xmlTypeName, "Reverb",
        "Pone el sonido dentro de un espacio. En un insert, con poca mezcla; en una pista FX, a la que se llega por envío, con la mezcla al 100 %.", "Fx|Reverb",
        {
            { "type",     "Espacio",          0, 2, 0, 0, "", 0, "Habitación|Sala|Placa", "Habitación: corta y cercana. Sala: grande, con más cola. Placa: densa y brillante desde el principio, sin paredes; muy usada en voz." },
            { "preDelay", "Predelay",         0, 200, 15, 40, "ms", 0, nullptr, "Lo que tarda en empezar. De 20 a 60 ms separa la voz de su reverb, y se entiende mejor." },
            { "decay",    "Duración",         0.2f, 10, 1.4f, 1.8f, "s", 2, nullptr, "Cuánto tarda la cola en caer 60 dB. Voz hablada: menos de 1 s. Balada: 2 s o más." },
            { "size",     "Tamaño",           0, 100, 50, 0, "%", 0, nullptr, "Lo grandes que son las distancias entre rebotes. Pequeño: denso y cercano. Grande: abierto." },
            { "damping",  "Agudos de la cola", 1000, 16000, 6000, 4500, "Hz", 0, nullptr, "Por encima de esta frecuencia la cola se apaga antes. Bájala para una reverb más oscura y natural." },
            { "lowCut",   "Corte de graves",  20, 600, 150, 120, "Hz", 0, nullptr, "Quita graves antes de la reverb, para que no emborrone la mezcla." },
            { "width",    "Anchura",          0, 100, 100, 0, "%", 0, nullptr, "Apertura en estéreo. A 0, la reverb queda en el centro." },
            { "mix",      "Mezcla",           0, 100, 25, 0, "%", 0, nullptr, "Cuánta reverb se oye. En una pista FX, al 100 %. Hasta el 50 %, la señal original no baja." },
        },
        {
            { "Habitación", {} },
            { "Locución con aire", { { "type", 0 }, { "decay", 0.5f }, { "preDelay", 5 }, { "size", 25 }, { "damping", 7000 }, { "lowCut", 200 }, { "mix", 12 } } },
            { "Placa para voz", { { "type", 2 }, { "decay", 1.8f }, { "preDelay", 35 }, { "size", 50 }, { "damping", 9000 }, { "lowCut", 220 }, { "mix", 20 } } },
            { "Sala grande", { { "type", 1 }, { "decay", 2.8f }, { "preDelay", 28 }, { "size", 75 }, { "damping", 5500 }, { "lowCut", 140 }, { "mix", 25 } } },
            { "Catedral", { { "type", 1 }, { "decay", 6.5f }, { "preDelay", 45 }, { "size", 100 }, { "damping", 3800 }, { "lowCut", 120 }, { "mix", 35 } } },
            { "Room corta para FX", { { "type", 0 }, { "decay", 0.45f }, { "preDelay", 4 }, { "size", 30 }, { "damping", 7000 }, { "lowCut", 180 }, { "mix", 100 } } },
            { "Placa corta para la escucha", { { "type", 2 }, { "decay", 1.2f }, { "preDelay", 20 }, { "size", 40 }, { "damping", 7500 }, { "lowCut", 200 }, { "mix", 100 } } },
            { "Para pista FX (100 %)", { { "type", 1 }, { "decay", 1.9f }, { "preDelay", 25 }, { "size", 55 }, { "damping", 6500 }, { "lowCut", 180 }, { "mix", 100 } } },
        } };
    return i;
}

const BasicPlugin::Info& BasicDelay::description()
{
    static const Info i { BasicDelay::xmlTypeName, "Delay",
        "Ecos: repite el sonido cada cierto tiempo. Puede ir al tempo de la sesión o a un tiempo fijo.", "Fx|Delay",
        {
            { "sync",     "Tempo",            0, 7, 0, 0, "", 0, "Libre|1/2|1/4 con puntillo|1/4|1/8 con puntillo|1/8|1/8 tresillo|1/16", "Libre: el tiempo se pone en milisegundos. Las demás van al tempo de la sesión: 1/4 es un eco por negra." },
            { "time",     "Tiempo",           1, 2000, 350, 300, "ms", 0, nullptr, "Cada cuánto se repite, si el tempo está en «Libre». Hasta 40 ms engorda; de 80 a 140, eco corto; más, ecos sueltos." },
            { "feedback", "Repeticiones",     0, 95, 35, 0, "%", 0, nullptr, "Cuánto vuelve a entrar cada eco. A 0 solo hay uno. Por encima de 80 dura mucho." },
            { "pingPong", "Reparto",          0, 1, 0, 0, "", 0, "Recto|Ping-pong", "Ping-pong: los ecos van alternando izquierda y derecha. Solo en pistas estéreo." },
            { "lowCut",   "Corte de graves",  20, 2000, 150, 200, "Hz", 0, nullptr, "Cada eco pierde graves por debajo de aquí. Así no se acumulan." },
            { "highCut",  "Corte de agudos",  800, 20000, 6000, 4500, "Hz", 0, nullptr, "Cada eco pierde agudos por encima de aquí, como en una cinta. Más bajo: ecos más lejanos." },
            { "mix",      "Mezcla",           0, 100, 25, 0, "%", 0, nullptr, "Cuánto eco se oye. En una pista FX, al 100 %. Hasta el 50 %, la señal original no baja." },
        },
        {
            { "Eco sencillo", {} },
            { "Doblaje corto (slap)", { { "time", 110 }, { "feedback", 5 }, { "highCut", 5000 }, { "mix", 22 } } },
            { "Corcheas ping-pong", { { "sync", 5 }, { "feedback", 45 }, { "pingPong", 1 }, { "highCut", 5500 }, { "mix", 25 } } },
            { "Corchea con puntillo", { { "sync", 4 }, { "feedback", 40 }, { "highCut", 6500 }, { "mix", 28 } } },
            { "Eco telefónico", { { "time", 280 }, { "feedback", 30 }, { "lowCut", 600 }, { "highCut", 2800 }, { "mix", 30 } } },
            { "Para pista FX (100 %)", { { "sync", 3 }, { "feedback", 35 }, { "lowCut", 250 }, { "highCut", 5000 }, { "mix", 100 } } },
        } };
    return i;
}

const BasicPlugin::Info& BasicChorus::description()
{
    static const Info i { BasicChorus::xmlTypeName, "Chorus",
        "Suma copias que se desafinan y se retrasan un poco, como varias voces a la vez. Engorda y abre guitarras, teclados y coros.", "Fx|Modulation",
        {
            { "rate",   "Velocidad",        0.05f, 6, 0.6f, 0.8f, "Hz", 2, nullptr, "Lo rápido que se mueven las copias. Lento: ancho y suave. Rápido: vibrato." },
            { "depth",  "Profundidad",      0, 100, 40, 0, "%", 0, nullptr, "Cuánto se desafinan las copias. Con la velocidad alta, bájala." },
            { "voices", "Voces",            0, 3, 2, 0, "", 0, "1|2|3|4", "Cuántas copias se suman." },
            { "delay",  "Retardo",          3, 30, 12, 0, "ms", 1, nullptr, "Lo lejos que quedan las copias de la señal original. Menos de 7 ms suena más metálico." },
            { "width",  "Anchura",          0, 100, 100, 0, "%", 0, nullptr, "Reparto de las copias en estéreo. A 0, todas en el centro." },
            { "lowCut", "Corte de graves",  20, 800, 120, 150, "Hz", 0, nullptr, "Deja los graves fuera del efecto, para que sigan firmes y centrados." },
            { "mix",    "Mezcla",           0, 100, 45, 0, "%", 0, nullptr, "Cuánto efecto se oye. Hasta el 50 %, la señal original no baja." },
        },
        {
            { "Clásico", {} },
            { "Abrir una guitarra", { { "rate", 0.35f }, { "depth", 45 }, { "voices", 1 }, { "delay", 14 }, { "mix", 40 } } },
            { "Coros anchos", { { "rate", 0.45f }, { "depth", 30 }, { "voices", 3 }, { "delay", 20 }, { "lowCut", 250 }, { "mix", 40 } } },
            { "Doblar una voz", { { "rate", 0.2f }, { "depth", 18 }, { "voices", 1 }, { "delay", 24 }, { "lowCut", 200 }, { "mix", 25 } } },
            { "Vibrato", { { "rate", 5 }, { "depth", 25 }, { "voices", 0 }, { "delay", 5 }, { "lowCut", 20 }, { "mix", 100 } } },
        } };
    return i;
}

const BasicPlugin::Info& BasicPhaser::description()
{
    static const Info i { BasicPhaser::xmlTypeName, "Phaser",
        "Unos huecos que suben y bajan por el sonido: el barrido de las guitarras y los teclados de los 70.", "Fx|Modulation",
        {
            { "rate",     "Velocidad",       0.02f, 6, 0.3f, 0.5f, "Hz", 2, nullptr, "Lo rápido que se mueve el barrido." },
            { "depth",    "Profundidad",     0, 100, 70, 0, "%", 0, nullptr, "Cuánto recorre. A 0 se queda quieto en el centro." },
            { "centre",   "Centro",          100, 5000, 700, 800, "Hz", 0, nullptr, "Alrededor de qué frecuencia se mueve." },
            { "stages",   "Etapas",          0, 2, 1, 0, "", 0, "4|6|8", "Cuántos huecos: 4 etapas hacen 2; 6, 3; y 8, 4. Más etapas, más marcado." },
            { "feedback", "Realimentación",  0, 95, 40, 0, "%", 0, nullptr, "Lo afilados que son los huecos. Alta: suena a reactor." },
            { "spread",   "Estéreo",         0, 180, 90, 0, "°", 0, nullptr, "Diferencia entre izquierda y derecha. A 0 se mueven a la vez; a 180, al revés." },
            { "mix",      "Mezcla",          0, 100, 50, 0, "%", 0, nullptr, "Cuánto efecto se oye. Los huecos son más profundos al 50 %." },
        },
        {
            { "Clásico", {} },
            { "Lento y ancho", { { "rate", 0.08f }, { "depth", 85 }, { "stages", 2 }, { "spread", 150 }, { "feedback", 30 } } },
            { "Guitarra funk", { { "rate", 0.9f }, { "depth", 60 }, { "centre", 900 }, { "stages", 0 }, { "feedback", 25 } } },
            { "Reactor", { { "rate", 0.12f }, { "depth", 100 }, { "centre", 600 }, { "stages", 2 }, { "feedback", 85 } } },
        } };
    return i;
}

//==============================================================================
//  Base
//==============================================================================
juce::NormalisableRange<float> BasicPlugin::range (const Param& p)
{
    juce::NormalisableRange<float> r (p.min, p.max, p.choices != nullptr ? 1.0f : 0.0f);
    if (p.centre > 0.0f) r.setSkewForCentre (p.centre);
    return r;
}

juce::String BasicPlugin::text (const Param& p, float v)
{
    if (p.choices != nullptr)
        return juce::StringArray::fromTokens (juce::String::fromUTF8 (p.choices), "|", {})[juce::roundToInt (v)];

    const juce::String unit = juce::String::fromUTF8 (p.unit), id (p.id);

    if ((id == "lowCut" || id == "keyLowCut") && v <= p.min + 0.5f && p.min <= 20.0f)   return "Apagado";
    if (id == "highCut" && v >= 19900.0f)                                               return "Apagado";
    if (unit == "Hz" && v >= 1000.0f)                                                   return juce::String (v / 1000.0f, v >= 10000.0f ? 1 : 2).replaceCharacter ('.', ',') + " kHz";

    auto s = juce::String (v, unit == "ms" && v < 10.0f ? juce::jmax (1, p.decimals) : unit == "ms" && v >= 100.0f ? 0 : p.decimals).replaceCharacter ('.', ',');
    if (unit == "dB" && v > 0.049f && p.min < 0.0f) s = "+" + s;
    if (unit == "dB" && s.trimCharactersAtStart ("-0,").isEmpty()) s = "0";
    return unit.isEmpty() ? s : unit == ":1" ? s + ":1" : unit == juce::String::fromUTF8 ("°") ? s + unit : s + " " + unit;
}

/** Al reves: lo que se escribe en la casilla o en la automatizacion. */
static float valueOf (const Param& p, const juce::String& written)
{
    const auto t = written.trim().replaceCharacter (',', '.');

    if (p.choices != nullptr)
        return (float) juce::jmax (0, juce::StringArray::fromTokens (juce::String::fromUTF8 (p.choices), "|", {}).indexOf (written.trim(), true));

    if (t.startsWithIgnoreCase ("apagado"))
        return juce::String (p.id) == "highCut" ? p.max : p.min;

    return juce::jlimit (p.min, p.max, t.getFloatValue() * (juce::String (p.unit) == "Hz" && t.containsIgnoreCase ("k") ? 1000.0f : 1.0f));
}

BasicPlugin::BasicPlugin (te::PluginCreationInfo i, const Info& d) : te::Plugin (i), details (d)
{
    for (auto& p : details.params)
    {
        auto value = std::make_unique<juce::CachedValue<float>>();
        value->referTo (state, p.id, getUndoManager(), p.def);
        auto a = addParam (p.id, juce::String::fromUTF8 (p.name), range (p),
                           [&p] (float v) { return text (p, v); }, [&p] (const juce::String& s) { return valueOf (p, s); });
        a->attachToCurrentValue (*value);
        params.push_back (a);
        values.push_back (std::move (value));
    }
}

BasicPlugin::~BasicPlugin()
{
    for (auto& p : params)
        p->detachFromCurrentValue();
}

int BasicPlugin::indexOf (const char* id) const
{
    for (size_t i = 0; i < details.params.size(); ++i)
        if (juce::CharacterFunctions::compare (juce::CharPointer_ASCII (details.params[i].id), juce::CharPointer_ASCII (id)) == 0)
            return (int) i;

    jassertfalse;
    return 0;
}

void BasicPlugin::apply (const Preset& preset)
{
    getUndoManager()->beginNewTransaction (T ("Ajuste: ") + juce::String::fromUTF8 (preset.name));

    for (size_t i = 0; i < params.size(); ++i)
    {
        float v = details.params[i].def;
        for (auto& [id, value] : preset.values) if (juce::String (id) == details.params[i].id) v = value;
        params[i]->setParameter (v, juce::sendNotification);
    }
}

void BasicPlugin::restorePluginStateFromValueTree (const juce::ValueTree& v)
{
    for (size_t i = 0; i < params.size(); ++i)
    {
        if (v.hasProperty (details.params[i].id)) *values[i] = (float) v[details.params[i].id];
        else                                      values[i]->resetToDefault();

        params[i]->updateFromAttachedValue();
    }
}

void BasicPlugin::initialise (const te::PluginInitialisationInfo& i)
{
    currentRate = i.sampleRate;
    prepare (i.sampleRate);
}

void BasicPlugin::Scope::push (const juce::AudioBuffer<float>& b, int start, int num, int channels, int first)
{
    int p = position.load (std::memory_order_relaxed);

    for (int i = 0; i < num; ++i)
    {
        float s = 0.0f;
        for (int c = 0; c < channels; ++c) s += b.getSample (first + c, start + i);
        data[(size_t) p].store (s / (float) channels, std::memory_order_relaxed);
        p = (p + 1) % size;
    }

    position.store (p, std::memory_order_release);
}

void BasicPlugin::Scope::read (float* dest, int num) const
{
    int p = (position.load (std::memory_order_acquire) - num + size) % size;

    for (int i = 0; i < num; ++i, p = (p + 1) % size)
        dest[i] = data[(size_t) p].load (std::memory_order_relaxed);
}

void BasicPlugin::applyToBuffer (const te::PluginRenderContext& rc)
{
    if (rc.destBuffer == nullptr || rc.bufferNumSamples <= 0)
        return;

    auto& b = *rc.destBuffer;
    const int channels = juce::jmin (2, b.getNumChannels());

    if (channels == 0)
        return;

    const juce::ScopedNoDenormals quiet;
    const bool seen = viewers.load (std::memory_order_relaxed) > 0;
    float* ch[2] {};
    const float* key[2] {};
    int keys = 0;

    for (int c = 0; c < channels; ++c)
        ch[c] = b.getWritePointer (c, rc.bufferStartSample);

    if (getSidechainSourceID().isValid())
        for (int c = 2; c < juce::jmin (4, b.getNumChannels()); ++c)
            key[keys++] = b.getReadPointer (c, rc.bufferStartSample);

    hasKey.store (keys > 0, std::memory_order_relaxed);
    if (seen && keys > 0) keyed.push (b, rc.bufferStartSample, rc.bufferNumSamples, keys, 2);
    if (seen) before.push (b, rc.bufferStartSample, rc.bufferNumSamples, channels);
    process (ch, channels, rc.bufferNumSamples, keys > 0 ? key : nullptr, keys, rc.editTime.getStart());
    if (seen) after.push (b, rc.bufferStartSample, rc.bufferNumSamples, channels);

    for (int c = 2; c < b.getNumChannels(); ++c)
        b.clear (c, rc.bufferStartSample, rc.bufferNumSamples);         // la llave no sigue adelante
}

//==============================================================================
//  Cada uno
//==============================================================================
basics::Eq::Settings BasicEq::settings() const
{
    basics::Eq::Settings s;
    s.lowCut = get (0); s.lowCutSlope = get (1); s.lowFreq = get (2); s.lowGain = get (3);
    for (int b = 0; b < 3; ++b) { s.freq[(size_t) b] = get (4 + 3 * b); s.gain[(size_t) b] = get (5 + 3 * b); s.q[(size_t) b] = get (6 + 3 * b); }
    s.highFreq = get (13); s.highGain = get (14); s.highCut = get (15); s.highCutSlope = get (16); s.output = get (17);
    return s;
}

void BasicEq::process (float* const* ch, int channels, int n, const float* const*, int, te::TimePosition)
{
    dsp.process (ch, channels, n, settings());
}

basics::Compressor::Settings BasicCompressor::settings() const
{
    basics::Compressor::Settings s;
    s.threshold = get (0); s.ratio = get (1); s.attack = get (2); s.release = get (3); s.knee = get (4);
    s.makeup = get (5); s.automatic = get (6) > 0.5f; s.keyLowCut = get (7); s.mix = get (8);
    return s;
}

static void keyedChannels (juce::StringArray* ins, juce::StringArray* outs)
{
    if (ins != nullptr)  *ins = { "L", "R", "Llave L", "Llave R" };
    if (outs != nullptr) *outs = { "L", "R" };
}

void BasicCompressor::getChannelNames (juce::StringArray* i, juce::StringArray* o)     { keyedChannels (i, o); }
void BasicDynamicEq::getChannelNames (juce::StringArray* i, juce::StringArray* o)      { keyedChannels (i, o); }
void BasicDucker::getChannelNames (juce::StringArray* i, juce::StringArray* o)         { keyedChannels (i, o); }

basics::DynamicEq::Settings BasicDynamicEq::settings() const
{
    basics::DynamicEq::Settings s;
    for (int b = 0; b < 3; ++b)
    {
        const auto k = (size_t) b;
        s.freq[k] = get (4 * b); s.q[k] = get (4 * b + 1); s.threshold[k] = get (4 * b + 2); s.amount[k] = get (4 * b + 3);
    }
    s.attack = get (12); s.release = get (13); s.listen = get (14) > 0.5f; s.output = get (15);
    return s;
}

void BasicDynamicEq::process (float* const* ch, int channels, int n, const float* const* key, int keys, te::TimePosition)
{
    dsp.process (ch, channels, n, key, keys, settings());
    for (size_t b = 0; b < bandGain.size(); ++b) { bandGain[b] = dsp.gain[b]; bandLevel[b] = dsp.level[b]; }
}

basics::Ducker::Settings BasicDucker::settings() const
{
    return { get (0), get (1), get (2), get (3), get (4), get (5) };
}

void BasicDucker::process (float* const* ch, int channels, int n, const float* const* key, int keys, te::TimePosition)
{
    activity = dsp.process (ch, channels, n, key, keys, settings());
    inputLevel = dsp.keyLevel;
}

void BasicCompressor::process (float* const* ch, int channels, int n, const float* const* key, int keys, te::TimePosition)
{
    activity = dsp.process (ch, channels, n, key, keys, settings());
    inputLevel = basics::toDb (dsp.inputPeak);
}

basics::Reverb::Settings BasicReverb::settings() const
{
    return { juce::roundToInt (get (0)), get (1), get (2), get (3), get (4), get (5), get (6), get (7) };
}

void BasicReverb::process (float* const* ch, int channels, int n, const float* const*, int, te::TimePosition)
{
    dsp.process (ch, channels, n, settings());
}

basics::Delay::Settings BasicDelay::settings (double bpm) const
{
    static constexpr double quarters[] { 0, 2, 1.5, 1, 0.75, 0.5, 1.0 / 3.0, 0.25 };
    const int sync = juce::jlimit (0, 7, juce::roundToInt (get (0)));
    basics::Delay::Settings s;
    s.timeMs = sync == 0 ? get (1) : (float) juce::jlimit (1.0, (double) basics::Delay::longest, quarters[sync] * 60000.0 / juce::jmax (1.0, bpm));
    s.feedback = get (2); s.pingPong = get (3) > 0.5f; s.lowCut = get (4); s.highCut = get (5); s.mix = get (6);
    return s;
}

void BasicDelay::process (float* const* ch, int channels, int n, const float* const*, int, te::TimePosition at)
{
    tempo.set (at);
    const auto s = settings (tempo.getTempo());
    activity = s.timeMs;
    dsp.process (ch, channels, n, s);
}

basics::Chorus::Settings BasicChorus::settings() const
{
    basics::Chorus::Settings s;
    s.rate = get (0); s.depth = get (1); s.voices = 1 + juce::roundToInt (get (2)); s.delay = get (3); s.width = get (4); s.lowCut = get (5); s.mix = get (6);
    return s;
}

void BasicChorus::process (float* const* ch, int channels, int n, const float* const*, int, te::TimePosition)
{
    dsp.process (ch, channels, n, settings());
    activity = (float) dsp.phase;
}

basics::Phaser::Settings BasicPhaser::settings() const
{
    basics::Phaser::Settings s;
    s.rate = get (0); s.depth = get (1); s.centre = get (2); s.stages = 4 + 2 * juce::roundToInt (get (3)); s.feedback = get (4); s.spread = get (5); s.mix = get (6);
    return s;
}

void BasicPhaser::process (float* const* ch, int channels, int n, const float* const*, int, te::TimePosition)
{
    dsp.process (ch, channels, n, settings());
    activity = (float) dsp.phase;
}

//==============================================================================
namespace Basics
{
void install (te::PluginManager& pm)
{
    pm.createBuiltInType<BasicEq>();
    pm.createBuiltInType<BasicCompressor>();
    pm.createBuiltInType<BasicDynamicEq>();
    pm.createBuiltInType<BasicDucker>();
    pm.createBuiltInType<BasicReverb>();
    pm.createBuiltInType<BasicDelay>();
    pm.createBuiltInType<BasicChorus>();
    pm.createBuiltInType<BasicPhaser>();
}

std::vector<const BasicPlugin::Info*> all()
{
    return { &BasicEq::description(), &BasicDynamicEq::description(), &BasicCompressor::description(), &BasicDucker::description(),
             &BasicReverb::description(),
             &BasicDelay::description(), &BasicChorus::description(), &BasicPhaser::description() };
}

te::Plugin::Ptr create (te::Edit& e, const char* type)
{
    juce::PluginDescription d;
    d.pluginFormatName = te::PluginManager::builtInPluginFormatName;
    d.fileOrIdentifier = type;
    return e.getPluginCache().createNewPlugin (type, d);
}
}

} // namespace txs
