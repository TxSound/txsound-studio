#include "SessionTimecode.h"
#include "Video.h"
#include "ui/Text.h"

using tx::T;

namespace txs::SessionTc
{
static const juce::Identifier rateId ("txTcRate"), startId ("txTcStart"), displayId ("txTimeDisplay");

const tc::Rate& rate (const te::Edit& e)
{
    if (auto r = tc::findRate (e.state.getProperty (rateId).toString().toStdString()))
        return *r;
    return tc::defaultRate();
}

std::int64_t startFrame (const te::Edit& e)
{
    // Se guarda la etiqueta (legible en el archivo de sesion); si no vale, 00:00:00:00
    if (auto f = tc::parse (e.state.getProperty (startId).toString().toStdString(), rate (e)))
        return *f;
    return 0;
}

double startSeconds (const te::Edit& e)        { return tc::frameToSeconds (startFrame (e), rate (e)); }
juce::String startText (const te::Edit& e)     { return tc::toString (startFrame (e), rate (e)); }

static void store (te::Edit& e, const tc::Rate& r, std::int64_t start, juce::UndoManager* um)
{
    e.state.setProperty (rateId, juce::String (r.id), um);
    e.state.setProperty (startId, juce::String (tc::toString (start, r)), um);
}

void setup (te::Edit& e, const tc::Rate& r, std::int64_t start)     { store (e, r, start, nullptr); }

std::int64_t frameAt (const te::Edit& e, double t)
{
    const auto& r = rate (e);
    return tc::secondsToFrame (tc::frameToSeconds (startFrame (e), r) + t, r);
}

double timelineOf (const te::Edit& e, std::int64_t absoluteFrame)
{
    const auto& r = rate (e);
    return tc::frameToSeconds (absoluteFrame - startFrame (e), r);
}

juce::String format (const te::Edit& e, double t)
{
    return tc::toString (frameAt (e, t), rate (e));
}

std::optional<double> parse (const te::Edit& e, const juce::String& text, juce::String& error)
{
    const auto& r = rate (e);
    const auto f = tc::parse (text.trim().toStdString(), r);

    if (! f)
    {
        error = T ("«") + text.trim() + T ("» no es un timecode válido a ") + T (r.name)
              + T (". Escribe HH:MM:SS:FF (por ejemplo 00:00:10:00) o solo las cifras (1000 = 10 segundos).");
        return std::nullopt;
    }

    if (*f < startFrame (e))
    {
        error = juce::String (tc::toString (*f, r)) + T (" es anterior al inicio de la sesión (") + startText (e)
              + T ("). Cambia el inicio en Archivo > Timecode de la sesión.");
        return std::nullopt;
    }

    return timelineOf (e, *f);
}

juce::Result change (te::Edit& e, const tc::Rate& newRate, std::int64_t newStart, bool keep)
{
    const double oldStartSec = startSeconds (e);
    const double newStartSec = tc::frameToSeconds (newStart, newRate);
    const auto delta = te::TimeDuration::fromSeconds (oldStartSec - newStartSec);

    juce::Array<te::Clip*> clips;
    for (auto t : te::getClipTracks (e))
        for (auto c : t->getClips())
            clips.add (c);

    if (keep && std::abs (delta.inSeconds()) > 1.0e-9)
    {
        for (auto c : clips)
            if (c->getPosition().getStart().inSeconds() + delta.inSeconds() < -1.0e-9)
                return juce::Result::fail (T ("El clip «") + c->getName() + T ("» quedaría antes del nuevo inicio (")
                                           + juce::String (tc::toString (newStart, newRate)) + T ("). No se ha cambiado nada."));

        e.getUndoManager().beginNewTransaction (T ("Timecode de la sesión"));

        // Primero los que se alejan del inicio, para que ningun clip pise a otro de paso
        std::sort (clips.begin(), clips.end(), [&delta] (te::Clip* a, te::Clip* b)
        {
            return delta.inSeconds() > 0 ? a->getPosition().getStart() > b->getPosition().getStart()
                                         : a->getPosition().getStart() < b->getPosition().getStart();
        });

        for (auto c : clips)
            c->setStart (c->getPosition().getStart() + delta, false, true);

        if (Video::file (e) != juce::File())
            Video::setStart (e, Video::start (e) + delta.inSeconds());

        auto& tr = e.getTransport();
        tr.setPosition (te::TimePosition::fromSeconds (juce::jmax (0.0, tr.getPosition().inSeconds() + delta.inSeconds())));
        const auto loop = tr.getLoopRange();
        if (loop.getLength() > te::TimeDuration() && loop.getStart().inSeconds() + delta.inSeconds() >= 0.0)
            tr.setLoopRange (loop + delta);
    }

    store (e, newRate, newStart, &e.getUndoManager());      // deshacer devuelve clips e inicio a la vez
    return juce::Result::ok();
}

Display display (const te::Edit& e)
{
    const auto s = e.state.getProperty (displayId, "tc").toString();
    return s == "bars" ? Display::bars : s == "min" ? Display::minSec : Display::timecode;
}

void setDisplay (te::Edit& e, Display d)
{
    e.state.setProperty (displayId, d == Display::bars ? "bars" : d == Display::minSec ? "min" : "tc", nullptr);
}

std::optional<double> fileOriginSeconds (const juce::File& f)
{
    // Archivo que falta o no se puede abrir: sin TC (createReaderFor no admite un flujo nulo)
    auto stream = f.existsAsFile() ? f.createInputStream() : nullptr;
    if (stream == nullptr)
        return std::nullopt;

    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatReader> reader (wav.createReaderFor (stream.release(), true));

    if (reader == nullptr || reader->sampleRate <= 0.0)
        return std::nullopt;

    const auto ref = reader->metadataValues.getValue (juce::WavAudioFormat::bwavTimeReference, {});

    if (ref.isEmpty() || ! ref.containsOnly ("0123456789"))
        return std::nullopt;

    return (double) ref.getLargeIntValue() / reader->sampleRate;
}
} // namespace txs::SessionTc

namespace txs::SessionTc
{
AbsoluteClips::AbsoluteClips (te::Edit& e) : state (e.state)
{
    apply (state);
    state.addListener (this);
}

AbsoluteClips::~AbsoluteClips()
{
    state.removeListener (this);
}

void AbsoluteClips::apply (juce::ValueTree v)
{
    if (v.hasType (te::IDs::AUDIOCLIP) && (int) v.getProperty (te::IDs::sync, 0) != (int) te::Clip::syncAbsolute)
        v.setProperty (te::IDs::sync, (int) te::Clip::syncAbsolute, nullptr);

    for (auto child : v)
        apply (child);
}
} // namespace txs::SessionTc
