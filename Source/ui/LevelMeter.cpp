#include "LevelMeter.h"
#include "ui/TXLookAndFeel.h"

namespace txs
{

LevelMeter::LevelMeter()
{
    startTimerHz (30);
}

float LevelMeter::dbToProportion (float db)
{
    // Escala de mesa: mas resolucion cerca de 0 dB
    db = juce::jlimit (-60.0f, 6.0f, db);

    if (db >= -20.0f)
        return juce::jmap (db, -20.0f, 6.0f, 0.45f, 1.0f);

    return juce::jmap (db, -60.0f, -20.0f, 0.0f, 0.45f);
}

void LevelMeter::timerCallback()
{
    if (! source)
        return;

    const int n = juce::jlimit (1, 2, numChannels());

    for (int c = 0; c < n; ++c)
    {
        const float v = source (c);
        level[c] = v > level[c] ? v : juce::jmax (v, level[c] - 1.5f);   // caida ~45 dB/s

        if (level[c] >= hold[c]) { hold[c] = level[c]; holdTicks[c] = 45; }
        else if (--holdTicks[c] <= 0) hold[c] = juce::jmax (-100.0f, hold[c] - 1.0f);

        if (v >= -0.01f)
            clipped[c] = true;
    }

    repaint();
}

void LevelMeter::paint (juce::Graphics& g)
{
    auto full = getLocalBounds().toFloat();
    const float gutter = full.getWidth() > 24.0f ? 15.0f : 0.0f;
    auto scale = full.removeFromLeft (gutter);
    auto r = full;
    g.setColour (juce::Colour (0xff0b0d10));
    g.fillRoundedRectangle (r, 2.0f);

    const int n = juce::jlimit (1, 2, numChannels ? numChannels() : 2);
    auto inner = r.reduced (2.0f);
    const float clipH = 5.0f;
    auto clipArea = inner.removeFromTop (clipH);
    inner.removeFromTop (2.0f);
    const float gap = 2.0f;
    const float w = (inner.getWidth() - gap * (float) (n - 1)) / (float) n;

    for (int c = 0; c < n; ++c)
    {
        auto bar = juce::Rectangle<float> (inner.getX() + (float) c * (w + gap), inner.getY(), w, inner.getHeight());
        auto clipBox = juce::Rectangle<float> (bar.getX(), clipArea.getY(), w, clipH);

        g.setColour (clipped[c] ? txui::hot : juce::Colour (0xff2a1414));
        g.fillRect (clipBox);

        const float p = dbToProportion (level[c]);
        auto filled = bar.withTop (bar.getBottom() - bar.getHeight() * p);

        juce::ColourGradient grad (txui::ok, bar.getBottomLeft(), txui::hot, bar.getTopLeft(), false);
        grad.addColour (dbToProportion (-18.0f), txui::ok);
        grad.addColour (dbToProportion (-6.0f), juce::Colour (0xffe8c547));
        grad.addColour (dbToProportion (-1.0f), txui::hot);
        g.setGradientFill (grad);
        g.fillRect (filled);

        const float hy = bar.getBottom() - bar.getHeight() * dbToProportion (hold[c]);
        g.setColour (juce::Colours::white.withAlpha (0.85f));
        g.fillRect (bar.getX(), hy, w, 1.5f);
    }

    // Marcas de escala (dBFS) y cifras en el margen izquierdo
    g.setFont (juce::FontOptions (9.0f));

    for (float db : { 0.0f, -6.0f, -12.0f, -18.0f, -24.0f, -40.0f })
    {
        const float y = inner.getBottom() - inner.getHeight() * dbToProportion (db);
        g.setColour (juce::Colours::white.withAlpha (0.18f));
        g.drawHorizontalLine ((int) y, inner.getX(), inner.getRight());

        if (gutter > 0.0f)
        {
            g.setColour (db == 0.0f ? txui::accent : txui::dim);
            g.drawText (juce::String ((int) db), juce::Rectangle<float> (scale.getX(), y - 6.0f, gutter - 2.0f, 12.0f),
                        juce::Justification::centredRight, false);
        }
    }
}

} // namespace txs
