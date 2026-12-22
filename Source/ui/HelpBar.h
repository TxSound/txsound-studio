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
    ~HelpBar() override;
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;

    /** Alto con el tamano de texto elegido: dos lineas de explicacion y una de equivalencias. */
    static int preferredHeight();

    /** Muestra la ayuda de un elemento (la barra lo hace sola con el que hay bajo el raton). */
    void show (const juce::String& id);
    const juce::String& current() const { return currentId; }

    /** El texto en ese hueco; si no cabe, con la letra mas pequena (used: la que ha quedado). */
    static juce::TextLayout fit (const HelpCatalog::Entry&, float size, int width, int height, float& used);

private:
    void timerCallback() override;

    AppContext& ctx;
    juce::String currentId;
    HelpCatalog::Entry entry;
};

} // namespace txs
