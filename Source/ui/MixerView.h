#pragma once

#include "AppContext.h"

namespace txs
{

/**
    Mezclador: una tira de canal por pista (entrada, inserts, panorama, fader, medidor,
    R/S/M) y el master con medicion de sonoridad (LUFS) y correlacion.
*/
class MixerView : public juce::Component,
                  public juce::DragAndDropContainer,
                  private juce::Timer,
                  private juce::ChangeListener
{
public:
    explicit MixerView (AppContext&);
    ~MixerView() override;

    void editChanged();
    void resized() override;
    void paint (juce::Graphics&) override;

    /** Abre la lista de plugins, con buscador, y pone el elegido en la posicion indicada. «replace»: el que habia, que
        solo se quita al elegir otro. */
    static void showPluginMenu (AppContext&, juce::Component& target, te::PluginList&, int slot, bool isMaster,
                                std::function<void()> onScanRequested,
                                te::AudioTrack* instrumentTrack = nullptr, te::Plugin::Ptr replace = {},
                                std::function<bool (te::Plugin&)> show = {});       // devuelve true si ya lo ensena: no se abre su ventana

    /** Una tira de canal suelta, para el editor de canal. onInsert: al pulsar un insert (true: ya se ve, sin ventana). */
    static std::unique_ptr<juce::Component> createStrip (AppContext&, te::AudioTrack&, std::function<void()> scan, std::function<bool (te::Plugin&)> onInsert);

    /** El campo de comentario debajo de cada canal. Del equipo, no de la sesion. */
    static bool areCommentsShown (AppContext&);
    void showComments (bool);

    std::function<void()> onScanPluginsRequested;
    std::function<void (te::AudioTrack&)> onEditChannel;        // boton «e» de una tira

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
    void followSelection();                     // elegir una pista en Edicion la trae a la vista
    juce::Array<te::EditItemID> lastChosen;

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
