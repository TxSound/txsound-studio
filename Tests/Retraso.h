#pragma once
#include "Comun.h"
#include <array>

namespace
{
/** Retrasa la senal 700 muestras y lo declara, como un limitador con anticipacion. */
struct RetrasoPlugin : te::Plugin
{
    explicit RetrasoPlugin (te::PluginCreationInfo i) : te::Plugin (i) {}
    ~RetrasoPlugin() override                           { notifyListenersOfDeletion(); }
    static constexpr const char* xmlTypeName = "txpruebaretraso";
    static constexpr int muestras = 700;
    juce::String getName() const override               { return "Retraso"; }
    juce::String getPluginType() override               { return xmlTypeName; }
    juce::String getSelectableDescription() override    { return "Retraso"; }
    double getLatencySeconds() override                 { return muestras / sampleRate; }
    void initialise (const te::PluginInitialisationInfo&) override { for (auto& m : memoria) m.assign ((size_t) muestras, 0.0f); pos = 0; }
    void deinitialise() override {}
    void applyToBuffer (const te::PluginRenderContext& rc) override
    {
        for (int i = 0; i < rc.bufferNumSamples; ++i)
        {
            for (int c = 0; c < juce::jmin (2, rc.destBuffer->getNumChannels()); ++c)
            {
                auto* d = rc.destBuffer->getWritePointer (c, rc.bufferStartSample);
                std::swap (d[i], memoria[(size_t) c][(size_t) pos]);
            }
            pos = (pos + 1) % muestras;
        }
    }
    std::array<std::vector<float>, 2> memoria;
    int pos = 0;
};

} // namespace
