#pragma once

#include "ClickRepair.h"
#include "ClipFormat.h"

/**
    De-click y De-mouth click sobre los clips. Nunca se escribe en el archivo del clip: se hace otro completo en la carpeta
    Audio, con solo los clics rehechos, y el clip pasa a usarlo. El original se recuerda, para poder volver a el.
*/
namespace txs::ClipRepair
{
using Kind = ClickRepair::Kind;

struct Mark
{
    double start = 0.0, end = 0.0;      // segundos del archivo
    int channel = -1;                   // -1: en todos
    float excessDb = 0.0f;
    bool on = true;                     // desmarcado: no se repara
    bool byHand = false;
};

/** Clics del archivo en [start, end). Sin valor: no se puede leer, o se ha pedido parar. Cualquier hilo. */
std::optional<std::vector<Mark>> scan (te::Engine&, const juce::File&, double start, double end,
                                       const ClickRepair::Settings&, const ClickRepair::Stop& = {});

/** La sensibilidad del modo automatico para esos tramos [inicio, fin). Escucha un minuto y medio como mucho, repartido. Cualquier hilo. */
std::optional<float> suggest (te::Engine&, const juce::File&, const std::vector<std::pair<double, double>>&, Kind, float strength, const ClickRepair::Stop& = {});

/** Preajustes de fabrica: el primero, el automatico. Los del usuario, en UserPresets con la familia familyOf(). */
struct Preset { juce::String name, note; ClickRepair::Settings settings; };
std::vector<Preset> presets (Kind);
juce::String familyOf (Kind);
juce::var toVar (const ClickRepair::Settings&);
ClickRepair::Settings fromVar (const juce::var&, Kind);

/** Pone juntas las marcas que se tocan. */
void tidy (std::vector<Mark>&);

/** Lo mas largo que se puede marcar a mano (segundos): mas alla, lo rehecho dejaria de parecerse a lo que habia. */
double longest (Kind);

/** Escribe una copia del archivo con las marcas encendidas reparadas; o, con removed, solo lo que se quita. Cualquier hilo. */
juce::Result write (te::Engine&, const juce::File& source, const juce::File& folder, const std::vector<Mark>&, Kind, bool removed,
                    juce::File& result, const ClickRepair::Stop& = {});

/** El clip pasa a usar el archivo reparado y recuerda el original. La transaccion la abre quien llama. */
juce::Result apply (te::Clip&, const juce::File& own, const juce::File& repaired);

/** Archivo de antes de reparar, o ninguno si el clip no esta reparado. */
juce::File originalOf (const te::Clip&);
juce::Result revert (te::Clip&);

juce::String nameOf (Kind);
ClickRepair::Settings load (juce::PropertiesFile&, Kind);
void save (juce::PropertiesFile&, const ClickRepair::Settings&);
} // namespace txs::ClipRepair
