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
    bool withHours = true;
    auto f = tc::parse (text.trim().toStdString(), r, &withHours);

    if (! f)
    {
        error = T ("«") + text.trim() + T ("» no es un timecode válido a ") + T (r.name)
              + T (". Escribe HH:MM:SS:FF (por ejemplo 00:00:10:00), minutos y segundos (1:30) o solo las cifras (1000 = 10 segundos).");
        return std::nullopt;
    }

    // Sin hora escrita y antes del inicio: la hora a la que empieza la sesion. Si aun queda antes, la siguiente, pero
    // solo si esta cerca: en una sesion que empieza en 09:59:50:00, "0:05" es 10:00:05:00
    if (! withHours && *f < startFrame (e))
    {
        const auto label = tc::toString (*f, r);
        const int hour = juce::String (tc::toString (startFrame (e), r)).substring (0, 2).getIntValue();
        auto field = [&label] (int i) { return juce::String (label).substring (i * 3, i * 3 + 2).getIntValue(); };

        const auto inHour = [&] (int h) { return tc::fromFields (h, field (1), field (2), field (3), r); };
        f = inHour (hour);

        if (*f < startFrame (e) && hour < 23 && inHour (hour + 1) - startFrame (e) < (std::int64_t) 1800 * r.nominal)
            f = inHour (hour + 1);
    }

    if (*f < startFrame (e))
    {
        error = juce::String (tc::toString (*f, r)) + T (" es anterior al inicio de la sesión (") + startText (e)
              + T ("). Cambia el inicio en Archivo > Timecode de la sesión.");
        return std::nullopt;
    }

    return timelineOf (e, *f);
}

std::optional<double> parseMinSec (const juce::String& text, juce::String& error)
{
    const auto parts = juce::StringArray::fromTokens (text.trim().replaceCharacter (',', '.'), ":", {});
    double t = 0.0;
    bool ok = parts.size() >= 1 && parts.size() <= 3;

    for (int i = 0; ok && i < parts.size(); ++i)
    {
        const auto& p = parts[i];
        const bool last = i == parts.size() - 1;
        ok = p.isNotEmpty() && p.containsOnly (last ? "0123456789." : "0123456789") && p.indexOfChar ('.') == p.lastIndexOfChar ('.') && p != "."
              && (i == 0 || p.getDoubleValue() < 60.0);
        t = t * 60.0 + p.getDoubleValue();
    }

    if (ok && t < 24.0 * 3600.0)
        return t;

    error = T ("«") + text.trim() + T ("» no es un tiempo válido. Escribe minutos y segundos (1:30 o 1:30,5) o solo segundos (90).");
    return std::nullopt;
}

static const juce::Identifier firstBarId ("txFirstBar");
int firstBar (const te::Edit& e)            { return juce::jlimit (1, 9999, (int) e.state.getProperty (firstBarId, 1)); }
void setFirstBar (te::Edit& e, int bar)
{
    if (bar <= 1) e.state.removeProperty (firstBarId, nullptr); else e.state.setProperty (firstBarId, juce::jmin (bar, 9999), nullptr);
}

std::optional<double> parseBars (const te::Edit& e, const juce::String& text, juce::String& error)
{
    juce::StringArray parts;
    parts.addTokens (text.trim(), ".,|: ", {});
    parts.removeEmptyStrings();
    bool ok = parts.size() >= 1 && parts.size() <= 3;
    for (auto& p : parts) ok = ok && p.length() <= 5 && p.containsOnly ("0123456789");

    if (ok)
    {
        const int bar = parts[0].getIntValue(), beat = parts.size() > 1 ? parts[1].getIntValue() : 1, ticks = parts[2].getIntValue();

        if (bar >= firstBar (e) && beat >= 1 && ticks < 960)
        {
            const auto start = e.tempoSequence.toTime (te::tempo::BarsAndBeats { bar - firstBar (e), {} });
            const int beats = e.tempoSequence.getTimeSigAt (start).numerator;

            if (beat > beats)
            {
                error = T ("El compás ") + juce::String (bar) + T (" tiene ") + juce::String (beats) + T (" tiempos: no hay un tiempo ") + juce::String (beat) + ".";
                return std::nullopt;
            }

            if (const double t = e.tempoSequence.toTime (te::tempo::BarsAndBeats { bar - firstBar (e), te::BeatDuration::fromBeats (beat - 1 + ticks / 960.0) }).inSeconds(); t < 24.0 * 3600.0)
                return juce::jmax (0.0, t);
        }
    }

    if (ok && parts[0].getIntValue() < firstBar (e)) { error = T ("La sesión empieza en el compás ") + juce::String (firstBar (e)) + "."; return std::nullopt; }
    error = T ("«") + text.trim() + T ("» no es un compás válido. Escribe el compás (17), el compás y el tiempo (17.3) o también la fracción, de 0 a 959 (17.3.480).");
    return std::nullopt;
}

juce::String formatAs (const te::Edit& e, double t, Display d)
{
    if (d == Display::timecode) return format (e, t);

    if (d == Display::minSec)
    {
        const auto ms = juce::roundToInt (std::abs (t) * 1000.0);
        return (t < 0 ? "-" : "") + juce::String::formatted ("%d:%02d.%03d", ms / 60000, (ms / 1000) % 60, ms % 1000);
    }

    // Primero se redondea a la fraccion: 3 | 4 | 959,9 es el 1 del compas siguiente
    const auto beat = te::BeatPosition::fromBeats (std::round (e.tempoSequence.toBeats (te::TimePosition::fromSeconds (t)).inBeats() * 960.0) / 960.0);
    const auto bb = e.tempoSequence.toBarsAndBeats (e.tempoSequence.toTime (beat) + te::TimeDuration::fromSeconds (1.0e-7));
    return juce::String::formatted ("%d | %d | %03d", bb.bars + firstBar (e), bb.getWholeBeats() + 1, juce::jlimit (0, 959, juce::roundToInt (bb.getFractionalBeats().inBeats() * 960.0)));
}

std::optional<double> parseAs (const te::Edit& e, const juce::String& text, juce::String& error, Display d)
{
    return d == Display::bars ? parseBars (e, text, error) : d == Display::minSec ? parseMinSec (text, error) : parse (e, text, error);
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

        for (auto& v : Video::clips (e))
            Video::setStart (e, v, v.start() + delta.inSeconds());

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
