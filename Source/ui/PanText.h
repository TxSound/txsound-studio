#pragma once
#include <juce_core/juce_core.h>
#include <optional>

/** El panorama en texto, como se lee en la barra: «L 30», «C», «R 30». */
namespace txs::PanText
{
inline juce::String write (double v)        { return std::abs (v) < 0.005 ? juce::String ("C") : (v < 0 ? "L " : "R ") + juce::String (juce::roundToInt (std::abs (v) * 100)); }

/** Lo que se escribe a mano: L30, 30 L, I30, R30, D30, C, -30, 30, 0. De -1 a 1; nada si no se entiende. */
inline std::optional<double> read (const juce::String& typed)
{
    auto t = typed.toUpperCase().removeCharacters (" %").replaceCharacter (',', '.');
    if (t.isEmpty()) return {};
    if (t == "C" || t == "CENTRO" || t == "0") return 0.0;

    double side = 0.0;
    auto sideOf = [] (juce::juce_wchar c) { return c == 'L' || c == 'I' ? -1.0 : c == 'R' || c == 'D' ? 1.0 : 0.0; };
    if ((side = sideOf (t[0])) != 0.0)                          t = t.substring (1);
    else if ((side = sideOf (t.getLastCharacter())) != 0.0)     t = t.dropLastCharacters (1);

    // Con letra, la cifra va sin signo
    const auto digits = side == 0.0 && (t[0] == '-' || t[0] == '+') ? t.substring (1) : t;
    if (digits.isEmpty() || ! digits.containsOnly ("0123456789.") || digits.indexOfChar ('.') != digits.lastIndexOfChar ('.') || digits == ".") return {};
    const double v = juce::jmin (100.0, digits.getDoubleValue()) / 100.0;
    return side != 0.0 ? side * v : t[0] == '-' ? -v : v;
}
}
