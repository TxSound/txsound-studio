#include "Menus.h"
#include "edu/Shortcuts.h"

namespace txs::Menus
{
namespace
{
using K = Item::Kind;

struct Maker
{
    Menu m;
    explicit Maker (const char* name)                                                        { m.name = T (name); }
    Maker& add (std::initializer_list<juce::CommandID> ids)                                  { for (auto c : ids) m.items.push_back ({ K::command, c, {} }); return *this; }
    Maker& sub (const char* name, std::initializer_list<juce::CommandID> ids)                { for (auto c : ids) m.items.push_back ({ K::command, c, T (name) }); return *this; }
    Maker& line()                                                                            { m.items.push_back ({ K::separator, 0, {} }); return *this; }
    Maker& own (K k)                                                                         { m.items.push_back ({ k, 0, {} }); return *this; }
    operator Menu() const                                                                    { return m; }
};

bool promo = true;
const char* const promoKey = "txMenuPromo";
}

const std::vector<Menu>& all()
{
    static const std::vector<Menu> menus
    {
        Maker ("Archivo")
            .add ({ Cmd::newSession, Cmd::openSession, Cmd::saveSession, Cmd::saveSessionAs, Cmd::saveTemplate, Cmd::closeSession }).own (K::copies).line()
            .sub ("Importar", { Cmd::importAudio, Cmd::importToNewTracks, Cmd::importVideo, Cmd::importAaf })
            .add ({ Cmd::exportMix }).line()
            .add ({ Cmd::sessionTimecode, Cmd::settings }),

        Maker ("Edición")
            .add ({ Cmd::undo, Cmd::redo }).line()
            .add ({ Cmd::copy, Cmd::cut, Cmd::paste, Cmd::duplicate, Cmd::duplicateTimes, Cmd::deleteSelection }).line()
            .sub ("Seleccionar", { Cmd::selectAll, Cmd::selectByTimecode })
            .sub ("Dividir y recortar", { Cmd::split, Cmd::trimStart, Cmd::trimEnd })
            .sub ("Fundidos", { Cmd::fadeIn, Cmd::fadeOut })
            .sub ("Mover", { Cmd::spotClip, Cmd::clipToCursor, Cmd::clipEndToCursor, Cmd::clipToStart, Cmd::clipToEnd, Cmd::nudgeLeft, Cmd::nudgeRight, Cmd::toggleGrid }),

        Maker ("Audio")
            .add ({ Cmd::normalize, Cmd::levelVoice, Cmd::toggleGainLine }).line()
            .add ({ Cmd::declick, Cmd::demouth, Cmd::unrepair }).line()
            .add ({ Cmd::offlineProcess, Cmd::detectSilence, Cmd::syncTakes, Cmd::fitMusic }).line()
            .add ({ Cmd::invertPolarity, Cmd::muteClips }),

        Maker ("Pista")
            .add ({ Cmd::addTracks })
            .sub ("Nueva pista", { Cmd::addMonoTrack, Cmd::addStereoTrack, Cmd::addInstrumentTrack, Cmd::addFxTrack, Cmd::addGroupTrack, Cmd::addFolderTrack, Cmd::addReferenceTrack })
            .line()
            .add ({ Cmd::duplicateTrack, Cmd::duplicateTrackEmpty, Cmd::convertTrack }).line()
            .sub ("Ir a otra pista", { Cmd::trackUp, Cmd::trackDown })
            .sub ("Grupos enlazados", { Cmd::linkTracks, Cmd::toggleGroups })
            .sub ("Ver y ocultar pistas", { Cmd::trackList, Cmd::hideTracks, Cmd::showAllTracks }).line()
            .add ({ Cmd::inputMonitor, Cmd::removePlugins }).line()
            .add ({ Cmd::deleteTrack }),

        Maker ("Mezcla")
            .own (K::trackMode).own (K::allModes)
            .add ({ Cmd::toggleAutoLanes, Cmd::automationFollowsClips, Cmd::suspendAutomation }).line()
            .add ({ Cmd::clearSolos, Cmd::soloFollowsClip }).line()
            .add ({ Cmd::monitorDim, Cmd::monitorMono, Cmd::monitorMute }).line()
            .add ({ Cmd::channelEditor }),

        Maker ("Transporte")
            .add ({ Cmd::playStop, Cmd::record, Cmd::returnToStart, Cmd::gotoTimecode }).line()
            .add ({ Cmd::toggleLoop, Cmd::loopToSelection }).line()
            .sub ("Grabación", { Cmd::recoverLast, Cmd::togglePunch, Cmd::togglePreRoll, Cmd::togglePostRoll, Cmd::toggleClick })
            .sub ("Mover el cursor", { Cmd::cursorLeft, Cmd::cursorRight, Cmd::clipStart, Cmd::clipEnd, Cmd::prevEdge, Cmd::nextEdge })
            .sub ("Marcadores", { Cmd::addMarker, Cmd::addCycleMarker, Cmd::prevMarker, Cmd::nextMarker, Cmd::showMarkers }).line()
            .add ({ Cmd::connect, Cmd::talkback }).own (K::talkbackSettings),

        Maker ("Promo")
            .add ({ Cmd::newFromFolder, Cmd::identifyAudio }).line()
            .add ({ Cmd::copyPiece, Cmd::pastePiece, Cmd::duplicatePiece, Cmd::mountVersions }).line()
            .add ({ Cmd::splitVoice, Cmd::fetchTotales }).line()
            .add ({ Cmd::deliverAll }),

        Maker ("Vídeo")
            .add ({ Cmd::videoTrack, Cmd::videoWindow, Cmd::videoTimecode, Cmd::videoToConnect }).line()
            .add ({ Cmd::textTrack, Cmd::textWindow }),

        Maker ("Ver")
            .add ({ Cmd::toggleMixer, Cmd::mixerWindow, Cmd::toggleComments }).line()
            .sub ("Ventanas", { Cmd::pluginBrowser, Cmd::mediaBrowser, Cmd::midiKeyboard, Cmd::closePluginWindows })
            .own (K::interfaceSize).own (K::helpSize).line()
            .sub ("Zoom", { Cmd::zoomIn, Cmd::zoomOut, Cmd::zoomToFit, Cmd::tracksTaller, Cmd::tracksShorter })
            .sub ("Onda", { Cmd::waveTaller, Cmd::waveShorter, Cmd::waveReset, Cmd::waveRectified })
            .sub ("Contador y regla", { Cmd::displayTimecode, Cmd::displayBars, Cmd::displayMinSec })
            .sub ("Desplazamiento", { Cmd::scrollPage, Cmd::scrollContinuous, Cmd::scrollNone, Cmd::cycleScroll }),

        Maker ("Ayuda")
            .add ({ Cmd::guide }).line()
            .add ({ Cmd::helpShortcuts, Cmd::about })
    };
    return menus;
}

bool isPromoShown()                                         { return promo; }
void load (juce::PropertiesFile& p)                         { promo = p.getBoolValue (promoKey, true); }
void setPromoShown (bool b, juce::PropertiesFile& p)        { promo = b; p.setValue (promoKey, b); }

std::vector<const Menu*> shown()
{
    std::vector<const Menu*> r;
    for (auto& m : all()) if (promo || ! (m == "Promo")) r.push_back (&m);
    return r;
}

static std::pair<const Menu*, const Item*> find (juce::CommandID id)
{
    for (auto& m : all()) for (auto& i : m.items) if (i.kind == K::command && i.id == id) return { &m, &i };
    return {};
}

juce::String menuOf (juce::CommandID id)        { const auto f = find (id); return f.first != nullptr ? f.first->name : juce::String(); }
juce::String subOf (juce::CommandID id)         { const auto f = find (id); return f.second != nullptr ? f.second->sub : juce::String(); }
juce::String routeOf (juce::CommandID id)       { const auto s = subOf (id); return menuOf (id) + (s.isEmpty() ? s : " > " + s); }

void addTo (juce::PopupMenu& to, juce::ApplicationCommandManager& cm, const std::vector<juce::CommandID>& ids)
{
    for (auto* m : shown())
    {
        juce::PopupMenu part;
        juce::StringArray done;
        for (auto& i : m->items)
        {
            if (i.kind != K::command || std::find (ids.begin(), ids.end(), i.id) == ids.end()) continue;
            std::vector<juce::CommandID> together;
            if (i.sub.isNotEmpty()) for (auto& k : m->items) if (k.sub == i.sub && std::find (ids.begin(), ids.end(), k.id) != ids.end()) together.push_back (k.id);
            if (together.size() < 2) { part.addCommandItem (&cm, i.id); continue; }
            if (done.contains (i.sub)) continue;
            done.add (i.sub);
            juce::PopupMenu s;
            for (auto c : together) s.addCommandItem (&cm, c);
            part.addSubMenu (i.sub, s);
        }
        if (part.getNumItems() == 0) continue;
        if (to.getNumItems() > 0) to.addSeparator();
        for (juce::PopupMenu::MenuItemIterator i (part); i.next();) to.addItem (i.getItem());
    }
    Shortcuts::nameKeys (to, cm);
}
}
