#pragma once

#include "AppContext.h"

namespace txs
{

/**
    Mezclador: una tira de canal por pista (entrada, inserts, panorama, fader, medidor,
    R/S/M) y el master con medicion de sonoridad (LUFS) y correlacion.
*/
class MixerView : public juce::Component,
                  private juce::Timer,
                  private juce::ChangeListener
{
public:
    explicit MixerView (AppContext&);
    ~MixerView() override;

    void editChanged();
    void resized() override;
    void paint (juce::Graphics&) override;

    /** Abre el selector de plugins y lo inserta en la posicion indicada. */
    static void showPluginMenu (AppContext&, te::PluginList&, int slot, bool isMaster,
                                std::function<void()> onScanRequested,
                                te::AudioTrack* instrumentTrack = nullptr);

    std::function<void()> onScanPluginsRequested;

private:
    class ChannelStrip;
    class MasterStrip;
    class MonitorStrip;
    class WidthGrip;

    int stripWidth() const;
    void setStripWidth (int);

    void timerCallback() override;
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void rebuildIfNeeded();

    AppContext& ctx;
    juce::Viewport viewport;
    juce::Component stripHolder;
    juce::OwnedArray<ChannelStrip> strips;
    juce::OwnedArray<WidthGrip> grips;          // en el borde derecho de cada canal
    std::unique_ptr<MasterStrip> master;
    std::unique_ptr<MonitorStrip> monitor;
    juce::String signature;
};

} // namespace txs
