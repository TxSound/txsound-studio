#pragma once

#include "AppContext.h"
#include "PluginPicker.h"

/** Los plugins que se pueden poner (los basicos de Studio y los VST3 activados), para el selector de inserts y el navegador. */
namespace txs::PluginCatalog
{
struct Entry
{
    juce::String id, name, maker, type, tip;
    PluginPicker::Kind kind = PluginPicker::Kind::vst3;     // los instrumentos de TxSound tambien son txsound: ver instrument
    bool instrument = false;
    std::optional<juce::PluginDescription> vst;             // nada: uno basico
    const char* basic = nullptr;
};

std::vector<Entry> all (te::Engine&);
std::optional<Entry> find (te::Engine&, const juce::String& id);

/** Crea el plugin y llama con el. Uno VST3 puede tardar: sale «Cargando…». */
void create (AppContext&, const Entry&, std::function<void (te::Plugin::Ptr)>);

/** Lo pone en la pista, detras de los inserts que haya, o en el master, y abre su ventana. Un instrumento va a la pista de
    instrumento o, si no lo es, a una nueva. Un paso de deshacer. Si no se puede, dice por que. */
juce::String put (AppContext&, const Entry&, te::AudioTrack*, bool master = false, int slot = -1);        // slot: esa ranura; -1, detras del ultimo

/** Lo que se arrastra desde el navegador. */
juce::var dragOf (const Entry&);
std::optional<Entry> dropped (te::Engine&, const juce::var&);
bool isDrag (const juce::var&);
} // namespace txs::PluginCatalog
