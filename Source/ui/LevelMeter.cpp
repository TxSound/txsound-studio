#include "LevelMeter.h"
#include "MeterStyle.h"
#include "ui/TXLookAndFeel.h"

namespace txs
{

LevelMeter::LevelMeter()
{
    startTimerHz (30);
}

int LevelMeter::bars() const
{
    return MeterDetector::isLoudness (current().unit->kind) ? 1 : juce::jlimit (1, 2, numChannels ? numChannels() : 2);
}

void LevelMeter::timerCallback()
{
    if (! source)
        return;

    auto& unit = *current().unit;
    const bool peaks = unit.kind == MeterDetector::Kind::peak || ! reading;
    const bool peakLine = unit.kind == MeterDetector::Kind::rms || unit.kind == MeterDetector::Kind::kSystem;    // la raya: el pico

    if (lastUnit != &unit)
    {
        lastUnit = &unit;
        maximum = level[0] = level[1] = hold[0] = hold[1] = -100.0f;
    }

    const std::array<float, 5> was { level[0], level[1], hold[0], hold[1], maximum };
    const bool lit = clipped[0] || clipped[1];

    for (int c = 0; c < juce::jlimit (1, 2, numChannels()); ++c)
    {
        const float peak = source (c), v = peaks ? peak : reading (c);
        maximum = juce::jmax (maximum, v);
        level[c] = peaks && v <= level[c] ? juce::jmax (v, level[c] - 1.5f) : v;   // en pico, caida de ~45 dB/s

        if (const float h = peakLine && ! peaks ? peak : level[c]; h >= hold[c]) { hold[c] = h; holdTicks[c] = 45; }
        else if (--holdTicks[c] <= 0) hold[c] = juce::jmax (-100.0f, hold[c] - 1.0f);

        if (peak >= -0.01f)
            clipped[c] = true;
    }

    // En silencio, una vez por segundo: por si han cambiado los colores o el objetivo
    if (was != std::array<float, 5> { level[0], level[1], hold[0], hold[1], maximum } || lit != (clipped[0] || clipped[1]) || ++idle >= 30)
    {
        idle = 0;
        repaint();
    }
}

void LevelMeter::mouseMove (const juce::MouseEvent& m)
{
    const bool over = showsUnit() && m.y >= getHeight() - unitHeight;
    setMouseCursor (over ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
    if (over != std::exchange (overUnit, over)) repaint();
}

void LevelMeter::paintUnit (juce::Graphics& g, juce::Rectangle<float> r, const MeterStyle::Unit& unit, bool lit)
{
    g.setColour (lit ? txui::accent.withAlpha (0.35f) : juce::Colour (0xff2a3038));
    g.fillRoundedRectangle (r, 3.0f);
    g.setColour (lit ? juce::Colours::white : txui::text.withAlpha (0.85f));
    g.setFont (juce::FontOptions (9.5f, juce::Font::bold));
    g.drawFittedText (T (unit.label), r.toNearestInt().reduced (1, 0), juce::Justification::centred, 1, 0.6f);
}

void LevelMeter::mouseDown (const juce::MouseEvent& m)
{
    const bool onLabel = showsUnit() && m.y >= getHeight() - unitHeight;

    if (m.mods.isPopupMenu() || onLabel)
    {
        if (onLabel && ! m.mods.isPopupMenu() && onUnit) onUnit();
        else if (onMenu) onMenu();
        return;
    }

    clipped[0] = clipped[1] = false;
    maximum = -100.0f;
    repaint();
}

std::vector<int> LevelMeter::marks (const MeterStyle::Unit& unit, float height)
{
    const int offset = unit.offset;
    // Numeros redondos en la unidad elegida, los que quepan. El cero de la unidad y el tope digital, siempre
    std::vector<int> r;
    auto y = [&] (int shown) { return height * unit.toProportion ((float) (shown - offset)); };
    auto add = [&] (int v)
    {
        const float db = (float) (v - offset);
        if (db < unit.bottom + 1.0f || db > unit.top - 0.5f) return;
        for (int other : r) if (std::abs (y (v) - y (other)) < 13.0f) return;
        r.push_back (v);
    };

    add (0);
    add (offset);

    if (unit.kind == MeterDetector::Kind::vu)
        for (int v : { 3, -3, -5, -7, -10, -20, 1, -1, -2 })        // la escala de siempre
            add (v);
    else if (MeterDetector::isLoudness (unit.kind))
        for (int v : { -23, -18, -14, -9, -30, -40, -5, -27, -50, -16, -20 })
            add (v);
    else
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
    const auto shown = current();
    auto& unit = *shown.unit;
    auto full = getLocalBounds().toFloat();
    const bool roomy = full.getWidth() >= 44.0f;

    // En que mide: siempre a la vista
    if (showsUnit())
        paintUnit (g, full.removeFromBottom ((float) unitHeight).withTrimmedTop (2.0f), unit, overUnit);

    // Pico mas alto, en la unidad elegida
    if (roomy)
    {
        auto top = full.removeFromTop (14.0f);
        g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
        g.setColour (clipped[0] || clipped[1] ? txui::hot : maximum > -99.0f ? txui::text : txui::dim);
        g.drawText (maximum > -99.0f ? juce::String (maximum + (float) unit.offset, 1) : T ("-∞"), top, juce::Justification::centredRight, false);
    }

    const float gutter = roomy ? 21.0f : full.getWidth() > 24.0f ? 16.0f : 0.0f;
    auto scale = full.removeFromLeft (gutter);
    auto r = full;
    g.setColour (juce::Colour (0xff0b0d10));
    g.fillRoundedRectangle (r, 2.0f);

    const int n = bars();
    const auto zone = shown.zone;
    auto inner = r.reduced (2.0f);
    const float clipH = 5.0f;
    auto clipArea = inner.removeFromTop (clipH);
    inner.removeFromTop (2.0f);
    const float gap = 2.0f;
    const float w = (inner.getWidth() - gap * (float) (n - 1)) / (float) n;

    const float midAt = unit.toProportion (zone.getStart()), highAt = juce::jmax (midAt + 0.002f, unit.toProportion (zone.getEnd()));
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

        g.setColour (clipped[c] || (n == 1 && clipped[1]) ? txui::hot : juce::Colour (0xff2a1414));
        g.fillRect (clipBox);

        const float p = unit.toProportion (level[c]);

        if (style.gradient)
        {
            g.setGradientFill (grad);
            g.fillRect (bar.withTop (bar.getBottom() - bar.getHeight() * p));
        }
        else
        {
            auto part = [&] (float from, float to, juce::Colour colour)
            {
                if (p <= from) return;
                g.setColour (colour);
                const float a = bar.getBottom() - bar.getHeight() * juce::jmin (p, to), b = bar.getBottom() - bar.getHeight() * from;
                g.fillRect (juce::Rectangle<float> (bar.getX(), a, w, b - a));
            };
            part (0.0f, midAt, style.low);
            part (midAt, highAt, style.mid);
            part (highAt, 1.0f, style.high);
        }

        const float hy = bar.getBottom() - bar.getHeight() * unit.toProportion (hold[c]);
        g.setColour (juce::Colours::white.withAlpha (0.85f));
        g.fillRect (bar.getX(), hy, w, 1.5f);
    }

    // El objetivo de este canal
    if (shown.own && shown.target)
    {
        const float y = inner.getBottom() - inner.getHeight() * unit.toProportion (*shown.target);
        g.setColour (juce::Colour (0xff0b0d10));
        g.fillRect (inner.getX(), y - 1.5f, inner.getWidth(), 3.0f);
        g.setColour (txui::accent);
        g.fillRect (r.getX(), y - 0.75f, r.getWidth(), 1.5f);
    }

    // Escala
    g.setFont (juce::FontOptions (roomy ? 10.0f : 9.0f));

    for (int v : marks (unit, inner.getHeight()))
    {
        const float y = inner.getBottom() - inner.getHeight() * unit.toProportion ((float) (v - unit.offset));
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
