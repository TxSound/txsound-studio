#include "PieceCopy.h"
#include "Routing.h"
#include "Texts.h"
#include "ui/Text.h"

using tx::T;

namespace txs::PieceCopy
{
bool isUsed (te::Edit& e, double start, double end)
{
    for (auto* t : te::getAudioTracks (e))
        for (auto* c : t->getClips())
            if (c->getPosition().getEnd().inSeconds() > start + 0.001 && c->getPosition().getStart().inSeconds() < end - 0.001) return true;
    for (auto& v : Video::clips (e)) if (v.end() > start + 0.001 && v.start() < end - 0.001) return true;
    for (auto& i : Texts::items (e)) if (i.end() > start + 0.001 && i.start() < end - 0.001) return true;
    return false;
}

juce::Result copyTo (te::Edit& e, double start, double end, double to, const juce::String& name, bool cycle)
{
    if (end <= start + 0.001)                   return juce::Result::fail (T ("La pieza no tiene duración."));
    if (to < end - 0.001 && to > start - (end - start) + 0.001) return juce::Result::fail (T ("La copia pisaría a la original."));

    // Las curvas, de todas las pistas (tambien grupos, FX y las que no tienen clips) y antes de tocar nada
    struct Curves { te::Track* track; std::vector<Automation::Copied> copied; };
    std::vector<Curves> curves;
    for (auto* t : te::getAllTracks (e))
        if (auto* a = dynamic_cast<te::AudioTrack*> (t)) curves.push_back ({ a, Automation::copy (*a, start, end) });

    struct Text { double start, length; juce::String text, kind; };
    std::vector<Text> texts;
    for (auto& i : Texts::items (e))
        if (i.start() >= start - 0.001 && i.start() < end - 0.001)
            texts.push_back ({ i.start() - start, juce::jmin (i.length(), end - i.start()), i.text(), i.kind() });

    const Clipboard::Keeper keep;
    ClipOps::Clips clips;
    for (auto* t : te::getAudioTracks (e)) if (Routing::isSourceTrack (*t)) for (auto* c : t->getClips()) clips.add (c);

    // El destino, limpio: tambien donde la pieza no tiene nada
    const te::TimeRange target { te::TimePosition::fromSeconds (to), te::TimePosition::fromSeconds (to + end - start) };
    const bool any = Clipboard::copy (e, clips, Video::clips (e), Clipboard::Span { start, end });
    for (auto* t : te::getAudioTracks (e)) if (Routing::isSourceTrack (*t)) te::deleteRegion (*t, target);
    for (auto& i : Texts::items (e))
    {
        // El que asoma por un borde es de lo de al lado: se recorta, como los clips
        const double a = i.start(), z = i.end(), stop = to + end - start;
        if (z <= to + 0.001 || a >= stop - 0.001) continue;
        if (a < to - 0.1)        Texts::setRange (e, i, a, to - a);
        else if (z > stop + 0.1) Texts::setRange (e, i, stop, z - stop);
        else                     Texts::remove (e, i);
    }

    if (any)
    {
        Clipboard::Pasted made;
        if (const auto r = Clipboard::paste (e, nullptr, to, made); r.failed()) return r;
    }

    for (auto& c : curves) if (auto* a = dynamic_cast<te::AudioTrack*> (c.track)) Automation::paste (*a, c.copied, to, end - start, true);
    for (auto& t : texts) Texts::add (e, to + t.start, t.length, t.text, t.kind);
    if (cycle) Markers::addCycle (e, to, to + end - start, name);
    return juce::Result::ok();
}
} // namespace txs::PieceCopy

namespace txs::PieceCopy
{
static const juce::Identifier secondsId ("txPieceSeconds"), versionId ("txPieceVersion");

te::MarkerClip* addPiece (te::Edit& e, double start, int seconds, int version, const juce::String& note)
{
    auto* m = Markers::addCycle (e, start, start + seconds, juce::String (seconds) + "\" V" + juce::String (version));
    if (m == nullptr) return nullptr;
    auto* um = &e.getUndoManager();
    m->state.setProperty (secondsId, seconds, um);
    m->state.setProperty (versionId, version, um);
    if (note.isNotEmpty()) Markers::setNote (*m, note);
    return m;
}

Mounted mountVersions (te::Edit& e)
{
    struct Slot { double start, end; juce::String name; int version; };
    std::map<int, std::vector<Slot>, std::greater<int>> groups;
    for (auto* m : Markers::getCycles (e))
        if (const int s = m->state[secondsId]; s > 0)
            groups[s].push_back ({ Markers::timeOf (*m), Markers::endOf (*m), m->getName(), (int) m->state[versionId] });

    Mounted r;
    e.getUndoManager().beginNewTransaction (T ("Montar las demás versiones"));

    for (auto& [seconds, slots] : groups)
    {
        std::sort (slots.begin(), slots.end(), [] (auto& a, auto& b) { return a.version < b.version; });
        const auto first = slots.front();
        if (slots.size() < 2 || ! isUsed (e, first.start, first.end)) continue;
        r.any = true;

        for (size_t i = 1; i < slots.size(); ++i)
        {
            auto& s = slots[i];
            if (isUsed (e, s.start, s.end)) { r.skipped.add (s.name); continue; }
            if (const auto done = copyTo (e, first.start, first.end, s.start, s.name, false); done.failed())
            {
                // Pegar deshace el paso entero si falla, tambien las ya copiadas: que no se diga que estan, ni quede una a medias
                e.getUndoManager().undoCurrentTransactionOnly();
                r.copied = 0;
                r.problems.add (s.name + ": " + done.getErrorMessage());
                return r;
            }
            ++r.copied;
        }
    }
    return r;
}

juce::String mountWithReport (te::Edit& e)
{
    const auto r = mountVersions (e);
    if (! r.any) return T ("No hay versiones que montar. Hacen falta los marcadores de cada pieza (los pone «Desde carpeta o zip») y que la primera versión tenga algo.");
    auto s = juce::String (r.copied) + T (r.copied == 1 ? " versión montada copiando la primera." : " versiones montadas copiando la primera.");
    if (! r.skipped.isEmpty())  s << T ("\n\nYa tenían algo y no se han tocado: ") << r.skipped.joinIntoString (", ") << ".";
    if (! r.problems.isEmpty()) s << T ("\n\nNo se han podido montar: ") << r.problems.joinIntoString (", ");
    return s;
}
} // namespace txs::PieceCopy
