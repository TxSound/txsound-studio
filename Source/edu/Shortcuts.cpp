#include "Shortcuts.h"
#include "KeyboardLayout.h"
#include "ui/SyncKey.h"
#include "ui/Text.h"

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
            { Cmd::muteClips,       KP ('m', alt, 0) },             // Mute/Unmute Objects de Cubase y Nuendo
            { Cmd::toggleGroups,    KP ('g', shift | alt, 0) },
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
            { Cmd::waveTaller,      KP (KP::upKey, ctrl | alt, 0) },
            { Cmd::waveShorter,     KP (KP::downKey, ctrl | alt, 0) },
            { Cmd::talkback,        KP (KP::F6Key) },
            { Cmd::offlineProcess,  KP (KP::F7Key) },
            { Cmd::guide,           KP (KP::F1Key) },
            { Cmd::channelEditor,   KP ('e', alt | shift, 0) },
            { Cmd::midiKeyboard,    KP ('k', alt | shift, 0) },
            { Cmd::inputMonitor,    KP ('i', shift, 0) },
            { Cmd::saveSessionAs,   KP ('s', ctrl | shift, 0) },
            { Cmd::duplicate,       KP ('d', ctrl, 0) },
            { Cmd::duplicateTimes,  KP ('k', ctrl, 0) },
            { Cmd::copy,            KP ('c', ctrl, 0) },
            { Cmd::cut,             KP ('x', ctrl, 0) },
            { Cmd::paste,           KP ('v', ctrl, 0) },
            { Cmd::trimStart,       KP ('a', shift | alt, 0) },
            { Cmd::trimEnd,         KP ('s', shift | alt, 0) },
            { Cmd::clipStart,       KP (KP::homeKey, ctrl, 0) },
            { Cmd::clipEnd,         KP (KP::endKey, ctrl, 0) },
            { Cmd::trackUp,         KP (KP::upKey) },
            { Cmd::trackDown,       KP (KP::downKey) },
            { Cmd::selectAll,       KP ('a', ctrl, 0) },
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
            { Cmd::waveTaller,       KP (KP::upKey, shift, 0) },
            { Cmd::waveShorter,      KP (KP::downKey, shift, 0) },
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

    std::vector<Binding> ableton()      // Ableton Live 12, teclas de Windows
    {
        return over (common(), {
            { Cmd::record,             KP (KP::F9Key) },
            { Cmd::returnToStart,      KP (KP::homeKey) },
            { Cmd::toggleLoop,         KP ('l', ctrl, 0) },
            { Cmd::toggleClick,        KP ('o', 0, 0) },
            { Cmd::exportMix,          KP ('r', ctrl | shift, 0) },
            { Cmd::addMonoTrack,       KP ('t', ctrl, 0) },
            { Cmd::addInstrumentTrack, KP ('t', ctrl | shift, 0) },
            { Cmd::addFxTrack,         KP ('t', ctrl | alt, 0) },        // Insert Return Track
            { Cmd::split,              KP ('e', ctrl, 0) },
            { Cmd::redo,               KP ('y', ctrl, 0) },
            { Cmd::toggleMixer,        KP ('m', ctrl | alt, 0) },
            { Cmd::videoWindow,        KP ('v', ctrl | alt, 0) },
            { Cmd::mediaBrowser,       KP ('b', ctrl | alt, 0) },
            { Cmd::midiKeyboard,       KP ('m', 0, 0) },
            { Cmd::muteClips,          KP ('0', 0, 0) },                 // Deactivate Selection
            { Cmd::zoomIn,             KP ('+', 0, 0) },
            { Cmd::zoomIn,             KP (KP::numberPadAdd) },
            { Cmd::zoomOut,            KP ('-', 0, 0) },
            { Cmd::zoomOut,            KP (KP::numberPadSubtract) },
            { Cmd::zoomToFit,          KP ('w', 0, 0) },                 // Optimize Arrangement Width
            { Cmd::tracksTaller,       KP ('+', alt, 0) },
            { Cmd::tracksShorter,      KP ('-', alt, 0) },
            { Cmd::toggleGrid,         KP ('4', ctrl, 0) },              // Snap to Grid
            { Cmd::toggleAutoLanes,    KP ('a', 0, 0) },
            { Cmd::settings,           KP (',', ctrl, 0) },

            { Cmd::clipToCursor,       KP ('l', ctrl | shift, 0) },      // Ctrl+L es el ciclo en Live
            { Cmd::addTracks,          KP ('n', ctrl | shift, 0) },
            { Cmd::importAudio,        KP ('i', ctrl | shift, 0) },
            { Cmd::recoverLast,        KP ('r', ctrl | alt, 0) },
            { Cmd::fadeIn,             KP ('i', ctrl | alt, 0) },
            { Cmd::fadeOut,            KP ('o', ctrl | alt, 0) },
            { Cmd::prevMarker,         KP ('b', shift, 0) },
            { Cmd::nextMarker,         KP ('n', shift, 0) },
            { Cmd::loopToSelection,    KP ('p', shift, 0) },
            { Cmd::togglePunch,        KP ('p', ctrl | shift, 0) },
            { Cmd::selectByTimecode,   KP ('t', shift | alt, 0) },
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
            { Cmd::trimStart,       KP ('a', 0, 0) },            // Trim Start to Insertion y Trim End to Insertion
            { Cmd::trimEnd,         KP ('s', 0, 0) },
            { Cmd::duplicateTimes,  KP ('r', alt, 0) },          // Repeat
            { Cmd::muteClips,       KP ('m', ctrl, 0) },         // Mute Clips
            { Cmd::linkTracks,      KP ('g', ctrl, 0) },         // Group Tracks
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
            { Cmd::waveTaller,      KP (']', ctrl | alt, 0) },   // como en Pro Tools; en un teclado espanol, las flechas
            { Cmd::waveShorter,     KP ('[', ctrl | alt, 0) },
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
            { Cmd::clipStart,       KP ('l', 0, 0) },            // Locate Selection Start
            { Cmd::trimStart,       KP ('e', 0, 0) },            // lado izquierdo y derecho de la seleccion, al cursor
            { Cmd::trimEnd,         KP ('d', 0, 0) },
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
                                     { "flstudio", "FL Studio", flStudio }, { "logic", "Logic Pro", logic }, { "studioone", "Studio One", studioOne }, { "ableton", "Ableton Live", ableton } };

    const Profile& find (const juce::String& id)
    {
        for (auto& p : profiles)
            if (id == p.id)
                return p;

        return profiles[0];
    }

    /** Perfil propio: la lista completa de teclas. lastKnown: la ultima orden que existia al guardarlo; las que se
        anadan a Studio despues toman la tecla del perfil original, si esta libre. */
    struct Own { juce::String id, name, base; std::vector<Binding> keys; };
    std::vector<Own>& owned()                       { static std::vector<Own> v; return v; }

    Own* findOwn (const juce::String& id)
    {
        for (auto& o : owned())
            if (o.id == id)
                return &o;

        return nullptr;
    }

    /** Sin el caracter que escribe: en un teclado espanol, Mayus + 7 escribe «/» y JUCE lo guardaria como esa tecla. */
    KP bare (const KP& k)                           { return KP (k.getKeyCode(), k.getModifiers(), 0); }

    /** Como se pulsan en el teclado que hay puesto. Si dos ordenes acaban en la misma tecla, se la queda la que ya la tenia. */
    std::vector<Binding> forThisKeyboard (const std::vector<Binding>& in)
    {
        std::vector<Binding> out;
        const auto taken = [&out] (const KP& k) { return std::any_of (out.begin(), out.end(), [&k] (auto& b) { return b.key == k; }); };

        const auto direct = [&in] (const KP& k) { return std::any_of (in.begin(), in.end(), [&k] (auto& b) { return b.key == k; }); };

        for (auto& b : in)
        {
            const auto k = KeyboardLayout::adapt (b.key);
            if (k == b.key || (k.isValid() && ! taken (k) && ! direct (k)))
                out.push_back ({ b.cmd, k });
        }

        return out;
    }

    std::vector<Binding> bindingsOf (const juce::String& id)
    {
        if (auto o = findOwn (id))
            return forThisKeyboard (o->keys);

        return forThisKeyboard (find (id).bindings());
    }

    const juce::Identifier profileTag ("PROFILE"), keyTag ("KEY");

    std::unique_ptr<juce::XmlElement> toXml (const Own& o)
    {
        auto x = std::make_unique<juce::XmlElement> (profileTag);
        x->setAttribute ("id", o.id);
        x->setAttribute ("name", o.name);
        x->setAttribute ("base", o.base);
        x->setAttribute ("lastKnown", (int) Cmd::lastCommand);

        for (auto& b : o.keys)
        {
            auto k = x->createNewChildElement (keyTag);
            k->setAttribute ("command", b.cmd);
            k->setAttribute ("key", bare (b.key).getTextDescription());
        }

        return x;
    }

    std::optional<Own> fromXml (const juce::XmlElement& x)
    {
        Own o { x.getStringAttribute ("id"), x.getStringAttribute ("name").trim(), x.getStringAttribute ("base"), {} };

        if (! x.hasTagName (profileTag) || o.name.isEmpty())
            return {};

        for (auto k : x.getChildWithTagNameIterator (keyTag))
        {
            const Binding b { k->getIntAttribute ("command"), KP::createFromDescription (k->getStringAttribute ("key")) };

            if (b.key.isValid() && b.cmd >= Cmd::newSession && b.cmd <= Cmd::lastCommand)
                o.keys.push_back (b);
        }

        for (auto& b : find (o.base).bindings())
            if (b.cmd > x.getIntAttribute ("lastKnown", (int) Cmd::lastCommand)
                 && std::none_of (o.keys.begin(), o.keys.end(), [&b] (auto& k) { return k.key == b.key; }))
                o.keys.push_back (b);

        return o;
    }

    juce::String newId()                            { return "own-" + juce::Uuid().toString().substring (0, 12); }

    juce::String freeName (juce::String name)
    {
        name = name.trim().isEmpty() ? juce::String ("Mi perfil") : name.trim().substring (0, 60);
        juce::StringArray used;
        for (auto& p : profiles) used.add (p.name);
        for (auto& o : owned()) used.add (o.name);

        if (! used.contains (name, true))
            return name;

        for (int i = 2;; ++i)
            if (const auto s = name + " " + juce::String (i); ! used.contains (s, true))
                return s;
    }
}

juce::StringArray getProfileIds()
{
    juce::StringArray r;
    for (auto& p : profiles) r.add (p.id);
    for (auto& o : owned()) r.add (o.id);
    return r;
}

juce::String getProfileName (const juce::String& id)
{
    if (auto o = findOwn (id))
        return o->name;

    return find (id).name;
}

bool hasKey (const juce::String& id, juce::CommandID cmd)
{
    const auto list = bindingsOf (id);
    return std::any_of (list.begin(), list.end(), [cmd] (auto& b) { return b.cmd == cmd; });
}

void applyProfile (juce::ApplicationCommandManager& cm, const juce::String& id)
{
    auto* km = cm.getKeyMappings();
    km->clearAllKeyPresses();
    SyncKey::setProfile (id, findOwn (id) != nullptr ? findOwn (id)->base : juce::String());

    for (auto& b : bindingsOf (id))
        km->addKeyPress (b.cmd, b.key);
}

juce::StringArray findClashes (const juce::String& id)
{
    juce::StringArray r;
    const auto list = bindingsOf (id);

    for (size_t i = 0; i < list.size(); ++i)
        for (size_t j = i + 1; j < list.size(); ++j)
            if (list[i].key == list[j].key)
                r.add (list[i].key.getTextDescription());

    return r;
}

juce::String describeProfile (juce::ApplicationCommandManager& cm, const juce::String& id)
{
    juce::String s;
    s << (isOwn (id) ? "Atajos: " : "Atajos estilo ") << getProfileName (id) << "\n\n";

    juce::Array<juce::CommandID> done;

    for (auto& b : bindingsOf (id))
    {
        if (done.contains (b.cmd))
            continue;

        done.add (b.cmd);
        juce::StringArray keys;

        for (auto& k : cm.getKeyMappings()->getKeyPressesAssignedToCommand (b.cmd))
            keys.add (keyText (k));

        s << cm.getNameOfCommand (b.cmd).paddedRight (' ', 34) << keys.joinIntoString ("  /  ") << "\n";
    }

    return s;
}

//==============================================================================
bool isOwn (const juce::String& id)                 { return findOwn (id) != nullptr; }

juce::String createOwn (const juce::String& name, const juce::String& baseId)
{
    auto source = findOwn (baseId);
    Own o { newId(), freeName (name), source != nullptr ? source->base : juce::String (find (baseId).id), bindingsOf (baseId) };
    owned().push_back (o);
    return o.id;
}

void renameOwn (const juce::String& id, const juce::String& name)
{
    if (auto o = findOwn (id); o != nullptr && name.trim().isNotEmpty() && name.trim() != o->name)
    {
        o->name = {};
        o->name = freeName (name);
    }
}

void removeOwn (const juce::String& id)
{
    auto& v = owned();
    v.erase (std::remove_if (v.begin(), v.end(), [&id] (auto& o) { return o.id == id; }), v.end());
}

juce::String keyText (const KP& k)                { return KeyboardLayout::text (k); }

void nameKeys (const juce::PopupMenu& m, juce::ApplicationCommandManager& cm)
{
    for (juce::PopupMenu::MenuItemIterator i (m, true); i.next();)
    {
        auto& item = i.getItem();
        if (item.commandManager == nullptr || item.itemID == 0) continue;
        juce::StringArray keys;
        for (auto& k : cm.getKeyMappings()->getKeyPressesAssignedToCommand (item.itemID)) keys.add (keyText (k));
        item.shortcutKeyDescription = keys.joinIntoString (",  ");
    }
}

juce::Array<KP> keysOf (const juce::String& id, juce::CommandID cmd)
{
    juce::Array<KP> r;
    for (auto& b : bindingsOf (id))
        if (b.cmd == cmd)
            r.add (b.key);
    return r;
}

juce::CommandID commandFor (const juce::String& id, const KP& key)
{
    for (auto& b : bindingsOf (id))
        if (b.key == key)
            return b.cmd;
    return 0;
}

void addKey (const juce::String& id, juce::CommandID cmd, const KP& key)
{
    if (auto o = findOwn (id); o != nullptr && key.isValid())
    {
        auto& k = o->keys;
        k.erase (std::remove_if (k.begin(), k.end(), [&key] (auto& b) { return b.key == key || KeyboardLayout::adapt (b.key) == key; }), k.end());
        k.push_back ({ cmd, bare (key) });
    }
}

void removeKeys (const juce::String& id, juce::CommandID cmd)
{
    if (auto o = findOwn (id))
        o->keys.erase (std::remove_if (o->keys.begin(), o->keys.end(), [cmd] (auto& b) { return b.cmd == cmd; }), o->keys.end());
}

void restoreKeys (const juce::String& id, juce::CommandID cmd)
{
    if (auto o = findOwn (id))
    {
        const auto base = o->base;
        removeKeys (id, cmd);
        for (auto& b : find (base).bindings())
            if (b.cmd == cmd)
                addKey (id, cmd, b.key);
    }
}

static const char* ownKey = "txOwnShortcuts";

void loadOwn (juce::PropertiesFile& settings)
{
    owned().clear();

    if (auto xml = settings.getXmlValue (ownKey))
        for (auto x : xml->getChildIterator())
            if (auto o = fromXml (*x); o && o->id.isNotEmpty())
                owned().push_back (*o);
}

void saveOwn (juce::PropertiesFile& settings)
{
    juce::XmlElement xml ("PROFILES");
    for (auto& o : owned())
        xml.addChildElement (toXml (o).release());

    if (owned().empty())    settings.removeValue (ownKey);
    else                    settings.setValue (ownKey, &xml);

    settings.saveIfNeeded();
}

bool exportOwn (const juce::String& id, const juce::File& f)
{
    auto o = findOwn (id);
    return o != nullptr && toXml (*o)->writeTo (f);
}

juce::String importOwn (const juce::File& f)
{
    auto xml = juce::parseXML (f);
    auto o = xml != nullptr ? fromXml (*xml) : std::nullopt;

    if (! o)
        return {};

    o->id = newId();
    o->name = freeName (o->name);
    owned().push_back (*o);
    return o->id;
}

} // namespace txs::Shortcuts
