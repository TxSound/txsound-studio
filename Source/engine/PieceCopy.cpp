#include "PieceCopy.h"
#include "Routing.h"
#include "Texts.h"
#include "Identify.h"
#include "Versions.h"
#include "ClipFormat.h"
#include "ClipGain.h"
#include "ui/Text.h"

using tx::T;

namespace txs::PieceCopy
{
bool isUsed (te::Edit& e, double start, double end, const te::AudioTrack* except)
{
    for (auto* t : te::getAudioTracks (e))
        if (t != except) for (auto* c : t->getClips())
            if (c->getPosition().getEnd().inSeconds() > start + 0.001 && c->getPosition().getStart().inSeconds() < end - 0.001) return true;
    for (auto& v : Video::clips (e)) if (v.end() > start + 0.001 && v.start() < end - 0.001) return true;
    for (auto& i : Texts::items (e)) if (i.end() > start + 0.001 && i.start() < end - 0.001) return true;
    return false;
}

juce::Result copyTo (te::Edit& e, double start, double end, double to, const juce::String& name, bool cycle, const te::AudioTrack* except)
{
    if (end <= start + 0.001)                   return juce::Result::fail (T ("La pieza no tiene duración."));
    if (to < end - 0.001 && to > start - (end - start) + 0.001) return juce::Result::fail (T ("La copia pisaría a la original."));

    // Las curvas, de todas las pistas (tambien grupos, FX y las que no tienen clips) y antes de tocar nada
    struct Curves { te::Track* track; std::vector<Automation::Copied> copied; };
    std::vector<Curves> curves;
    for (auto* t : te::getAllTracks (e))
        if (auto* a = dynamic_cast<te::AudioTrack*> (t); a != nullptr && a != except) curves.push_back ({ a, Automation::copy (*a, start, end) });

    struct Text { double start, length; juce::String text, kind; };
    std::vector<Text> texts;
    for (auto& i : Texts::items (e))
        if (i.start() >= start - 0.001 && i.start() < end - 0.001)
            texts.push_back ({ i.start() - start, juce::jmin (i.length(), end - i.start()), i.text(), i.kind() });

    const Clipboard::Keeper keep;
    ClipOps::Clips clips;
    for (auto* t : te::getAudioTracks (e)) if (t != except && Routing::isSourceTrack (*t)) for (auto* c : t->getClips()) clips.add (c);

    // El destino, limpio: tambien donde la pieza no tiene nada
    const te::TimeRange target { te::TimePosition::fromSeconds (to), te::TimePosition::fromSeconds (to + end - start) };
    const bool any = Clipboard::copy (e, clips, Video::clips (e), Clipboard::Span { start, end });
    for (auto* t : te::getAudioTracks (e)) if (t != except && Routing::isSourceTrack (*t)) te::deleteRegion (*t, target);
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
static const juce::Identifier secondsId ("txPieceSeconds"), versionId ("txPieceVersion"), nameId ("txPieceName");

juce::String nameOf (int seconds, int version, const juce::String& name)
{
    if (name.trim().isNotEmpty()) return juce::String (seconds) + " " + name.trim();
    return juce::String (seconds) + (version > 1 ? " V" + juce::String (version) : juce::String());
}

te::MarkerClip* addPiece (te::Edit& e, double start, int seconds, int version, const juce::String& note, const juce::String& name)
{
    auto* m = Markers::addCycle (e, start, start + seconds, nameOf (seconds, version, name));
    if (m == nullptr) return nullptr;
    auto* um = &e.getUndoManager();
    m->state.setProperty (secondsId, seconds, um);
    m->state.setProperty (versionId, version, um);
    if (name.trim().isNotEmpty()) m->state.setProperty (nameId, name.trim(), um);
    if (note.isNotEmpty()) Markers::setNote (*m, note);
    return m;
}

int nameVersions (te::Edit& e, const std::map<int, juce::String>& names)
{
    int n = 0;
    for (auto* m : Markers::getCycles (e))
    {
        const int s = m->state[secondsId], v = juce::jmax (1, (int) m->state[versionId]);
        const auto i = names.find (v);
        if (s <= 0 || i == names.end() || i->second.trim().isEmpty()) continue;
        // El que puso Studio: el de ahora, el de antes («30" V2») o el que ya se le dio
        const auto shown = m->getName();
        if (shown != nameOf (s, v, {}) && shown != juce::String (s) + "\" V" + juce::String (v) && shown != nameOf (s, v, m->state[nameId].toString())) continue;
        const auto wanted = nameOf (s, v, i->second);
        if (shown == wanted) continue;
        m->setName (wanted);
        m->state.setProperty (nameId, i->second.trim(), &e.getUndoManager());
        ++n;
    }
    return n;
}

//==============================================================================
namespace
{
/** La locucion de una pieza y su cierre: el ultimo grupo de clips, con los de antes que digan lo mismo que los cierres. */
struct Ending { te::AudioTrack* track = nullptr; double start = 0.0; };

te::AudioTrack* narrationIn (te::Edit& e, double start, double end)
{
    const auto profile = WorkProfile::load (WorkProfile::general());
    te::AudioTrack* best = nullptr;
    double last = -1.0;
    for (auto* t : te::getAudioTracks (e))
    {
        if (Identify::roleOfTrack (t->getName(), profile) != Identify::Role::narration || Versions::isTrackName (t->getName()) || WorkProfile::isGuide (t->getName())) continue;
        if (const auto g = Versions::groups (*t, start, end); ! g.empty() && g.back().end > last) { last = g.back().end; best = t; }
    }
    return best;
}

juce::String textOf (const Versions::Closing& c, const Heard& heard)
{
    juce::String s;
    for (auto id : c.clips) if (const auto i = heard.said.find (id.getRawID()); i != heard.said.end()) s << (s.isEmpty() ? "" : " ") << i->second;
    return s;
}

Ending endingIn (te::Edit& e, double start, double end, const Heard& heard, const std::vector<Versions::Closing>& closings)
{
    Ending r;
    r.track = narrationIn (e, start, end);
    if (r.track == nullptr) return r;
    const auto groups = Versions::groups (*r.track, start, end);
    size_t k = groups.size() - 1;

    // Un cierre cortado por una respiracion: el trozo de antes es suyo si lo que dice tambien lo dicen los otros cierres
    for (; k > 0 && groups[k].start - groups[k - 1].end < 1.2; --k)
    {
        const auto words = Versions::wordsOf (textOf (groups[k - 1], heard));
        int with = 0, listened = 0;
        for (auto& c : closings)
        {
            const auto said = Versions::wordsOf (textOf (c, heard));
            if (said.isEmpty()) continue;
            ++listened;
            int same = 0;
            for (auto& w : words) same += said.contains (w) ? 1 : 0;
            with += ! words.isEmpty() && same * 10 >= words.size() * 7 ? 1 : 0;
        }
        if (listened == 0 || with * 2 <= listened) break;
    }
    r.start = groups[k].start;
    return r;
}
} // namespace

std::vector<te::EditItemID> toHear (te::Edit& e)
{
    std::vector<te::EditItemID> r;
    int last = 0;
    for (auto& p : Versions::pieces (e))
    {
        if (p.seconds == last) continue;
        last = p.seconds;
        for (auto& c : Versions::closings (e, p.seconds)) r.insert (r.end(), c.clips.begin(), c.clips.end());
    }
    if (r.empty()) return r;
    last = 0;
    for (auto& p : Versions::pieces (e))
    {
        if (p.seconds == last) continue;
        last = p.seconds;
        if (auto* t = narrationIn (e, p.start, p.end))
        {
            const auto g = Versions::groups (*t, p.start, p.end);
            for (size_t k = g.size() > 3 ? g.size() - 3 : 0; k < g.size(); ++k) r.insert (r.end(), g[k].clips.begin(), g[k].clips.end());
        }
    }
    return r;
}

Mounted mountVersions (te::Edit& e, const Heard& heard)
{
    std::map<int, std::vector<Versions::Piece>, std::greater<int>> groups;
    for (auto& p : Versions::pieces (e)) groups[p.seconds].push_back (p);

    Mounted r;
    e.getUndoManager().beginNewTransaction (T ("Montar las demás versiones"));
    auto fail = [&] (const juce::String& why)
    {
        // Pegar deshace el paso entero si falla, tambien las ya copiadas: que no se diga que estan, ni quede una a medias
        e.getUndoManager().undoCurrentTransactionOnly();
        r.copied = r.swapped = 0;
        r.notes.clear();
        r.problems.add (why);
        return r;
    };

    auto* source = Versions::track (e);
    std::vector<Versions::Closing> borrowed;            // los de la duracion mas larga, para las que no tienen
    for (auto& [seconds, slots] : groups) if (borrowed.empty()) borrowed = Versions::closings (e, seconds);
    if (borrowed.empty()) source = nullptr;             // una pista vacia o sin cierres no cambia nada

    for (auto& [seconds, slots] : groups)
    {
        const auto first = slots.front();
        if (slots.size() < 2 || ! isUsed (e, first.start, first.end, source)) continue;
        r.any = true;

        // Que cierre es de cada version, y donde empieza el de la primera
        auto closings = source != nullptr ? Versions::closings (e, seconds) : std::vector<Versions::Closing>();
        if (closings.empty() && source != nullptr)
        {
            closings = borrowed;
            r.notes.add (T ("La pieza de ") + juce::String (seconds) + T (" no tiene cierres propios en la pista de versiones: se han usado los de la más larga."));
        }
        Versions::Match which;
        Ending ending;
        const int count = slots.back().version;
        if (! closings.empty())
        {
            juce::StringArray texts, phrases (heard.phrases);
            for (auto& c : closings) texts.add (textOf (c, heard));
            while (phrases.size() < count) phrases.add ({});
            which = Versions::match (texts, phrases, count);
            for (auto& n : which.notes) r.notes.addIfNotAlreadyThere (juce::String (seconds) + ": " + n);
            r.byOrder = r.byOrder || which.byOrder;
            ending = endingIn (e, first.start, first.end, heard, closings);
            if (ending.track == nullptr) r.notes.add (T ("La primera pieza de ") + juce::String (seconds) + T (" no tiene locución: los cierres no se han puesto."));
        }

        for (size_t i = 1; i < slots.size(); ++i)
        {
            auto& s = slots[i];
            const auto shown = nameOf (s.seconds, s.version, s.name);
            if (isUsed (e, s.start, s.end, source)) { r.skipped.add (shown); continue; }
            if (const auto done = copyTo (e, first.start, first.end, s.start, shown, false, source); done.failed()) return fail (shown + ": " + done.getErrorMessage());
            ++r.copied;
            if (ending.track == nullptr) continue;

            // Fuera el cierre de la primera. Aunque no haya otro: mejor un hueco que una fecha equivocada
            const double at = s.start + ending.start - first.start;
            for (int k = ending.track->getClips().size(); --k >= 0;)
                if (auto* c = ending.track->getClips()[k]; c->getPosition().getStart().inSeconds() > at - 0.001 && c->getPosition().getStart().inSeconds() < s.end) c->removeFromParent();

            const int k = which.closing[(size_t) s.version - 1];
            if (k < 0) { r.notes.add (shown + T (": no hay cierre para esta versión. Se ha quedado sin él.")); continue; }
            const auto& closing = closings[(size_t) k];
            for (auto id : closing.clips)
            {
                auto* c = te::findClipForID (e, id);
                if (c == nullptr) continue;
                auto state = c->state.createCopy();
                e.createNewItemID().writeID (state, nullptr);
                state.setProperty (te::IDs::start, at + c->getPosition().getStart().inSeconds() - closing.start, nullptr);
                state.setProperty (te::IDs::mute, false, nullptr);
                auto* placed = te::insertClipWithState (*ending.track, state);
                if (placed == nullptr) return fail (shown + T (": no se ha podido poner su cierre."));
                if (const auto fit = ClipFormat::fitTo (*placed, *ending.track); fit.failed()) return fail (shown + ": " + fit.getErrorMessage());
            }
            ++r.swapped;
            if (const double over = at + closing.end - closing.start - s.end; over > 0.005)
                r.notes.add (shown + T (": su cierre no cabe. Se pasa ") + juce::String (over, 2) + T (" s del final de la pieza; está entero, colócalo tú."));
        }
    }
    if (r.swapped > 0) ClipGain::makeUnique (e);
    return r;
}

juce::String mountWithReport (te::Edit& e, const Heard& heard)
{
    const auto r = mountVersions (e, heard);
    if (! r.any && r.problems.isEmpty()) return T ("No hay versiones que montar. Hacen falta los marcadores de cada pieza (los pone «Desde carpeta o zip») y que la primera versión tenga algo.");
    auto s = juce::String (r.copied) + T (r.copied == 1 ? " versión montada copiando la primera." : " versiones montadas copiando la primera.");
    if (r.swapped > 0) s << " " << juce::String (r.swapped) + T (r.swapped == 1 ? " lleva ya su cierre." : " llevan ya su cierre.");
    if (r.swapped > 0 && r.byOrder) s << T ("\n\nLos cierres van por su orden en la pista de versiones, sin comprobar lo que dicen: hace falta el guion y la transcripción. Escúchalos.");
    if (! r.notes.isEmpty())    s << "\n\n" << r.notes.joinIntoString ("\n");
    if (! r.skipped.isEmpty())  s << T ("\n\nYa tenían algo y no se han tocado: ") << r.skipped.joinIntoString (", ") << ".";
    if (! r.problems.isEmpty()) s << T ("\n\nNo se han podido montar: ") << r.problems.joinIntoString (", ");
    return s;
}
} // namespace txs::PieceCopy
