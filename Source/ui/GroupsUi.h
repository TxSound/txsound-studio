#pragma once

#include "AppContext.h"
#include "engine/TrackGroups.h"

/** Grupos de pistas enlazadas (0.67) en Edicion y en Mezcla: el menu, la ventana y la etiqueta con su letra. */
namespace txs::GroupsUi
{
/** Pregunta el nombre y que se enlaza. Con «existing», lo cambia. */
void ask (AppContext&, const TrackGroups::Tracks&, int existing = 0);

/** Submenu «Grupos enlazados». clicked: la pista sobre la que se ha hecho clic; tracks: a las que afecta el menu. */
void addToMenu (juce::PopupMenu&, AppContext&, te::AudioTrack& clicked, const TrackGroups::Tracks& tracks);

/** Todos, activados o no. Devuelve lo que hay que decir. */
juce::String toggleAll (te::Edit&);

juce::Colour colourOf (int id);

/** Las letras de los grupos de una pista: de color, activos; en gris, desactivados. Clic: el menu. */
class Chip : public juce::Component, public juce::SettableTooltipClient
{
public:
    Chip (AppContext&, te::AudioTrack&);

    bool update();                              // true: ha cambiado si se ve o no
    static constexpr int width = 26;

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;

private:
    AppContext& ctx;
    te::AudioTrack::Ptr track;
    std::vector<TrackGroups::Group> groups;
    juce::String look { "-" };
};
} // namespace txs::GroupsUi
