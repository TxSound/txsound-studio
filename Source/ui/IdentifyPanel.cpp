#include "IdentifyPanel.h"
#include "DeliveryPanel.h"
#include "engine/Exporter.h"
#include "Notice.h"
#include "ScriptPlanPanel.h"
#include "VersionsPanel.h"
#include "engine/PairUp.h"
#include "engine/ClipFormat.h"
#include "engine/SessionTimecode.h"

namespace txs
{
using Identify::Role;
using Identify::Trust;

static constexpr int playWidth = 34, whenWidth = 96, roleWidth = 170, trustWidth = 64;
static const std::pair<Role, char> roleKeys[] { { Role::totales, 'T' }, { Role::original, 'V' }, { Role::narration, 'L' }, { Role::reference, 'R' }, { Role::music, 'M' }, { Role::effects, 'E' } };

IdentifyPanel::IdentifyPanel (AppContext& c, const juce::String& p) : ctx (c), profile (p), session (c.studio.getSessionFile()), preview (c.studio.getEngine())
{
    list.setModel (this);
    list.setRowHeight (34);
    list.setMultipleSelectionEnabled (true);
    list.setColour (juce::ListBox::backgroundColourId, juce::Colour (0xff171a1f));
    status.setColour (juce::Label::textColourId, txui::dim);
    status.setJustificationType (juce::Justification::topLeft);
    status.setText (T ("Escucha cada voz en este equipo, sin internet, y la compara con el guion para saber si es Totales, Locución, la versión original o una referencia. "
                       "Nada se borra: al cambiar el tipo de un audio, su clip cambia de pista."), juce::dontSendNotification);
    go.onClick = [this] { if (listener.isRunning()) listener.cancel(); else start(); };
    script.onClick = [this] { openScript(); };
    mount.onClick = [this] { mountVersions(); };
    join.onClick = [this] { joinPair(); };
    split.onClick = [this] { separatePair(); };
    ok.onClick = [this]
    {
        const int n = accept();
        status.setText (n == 0 ? T ("Aceptado. No había nada nuevo que aprender.") : T ("Aceptado. El perfil ha aprendido ") + juce::String (n) + T (n == 1 ? " nombre: la próxima vez irá solo a su pista." : " nombres: la próxima vez irán solos a su pista."), juce::dontSendNotification);
    };
    join.setTooltip (T ("Elige dos clips mono que empiecen a la vez: quedan en uno estéreo, el de la pista de arriba a la izquierda."));
    split.setTooltip (T ("Un clip estéreo, en dos mono: el izquierdo y el derecho, cada uno en su pista."));
    ok.setTooltip (T ("Lo que has corregido se guarda en el perfil, por el nombre de cada audio."));
    listener.onFinish = [this] (juce::Result r, std::vector<Identify::Entry> all)
    {
        go.setButtonText (T ("Identificar audios"));
        if (ctx.edit() == nullptr || ctx.studio.getSessionFile() != session) return;
        if (r.failed()) status.setText (r.getErrorMessage(), juce::dontSendNotification);
        else { waiting = std::move (all); showWhenFree(); }
    };

    for (juce::Component* k : { (juce::Component*) &list, (juce::Component*) &status, (juce::Component*) &go, (juce::Component*) &script, (juce::Component*) &mount, (juce::Component*) &join, (juce::Component*) &split, (juce::Component*) &ok }) addAndMakeVisible (k);
    for (auto* b : { &go, &script, &mount, &join, &split, &ok }) b->setWantsKeyboardFocus (false);
    setWantsKeyboardFocus (true);
    HelpCatalog::tag (*this, "identify");
    HelpCatalog::tag (list, "identify");
    HelpCatalog::tag (go, "identify");
    HelpCatalog::tag (script, "script.plan");
    HelpCatalog::tag (mount, "pieces.mount");
    for (auto* b : { &join, &split }) HelpCatalog::tag (*b, "identify.pair");
    HelpCatalog::tag (ok, "identify.accept");
    setSize (900, 560);
    startTimerHz (5);
}

IdentifyPanel::~IdentifyPanel()     { listener.onFinish = nullptr; preview.stop(); Identify::setPending (this, false); }

// Con la entrega abierta, o exportando, no se mueve nada: lo que se entrega es lo que se ve
void IdentifyPanel::showWhenFree()
{
    if (! waiting) return;
    if (! ready()) { waiting.reset(); return Identify::setPending (this, false); }
    if (Exporter::isRunning() || DeliveryPanel::isOpen())
    {
        Identify::setPending (this, true);
        return status.setText (T ("Ya está escuchado. Los audios se repartirán al cerrar la entrega."), juce::dontSendNotification);
    }
    Identify::setPending (this, false);
    show (*std::exchange (waiting, std::nullopt));
}

bool IdentifyPanel::ready() const   { return ctx.edit() != nullptr && ctx.studio.getSessionFile() == session; }
bool IdentifyPanel::isDoubt (const Identify::Entry& x) const    { return x.decision.trust == Trust::low && (x.heard.voice || x.heard.fromAaf); }

void IdentifyPanel::start()
{
    auto* e = ctx.edit();
    if (e == nullptr) return;
    const auto plan = ScriptPlanUi::stored (*e);
    if (! plan) return status.setText (T ("No hay guion en esta sesión. Ábrelo con «Guion…»: sin él no se puede saber qué es cada voz."), juce::dontSendNotification);

    if (const auto r = listener.start (*e, Transcriber::Tools::find (ctx.studio.getEngine()), *plan, WorkProfile::load (profile)); r.failed())
        return status.setText (r.getErrorMessage() + T (" Los audios se quedan repartidos como siempre."), juce::dontSendNotification);

    go.setButtonText (T ("Cancelar"));
}

void IdentifyPanel::timerCallback()
{
    if (waiting) showWhenFree();

    if (listener.isRunning())
        status.setText (listener.getStage() + "  " + juce::String (juce::roundToInt (listener.getProgress() * 100.0)) + T (" %\nPuedes seguir trabajando."), juce::dontSendNotification);

    if (playing >= 0 && ! preview.isPlaying()) { playing = -1; list.repaint(); }
}

void IdentifyPanel::show (std::vector<Identify::Entry> all)
{
    auto* e = ctx.edit();
    if (e == nullptr) return;
    entries = std::move (all);
    touched.clear();
    opened.clear();
    preview.stop();
    playing = -1;
    e->getUndoManager().beginNewTransaction (T ("Identificar audios"));
    const auto known = WorkProfile::load (profile);
    const int kept = Identify::keepTouched (*e, entries, known);
    const auto problems = Identify::apply (*e, entries, known);

    // Primero lo dudoso
    std::stable_sort (entries.begin(), entries.end(), [this] (auto& a, auto& b)
    {
        auto rank = [this] (const Identify::Entry& x) { return isDoubt (x) ? 0 : ! x.heard.voice ? 3 : juce::jmax (1, (int) x.decision.trust); };
        return rank (a) != rank (b) ? rank (a) < rank (b) : a.heard.start < b.heard.start;
    });
    session.getSiblingFile (T ("Qué es cada audio.txt")).replaceWithText (Identify::report (*e, entries), false, false, "\r\n");

    // Las pistas con dudas, ya abiertas
    for (auto& x : entries)
        if (isDoubt (x))
            if (auto* c = te::findClipForID (*e, x.clip); c != nullptr && c->getTrack() != nullptr) opened.insert (c->getTrack()->itemID.getRawID());
    rebuild();
    sayCount();
    if (kept > 0) status.setText (status.getText() + "\n" + juce::String (kept) + T (kept == 1 ? " clip se ha movido o copiado mientras escuchaba: se queda donde está. Míralo tú." : " clips se han movido o copiado mientras escuchaba: se quedan donde están. Míralos tú."), juce::dontSendNotification);
    if (! problems.isEmpty()) status.setText (status.getText() + T ("\nNo se han podido mover: ") + problems.joinIntoString (", "), juce::dontSendNotification);
}

void IdentifyPanel::sayCount()
{
    int doubts = 0, voices = 0;
    for (auto& x : entries) { voices += x.heard.voice ? 1 : 0; doubts += isDoubt (x) ? 1 : 0; }
    status.setText (juce::String (voices) + T (" voces identificadas de ") + juce::String ((int) entries.size()) + T (" audios. ")
                     + (doubts > 0 ? juce::String (doubts) + T (doubts == 1 ? " en duda, en naranja: míralo." : " en duda, en naranja: míralos.") : T ("Ninguna en duda."))
                     + T ("\nElige una o varias filas y pulsa T Totales, V Totales VO, L Locución, R referencia, M Música o E Efectos. Espacio: oírla."), juce::dontSendNotification);
}

void IdentifyPanel::rebuild()
{
    auto* e = ctx.edit();
    rows.clear();
    if (e != nullptr)
    {
        std::map<juce::uint64, std::vector<int>> inside;
        for (int i = 0; i < (int) entries.size(); ++i)
            if (auto* c = te::findClipForID (*e, entries[(size_t) i].clip); c != nullptr && c->getTrack() != nullptr) inside[c->getTrack()->itemID.getRawID()].push_back (i);

        juce::Array<te::AudioTrack*> order;
        for (int round = 0; round < 2; ++round)         // con dudas, arriba
            for (auto* t : te::getAudioTracks (*e))
                if (const auto k = inside.find (t->itemID.getRawID()); k != inside.end())
                    if (std::any_of (k->second.begin(), k->second.end(), [this] (int i) { return isDoubt (entries[(size_t) i]); }) == (round == 0)) order.add (t);

        for (auto* t : order)
        {
            rows.push_back ({ t->itemID, -1 });
            if (opened.count (t->itemID.getRawID())) for (int i : inside[t->itemID.getRawID()]) rows.push_back ({ t->itemID, i });
        }
    }
    list.updateContent();
    list.repaint();
}

std::vector<int> IdentifyPanel::under (const Row& r) const
{
    if (r.entry >= 0) return { r.entry };
    std::vector<int> v;
    if (auto* e = ctx.edit())
        for (int i = 0; i < (int) entries.size(); ++i)
            if (auto* c = te::findClipForID (*e, entries[(size_t) i].clip); c != nullptr && c->getTrack() != nullptr && c->getTrack()->itemID == r.track) v.push_back (i);
    return v;
}

std::vector<int> IdentifyPanel::chosen() const
{
    std::set<int> all;
    const auto s = list.getSelectedRows();
    for (int i = 0; i < s.size(); ++i)
        if (juce::isPositiveAndBelow (s[i], (int) rows.size())) for (int k : under (rows[(size_t) s[i]])) all.insert (k);
    return { all.begin(), all.end() };
}

void IdentifyPanel::toggle (int row)
{
    if (! juce::isPositiveAndBelow (row, (int) rows.size()) || rows[(size_t) row].entry >= 0) return;
    const auto id = rows[(size_t) row].track.getRawID();
    if (! opened.erase (id)) opened.insert (id);
    rebuild();
}

void IdentifyPanel::setRole (int entry, Role role)      { setRoles ({ entry }, role); }

void IdentifyPanel::setRoles (std::vector<int> which, Role role)
{
    auto* e = ctx.edit();
    if (! ready() || which.empty()) return;
    e->getUndoManager().beginNewTransaction (T ("Cambiar el tipo de un audio"));
    const auto p = WorkProfile::load (profile);
    juce::StringArray problems;
    std::set<juce::uint64> clips;

    for (int i : which)
    {
        if (! juce::isPositiveAndBelow (i, (int) entries.size())) continue;
        auto& x = entries[(size_t) i];
        if (const auto r = Identify::change (*e, x, role, p); r.failed()) { problems.add (x.heard.name + ": " + r.getErrorMessage()); continue; }
        touched.insert (i);
        clips.insert (x.clip.getRawID());
        if (auto* c = te::findClipForID (*e, x.clip); c != nullptr && c->getTrack() != nullptr) opened.insert (c->getTrack()->itemID.getRawID());
    }

    rebuild();
    list.deselectAllRows();
    for (int i = 0; i < (int) rows.size(); ++i) if (rows[(size_t) i].entry >= 0 && clips.count (entries[(size_t) rows[(size_t) i].entry].clip.getRawID())) list.selectRow (i, true, false);
    sayCount();
    if (! problems.isEmpty()) txs::notice (juce::MessageBoxIconType::WarningIcon, T ("Identificar audios"), problems.joinIntoString ("\n"));
}

int IdentifyPanel::accept()
{
    auto* e = ctx.edit();
    if (! ready() || touched.empty()) return 0;
    auto p = WorkProfile::load (profile);
    int n = 0;
    for (int i : touched)
        if (auto* c = te::findClipForID (*e, entries[(size_t) i].clip); c != nullptr)
        {
            const auto was = c->state[Aaf::sortedAsId].toString();
            n += p.learn (was.isNotEmpty() ? was : entries[(size_t) i].heard.name, c->state[Aaf::sortedToId].toString()) ? 1 : 0;
        }
    touched.clear();
    if (n > 0)
        if (const auto r = p.saveLearned(); r.failed()) { txs::notice (juce::MessageBoxIconType::WarningIcon, T ("Identificar audios"), r.getErrorMessage()); return 0; }
    return n;
}

void IdentifyPanel::joinPair()
{
    auto* e = ctx.edit();
    if (! ready()) return;
    const auto which = chosen();
    ClipOps::Clips clips, made;
    for (int i : which) if (auto* c = te::findClipForID (*e, entries[(size_t) i].clip)) clips.add (c);
    e->getUndoManager().beginNewTransaction (T ("Unir L y R"));
    const auto r = which.size() == 2 ? PairUp::joinClips (*e, clips, made) : juce::Result::fail (T ("Elige dos clips mono, de dos pistas y a la vez: uno será el izquierdo y otro el derecho."));
    if (r.failed() || made.isEmpty())
    {
        e->getUndoManager().undoCurrentTransactionOnly();
        return txs::notice (juce::MessageBoxIconType::InfoIcon, T ("Unir L y R"), r.failed() ? r.getErrorMessage() : T ("No se han podido unir."));
    }

    auto x = entries[(size_t) which[0]];
    x.clip = made[0]->itemID;
    x.decision.why = T ("Has unido sus dos lados.");
    for (auto i = which.rbegin(); i != which.rend(); ++i) entries.erase (entries.begin() + *i);
    entries.push_back (x);
    touched.clear();
    if (auto* t = made[0]->getTrack()) opened.insert (t->itemID.getRawID());
    rebuild();
}

void IdentifyPanel::separatePair()
{
    auto* e = ctx.edit();
    if (! ready()) return;
    const auto which = chosen();
    auto* c = which.size() == 1 ? te::findClipForID (*e, entries[(size_t) which[0]].clip) : nullptr;
    if (c == nullptr) return txs::notice (juce::MessageBoxIconType::InfoIcon, "Separar", T ("Elige un clip estéreo."));
    ClipOps::Clips made;
    e->getUndoManager().beginNewTransaction (T ("Separar L y R"));
    if (const auto r = PairUp::separate (*e, *c, made); r.failed() || made.size() != 2)
    {
        e->getUndoManager().undoCurrentTransactionOnly();
        return txs::notice (juce::MessageBoxIconType::InfoIcon, "Separar", r.failed() ? r.getErrorMessage() : T ("No se ha podido separar."));
    }
    auto right = entries[(size_t) which[0]];
    entries[(size_t) which[0]].clip = made[0]->itemID;
    right.clip = made[1]->itemID;
    entries.push_back (right);
    for (auto& k : made) if (auto* t = k->getTrack()) opened.insert (t->itemID.getRawID());
    rebuild();
}

void IdentifyPanel::play (int row)
{
    auto* e = ctx.edit();
    if (! ready() || ! juce::isPositiveAndBelow (row, (int) rows.size())) return;
    const auto mine = under (rows[(size_t) row]);
    if (mine.empty()) return;
    int first = mine[0];
    for (int i : mine) if (entries[(size_t) i].heard.start < entries[(size_t) first].heard.start) first = i;
    if (playing == first && preview.isPlaying()) { preview.stop(); playing = -1; return list.repaint(); }
    auto* c = dynamic_cast<te::AudioClipBase*> (te::findClipForID (*e, entries[(size_t) first].clip));
    if (c == nullptr) return;
    if (e->getTransport().isPlaying()) e->getTransport().stop (false, false);
    MediaPiece p;
    p.file = ClipFormat::ownFile (*c);
    p.in = c->getPosition().getOffset().inSeconds();
    p.out = p.in + c->getPosition().getLength().inSeconds();
    p.fadeIn = c->getFadeIn().inSeconds();
    p.fadeOut = c->getFadeOut().inSeconds();
    preview.setPiece (p);
    preview.setLevel (juce::jlimit (-60.0f, 12.0f, c->getGainDB()));
    preview.play();
    playing = first;
    list.repaint();
}

void IdentifyPanel::askRole (int row)
{
    if (! list.isRowSelected (row)) list.selectRow (row);
    const auto which = chosen();
    if (which.empty()) return;
    juce::PopupMenu m;
    m.addSectionHeader (which.size() == 1 ? T ("Este audio es") : juce::String ((int) which.size()) + T (" audios son"));
    for (auto [r, key] : roleKeys)
    {
        juce::PopupMenu::Item i (Identify::nameOf (r));
        i.shortcutKeyDescription = juce::String::charToString (key);
        i.isTicked = std::all_of (which.begin(), which.end(), [this, r = r] (int k) { return entries[(size_t) k].decision.role == r; });
        i.action = [sp = juce::Component::SafePointer<IdentifyPanel> (this), which, r = r] { if (sp != nullptr) sp->setRoles (which, r); };
        m.addItem (std::move (i));
    }
    m.showMenuAsync (juce::PopupMenu::Options().withMousePosition());
}

void IdentifyPanel::listBoxItemClicked (int row, const juce::MouseEvent& ev)
{
    auto* e = ctx.edit();
    if (e == nullptr || ! juce::isPositiveAndBelow (row, (int) rows.size())) return;
    const auto r = rows[(size_t) row];
    if (ev.mods.isPopupMenu()) return askRole (row);
    if (ev.x < playWidth) return play (row);
    if (r.entry < 0) { if (ev.x < playWidth + whenWidth && ! ev.mods.isShiftDown() && ! ev.mods.isCommandDown()) toggle (row); return; }
    if (ev.x >= playWidth + whenWidth && ev.x < playWidth + whenWidth + roleWidth && ! ev.mods.isShiftDown() && ! ev.mods.isCommandDown()) return askRole (row);

    if (auto* c = te::findClipForID (*e, entries[(size_t) r.entry].clip))
    {
        ctx.selection().selectOnly (c);
        if (! e->getTransport().isPlaying()) e->getTransport().setPosition (c->getPosition().getStart());
    }
}

void IdentifyPanel::listBoxItemDoubleClicked (int row, const juce::MouseEvent& ev)     { if (ev.x >= playWidth + whenWidth) toggle (row); }

void IdentifyPanel::selectedRowsChanged (int)
{
    const auto n = chosen().size();
    join.setEnabled (n == 2);
    split.setEnabled (n == 1);
}

bool IdentifyPanel::keyPressed (const juce::KeyPress& k)
{
    if (k.getModifiers().isCommandDown() || k.getModifiers().isAltDown()) return false;
    const int row = list.getLastRowSelected();
    if (k == juce::KeyPress::spaceKey && row >= 0)  { play (row); return true; }
    if (k == juce::KeyPress::returnKey && row >= 0) { toggle (row); return true; }
    const auto c = juce::CharacterFunctions::toUpperCase ((juce::juce_wchar) k.getKeyCode());
    for (auto [r, key] : roleKeys)
        if (c == (juce::juce_wchar) key)
            if (const auto which = chosen(); ! which.empty()) { setRoles (which, r); return true; }
    return false;
}

juce::String IdentifyPanel::getTooltipForRow (int row)
{
    return juce::isPositiveAndBelow (row, (int) rows.size()) && rows[(size_t) row].entry >= 0 ? entries[(size_t) rows[(size_t) row].entry].decision.why : juce::String();
}

void IdentifyPanel::paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected)
{
    auto* e = ctx.edit();
    if (e == nullptr || ! juce::isPositiveAndBelow (row, (int) rows.size())) return;
    const auto& q = rows[(size_t) row];
    const auto orange = juce::Colour (0xffe08a2c);
    const auto mine = under (q);
    int doubts = 0;
    for (int i : mine) doubts += isDoubt (entries[(size_t) i]) ? 1 : 0;

    if (q.entry < 0) g.fillAll (juce::Colour (0xff232830));
    if (doubts > 0)  { g.setColour (orange.withAlpha (q.entry < 0 ? 0.12f : 0.18f)); g.fillRect (0, 0, w, h); }
    if (selected)    { g.setColour (txui::accent.withAlpha (0.25f)); g.fillRect (0, 0, w, h); }

    auto r = juce::Rectangle<int> (0, 0, w, h).reduced (0, 1);
    const bool on = playing >= 0 && std::find (mine.begin(), mine.end(), playing) != mine.end();
    const auto b = r.removeFromLeft (playWidth).toFloat().withSizeKeepingCentre (12.0f, 12.0f);
    g.setColour (on ? txui::ok : txui::dim);
    juce::Path shape;
    if (on) shape.addRectangle (b.reduced (1.0f)); else shape.addTriangle (b.getTopLeft(), b.getBottomLeft(), { b.getRight(), b.getCentreY() });
    g.fillPath (shape);

    if (q.entry < 0)
    {
        auto* t = te::findAudioTrackForID (*e, q.track);
        const bool open = opened.count (q.track.getRawID()) > 0;
        g.setColour (txui::text);
        juce::Path arrow;
        auto a = r.removeFromLeft (20).toFloat().withSizeKeepingCentre (9.0f, 9.0f);
        if (open) arrow.addTriangle (a.getTopLeft(), a.getTopRight(), { a.getCentreX(), a.getBottom() }); else arrow.addTriangle (a.getTopLeft(), a.getBottomLeft(), { a.getRight(), a.getCentreY() });
        g.fillPath (arrow);
        g.setFont (juce::FontOptions (14.0f, juce::Font::bold));
        auto right = r.removeFromRight (230).withTrimmedRight (10);
        g.drawText (t != nullptr ? t->getName() : juce::String(), r.withTrimmedLeft (4), juce::Justification::centredLeft, true);
        g.setFont (juce::FontOptions (13.0f));
        g.setColour (doubts > 0 ? orange : txui::dim);
        g.drawText (juce::String ((int) mine.size()) + (mine.size() == 1 ? " clip" : " clips") + (doubts > 0 ? T (" · ") + juce::String (doubts) + T (" en duda") : juce::String()), right, juce::Justification::centredRight);
        return;
    }

    const auto& x = entries[(size_t) q.entry];
    const bool doubt = doubts > 0;
    g.setFont (juce::FontOptions (13.0f));
    g.setColour (txui::dim);
    g.drawText (SessionTc::format (*e, x.heard.start), r.removeFromLeft (whenWidth).withTrimmedLeft (6), juce::Justification::centredLeft);
    auto role = r.removeFromLeft (roleWidth).reduced (0, 4);
    g.setColour (juce::Colour (0xff2b313a));
    g.fillRoundedRectangle (role.withTrimmedRight (6).toFloat(), 4.0f);
    g.setColour (txui::text);
    g.drawText (Identify::nameOf (x.decision.role) + T (" ▾"), role.withTrimmedLeft (8), juce::Justification::centredLeft);
    g.setColour (doubt ? orange : x.decision.trust == Trust::high ? txui::ok : txui::dim);
    g.drawText (Identify::nameOf (x.decision.trust), r.removeFromLeft (trustWidth), juce::Justification::centred);
    auto top = r.removeFromTop (r.getHeight() / 2);
    g.setColour (txui::text);
    g.drawText (x.heard.name + (x.decision.mute ? T ("  (en Mute)") : juce::String()), top, juce::Justification::centredLeft, true);
    g.setColour (txui::dim);
    g.setFont (juce::FontOptions (12.0f));
    g.drawText (x.decision.why, r, juce::Justification::centredLeft, true);
}

void IdentifyPanel::openScript()
{
    auto chooser = std::make_shared<juce::FileChooser> (T ("El guion"), session.getParentDirectory(), ScriptText::wildcard);
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [sp = juce::Component::SafePointer<IdentifyPanel> (this), chooser] (const juce::FileChooser& fc)
    {
        const auto f = fc.getResult();
        if (sp == nullptr || f == juce::File()) return;
        ScriptPlan::Plan p;
        if (const auto r = ScriptPlanUi::read (f, sp->profile, p); r.failed()) return txs::notice (juce::MessageBoxIconType::WarningIcon, T ("Guion"), r.getErrorMessage());
        ScriptPlanUi::show (sp->ctx, f.getFileName(), sp->profile, p, [sp] (std::optional<ScriptPlan::Plan> r)
        {
            if (sp == nullptr || ! r || sp->ctx.edit() == nullptr || sp->ctx.studio.getSessionFile() != sp->session) return;
            ScriptPlanUi::store (*sp->ctx.edit(), *r);
            PieceCopy::nameVersions (*sp->ctx.edit(), r->names);
            sp->status.setText (T ("Guion listo. Pulsa «Identificar audios»."), juce::dontSendNotification);
        });
    });
}

void IdentifyPanel::mountVersions()
{
    VersionsUi::mount (ctx);
}

void IdentifyPanel::resized()
{
    auto r = getLocalBounds().reduced (12);
    status.setBounds (r.removeFromTop (44));
    auto b = r.removeFromBottom (32);
    go.setBounds (b.removeFromRight (170));
    b.removeFromRight (8);
    script.setBounds (b.removeFromRight (90));
    b.removeFromRight (8);
    ok.setBounds (b.removeFromRight (90).withTrimmedRight (8));
    mount.setBounds (b.removeFromLeft (210));
    b.removeFromLeft (8);
    join.setBounds (b.removeFromLeft (96));
    b.removeFromLeft (8);
    split.setBounds (b.removeFromLeft (84));
    r.removeFromBottom (8);
    list.setBounds (r);
}

} // namespace txs
