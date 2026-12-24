#pragma once

#include <juce_data_structures/juce_data_structures.h>

/**
    Preajustes del usuario: nombre y valores, por familias («declick», «demouth», «nivelar»...). Son del equipo y se guardan
    con los ajustes de Studio. No hay limite; un nombre repetido sustituye al anterior.
*/
namespace txs::UserPresets
{
struct Preset { juce::String name; juce::var values; };

std::vector<Preset> load (juce::PropertiesFile&, const juce::String& family);
bool save (juce::PropertiesFile&, const juce::String& family, const juce::String& name, const juce::var& values);     // false: sin nombre
void remove (juce::PropertiesFile&, const juce::String& family, const juce::String& name);
}
