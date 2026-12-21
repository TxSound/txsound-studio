#include "Shortcuts.h"

namespace txs::Shortcuts
{

using KP = juce::KeyPress;
using MK = juce::ModifierKeys;

namespace
{
    struct Binding { juce::CommandID cmd; KP key; };

    const int ctrl  = MK::commandModifier;
    const int shift = MK::shiftModifier;
    const int alt   = MK::altModifier;

    std::vector<Binding> common()
    {
        return {
            { Cmd::playStop,        KP (KP::spaceKey) },
            { Cmd::undo,            KP ('z', ctrl, 0) },
            { Cmd::redo,            KP ('z', ctrl | shift, 0) },
            { Cmd::saveSession,     KP ('s', ctrl, 0) },
            { Cmd::newSession,      KP ('n', ctrl, 0) },
            { Cmd::openSession,     KP ('o', ctrl, 0) },
            { Cmd::deleteSelection, KP (KP::deleteKey) },
            { Cmd::deleteSelection, KP (KP::backspaceKey) },
            { Cmd::addMarker,       KP (KP::insertKey) },
            { Cmd::addCycleMarker,  KP (KP::insertKey, shift, 0) },
            { Cmd::cycleScroll,     KP ('f', ctrl | shift, 0) },
            { Cmd::mixerWindow,     KP ('m', ctrl | shift, 0) },
            { Cmd::cursorLeft,      KP (KP::leftKey) },
            { Cmd::cursorRight,     KP (KP::rightKey) },
            { Cmd::nudgeLeft,       KP (KP::leftKey, ctrl, 0) },
            { Cmd::nudgeRight,      KP (KP::rightKey, ctrl, 0) },
            { Cmd::clipToCursor,    KP ('l', ctrl, 0) },
            { Cmd::toggleGainLine,  KP ('g', ctrl | shift, 0) },
            { Cmd::toggleAutoLanes, KP ('a', ctrl | shift, 0) },
            { Cmd::invertPolarity,  KP ('i', shift | alt, 0) },
            { Cmd::nextEdge,        KP (KP::tabKey) },
            { Cmd::prevEdge,        KP (KP::tabKey, shift, 0) },
            { Cmd::clipEndToCursor, KP ('l', ctrl | alt, 0) },
            { Cmd::tracksTaller,    KP (KP::downKey, ctrl, 0) },
            { Cmd::tracksShorter,   KP (KP::upKey, ctrl, 0) },
        };
    }

    /** Las teclas del programa mandan sobre las comunes: si coinciden, la comun desaparece. */
    std::vector<Binding> over (std::vector<Binding> base, const std::vector<Binding>& own)
    {
        for (auto& o : own)
            base.erase (std::remove_if (base.begin(), base.end(), [&o] (auto& b) { return b.key == o.key; }), base.end());

        base.insert (base.end(), own.begin(), own.end());
        return base;
    }

    // Los cuatro perfiles siguientes estan contrastados tecla a tecla con los manuales oficiales (docs/ATAJOS.md, dic 2026).
    // La primera parte de cada uno sale en su manual. La segunda es de Studio: funciones que el manual no trae con tecla,
    // o que en un teclado espanol necesitan otra mas comoda.

    std::vector<Binding> reaper()
    {
        return over (common(), {
            { Cmd::record,           KP ('r', ctrl, 0) },
            { Cmd::toggleLoop,       KP ('r', 0, 0) },
            { Cmd::returnToStart,    KP ('w', 0, 0) },
            { Cmd::returnToStart,    KP (KP::homeKey) },
            { Cmd::exportMix,        KP ('r', ctrl | alt, 0) },
            { Cmd::addMonoTrack,     KP ('t', ctrl, 0) },
            { Cmd::split,            KP ('s', 0, 0) },
            { Cmd::toggleMixer,      KP ('m', ctrl, 0) },
            { Cmd::zoomIn,           KP ('+', 0, 0) },
            { Cmd::zoomIn,           KP (KP::numberPadAdd) },
            { Cmd::zoomOut,          KP ('-', 0, 0) },
            { Cmd::zoomOut,          KP (KP::numberPadSubtract) },
            { Cmd::zoomToFit,        KP (KP::pageDownKey, ctrl, 0) },
            { Cmd::tracksTaller,     KP (KP::pageUpKey) },
            { Cmd::tracksShorter,    KP (KP::pageDownKey) },
            { Cmd::toggleGrid,       KP ('s', alt, 0) },
            { Cmd::addMarker,        KP ('m', 0, 0) },
            { Cmd::addCycleMarker,   KP ('r', shift, 0) },       // region
            { Cmd::prevMarker,       KP ('[', 0, 0) },
            { Cmd::nextMarker,       KP (']', 0, 0) },
            { Cmd::gotoTimecode,     KP ('j', ctrl, 0) },
            { Cmd::toggleAutoLanes,  KP ('v', 0, 0) },
            { Cmd::settings,         KP ('p', ctrl, 0) },

            { Cmd::toggleClick,      KP ('m', ctrl | alt, 0) },
            { Cmd::fadeIn,           KP ('i', ctrl | alt, 0) },
            { Cmd::fadeOut,          KP ('o', ctrl | alt, 0) },
            { Cmd::normalize,        KP ('n', ctrl | shift, 0) },
            { Cmd::clearSolos,       KP ('s', ctrl | alt, 0) },
            { Cmd::zoomIn,           KP ('=', 0, 0) },
            { Cmd::addTracks,        KP ('t', ctrl | shift, 0) },
            { Cmd::importAudio,      KP ('i', ctrl | shift, 0) },
            { Cmd::recoverLast,      KP ('r', ctrl | shift, 0) },
            { Cmd::prevMarker,       KP ('b', shift, 0) },
            { Cmd::nextMarker,       KP ('n', shift, 0) },
            { Cmd::loopToSelection,  KP ('p', 0, 0) },
            { Cmd::togglePunch,      KP ('p', ctrl | shift, 0) },
            { Cmd::selectByTimecode, KP ('t', shift | alt, 0) },
        });
    }

    std::vector<Binding> flStudio()
    {
        return over (common(), {
            { Cmd::record,           KP ('r', 0, 0) },
            { Cmd::returnToStart,    KP (KP::homeKey) },
            { Cmd::toggleClick,      KP ('m', ctrl, 0) },
            { Cmd::exportMix,        KP ('r', ctrl, 0) },
            { Cmd::split,            KP (KP::insertKey) },       // cortar en el cursor
            { Cmd::toggleMixer,      KP (KP::F9Key) },
            { Cmd::zoomIn,           KP (KP::pageUpKey) },
            { Cmd::zoomOut,          KP (KP::pageDownKey) },
            { Cmd::zoomToFit,        KP ('4', shift, 0) },
            { Cmd::zoomToFit,        KP ('$', shift, 0) },       // Mayus+4 en teclado americano
            { Cmd::zoomToFit,        KP (0xb7, shift, 0) },      // y en el espanol
            { Cmd::toggleGrid,       KP (KP::backspaceKey) },
            { Cmd::addMarker,        KP ('t', ctrl, 0) },
            { Cmd::addMarker,        KP ('t', alt, 0) },
            { Cmd::prevMarker,       KP (KP::numberPadDivide, alt, 0) },
            { Cmd::nextMarker,       KP (KP::numberPadMultiply, alt, 0) },
            { Cmd::settings,         KP (KP::F10Key) },

            { Cmd::toggleLoop,       KP ('l', ctrl | shift, 0) },
            { Cmd::addTracks,        KP ('n', ctrl | shift, 0) },
            { Cmd::importAudio,      KP ('i', ctrl | shift, 0) },
            { Cmd::recoverLast,      KP ('r', ctrl | alt, 0) },
            { Cmd::fadeIn,           KP ('i', ctrl | alt, 0) },
            { Cmd::fadeOut,          KP ('o', ctrl | alt, 0) },
            { Cmd::prevMarker,       KP ('b', shift, 0) },
            { Cmd::nextMarker,       KP ('n', shift, 0) },
            { Cmd::loopToSelection,  KP ('p', shift, 0) },
            { Cmd::togglePunch,      KP ('p', ctrl | shift, 0) },
            { Cmd::selectByTimecode, KP ('t', shift | alt, 0) },
        });
    }

    std::vector<Binding> logic()        // Comando del Mac = Ctrl; Opcion = Alt
    {
        return over (common(), {
            { Cmd::record,           KP ('r', 0, 0) },
            { Cmd::recoverLast,      KP ('r', shift, 0) },       // Flashback Capture as Recording
            { Cmd::returnToStart,    KP (KP::returnKey) },
            { Cmd::toggleLoop,       KP ('c', 0, 0) },
            { Cmd::loopToSelection,  KP ('u', ctrl, 0) },
            { Cmd::toggleClick,      KP ('k', 0, 0) },
            { Cmd::exportMix,        KP ('b', ctrl, 0) },        // Bounce
            { Cmd::exportMix,        KP ('e', ctrl, 0) },
            { Cmd::importAudio,      KP ('i', ctrl, 0) },
            { Cmd::addTracks,        KP ('n', ctrl | alt, 0) },
            { Cmd::addMonoTrack,     KP ('a', ctrl | alt, 0) },
            { Cmd::addInstrumentTrack, KP ('s', ctrl | alt, 0) },
            { Cmd::split,            KP ('t', ctrl, 0) },
            { Cmd::toggleMixer,      KP ('x', 0, 0) },
            { Cmd::mixerWindow,      KP ('2', ctrl, 0) },
            { Cmd::clearSolos,       KP ('s', alt, 0) },
            { Cmd::zoomIn,           KP (KP::rightKey, ctrl, 0) },
            { Cmd::zoomOut,          KP (KP::leftKey, ctrl, 0) },
            { Cmd::zoomToFit,        KP ('z', 0, 0) },
            { Cmd::nudgeLeft,        KP (KP::leftKey, alt, 0) },
            { Cmd::nudgeRight,       KP (KP::rightKey, alt, 0) },
            { Cmd::clipToCursor,     KP (';', 0, 0) },
            { Cmd::toggleGrid,       KP ('g', ctrl, 0) },
            { Cmd::addMarker,        KP ('\'', alt, 0) },
            { Cmd::addCycleMarker,   KP ('\'', shift | alt, 0) },
            { Cmd::prevMarker,       KP (',', alt, 0) },
            { Cmd::nextMarker,       KP ('.', alt, 0) },
            { Cmd::gotoTimecode,     KP ('/', 0, 0) },
            { Cmd::toggleAutoLanes,  KP ('a', 0, 0) },
            { Cmd::cycleScroll,      KP ('`', 0, 0) },           // Catch Playhead
            { Cmd::settings,         KP (',', ctrl, 0) },
            { Cmd::record,           KP (KP::numberPadMultiply) },

            { Cmd::gotoTimecode,     KP (KP::numberPadDivide) },
            { Cmd::fadeIn,           KP ('i', ctrl | alt, 0) },
            { Cmd::fadeOut,          KP ('o', ctrl | alt, 0) },
            { Cmd::togglePunch,      KP ('p', ctrl | shift, 0) },
            { Cmd::selectByTimecode, KP ('t', shift | alt, 0) },
        });
    }

    std::vector<Binding> studioOne()
    {
        return over (common(), {
            { Cmd::record,           KP (KP::numberPadMultiply) },
            { Cmd::toggleLoop,       KP (KP::numberPadDivide) },
            { Cmd::toggleLoop,       KP ('/', 0, 0) },
            { Cmd::loopToSelection,  KP ('p', shift, 0) },
            { Cmd::loopToSelection,  KP ('p', 0, 0) },
            { Cmd::toggleClick,      KP ('c', 0, 0) },
            { Cmd::togglePunch,      KP ('i', 0, 0) },
            { Cmd::exportMix,        KP ('e', ctrl, 0) },
            { Cmd::addTracks,        KP ('t', 0, 0) },
            { Cmd::split,            KP ('x', alt, 0) },
            { Cmd::normalize,        KP ('n', alt, 0) },
            { Cmd::toggleMixer,      KP (KP::F3Key) },
            { Cmd::zoomIn,           KP ('e', 0, 0) },
            { Cmd::zoomOut,          KP ('w', 0, 0) },
            { Cmd::zoomToFit,        KP ('z', alt, 0) },
            { Cmd::tracksTaller,     KP ('e', shift, 0) },
            { Cmd::tracksShorter,    KP ('w', shift, 0) },
            { Cmd::nudgeLeft,        KP (KP::leftKey, alt, 0) },
            { Cmd::nudgeRight,       KP (KP::rightKey, alt, 0) },
            { Cmd::toggleGrid,       KP ('n', 0, 0) },
            { Cmd::addMarker,        KP ('y', 0, 0) },
            { Cmd::prevMarker,       KP ('b', shift, 0) },
            { Cmd::nextMarker,       KP ('n', shift, 0) },
            { Cmd::toggleAutoLanes,  KP ('a', 0, 0) },
            { Cmd::cycleScroll,      KP ('f', 0, 0) },
            { Cmd::settings,         KP (',', ctrl, 0) },

            { Cmd::returnToStart,    KP (KP::numberPadDecimalPoint) },
            { Cmd::returnToStart,    KP (',', 0, 0) },
            { Cmd::importAudio,      KP ('o', ctrl | shift, 0) },
            { Cmd::record,           KP ('*', shift, 0) },       // en teclado espanol es Mayus + '+'
            { Cmd::record,           KP ('+', shift, 0) },
            { Cmd::recoverLast,      KP (KP::numberPadMultiply, shift, 0) },
            { Cmd::recoverLast,      KP ('r', ctrl | alt, 0) },
            { Cmd::fadeIn,           KP ('i', ctrl | alt, 0) },
            { Cmd::fadeOut,          KP ('o', ctrl | alt, 0) },
            { Cmd::selectByTimecode, KP ('t', shift | alt, 0) },
        });
    }

    std::vector<Binding> proTools()
    {
        auto b = common();
        b.insert (b.end(), {
            { Cmd::record,          KP (KP::spaceKey, ctrl, 0) },
            { Cmd::record,          KP (KP::F12Key) },
            { Cmd::returnToStart,   KP (KP::returnKey) },
            { Cmd::toggleLoop,      KP ('l', ctrl | shift, 0) },
            { Cmd::toggleClick,     KP (KP::numberPad7) },
            { Cmd::exportMix,       KP ('b', ctrl | alt, 0) },
            { Cmd::importAudio,     KP ('i', ctrl | shift, 0) },
            { Cmd::addTracks,       KP ('n', ctrl | shift, 0) }, // ventana New Tracks
            { Cmd::selectByTimecode, KP (KP::numberPadDivide) },
            { Cmd::recoverLast,     KP ('r', ctrl | alt, 0) },
            { Cmd::addStereoTrack,  KP ('n', ctrl | shift | alt, 0) },
            { Cmd::split,           KP ('e', ctrl, 0) },
            { Cmd::split,           KP ('b', 0, 0) },
            { Cmd::fadeIn,          KP ('d', 0, 0) },
            { Cmd::fadeOut,         KP ('g', 0, 0) },
            { Cmd::toggleMixer,     KP ('=', ctrl, 0) },
            // Pro Tools usa Ctrl+] / Ctrl+[ (teclado US). En un teclado espanol los corchetes
            // van con AltGr, asi que se anaden Ctrl + / Ctrl - (teclas directas).
            { Cmd::zoomIn,          KP (']', ctrl, 0) },
            { Cmd::zoomOut,         KP ('[', ctrl, 0) },
            { Cmd::zoomIn,          KP ('+', ctrl, 0) },
            { Cmd::zoomIn,          KP (KP::numberPadAdd, ctrl, 0) },
            { Cmd::zoomOut,         KP ('-', ctrl, 0) },
            { Cmd::zoomOut,         KP (KP::numberPadSubtract, ctrl, 0) },
            { Cmd::zoomToFit,       KP ('a', ctrl | alt, 0) },
            { Cmd::nudgeLeft,       KP (KP::numberPadSubtract) },
            { Cmd::nudgeRight,      KP (KP::numberPadAdd) },
            { Cmd::toggleGrid,      KP (KP::F4Key) },            // modo Grid
            { Cmd::togglePunch,     KP ('p', ctrl | shift, 0) }, // QuickPunch
        });
        return b;
    }

    std::vector<Binding> cubase()
    {
        auto b = common();
        b.insert (b.end(), {
            { Cmd::record,          KP (KP::numberPadMultiply) },
            { Cmd::record,          KP ('*', 0, 0) },            // '*' del teclado principal
            { Cmd::record,          KP ('*', shift, 0) },        // en teclado espanol es Mayus + '+'
            { Cmd::record,          KP ('+', shift, 0) },
            { Cmd::record,          KP ('r', 0, 0) },
            { Cmd::returnToStart,   KP (KP::numberPadDecimalPoint) },
            { Cmd::returnToStart,   KP (KP::homeKey) },
            { Cmd::toggleLoop,      KP (KP::numberPadDivide) },
            { Cmd::toggleClick,     KP ('c', 0, 0) },
            { Cmd::exportMix,       KP ('e', ctrl | shift, 0) },
            { Cmd::importAudio,     KP ('i', ctrl, 0) },
            { Cmd::addTracks,       KP ('t', 0, 0) },
            { Cmd::nextEdge,        KP ('n', 0, 0) },
            { Cmd::prevEdge,        KP ('b', 0, 0) },
            { Cmd::recoverLast,     KP (KP::numberPadMultiply, shift, 0) },
            { Cmd::recoverLast,     KP ('r', ctrl | alt, 0) },
            { Cmd::selectByTimecode, KP ('t', shift | alt, 0) },
            { Cmd::addMonoTrack,    KP ('t', ctrl, 0) },
            { Cmd::addStereoTrack,  KP ('t', ctrl | alt, 0) },
            { Cmd::split,           KP ('x', alt, 0) },
            { Cmd::toggleMixer,     KP (KP::F3Key) },
            { Cmd::zoomIn,          KP ('h', 0, 0) },
            { Cmd::zoomOut,         KP ('g', 0, 0) },
            { Cmd::zoomIn,          KP ('+', ctrl, 0) },
            { Cmd::zoomOut,         KP ('-', ctrl, 0) },
            { Cmd::zoomToFit,       KP ('f', shift, 0) },
            { Cmd::loopToSelection, KP ('p', 0, 0) },
            { Cmd::prevMarker,      KP ('b', shift, 0) },
            { Cmd::nextMarker,      KP ('n', shift, 0) },
            { Cmd::cycleScroll,     KP ('f', 0, 0) },            // autodesplazamiento de Cubase/Nuendo
            { Cmd::toggleGrid,      KP ('j', 0, 0) },
            { Cmd::togglePunch,     KP ('i', 0, 0) },
            { Cmd::fadeIn,          KP ('i', ctrl | alt, 0) },
            { Cmd::fadeOut,         KP ('o', ctrl | alt, 0) },
        });
        return b;
    }
}

namespace
{
    struct Profile { const char* id; const char* name; std::vector<Binding> (*bindings)(); };

    // "cubase" se queda como identificador: ya esta guardado en los ajustes de quien lo usa
    constexpr Profile profiles[] = { { "protools", "Pro Tools", proTools }, { "cubase", "Cubase / Nuendo", cubase }, { "reaper", "Reaper", reaper },
                                     { "flstudio", "FL Studio", flStudio }, { "logic", "Logic Pro", logic }, { "studioone", "Studio One", studioOne } };

    const Profile& find (const juce::String& id)
    {
        for (auto& p : profiles)
            if (id == p.id)
                return p;

        return profiles[0];
    }
}

juce::StringArray getProfileIds()
{
    juce::StringArray r;
    for (auto& p : profiles) r.add (p.id);
    return r;
}

juce::String getProfileName (const juce::String& id)        { return find (id).name; }

bool hasKey (const juce::String& id, juce::CommandID cmd)
{
    const auto list = find (id).bindings();
    return std::any_of (list.begin(), list.end(), [cmd] (auto& b) { return b.cmd == cmd; });
}

void applyProfile (juce::ApplicationCommandManager& cm, const juce::String& id)
{
    auto* km = cm.getKeyMappings();
    km->clearAllKeyPresses();

    for (auto& b : find (id).bindings())
        km->addKeyPress (b.cmd, b.key);
}

juce::StringArray findClashes (const juce::String& id)
{
    juce::StringArray r;
    const auto list = find (id).bindings();

    for (size_t i = 0; i < list.size(); ++i)
        for (size_t j = i + 1; j < list.size(); ++j)
            if (list[i].key == list[j].key)
                r.add (list[i].key.getTextDescription());

    return r;
}

juce::String describeProfile (juce::ApplicationCommandManager& cm, const juce::String& id)
{
    juce::String s;
    s << "Atajos estilo " << getProfileName (id) << "\n\n";

    juce::Array<juce::CommandID> done;

    for (auto& b : find (id).bindings())
    {
        if (done.contains (b.cmd))
            continue;

        done.add (b.cmd);
        juce::StringArray keys;

        for (auto& k : cm.getKeyMappings()->getKeyPressesAssignedToCommand (b.cmd))
            keys.add (k.getTextDescriptionWithIcons());

        s << cm.getNameOfCommand (b.cmd).paddedRight (' ', 34) << keys.joinIntoString ("  /  ") << "\n";
    }

    return s;
}

} // namespace txs::Shortcuts
