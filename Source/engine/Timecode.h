#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

/**
    Timecode SMPTE (C++ puro, sin JUCE: se prueba aparte con TxStudioTests).

    Se trabaja siempre con un numero de cuadro (frame) entero contado desde 00:00:00:00. El texto
    "HH:MM:SS:FF" es solo una etiqueta: en 29,97 drop-frame (separador ';') se saltan las etiquetas
    :00 y :01 de cada minuto salvo los multiplos de 10, sin saltar ningun cuadro real.
    Tiempo real de un cuadro = den / num segundos (23,976 y 29,97 van a 1000/1001 de la velocidad nominal).
*/
namespace txs::tc
{
struct Rate
{
    const char* id;        // se guarda en la sesion: "25", "2997df"...
    const char* name;      // texto para el usuario: "25 fps", "29,97 fps drop-frame"
    int nominal;           // cuadros por segundo de etiqueta (24, 25, 30, 50)
    std::int64_t num, den; // cuadros reales por segundo = num / den
    bool drop;
};

const std::vector<Rate>& rates();
const Rate& defaultRate();                         // 25 fps
const Rate* findRate (const std::string& id);      // nullptr si no existe

/** Cuadros que dura un dia (24 h de etiquetas). */
std::int64_t framesPerDay (const Rate&);

/** Etiqueta del cuadro (se da la vuelta a las 24 h). Drop-frame usa ';' antes de los cuadros. */
std::string toString (std::int64_t frame, const Rate&);

/** Cuadro de una etiqueta valida (hh < 24, mm < 60, ss < 60, ff < nominal). Las etiquetas que el
    drop-frame salta (mm:00;00 y ;01 fuera de los minutos multiplos de 10) pasan al cuadro siguiente que existe. */
std::int64_t fromFields (int hh, int mm, int ss, int ff, const Rate&);

/**
    Lee lo que escribe el usuario. Admite separadores ':' ';' '.' ',' o espacios, o solo cifras,
    alineadas por la derecha como en Pro Tools: "10" = 00:00:00:10, "1000" = 00:00:10:00,
    "10000000" = 10:00:00:00, "1:00:00" = 00:01:00:00. Con un solo separador son minutos y segundos:
    "1:30" = 00:01:30:00. nullopt si no es un timecode valido. withHours: si lleva escrita la hora.
*/
std::optional<std::int64_t> parse (const std::string& text, const Rate&, bool* withHours = nullptr);

/** Segundos reales desde 00:00:00:00 al inicio de ese cuadro. */
double frameToSeconds (std::int64_t frame, const Rate&);

/** Cuadro que contiene ese instante (redondea hacia abajo; una millonesima de cuadro de tolerancia
    para que el error de coma flotante no deje un instante exacto en el cuadro anterior). */
std::int64_t secondsToFrame (double seconds, const Rate&);

/** Cuadro mas cercano a ese instante. */
std::int64_t nearestFrame (double seconds, const Rate&);
} // namespace txs::tc
