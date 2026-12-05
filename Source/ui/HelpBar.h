#pragma once

#include "AppContext.h"

namespace txs
{

/** Barra de ayuda contextual: explica el elemento bajo el raton y como se llama en Pro Tools y Nuendo. */
class HelpBar : public juce::Component,
                private juce::Timer
{
public:
    explicit HelpBar (AppContext&);
    void paint (juce::Graphics&) override;

private:
    void timerCallback() override;

    AppContext& ctx;
    juce::String currentId;
    HelpCatalog::Entry entry;
};

} // namespace txs
