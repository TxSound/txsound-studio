#include "KeyboardLayout.h"
#include "ui/Text.h"

#if JUCE_WINDOWS
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #include <windows.h>
#endif

namespace txs::KeyboardLayout
{

using KP = juce::KeyPress;
using MK = juce::ModifierKeys;

#if JUCE_WINDOWS

static Key ofVirtual (UINT vk, int mods)
{
    const UINT c = vk != 0 ? MapVirtualKeyExW (vk, MAPVK_VK_TO_CHAR, GetKeyboardLayout (0)) : 0;
    return { (int) LOWORD (c), mods, (c & 0x80000000u) != 0 };
}

Key find (juce::juce_wchar c)
{
    const auto layout = GetKeyboardLayout (0);

    // Las que lo escriben sin nada mas. Solo las de la zona de letras: las del numerico son otras teclas
    for (UINT scan = 0x02; scan <= 0x56; ++scan)
    {
        if (scan == 0x37 || (scan >= 0x47 && scan <= 0x53)) continue;
        const auto k = ofVirtual (MapVirtualKeyExW (scan, MAPVK_VSC_TO_VK, layout), 0);
        if (k.code > 32 && juce::CharacterFunctions::toLowerCase ((juce::juce_wchar) k.code) == juce::CharacterFunctions::toLowerCase (c)) return k;
    }

    const SHORT r = c < 0x10000 ? VkKeyScanExW ((WCHAR) c, layout) : (SHORT) -1;
    if (r == -1 || (HIBYTE (r) & ~1) != 0)       // no esta, o va con AltGr: con Ctrl no se distinguiria
        return {};

    return ofVirtual (LOBYTE (r), (HIBYTE (r) & 1) != 0 ? MK::shiftModifier : 0);
}

Key samePlace (juce::juce_wchar c)
{
    static const std::pair<char, UINT> american[] { { '`', 0x29 }, { '-', 0x0c }, { '=', 0x0d }, { '[', 0x1a }, { ']', 0x1b }, { '\\', 0x2b },
                                                    { ';', 0x27 }, { '\'', 0x28 }, { ',', 0x33 }, { '.', 0x34 }, { '/', 0x35 } };
    for (auto& [key, scan] : american)
        if ((juce::juce_wchar) key == c)
            return ofVirtual (MapVirtualKeyExW (scan, MAPVK_VSC_TO_VK, GetKeyboardLayout (0)), 0);

    return {};
}

bool isSpanish()        { return PRIMARYLANGID (LOWORD (GetKeyboardLayout (0))) == LANG_SPANISH; }

#else

Key find (juce::juce_wchar c)       { return { (int) c, 0, false }; }
Key samePlace (juce::juce_wchar c)  { return { (int) c, 0, false }; }
bool isSpanish()                    { return false; }

#endif

KP adapt (const KP& k)
{
    const int code = k.getKeyCode(), mods = k.getModifiers().getRawFlags();
    const auto c = (juce::juce_wchar) code;

    if (code <= 32 || code >= 127 || juce::CharacterFunctions::isLetterOrDigit (c))
        return k;

    // Un acento suelto espera a la letra siguiente, asi que no llega como atajo; con Ctrl o Alt si
    const bool chord = (mods & (MK::commandModifier | MK::altModifier)) != 0;
    const auto usable = [chord] (const Key& x) { return x.code > 32 && (! x.dead || chord); };

    auto x = find (c);
    if (! usable (x)) x = samePlace (c);
    return usable (x) ? KP (x.code, MK (mods | x.mods), 0) : KP();
}

/** JUCE no pasa a mayusculas lo que no es ASCII. */
static juce::juce_wchar upper (juce::juce_wchar c)     { return c >= 0xe0 && c <= 0xfe && c != 0xf7 ? c - 0x20 : c; }

juce::String text (const KP& k)
{
    static const std::pair<const char*, const char*> names[] {
        { "numpad separator", "Num separador" }, { "numpad", "Num" }, { "spacebar", "Espacio" }, { "return", "Intro" }, { "escape", "Esc" }, { "backspace", "Retroceso" },
        { "delete", "Supr" }, { "insert", "Insert" }, { "cursor left", "Flecha izquierda" }, { "cursor right", "Flecha derecha" }, { "cursor up", "Flecha arriba" },
        { "cursor down", "Flecha abajo" }, { "page up", "Re Pág" }, { "page down", "Av Pág" }, { "home", "Inicio" }, { "end", "Fin" }, { "tab", "Tab" },
        { "shift", "Mayús" }, { "ctrl", "Ctrl" }, { "alt", "Alt" } };

    // Sin el caracter: con el, JUCE escribe «/» para Mayus + 7 y se pierde la tecla
    auto s = KP (k.getKeyCode(), k.getModifiers(), 0).getTextDescription();

    // JUCE escribe el codigo (#f1) de lo que no es ASCII: ñ, ç, º, ¡
    if (const int code = k.getKeyCode(); code >= 0xa0 && code < 0x10000 && s.contains ("#"))
        s = s.upToLastOccurrenceOf ("#", false, false) + juce::String::charToString (upper ((juce::juce_wchar) code));

    for (auto& [from, to] : names)
        s = s.replace (from, tx::T (to));

    return s;
}

} // namespace txs::KeyboardLayout
