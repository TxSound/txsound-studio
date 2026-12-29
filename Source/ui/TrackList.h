#pragma once

#include "AppContext.h"
#include "engine/SessionGuard.h"
#include "engine/Folders.h"

namespace txs
{

class EditView;

/**
    Lista de todas las pistas de la sesion, con una marca para verlas u ocultarlas (como la lista de pistas de Pro Tools o la
    pestana Visibilidad de Nuendo). Una pista oculta suena igual: solo deja de verse en Edicion y en Mezcla.
*/
class TrackList : public juce::Component,
                  private juce::ListBoxModel,
                  private juce::Timer
{
public:
    TrackList (EditView&, AppContext&);

    void resized() override;

    /** La abre en un globo que senala a ese componente. */
    static void show (EditView&, AppContext&, juce::Component& target);

private:
    int getNumRows() override                   { return tracks.size(); }
    void paintListBoxItem (int, juce::Graphics&, int w, int h, bool) override;
    void listBoxItemClicked (int, const juce::MouseEvent&) override;
    juce::String getTooltipForRow (int) override;
    void timerCallback() override;
    void refresh();

    juce::Component::SafePointer<EditView> view;
    AppContext& ctx;
    te::Edit* edit = nullptr;
    juce::Array<te::AudioTrack::Ptr> tracks;
    SessionGuard guard { [this] { timerCallback(); } };
    juce::String look;
    juce::ListBox list;
    juce::TextButton all { T ("Mostrar todas") }, only { T ("Solo las elegidas") }, hide { T ("Ocultar las elegidas") };

    static constexpr int rowH = 24, tickW = 30, viewsW = 48;
};

} // namespace txs
