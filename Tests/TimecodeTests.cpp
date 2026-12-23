// Pruebas del timecode (sin JUCE). cmake -B build-tests -DTXSTUDIO_TESTS_ONLY=ON && cmake --build build-tests && ctest --test-dir build-tests
#include "engine/Timecode.h"
#include <cstdio>
#include <cmath>

using namespace txs::tc;

static int fallos = 0;
static void ver (bool ok, const char* que)
{
    std::printf ("%s  %s\n", ok ? "bien " : "FALLO", que);
    if (! ok) ++fallos;
}

static const Rate& R (const char* id) { return *findRate (id); }

int main()
{
    const auto& r25 = R ("25");
    const auto& df = R ("2997df");
    const auto& nd = R ("2997nd");
    const auto& r23 = R ("23976");

    ver (defaultRate().nominal == 25 && std::string (defaultRate().id) == "25", "25 fps por defecto");

    // Etiquetas
    ver (toString (0, r25) == "00:00:00:00", "cero");
    ver (toString (25 * 3600 * 10, r25) == "10:00:00:00", "10 h a 25 fps");
    ver (toString (25 * 3600 * 24, r25) == "00:00:00:00", "vuelta a las 24 h");
    ver (toString (24 * 61 + 5, r23) == "00:01:01:05", "23,976 etiqueta a 24");

    // Drop-frame
    ver (toString (1799, df) == "00:00:59;29", "DF ultimo cuadro del minuto 0");
    ver (toString (1800, df) == "00:01:00;02", "DF salta ;00 y ;01 en el minuto 1");
    ver (toString (17982, df) == "00:10:00;00", "DF minuto 10 no salta");
    ver (toString (framesPerDay (df) - 1, df) == "23:59:59;29", "DF ultimo cuadro del dia");
    ver (framesPerDay (df) == 2589408, "DF cuadros por dia");
    ver (fromFields (0, 1, 0, 0, df) == 1800, "DF etiqueta inexistente pasa a la siguiente");
    bool ida = true;
    for (std::int64_t f = 0; f < 200000; f += 7)
        ida = ida && *parse (toString (f, df), df) == f;
    ver (ida, "DF ida y vuelta etiqueta <-> cuadro");
    ver (toString (*parse ("01:00:00;00", df), nd) != "01:00:00:00", "DF y ND difieren a la hora");
    ver (std::fabs (frameToSeconds (*parse ("01:00:00;00", df), df) - 3600.0) < 0.01, "DF: 1 h de etiqueta = 1 h real (3,6 ms)");

    // Lectura de lo que escribe el usuario
    ver (parse ("10:00:00:00", r25) == 25 * 36000, "con separadores");
    ver (parse ("10000000", r25) == 25 * 36000, "solo cifras, 8");
    ver (parse ("1000", r25) == 250, "solo cifras, 4: segundos y cuadros");
    ver (parse ("10", r25) == 10, "solo cifras, 2: cuadros");
    ver (parse ("1:00:00", r25) == 25 * 60, "separadores, alineado a la derecha");
    ver (parse ("1:30", r25) == 25 * 90 && parse ("0:05", r25) == 125 && parse ("1.30", r25) == 25 * 90 && ! parse ("1:60", r25), "un separador: minutos y segundos");
    {
        bool horas = false;
        ver (parse ("1:30", r25, &horas) && ! horas && parse ("01:00:00:00", r25, &horas) && horas && parse ("130", r25, &horas) == std::nullopt, "dice si lleva la hora");
    }
    ver (parse ("00.00.05.12", r25) == 137, "puntos");
    ver (parse (" 00:00:01:00 ", r25) == 25, "espacios alrededor");
    ver (! parse ("00:00:00:25", r25), "cuadro fuera de rango");
    ver (! parse ("00:60:00:00", r25), "minuto fuera de rango");
    ver (! parse ("24:00:00:00", r25), "hora fuera de rango");
    ver (! parse ("", r25) && ! parse ("abc", r25) && ! parse ("1:2:3:4:5", r25) && ! parse ("123456789", r25), "textos no validos");
    ver (! parse ("00:000:00:00", r25), "campo de 3 cifras");
    ver (parse ("00:00:00:29", nd) == 29 && ! parse ("00:00:00:29", r25), "limite de cuadros segun fps");

    // Segundos
    ver (frameToSeconds (25, r25) == 1.0 && secondsToFrame (1.0, r25) == 25, "25 fps: 25 cuadros = 1 s");
    ver (secondsToFrame (0.0399, r25) == 0 && secondsToFrame (0.04, r25) == 1, "redondeo hacia abajo en el borde");
    ver (nearestFrame (0.0399, r25) == 1, "cuadro mas cercano");
    bool exacto = true;
    for (auto& r : rates())
        for (std::int64_t f = 0; f < 100000; f += 13)
            exacto = exacto && secondsToFrame (frameToSeconds (f, r), r) == f && nearestFrame (frameToSeconds (f, r), r) == f;
    ver (exacto, "cuadro -> segundos -> cuadro, todas las frecuencias");
    bool lejos = true;
    for (auto& r : rates())
    {
        const auto f = framesPerDay (r) - 1;
        lejos = lejos && secondsToFrame (frameToSeconds (f, r), r) == f;
    }
    ver (lejos, "exacto tambien a las 23:59:59");

    std::printf (fallos ? "\n%d fallos\n" : "\nTodo bien\n", fallos);
    return fallos ? 1 : 0;
}
