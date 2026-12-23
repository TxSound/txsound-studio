#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

/** Tipo de efecto de un plugin, para ordenar la lista. Sale de la categoria que declara el plugin (VST3) y, si solo dice
    «Fx», de su nombre. */
namespace txs::PluginTypes
{
    /** En el orden en que salen en la lista. */
    juce::StringArray all();
    juce::String of (const juce::PluginDescription&);
    juce::String of (const juce::String& category, const juce::String& name, bool isInstrument);
}
