#include "LevelMeter.h"
#include "MeterStyle.h"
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
        maximum = juce::jmax (maximum, v);
        level[c] = v > level[c] ? v : juce::jmax (v, level[c] - 1.5f);   // caida ~45 dB/s

        if (level[c] >= hold[c]) { hold[c] = level[c]; holdTicks[c] = 45; }
        else if (--holdTicks[c] <= 0) hold[c] = juce::jmax (-100.0f, hold[c] - 1.0f);

        if (v >= -0.01f)
            clipped[c] = true;
    }

    repaint();
}

void LevelMeter::mouseDown (const juce::MouseEvent& m)
{
    if (m.mods.isPopupMenu())
    {
        if (onMenu) onMenu();
        return;
    }

    clipped[0] = clipped[1] = false;
    maximum = -100.0f;
    repaint();
}

std::vector<int> LevelMeter::marks (int offset, float height)
{
    // Numeros redondos en la unidad elegida, los que quepan. El cero de la unidad y el tope digital, siempre
    std::vector<int> r { 0 };
    auto y = [&] (int shown) { return height * dbToProportion ((float) (shown - offset)); };
    auto add = [&] (int v)
    {
        const float db = (float) (v - offset);
        if (db < -56.0f || db > 5.0f) return;
        for (int other : r) if (std::abs (y (v) - y (other)) < 13.0f) return;
        r.push_back (v);
    };

    add (offset);
    for (int step : { 6, 10, 3 })
        for (int v = offset - offset % step + (offset % step > 0 ? step : 0) + step; v >= offset - 60; v -= step)
            if (step != 10 || v - offset < -24)
                if (step != 6 || v - offset >= -24)
                    add (v);

    std::sort (r.begin(), r.end(), std::greater<int>());
    return r;
}

void LevelMeter::paint (juce::Graphics& g)
{
    auto& style = MeterStyle::get();
    auto& unit = MeterStyle::unit();
    auto full = getLocalBounds().toFloat();
    const bool roomy = full.getWidth() >= 44.0f;

    // Pico mas alto, en la unidad elegida, y nombre de la unidad
    if (roomy)
    {
        auto top = full.removeFromTop (14.0f), bottom = full.removeFromBottom (12.0f);
        g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
        g.setColour (clipped[0] || clipped[1] ? txui::hot : maximum > -99.0f ? txui::text : txui::dim);
        g.drawText (maximum > -99.0f ? juce::String (maximum + (float) unit.offset, 1) : T ("-∞"), top, juce::Justification::centredRight, false);
        g.setFont (juce::FontOptions (9.0f));
        g.setColour (txui::dim);
        g.drawText (unit.label, bottom, juce::Justification::centredRight, false);
    }

    const float gutter = roomy ? 21.0f : full.getWidth() > 24.0f ? 16.0f : 0.0f;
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

    const float midAt = dbToProportion (style.midFrom), highAt = juce::jmax (midAt + 0.002f, dbToProportion (style.highFrom));
    juce::ColourGradient grad (style.low, inner.getBottomLeft(), style.high, inner.getTopLeft(), false);

    if (style.gradient)
    {
        // El color de cada zona es ya el suyo donde empieza; la transicion se hace justo antes
        grad.addColour (juce::jmax (0.0, midAt - 0.12), style.low);
        grad.addColour (midAt, style.mid);
        grad.addColour (juce::jmax ((double) midAt, highAt - 0.08), style.mid);
        grad.addColour (highAt, style.high);
    }

    for (int c = 0; c < n; ++c)
    {
        auto bar = juce::Rectangle<float> (inner.getX() + (float) c * (w + gap), inner.getY(), w, inner.getHeight());
        auto clipBox = juce::Rectangle<float> (bar.getX(), clipArea.getY(), w, clipH);

        g.setColour (clipped[c] ? txui::hot : juce::Colour (0xff2a1414));
        g.fillRect (clipBox);

        const float p = dbToProportion (level[c]);

        if (style.gradient)
        {
            g.setGradientFill (grad);
            g.fillRect (bar.withTop (bar.getBottom() - bar.getHeight() * p));
        }
        else
        {
            auto zone = [&] (float from, float to, juce::Colour colour)
            {
                if (p <= from) return;
                g.setColour (colour);
                const float a = bar.getBottom() - bar.getHeight() * juce::jmin (p, to), b = bar.getBottom() - bar.getHeight() * from;
                g.fillRect (juce::Rectangle<float> (bar.getX(), a, w, b - a));
            };
            zone (0.0f, midAt, style.low);
            zone (midAt, highAt, style.mid);
            zone (highAt, 1.0f, style.high);
        }

        const float hy = bar.getBottom() - bar.getHeight() * dbToProportion (hold[c]);
        g.setColour (juce::Colours::white.withAlpha (0.85f));
        g.fillRect (bar.getX(), hy, w, 1.5f);
    }

    // Escala
    g.setFont (juce::FontOptions (roomy ? 10.0f : 9.0f));

    for (int v : marks (unit.offset, inner.getHeight()))
    {
        const float y = inner.getBottom() - inner.getHeight() * dbToProportion ((float) (v - unit.offset));
        g.setColour (juce::Colours::white.withAlpha (0.18f));
        g.drawHorizontalLine ((int) y, inner.getX(), inner.getRight());

        if (gutter > 0.0f)
        {
            g.setColour (v == 0 ? txui::accent : txui::dim);
            g.drawText (v > 0 && unit.offset > 0 ? "+" + juce::String (v) : juce::String (v),
                        juce::Rectangle<float> (scale.getX(), y - 6.0f, gutter - 2.0f, 12.0f), juce::Justification::centredRight, false);
        }
    }
}

} // namespace txs
