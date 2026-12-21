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
        });
        return b;
    }
}

juce::StringArray getProfileIds()               { return { "protools", "cubase" }; }

juce::String getProfileName (const juce::String& id)
{
    return id == "cubase" ? "Cubase / Nuendo" : "Pro Tools";
}

void applyProfile (juce::ApplicationCommandManager& cm, const juce::String& id)
{
    auto* km = cm.getKeyMappings();
    km->clearAllKeyPresses();

    for (auto& b : (id == "cubase" ? cubase() : proTools()))
        km->addKeyPress (b.cmd, b.key);
}

juce::StringArray findClashes (const juce::String& id)
{
    juce::StringArray r;
    const auto list = id == "cubase" ? cubase() : proTools();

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

    for (auto& b : (id == "cubase" ? cubase() : proTools()))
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
