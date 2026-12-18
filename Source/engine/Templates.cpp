#include "Templates.h"
#include "TrackHelpers.h"
#include "SessionTimecode.h"
#include "ui/Text.h"

using tx::T;

namespace txs::Templates
{

static const juce::Identifier loudId ("txLoudnessTarget"), tpId ("txTruePeak"), normId ("txLoudnessNorm"),
                              templateId ("txTemplate");

namespace col
{
    constexpr juce::uint32 voz = 0xff3cc8e6, musica = 0xff9b7be8, fx = 0xfff29a3c,
                           bat = 0xffe5533d, bajo = 0xff52c48a, gtr = 0xffe8c547;
}

const std::vector<Template>& getAll()
{
    static const std::vector<Template> all
    {
        { T ("vacia"), T ("Sesión vacía"),
          T ("Sin pistas. Crea tú las pistas que necesites."),
          {}, 120.0, false, -16.0f, -1.0f, T ("Locución / podcast (-16 LUFS)") },

        { T ("voz"), T ("Voz"),
          T ("Una pista mono para grabar una voz (locución, canción o doblaje) y editarla."),
          { { T ("Voz"), false, col::voz } },
          120.0, false, -16.0f, -1.0f, T ("Locución / podcast (-16 LUFS)") },

        { T ("podcast"), T ("Podcast"),
          T ("Dos locutores en mono y una pista estéreo para la sintonía y la música."),
          { { T ("Locutor 1"), false, col::voz }, { T ("Locutor 2"), false, col::voz },
            { T ("Sintonía"), true, col::musica } },
          120.0, false, -16.0f, -1.0f, T ("Podcast (-16 LUFS)") },

        { T ("banda"), T ("Banda"),
          T ("Grabación de una banda: batería con overheads en estéreo, bajo, guitarras y voz. Con metrónomo."),
          { { T ("Bombo"), false, col::bat }, { T ("Caja"), false, col::bat }, { T ("OH"), true, col::bat },
            { T ("Bajo"), false, col::bajo }, { T ("Guitarra 1"), false, col::gtr }, { T ("Guitarra 2"), false, col::gtr },
            { T ("Voz"), false, col::voz } },
          120.0, true, -14.0f, -1.0f, T ("Música en plataformas (-14 LUFS)"), true },

        { T ("mezcla"), T ("Mezcla musical"),
          T ("Pistas preparadas para importar un multipista y mezclarlo."),
          { { T ("Bombo"), false, col::bat }, { T ("Caja"), false, col::bat }, { T ("OH"), true, col::bat },
            { T ("Bajo"), false, col::bajo }, { T ("Guitarras"), true, col::gtr }, { T ("Teclados"), true, col::musica },
            { T ("Voz"), false, col::voz }, { T ("Coros"), true, col::voz } },
          120.0, false, -14.0f, -1.0f, T ("Música en plataformas (-14 LUFS)"), true },

        { T ("spot"), T ("Spot de TV"),
          T ("Locución, música y efectos para una pieza de emisión, en timecode: coloca cada pieza en su TC. Exporta a -23 LUFS / -1 dBTP (EBU R128)."),
          { { T ("Locución"), false, col::voz }, { T ("Música"), true, col::musica }, { T ("Efectos"), true, col::fx } },
          120.0, false, -23.0f, -1.0f, T ("Emisión TV, EBU R128 (-23 LUFS, -1 dBTP)") },
    };

    return all;
}

const Template* find (const juce::String& id)
{
    for (auto& t : getAll())
        if (t.id == id)
            return &t;

    return nullptr;
}

void apply (te::Edit& edit, const juce::String& id)
{
    auto t = find (id);

    if (t == nullptr)
        t = find ("vacia");

    edit.state.setProperty (templateId, t->id, nullptr);

    if (auto tempo = edit.tempoSequence.getTempo (0))
        tempo->setBpm (t->bpm);

    edit.clickTrackEnabled = t->click;
    edit.clickTrackEmphasiseBars = true;

    // Una sesion nueva de Tracktion trae una pista por defecto: se parte de cero
    for (auto existing : te::getAudioTracks (edit))
        edit.deleteTrack (existing);

    for (auto& def : t->tracks)
        TrackHelpers::addAudioTrack (edit, def.stereo, def.name, juce::Colour (def.colour));

    // Master a 0 dB, como en Pro Tools y Nuendo (Tracktion lo crea a -3 dB)
    if (auto mv = edit.getMasterVolumePlugin())
        mv->setVolumeDb (0.0f);

    setLoudnessTarget (edit, t->loudnessTarget, t->truePeakCeiling, t->loudnessNorm);
    SessionTc::setDisplay (edit, t->barsDisplay ? SessionTc::Display::bars : SessionTc::Display::timecode);
    edit.getUndoManager().clearUndoHistory();
}

float getLoudnessTarget (te::Edit& e)        { return (float) e.state.getProperty (loudId, -16.0f); }
float getTruePeakCeiling (te::Edit& e)       { return (float) e.state.getProperty (tpId, -1.0f); }
juce::String getLoudnessNorm (te::Edit& e)   { return e.state.getProperty (normId, T ("Locución / podcast (-16 LUFS)")).toString(); }

void setLoudnessTarget (te::Edit& e, float lufs, float tp, const juce::String& norm)
{
    e.state.setProperty (loudId, lufs, nullptr);
    e.state.setProperty (tpId, tp, nullptr);
    e.state.setProperty (normId, norm, nullptr);
}

} // namespace txs::Templates
