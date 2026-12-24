#pragma once

#include "AppContext.h"
#include "engine/OfflineFavourites.h"
#include "engine/SessionGuard.h"

namespace txs
{
/**
    Procesado offline directo (F7): la cadena del clip elegido. Se queda abierta y sigue a la seleccion.

    Los cambios en un plugin se oyen al momento: mientras tanto, la cadena suena en directo dentro del clip. Al soltar, el archivo se
    rehace por detras, y al cerrar la ventana el clip se queda con el.
*/
class OfflinePanel : public juce::Component, private juce::Timer
{
public:
    static void show (AppContext&, const juce::Array<te::AudioClipBase*>&);
    static OfflinePanel* active();

    /** Un favorito sobre esos clips, sin abrir la ventana. */
    static void applyFavourite (AppContext&, const juce::Array<te::AudioClipBase*>&, int bank, int slot, bool replaceAll = false);

    ~OfflinePanel() override;

    void setClips (const juce::Array<te::AudioClipBase*>&);
    int numClips() const                                { return (int) clips.size(); }
    const OfflineChain::Chain& chain() const            { return now; }
    bool isMixed() const                                { return mixed; }       // cada clip lleva una cadena distinta

    void add (OfflineChain::Step);
    void addPlugin (te::Plugin::Ptr);
    void remove (const juce::String& uid);
    void move (const juce::String& uid, int to);
    void setOn (const juce::String& uid, bool);
    void setValue (const juce::String& uid, const juce::String& param, float, bool dragging = false);
    void setMargins (double before, double after);
    void select (const juce::String& uid);
    void openWindow (const juce::String& uid);
    te::Plugin* pluginOf (const juce::String& uid) const;
    void favourite (int bank, int slot, bool replaceAll = false);
    void saveFavourite (int bank, int slot, const juce::String& name);

    void setAutoApply (bool);
    void apply();                                       // sin «Auto aplicar»
    bool hasChanges() const                             { return dirty; }
    void fix();
    void compare (bool original);                       // que suene como estaba
    void loop (bool);
    bool isLive() const                                 { return live != nullptr; }
    void finish();
    juce::String statusText() const                     { return status.getText(); }
    void tick()                                         { timerCallback(); }

    void resized() override;
    void paint (juce::Graphics&) override;

private:
    struct Row;
    struct Controls;
    struct Favourites;
    struct Watch;

    explicit OfflinePanel (AppContext&);
    void timerCallback() override;
    void load();                                        // la cadena de los clips
    void commit();
    void changed (bool commitNow);
    void syncPlugins();                                 // uno abierto por cada paso de plugin
    void readPlugins (bool all);                        // lo que se haya movido en ellos, a la cadena
    void updateLive();
    void leaveLive();
    void release();                                     // la sesion se cierra
    void rebuild();
    void report();
    void showAddMenu();
    void showPlugins();
    void close();
    OfflineChain::Step* find (const juce::String& uid);

    AppContext& ctx;
    std::vector<te::AudioClipBase::Ptr> clips;
    OfflineChain::Chain now;
    bool mixed = false, dirty = false, autoApply = true, comparing = false, finished = false, pending = false;
    juce::String chosen, loaded;                        // loaded: la cadena tal como estaba en el clip, para ver si alguien la cambia
    std::map<juce::String, std::unique_ptr<Watch>> watches;

    std::shared_ptr<OfflineChain::LiveChain> live;
    te::AudioClipBase::Ptr liveClip;
    juce::File beforeLive;
    juce::String liveShape;
    struct { bool on = false, looping = false; te::TimeRange range; } wasLoop;
    SessionGuard guard { [this] { release(); } };

    juce::Label title, status, stepTitle, stepHelp, beforeLabel, afterLabel;
    juce::Viewport list;
    juce::Component rows;
    juce::OwnedArray<Row> items;
    std::unique_ptr<Controls> controls;
    std::unique_ptr<Favourites> favourites;
    juce::Slider before, after;
    juce::TextButton addStep, applyButton, fixButton, playButton, compareButton, clearButton, closeButton;
    juce::ToggleButton automatic;
};
} // namespace txs
