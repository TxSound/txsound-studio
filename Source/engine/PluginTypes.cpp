#include "PluginTypes.h"
#include "ui/Text.h"

namespace txs::PluginTypes
{

using tx::T;

juce::StringArray all()
{
    return { T ("Ecualización"), T ("Dinámica"), T ("Tira de canal"), T ("Reverb"), T ("Delay"), T ("Modulación"), T ("Saturación y distorsión"), T ("Filtros"),
             T ("Afinación y tono"), T ("Voz"), T ("Restauración y ruido"), T ("Estéreo y espacio"), T ("Masterización"), T ("Medidores y análisis"),
             T ("Guitarra y bajo"), T ("Batería"), T ("Herramientas"), T ("Instrumentos"), T ("Otros") };
}

juce::String of (const juce::PluginDescription& d)      { return of (d.category, d.name, d.isInstrument); }

juce::String of (const juce::String& category, const juce::String& name, bool isInstrument)
{
    if (isInstrument)
        return T ("Instrumentos");

    // Lo primero que declara el plugin es lo que mas lo define. «Mastering» y «Tools», solo si no dice nada mas concreto
    static const std::pair<const char*, const char*> kinds[] {
        { "channel strip", "Tira de canal" }, { "eq", "Ecualización" }, { "dynamics", "Dinámica" }, { "reverb", "Reverb" }, { "roomfx", "Reverb" }, { "delay", "Delay" },
        { "modulation", "Modulación" }, { "distortion", "Saturación y distorsión" }, { "pitch", "Afinación y tono" }, { "restoration", "Restauración y ruido" },
        { "analyzer", "Medidores y análisis" }, { "vocals", "Voz" }, { "guitar", "Guitarra y bajo" }, { "bass", "Guitarra y bajo" }, { "drum", "Batería" },
        { "filter", "Filtros" }, { "spatial", "Estéreo y espacio" }, { "surround", "Estéreo y espacio" }, { "sound field", "Estéreo y espacio" },
        { "stereo", "Estéreo y espacio" }, { "up-downmix", "Estéreo y espacio" }, { "ambisonics", "Estéreo y espacio" } };

    auto parts = juce::StringArray::fromTokens (category.toLowerCase(), "|", {});
    parts.trim();

    if (parts.contains ("eq") && parts.contains ("dynamics"))
        return T ("Tira de canal");

    for (auto& p : parts)
        for (auto& [word, kind] : kinds)
            if (juce::String (word) == "eq" ? p == word : p.contains (word))
                return T (kind);

    if (parts.contains ("mastering"))   return T ("Masterización");
    if (parts.contains ("tools") || parts.contains ("network") || parts.contains ("generator")) return T ("Herramientas");

    // No lo dice: por el nombre. Entre espacios, solo como palabra entera
    static const std::pair<const char*, const char*> names[] {
        { "channel strip", "Tira de canal" }, { "channelstrip", "Tira de canal" }, { "verb", "Reverb" }, { "delay", "Delay" }, { "echo", "Delay" },
        { "chorus", "Modulación" }, { "flanger", "Modulación" }, { "phaser", "Modulación" }, { "tremolo", "Modulación" },
        { "comp ", "Dinámica" }, { "compres", "Dinámica" }, { "limit", "Dinámica" }, { " gate", "Dinámica" }, { "expander", "Dinámica" }, { "clip", "Dinámica" }, { "transient", "Dinámica" },
        { "deess", "Dinámica" }, { "de-ess", "Dinámica" }, { "equal", "Ecualización" }, { " eq", "Ecualización" }, { "eq ", "Ecualización" },
        { "saturat", "Saturación y distorsión" }, { "distor", "Saturación y distorsión" }, { "tape", "Saturación y distorsión" }, { "tube", "Saturación y distorsión" },
        { "pitch", "Afinación y tono" }, { "tune", "Afinación y tono" }, { "noise", "Restauración y ruido" }, { "vocal", "Voz" }, { "voice", "Voz" },
        { "guitar", "Guitarra y bajo" }, { "bass", "Guitarra y bajo" }, { " amp ", "Guitarra y bajo" }, { "drum", "Batería" }, { "filter", "Filtros" },
        { "stereo", "Estéreo y espacio" }, { " pan", "Estéreo y espacio" }, { "master", "Masterización" }, { "meter", "Medidores y análisis" }, { "analy", "Medidores y análisis" } };

    const auto n = " " + name.toLowerCase() + " ";
    for (auto& [word, kind] : names)
        if (n.contains (word))
            return T (kind);

    return T ("Otros");
}

} // namespace txs::PluginTypes
