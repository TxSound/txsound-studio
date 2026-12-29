#include "IdentifyPanel.h"
#include "Notice.h"
#include "ScriptPlanPanel.h"
#include "engine/PieceCopy.h"
#include "engine/SessionTimecode.h"

namespace txs
{
using Identify::Role;
using Identify::Trust;

static const int whenWidth = 96, roleWidth = 170, trustWidth = 64;

IdentifyPanel::IdentifyPanel (AppContext& c, const juce::String& p) : ctx (c), profile (p), session (c.studio.getSessionFile())
{
    list.setModel (this);
    list.setRowHeight (40);
    list.setColour (juce::ListBox::backgroundColourId, juce::Colour (0xff171a1f));
    status.setColour (juce::Label::textColourId, txui::dim);
    status.setJustificationType (juce::Justification::topLeft);
    status.setText (T ("Escucha cada voz en este equipo, sin internet, y la compara con el guion para saber si es Totales, Locución, la versión original o una referencia. "
                       "Nada se borra: pulsa el tipo de un audio para cambiarlo, y su clip cambia de pista."), juce::dontSendNotification);
    go.onClick = [this] { if (listener.isRunning()) listener.cancel(); else start(); };
    script.onClick = [this] { openScript(); };
    mount.onClick = [this] { mountVersions(); };
    listener.onFinish = [this] (juce::Result r, std::vector<Identify::Entry> all)
    {
        stopTimer();
        go.setButtonText (T ("Identificar audios"));
        if (ctx.edit() == nullptr || ctx.studio.getSessionFile() != session) return;
        if (r.failed()) status.setText (r.getErrorMessage(), juce::dontSendNotification);
        else show (std::move (all));
    };

    for (juce::Component* k : { (juce::Component*) &list, (juce::Component*) &status, (juce::Component*) &go, (juce::Component*) &script, (juce::Component*) &mount }) addAndMakeVisible (k);
    for (auto* b : { &go, &script, &mount }) b->setWantsKeyboardFocus (false);
    HelpCatalog::tag (*this, "identify");
    HelpCatalog::tag (list, "identify");
    HelpCatalog::tag (go, "identify");
    HelpCatalog::tag (script, "script.plan");
    HelpCatalog::tag (mount, "pieces.mount");
    setSize (900, 560);
}

IdentifyPanel::~IdentifyPanel()     { listener.onFinish = nullptr; }

void IdentifyPanel::start()
{
    auto* e = ctx.edit();
    if (e == nullptr) return;
    const auto plan = ScriptPlanUi::stored (*e);
    if (! plan) return status.setText (T ("No hay guion en esta sesión. Ábrelo con «Guion…»: sin él no se puede saber qué es cada voz."), juce::dontSendNotification);

    if (const auto r = listener.start (*e, Transcriber::Tools::find (ctx.studio.getEngine()), *plan, WorkProfile::load (profile)); r.failed())
        return status.setText (r.getErrorMessage() + T (" Los audios se quedan repartidos como siempre."), juce::dontSendNotification);

    go.setButtonText (T ("Cancelar"));
    startTimerHz (5);
}

void IdentifyPanel::timerCallback()
{
    status.setText (listener.getStage() + "  " + juce::String (juce::roundToInt (listener.getProgress() * 100.0)) + T (" %\nPuedes seguir trabajando."), juce::dontSendNotification);
}

void IdentifyPanel::show (std::vector<Identify::Entry> all)
{
    auto* e = ctx.edit();
    if (e == nullptr) return;
    entries = std::move (all);
    e->getUndoManager().beginNewTransaction (T ("Identificar audios"));
    const auto problems = Identify::apply (*e, entries, WorkProfile::load (profile));

    int doubts = 0, voices = 0;
    for (auto& x : entries) { voices += x.heard.voice ? 1 : 0; doubts += x.heard.voice && x.decision.trust == Trust::low ? 1 : 0; }
    auto s = juce::String (voices) + T (" voces identificadas de ") + juce::String ((int) entries.size()) + T (" audios. ")
              + (doubts > 0 ? juce::String (doubts) + T (doubts == 1 ? " en duda, en naranja: míralo." : " en duda, en naranja: míralos.") : T ("Ninguna en duda."))
              + T (" Pulsa el tipo de uno para cambiarlo.");
    if (! problems.isEmpty()) s << T ("\nNo se han podido mover: ") << problems.joinIntoString (", ");
    status.setText (s, juce::dontSendNotification);

    // Primero lo dudoso
    std::stable_sort (entries.begin(), entries.end(), [] (auto& a, auto& b)
    {
        auto rank = [] (const Identify::Entry& x) { return ! x.heard.voice ? 3 : (int) x.decision.trust; };
        return rank (a) != rank (b) ? rank (a) < rank (b) : a.heard.start < b.heard.start;
    });
    session.getSiblingFile (T ("Qué es cada audio.txt")).replaceWithText (Identify::report (*e, entries), false, false, "\r\n");
    list.updateContent();
    list.repaint();
}

void IdentifyPanel::setRole (int row, Role role)
{
    auto* e = ctx.edit();
    if (e == nullptr || ctx.studio.getSessionFile() != session || ! juce::isPositiveAndBelow (row, getNumRows())) return;
    e->getUndoManager().beginNewTransaction (T ("Cambiar el tipo de un audio"));
    if (const auto r = Identify::change (*e, entries[(size_t) row], role, WorkProfile::load (profile)); r.failed())
        txs::notice (juce::MessageBoxIconType::WarningIcon, T ("Identificar audios"), r.getErrorMessage());
    list.repaint();
}

void IdentifyPanel::listBoxItemClicked (int row, const juce::MouseEvent& ev)
{
    auto* e = ctx.edit();
    if (e == nullptr || ! juce::isPositiveAndBelow (row, getNumRows())) return;

    if (ev.x >= whenWidth && ev.x < whenWidth + roleWidth)
    {
        juce::PopupMenu m;
        for (auto r : { Role::totales, Role::narration, Role::original, Role::reference, Role::music, Role::effects })
            m.addItem (Identify::nameOf (r), true, entries[(size_t) row].decision.role == r, [sp = juce::Component::SafePointer<IdentifyPanel> (this), row, r] { if (sp != nullptr) sp->setRole (row, r); });
        m.showMenuAsync (juce::PopupMenu::Options().withMousePosition());
        return;
    }

    if (auto* c = te::findClipForID (*e, entries[(size_t) row].clip))
    {
        ctx.selection().selectOnly (c);
        if (! e->getTransport().isPlaying()) e->getTransport().setPosition (c->getPosition().getStart());
    }
}

juce::String IdentifyPanel::getTooltipForRow (int row)     { return juce::isPositiveAndBelow (row, getNumRows()) ? entries[(size_t) row].decision.why : juce::String(); }

void IdentifyPanel::paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected)
{
    auto* e = ctx.edit();
    if (e == nullptr || ! juce::isPositiveAndBelow (row, getNumRows())) return;
    const auto& x = entries[(size_t) row];
    const bool doubt = x.heard.voice && x.decision.trust == Trust::low;
    if (selected) g.fillAll (txui::accent.withAlpha (0.2f));
    if (doubt) { g.setColour (juce::Colour (0xffe08a2c).withAlpha (0.18f)); g.fillRect (0, 0, w, h); }
    auto r = juce::Rectangle<int> (0, 0, w, h).reduced (0, 2);
    g.setFont (juce::FontOptions (13.0f));
    g.setColour (txui::dim);
    g.drawText (SessionTc::format (*e, x.heard.start), r.removeFromLeft (whenWidth).withTrimmedLeft (6), juce::Justification::centredLeft);
    auto role = r.removeFromLeft (roleWidth).reduced (0, 6);
    g.setColour (juce::Colour (0xff2b313a));
    g.fillRoundedRectangle (role.withTrimmedRight (6).toFloat(), 4.0f);
    g.setColour (txui::text);
    g.drawText (Identify::nameOf (x.decision.role) + T (" ▾"), role.withTrimmedLeft (8), juce::Justification::centredLeft);
    g.setColour (doubt ? juce::Colour (0xffe08a2c) : x.decision.trust == Trust::high ? txui::ok : txui::dim);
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
            sp->status.setText (T ("Guion listo. Pulsa «Identificar audios»."), juce::dontSendNotification);
        });
    });
}

void IdentifyPanel::mountVersions()
{
    if (auto* e = ctx.edit()) txs::notice (juce::MessageBoxIconType::InfoIcon, T ("Montar las demás versiones"), PieceCopy::mountWithReport (*e));
}

void IdentifyPanel::resized()
{
    auto r = getLocalBounds().reduced (12);
    status.setBounds (r.removeFromTop (44));
    auto b = r.removeFromBottom (32);
    go.setBounds (b.removeFromRight (170));
    b.removeFromRight (8);
    script.setBounds (b.removeFromRight (110));
    mount.setBounds (b.removeFromLeft (230));
    r.removeFromBottom (8);
    list.setBounds (r);
}

} // namespace txs
