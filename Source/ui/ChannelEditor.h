#pragma once

#include "AppContext.h"
#include "engine/SessionGuard.h"

namespace txs
{

/**
    Editor de canal: una pista entera a la vista. A la izquierda, su tira de la mesa (inserts, envios, pan y fader); en el
    centro, el insert elegido, sin abrir su ventana si es un basico de Studio. Las pestanas de arriba son sus inserts, en orden.
*/
class ChannelEditor : public juce::Component,
                      private juce::Timer
{
public:
    explicit ChannelEditor (AppContext&);
    ~ChannelEditor() override;

    void setTrack (te::AudioTrack*);
    te::AudioTrack* getTrack() const                { return track.get(); }
    te::Plugin* getPlugin() const                   { return plugin.get(); }

    /** Ensena un insert de la pista (nullptr: la eleccion de basicos). */
    void showPlugin (te::Plugin*);
    void addBasic (const char* type);

    std::function<void()> onTrackChange, onScanPluginsRequested;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    struct Starter;
    struct External;

    void timerCallback() override;
    void step (int direction);
    void fillTracks();
    void insertMenu (te::Plugin&);
    void openPicker (juce::Component& from);

    AppContext& ctx;
    te::AudioTrack::Ptr track;
    te::Plugin::Ptr plugin;
    std::unique_ptr<juce::Component> strip, body;
    juce::ComboBox tracks;
    juce::Array<te::EditItemID> trackIds;
    juce::TextButton previous, next, add, key;
    juce::OwnedArray<juce::Button> tabs;
    juce::Rectangle<int> centre;
    juce::String tabsNow, tracksNow;
    SessionGuard guard { [this] { setTrack (nullptr); } };
};

} // namespace txs
