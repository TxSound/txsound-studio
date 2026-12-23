#pragma once

#include <cstdint>
#include <functional>
#include <vector>

/**
    Clics de una grabacion: encontrarlos y repararlos. Dos clases:
      - click: chasquidos de un golpe (corte digital, cable, estatica). Muy cortos y a toda banda: se rehace el trozo entero.
      - mouth: ruidos de boca (saliva, labios). Mas largos y solo en agudos: se rehace la parte aguda y los graves no se tocan.
    El trozo se rehace a partir de lo que suena antes y despues (prediccion lineal en los dos sentidos), no se silencia.

    No depende de JUCE ni del motor: se puede llamar desde cualquier hilo.
*/
namespace txs::ClickRepair
{
enum class Kind { click, mouth };

struct Settings
{
    Kind kind = Kind::click;
    float sensitivity = 50.0f;      // 0 a 100 %: cuanto tiene que sobresalir de lo que lo rodea
    float maxMs = 2.0f;             // lo que dure mas no es un clic

    static Settings defaults (Kind k)   { return { k, 50.0f, k == Kind::click ? 2.0f : 10.0f }; }
};

struct Click
{
    int start = 0, end = 0;         // muestras
    int channel = 0;
    float excessDb = 0.0f;          // cuanto sobresale
    bool on = true;                 // desmarcado: no se repara
};

using Stop = std::function<bool()>;

/** Clics de un canal, por orden. */
std::vector<Click> detect (const float* x, int num, double sampleRate, const Settings&, const Stop& = {});

/** Repara en el sitio los que esten marcados. Fuera de ellos (y de un borde de menos de 1 ms) no cambia ni una muestra. */
void repair (float* x, int num, double sampleRate, const std::vector<Click>&, Kind, const Stop& = {});
} // namespace txs::ClickRepair
