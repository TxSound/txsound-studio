#include "TrackActions.h"
#include "Notice.h"
#include "engine/TrackTools.h"

namespace txs::TrackActions
{
static juce::Array<te::AudioTrack::Ptr> held (const Tracks& t)
{
    juce::Array<te::AudioTrack::Ptr> r;
    for (auto* x : t) r.add (x);
    return r;
}

void duplicate (AppContext& ctx, const Tracks& tracks, bool withClips)
{
    auto* e = ctx.edit();
    if (e == nullptr || tracks.isEmpty()) return;
    e->getUndoManager().beginNewTransaction (T (tracks.size() > 1 ? "Duplicar pistas" : "Duplicar pista"));
    juce::StringArray no;
    te::AudioTrack* last = nullptr;
    for (auto* t : tracks)
        if (auto* n = TrackTools::duplicate (*t, withClips)) last = n; else no.add (t->getName());
    if (last != nullptr && ctx.pickTrack != nullptr)
        juce::MessageManager::callAsync ([&ctx, t = te::AudioTrack::Ptr (last), e] { if (ctx.edit() == e && ctx.pickTrack != nullptr) ctx.pickTrack (*t, {}); });
    if (! no.isEmpty())
        txs::notice (juce::MessageBoxIconType::InfoIcon, T ("Duplicar pista"), T ("No se han duplicado: ") + no.joinIntoString (", ") + T (". Las carpetas no se duplican, y hace falta un bus libre para cada pista FX."));
}

void convert (AppContext& ctx, const Tracks& tracks, bool stereo)
{
    auto* e = ctx.edit();
    if (e == nullptr || tracks.isEmpty()) return;
    if (e->getTransport().isRecording())
        return txs::notice (juce::MessageBoxIconType::InfoIcon, T ("Convertir la pista"), T ("Antes hay que parar la grabación."));

    e->getUndoManager().beginNewTransaction (T (stereo ? "Convertir en estéreo" : "Convertir en mono"));
    juce::StringArray say;
    for (auto* t : tracks)
    {
        if (! TrackTools::canConvert (*t) || TrackHelpers::isStereo (*t) == stereo) continue;
        if (const auto r = TrackTools::convert (*t, stereo); r.failed())    say.add (t->getName() + ": " + r.getErrorMessage());
        else if (const auto no = TrackTools::notFor (*t, stereo); ! no.isEmpty())
            say.add (t->getName() + ": " + no.joinIntoString (", ") + T (stereo ? " no admite estéreo y puede sonar solo por un lado." : " no admite mono y puede sonar distinto."));
    }
    if (! say.isEmpty()) txs::notice (juce::MessageBoxIconType::WarningIcon, T ("Convertir la pista"), say.joinIntoString ("\n") + T ("\n\nCon deshacer vuelve a como estaba."));
}

void addToMenu (juce::PopupMenu& m, AppContext& ctx, const Tracks& tracks)
{
    const auto set = held (tracks);
    auto raw = [set] { Tracks r; for (auto& t : set) r.add (t.get()); return r; };
    const bool several = tracks.size() > 1;
    bool dup = false, toStereo = false, toMono = false;
    for (auto* t : tracks)
    {
        dup = dup || TrackTools::canDuplicate (*t);
        if (TrackTools::canConvert (*t)) (TrackHelpers::isStereo (*t) ? toMono : toStereo) = true;
    }
    m.addItem (T (several ? "Duplicar las pistas" : "Duplicar la pista"), dup, false, [&ctx, raw] { duplicate (ctx, raw(), true); });
    m.addItem (T (several ? "Duplicar las pistas sin sus clips" : "Duplicar la pista sin sus clips"), dup, false, [&ctx, raw] { duplicate (ctx, raw(), false); });
    if (toStereo) m.addItem (T ("Convertir en estéreo"), [&ctx, raw] { convert (ctx, raw(), true); });
    if (toMono)   m.addItem (T ("Convertir en mono"), [&ctx, raw] { convert (ctx, raw(), false); });
}
} // namespace txs::TrackActions
