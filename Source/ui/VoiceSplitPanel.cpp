#include "VoiceSplitPanel.h"
#include "MainKey.h"
#include "UiScale.h"
#include "Notice.h"
#include "ScriptPlanPanel.h"
#include "WindowPlace.h"
#include "engine/ClipFormat.h"
#include "engine/Identify.h"
#include "engine/SessionTimecode.h"
#include "engine/TrackHelpers.h"

namespace txs
{
using VoiceSplit::To;
static constexpr int playWidth = 34, whereWidth = 190, whenWidth = 96;
static juce::String splitTitle()    { return T ("Repartir locución grabada"); }

static std::vector<VoiceSplit::Place> firstPieces (te::Edit& e)
{
    std::vector<VoiceSplit::Place> r;
    for (auto& p : Versions::pieces (e))
        if (r.empty() || r.back().seconds != p.seconds) r.push_back ({ p.seconds, p.start, p.end, {} });
    return r;
}

void VoiceSplitPanel::show (AppContext& ctx, te::AudioClipBase* c)
{
    auto* e = ctx.edit();
    if (e == nullptr) return;
    auto no = [] (const juce::String& s) { txs::notice (juce::MessageBoxIconType::InfoIcon, splitTitle(), s); };
    if (c == nullptr)                                               return no (T ("Elige un solo clip: el de la locución entera, con todas las frases y los cierres."));
    if (! SilenceCut::canCut (*c) || std::abs (c->getSpeedRatio() - 1.0) > 1.0e-6)   return no (T ("Ese clip está en bucle, al revés o con la velocidad cambiada: no se puede repartir."));
    const auto plan = ScriptPlanUi::stored (*e);
    if (! plan || plan->textOf (ScriptPlan::Use::narration).isEmpty())  return no (T ("Esta sesión no tiene guion con locución. Cárgalo en Edición > Identificar audios > Guion…"));
    auto places = firstPieces (*e);
    if (places.empty())                                             return no (T ("No hay piezas. Hacen falta los marcadores de cada pieza: los pone «Desde carpeta o zip»."));
    if (! Transcriber::Tools::find (ctx.studio.getEngine()).isValid())  return no (T ("Hace falta la transcripción: instala «Transcripción para TxSound Studio»."));

    auto* panel = new VoiceSplitPanel (ctx, *c, *plan, std::move (places));
    juce::DialogWindow::LaunchOptions o;
    o.content.setOwned (UiScale::fitted (std::unique_ptr<juce::Component> (panel), UiScale::screenFor (juce::TopLevelWindow::getActiveTopLevelWindow())).release());
    o.dialogTitle = splitTitle();
    o.dialogBackgroundColour = juce::Colour (0xff1c2026);
    o.escapeKeyTriggersCloseButton = true;
    o.useNativeTitleBar = true;
    o.resizable = true;
    if (auto* w = o.launchAsync()) { w->setLookAndFeel (&ctx.lnf); WindowPlace::keep (*w, "VoiceSplitPanel"); }
    panel->start();
}

VoiceSplitPanel::VoiceSplitPanel (AppContext& c, te::AudioClipBase& k, ScriptPlan::Plan p, std::vector<VoiceSplit::Place> where)
    : ctx (c), original (k.itemID), plan (std::move (p)), places (std::move (where)), preview (c.studio.getEngine())
{
    list.setModel (this);
    list.setRowHeight (40);
    list.setMultipleSelectionEnabled (true);
    list.setColour (juce::ListBox::backgroundColourId, juce::Colour (0xff171a1f));
    status.setColour (juce::Label::textColourId, txui::dim);
    status.setJustificationType (juce::Justification::topLeft);
    apply.setEnabled (false);
    MainKey::accept (apply);
    apply.onClick = [this]
    {
        const auto r = place();
        const auto text = juce::String (r.placed) + T (r.placed == 1 ? " clip colocado." : " clips colocados.") + T (" El original se queda en su sitio, en Mute. Un solo deshacer lo quita todo.")
                            + (r.problems.isEmpty() ? juce::String() : T ("\n\nNo se han podido poner: ") + r.problems.joinIntoString (", "));
        shut (1);
        txs::notice (juce::MessageBoxIconType::InfoIcon, splitTitle(), text);
    };
    cancel.onClick = [this] { shut (0); };
    listener.onFinish = [this] (juce::Result r, std::vector<Transcriber::Done> done)
    {
        if (closed || listener.wasCancelled()) return;
        if (r.failed()) { stopTimer(); return say (r.getErrorMessage()); }
        if (! done.empty()) words = done.front().words;
        heard = true;
        combine();
    };
    for (juce::Component* x : { (juce::Component*) &list, (juce::Component*) &status, (juce::Component*) &apply, (juce::Component*) &cancel }) addAndMakeVisible (x);
    for (auto* b : { &apply, &cancel }) b->setWantsKeyboardFocus (false);
    HelpCatalog::tag (*this, "voice.split");
    HelpCatalog::tag (list, "voice.split");
    HelpCatalog::tag (apply, "voice.split");
    setWantsKeyboardFocus (true);
    setSize (860, 520);
}

VoiceSplitPanel::~VoiceSplitPanel()     { listener.onFinish = nullptr; preview.stop(); }

te::AudioClipBase* VoiceSplitPanel::clip() const
{
    auto* e = closed ? nullptr : ctx.edit();
    return e != nullptr ? dynamic_cast<te::AudioClipBase*> (te::findClipForID (*e, original)) : nullptr;
}

void VoiceSplitPanel::shut (int result)     { if (auto* w = findParentComponentOfClass<juce::DialogWindow>()) w->exitModalState (result); }
void VoiceSplitPanel::say (const juce::String& s)   { status.setText (s, juce::dontSendNotification); }

void VoiceSplitPanel::Job::run()
{
    auto stop = [this] { return threadShouldExit(); };
    sounding = VoiceSplit::speaking ({ { file, offset, length, offset } }, 0.1, stop);
    for (auto& r : references) spoken.push_back (VoiceSplit::speaking (r, 0.45, stop));
    if (! threadShouldExit()) done = true;
}

void VoiceSplitPanel::start()
{
    auto* k = clip();
    if (k == nullptr) return;
    auto& e = *ctx.edit();
    const auto profile = WorkProfile::load (WorkProfile::general());

    job.file = ClipFormat::ownFile (*k);
    job.offset = k->getPosition().getOffset().inSeconds();
    job.length = k->getPosition().getLength().inSeconds();
    // La de referencia: la pista con ese papel que tenga algo en esa pieza
    for (auto& p : places)
    {
        std::vector<VoiceSplit::Source> best;
        for (auto* t : te::getAudioTracks (e))
            if (Identify::roleOfTrack (t->getName(), profile) == Identify::Role::reference)
                if (auto s = VoiceSplit::sourcesIn (*t, p.start, p.end); s.size() > best.size()) best = std::move (s);
        job.references.push_back (std::move (best));
    }
    job.startThread (juce::Thread::Priority::low);

    const auto lines = plan.textOf (ScriptPlan::Use::narration);
    if (const auto r = listener.start (e, Transcriber::Tools::find (ctx.studio.getEngine()), { { {}, k->getName(), {}, k->itemID } }, ScriptPlan::languageOf (lines.joinIntoString (" ")), lines.joinIntoString (" ").substring (0, 400)); r.failed())
        return say (r.getErrorMessage());
    startTimerHz (5);
}

void VoiceSplitPanel::timerCallback()
{
    if (closed) return shut (0);
    if (! ready)
    {
        if (listener.isRunning()) say (listener.getStage() + "  " + juce::String (juce::roundToInt (listener.getProgress() * 100.0)) + T (" %\nPuedes seguir trabajando."));
        combine();
    }
    if (playing >= 0 && ! preview.isPlaying()) { playing = -1; list.repaint(); }
}

void VoiceSplitPanel::combine()
{
    if (ready || ! heard || ! job.done) return;
    // Las palabras cuentan desde el principio del clip; los trozos, desde el del archivo
    for (auto& w : words) { w.start += job.offset; w.end += job.offset; }
    for (size_t i = 0; i < places.size() && i < job.spoken.size(); ++i) places[i].reference = job.spoken[i];
    propose (job.sounding, words);
}

void VoiceSplitPanel::propose (const std::vector<Speech::Segment>& sounding, const std::vector<ScriptText::Word>& said)
{
    ready = true;
    auto p = VoiceSplit::propose (sounding, said, plan, places);
    parts = std::move (p.parts);
    rows = std::move (p.rows);
    int used = 0, doubts = 0;
    for (auto& r : rows) { used += r.to != To::nowhere ? 1 : 0; doubts += r.to != To::nowhere && ! r.sure ? 1 : 0; }
    say (parts.empty() ? T ("En ese clip no se oye ninguna voz.")
                       : juce::String ((int) parts.size()) + T (parts.size() == 1 ? " trozo; " : " trozos; ") + juce::String (used) + T (used == 1 ? " sitio propuesto" : " sitios propuestos")
                         + (doubts > 0 ? T (", ") + juce::String (doubts) + T (doubts == 1 ? " por revisar, en naranja." : " por revisar, en naranja.") : juce::String ("."))
                         + T ("\nEspacio o ▶: oírlo. Para cambiar a dónde va, pulsa en su destino. Al colocar, el original se queda en Mute."));
    apply.setEnabled (used > 0);
    list.updateContent();
    list.repaint();
}

VoiceSplit::Applied VoiceSplitPanel::place()
{
    auto* k = clip();
    if (k == nullptr) return {};
    auto& e = *ctx.edit();
    preview.stop();
    const auto profile = WorkProfile::load (WorkProfile::general());
    e.getUndoManager().beginNewTransaction (splitTitle());

    te::AudioTrack* narration = nullptr;
    for (auto* t : te::getAudioTracks (e))
        if (narration == nullptr && Identify::roleOfTrack (t->getName(), profile) == Identify::Role::narration && ! Versions::isTrackName (t->getName()) && ! WorkProfile::isGuide (t->getName())
             && t != k->getTrack()) narration = t;
    const bool stereo = te::findClipForID (e, original) != nullptr && k->getTrack() != nullptr && TrackHelpers::isStereo (*dynamic_cast<te::AudioTrack*> (k->getTrack()));
    if (narration == nullptr) narration = TrackHelpers::addAudioTrack (e, stereo, Identify::trackFor (Identify::Role::narration, profile));

    auto* closings = Versions::track (e);
    if (closings == nullptr && std::any_of (rows.begin(), rows.end(), [] (auto& r) { return r.to == To::versions; }))
    {
        // Callada: es de donde se cogen los cierres, y si sonara iria encima de la primera pieza
        closings = TrackHelpers::addAudioTrack (e, stereo, T ("Loc versiones"), narration != nullptr ? narration->getColour() : juce::Colour());
        if (closings != nullptr) closings->setMute (true);
    }
    if (narration == nullptr) return {};
    auto r = VoiceSplit::apply (e, *k, parts, rows, *narration, closings != nullptr ? *closings : *narration);
    if (r.placed == 0) e.getUndoManager().undoCurrentTransactionOnly();
    return r;
}

void VoiceSplitPanel::setTo (To to, int seconds)
{
    const auto chosen = list.getSelectedRows();
    for (int i = 0; i < chosen.size(); ++i)
    {
        if (! juce::isPositiveAndBelow (chosen[i], getNumRows())) continue;
        auto& r = rows[(size_t) chosen[i]];
        const auto where = std::find_if (places.begin(), places.end(), [seconds] (auto& p) { return p.seconds == seconds; });
        if (to != To::nowhere && where != places.end() && (r.to != to || r.seconds != seconds))
        {
            // Detras de lo que ya va a ese sitio
            double at = where->start;
            for (auto& x : rows)
                if (&x != &r && x.to == to && x.seconds == seconds && ! x.parts.empty())
                    at = juce::jmax (at, x.at + parts[(size_t) x.parts.back()].end - parts[(size_t) x.parts.front()].start + (to == To::versions ? 0.5 : 0.1));
            r.at = at;
            r.seconds = seconds;
        }
        r.to = to;
        r.sure = true;
        r.why = T ("lo has elegido tú");
    }
    apply.setEnabled (std::any_of (rows.begin(), rows.end(), [] (auto& r) { return r.to != To::nowhere; }));
    list.repaint();
}

void VoiceSplitPanel::ask (int row)
{
    if (! list.isRowSelected (row)) list.selectRow (row);
    juce::PopupMenu m;
    juce::Component::SafePointer<VoiceSplitPanel> self (this);
    auto add = [&] (const juce::String& s, To to, int seconds) { m.addItem (s, [self, to, seconds] { if (self != nullptr) self->setTo (to, seconds); }); };
    for (auto& p : places) add (T ("Locución, en la pieza de ") + juce::String (p.seconds), To::piece, p.seconds);
    if (! places.empty()) add (T ("Cierre, en la pista de versiones"), To::versions, places.front().seconds);
    add (T ("No se usa"), To::nowhere, 0);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (list).withMousePosition().withDeletionCheck (*this));
}

void VoiceSplitPanel::listen (int row)
{
    auto* k = clip();
    if (k == nullptr || ! juce::isPositiveAndBelow (row, getNumRows())) return;
    if (playing == row && preview.isPlaying()) { preview.stop(); playing = -1; return list.repaint(); }
    auto& t = ctx.edit()->getTransport();
    if (t.isPlaying()) t.stop (false, false);
    const auto& r = rows[(size_t) row];
    MediaPiece p;
    p.file = ClipFormat::ownFile (*k);
    p.in = parts[(size_t) r.parts.front()].start;
    p.out = parts[(size_t) r.parts.back()].end;
    preview.setPiece (p);
    preview.setLevel (k->getGainDB());
    preview.play();
    playing = row;
    list.repaint();
}

void VoiceSplitPanel::listBoxItemClicked (int row, const juce::MouseEvent& m)
{
    if (m.x < playWidth)                                    listen (row);
    else if (m.x < playWidth + whereWidth || m.mods.isPopupMenu())  ask (row);
}

bool VoiceSplitPanel::keyPressed (const juce::KeyPress& k)
{
    if (k == juce::KeyPress::spaceKey) { listen (list.getSelectedRow()); return true; }
    return false;
}

void VoiceSplitPanel::paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected)
{
    if (! juce::isPositiveAndBelow (row, getNumRows())) return;
    const auto& x = rows[(size_t) row];
    if (selected) g.fillAll (txui::accent.withAlpha (0.25f));
    auto r = juce::Rectangle<int> (0, 0, w, h);
    g.setFont (juce::FontOptions (13.0f));
    g.setColour (row == playing ? txui::ok : txui::dim);
    g.drawText (juce::String::fromUTF8 (row == playing ? "■" : "▶"), r.removeFromLeft (playWidth), juce::Justification::centred);
    auto where = r.removeFromLeft (whereWidth).reduced (0, 8);
    g.setColour (juce::Colour (0xff2b313a));
    g.fillRoundedRectangle (where.withTrimmedRight (6).toFloat(), 4.0f);
    g.setColour (x.to == To::nowhere ? txui::dim : x.sure ? txui::text : txui::warm);
    g.drawText ((x.to == To::piece ? T ("Locución ") + juce::String (x.seconds) : x.to == To::versions ? T ("Cierre versión ") + juce::String (juce::jmax (1, x.version)) : T ("No se usa")) + T (" ▾"),
                where.withTrimmedLeft (8), juce::Justification::centredLeft);
    g.setColour (txui::dim);
    auto* e = closed ? nullptr : ctx.edit();
    g.drawText (x.to == To::nowhere || e == nullptr ? juce::String ("-") : SessionTc::format (*e, x.at), r.removeFromLeft (whenWidth), juce::Justification::centredLeft);
    auto top = r.removeFromTop (r.getHeight() / 2);
    g.setColour (x.to == To::nowhere ? txui::dim : txui::text);
    g.drawText (x.line.isNotEmpty() ? x.line : x.heard, top, juce::Justification::centredLeft, true);
    g.setColour (x.sure ? txui::dim : txui::warm);
    g.setFont (juce::FontOptions (12.0f));
    g.drawText (x.why + (x.heard.isNotEmpty() ? T (" · se oye: ") + x.heard : juce::String()), r, juce::Justification::centredLeft, true);
}

void VoiceSplitPanel::resized()
{
    auto r = getLocalBounds().reduced (14);
    status.setBounds (r.removeFromTop (42));
    r.removeFromTop (4);
    auto b = r.removeFromBottom (32);
    apply.setBounds (b.removeFromRight (130));
    b.removeFromRight (8);
    cancel.setBounds (b.removeFromRight (100));
    r.removeFromBottom (8);
    list.setBounds (r);
}
} // namespace txs
