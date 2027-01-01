#include "VoiceLevelPanel.h"
#include "Notice.h"
#include "MainKey.h"
#include "WindowPlace.h"
#include "engine/Normalize.h"
#include "engine/UserPresets.h"
#include "UiScale.h"

namespace txs
{

static VoiceLevelPanel* current = nullptr;
static const char* const undoName = "Nivelar voz";

struct VoiceLevelPanel::Job
{
    std::atomic<bool> cancel { false }, done { false };
    std::vector<std::optional<VoiceLevel::Audio>> audio;
};

namespace
{
    struct Window : juce::DialogWindow
    {
        Window (juce::LookAndFeel& l) : DialogWindow (T ("Nivelar voz"), juce::Colour (0xff1b1e23), true)
        {
            setLookAndFeel (&l);
            setUsingNativeTitleBar (true);
        }

        ~Window() override                          { setLookAndFeel (nullptr); }

        void closeButtonPressed() override
        {
            if (auto p = VoiceLevelPanel::active())
                p->finish (false);
        }
    };
}

VoiceLevelPanel* VoiceLevelPanel::active()          { return current; }

void VoiceLevelPanel::show (AppContext& c, const juce::Array<te::AudioClipBase*>& clips, double from, double to, std::function<void()> onChange)
{
    if (current != nullptr)
        current->finish (false);

    if (clips.isEmpty() || c.edit() == nullptr)
        return;

    auto w = new Window (c.lnf);
    auto p = new VoiceLevelPanel (c, clips, from, to, std::move (onChange));
    w->setContentOwned (UiScale::fitted (std::unique_ptr<juce::Component> (p), UiScale::screenFor (juce::TopLevelWindow::getActiveTopLevelWindow())).release(), true);
    w->centreWithSize (w->getWidth(), w->getHeight());
    w->setVisible (true);
    WindowPlace::keep (*w, "VoiceLevelPanel");
}

VoiceLevelPanel::VoiceLevelPanel (AppContext& c, const juce::Array<te::AudioClipBase*>& clips, double from, double to, std::function<void()> f)
    : ctx (c), onChange (std::move (f)), edit (c.edit())
{
    current = this;
    settings = VoiceLevel::load (ctx.studio.getEngine().getPropertyStorage().getPropertiesFile());
    job = std::make_shared<Job>();
    std::vector<std::tuple<juce::File, double, double>> pieces;

    for (auto clip : clips)
    {
        const auto pos = clip->getPosition();
        const double a = juce::jmax (from, pos.getStart().inSeconds()), b = juce::jmin (to, pos.getEnd().inSeconds());

        if (b - a < 0.05)
            continue;

        VoiceLevel::Item item;
        item.clipGain = clip->getGainDB();
        item.line = ClipGain::ranges (*clip);
        item.whole = a - pos.getStart().inSeconds() < 0.001 && pos.getEnd().inSeconds() - b < 0.001;
        targets.push_back ({ clip, item });
        pieces.push_back ({ clip->getOriginalFile(), ClipGain::toSource (*clip, a), ClipGain::toSource (*clip, b) });
    }

    pool.addJob ([j = job, pieces]
    {
        for (auto& [file, a, b] : pieces)
            j->audio.push_back (VoiceLevel::analyse (file, a, b, [&j] { return j->cancel.load(); }));

        j->done = true;
    });

    auto label = [this] (juce::Label& l, const juce::String& text)
    {
        l.setText (text, juce::dontSendNotification);
        addAndMakeVisible (l);
    };
    label (treatmentLabel, "Preajuste");
    label (note, {});
    note.setColour (juce::Label::textColourId, txui::dim);
    note.setFont (juce::FontOptions (12.0f));
    treatment.onChange = [this] { if (! loading) choosePreset (treatment.getText()); };
    presetMenu.setButtonText (juce::String::charToString (0x25be));
    presetMenu.setTooltip (T ("Guardar o borrar preajustes propios"));
    presetMenu.onClick = [this] { showPresetMenu(); };
    automatic.setButtonText (T ("Automático: elegir por mí cuánto igualar"));
    automatic.onClick = [this] { changed(); };
    label (presetLabel, "Objetivo");
    label (targetLabel, T ("Sonoridad integrada"));
    label (uniformLabel, "Uniformidad");
    label (upLabel, T ("Subida máxima"));
    label (downLabel, T ("Bajada máxima"));
    label (thresholdLabel, T ("No subir por debajo de"));
    label (rampLabel, "Rampa entre puntos");
    label (breathLabel, "Respiraciones");
    label (breathDbLabel, "Bajarlas");
    label (status, T ("Analizando la voz…"));
    label (hint, T ("En el clip, las respiraciones salen en violeta: clic en una para dejarla o volver a tratarla; Alt + arrastrar para marcar otra."));
    hint.setColour (juce::Label::textColourId, txui::dim);
    hint.setFont (juce::FontOptions (12.0f));
    for (auto* l : { &status, &hint }) l->setJustificationType (juce::Justification::topLeft);

    preset.addItem (T ("Promo (−23 LUFS)"), 1);
    preset.addItem (T ("Cuña (−18 LUFS)"), 2);
    preset.addItem ("Valor libre", 3);
    preset.onChange = [this]
    {
        if (preset.getSelectedId() == 1) target.setValue (-23.0);
        if (preset.getSelectedId() == 2) target.setValue (-18.0);
    };
    breaths.addItem ("Dejarlas, sin subirlas", 1);
    breaths.addItem ("Bajarlas", 2);
    breaths.addItem ("Silenciarlas", 3);
    breaths.onChange = [this] { changed(); };

    auto slider = [this] (juce::Slider& s, double a, double b, double step, const char* unit)
    {
        s.setSliderStyle (juce::Slider::LinearHorizontal);
        s.setTextBoxStyle (juce::Slider::TextBoxRight, false, 78, 24);
        s.setRange (a, b, step);
        s.setTextValueSuffix (unit);
        s.onValueChange = [this] { changed(); };
        addAndMakeVisible (s);
    };
    slider (target, -40.0, -6.0, 0.5, " LUFS");
    slider (uniform, 0.0, 100.0, 1.0, " %");
    slider (up, 0.0, 18.0, 0.5, " dB");
    slider (down, 0.0, 30.0, 0.5, " dB");
    slider (threshold, -40.0, -3.0, 1.0, " dB");
    slider (ramp, 5.0, 300.0, 5.0, " ms");
    slider (breathDb, 1.0, 40.0, 0.5, " dB");

    for (auto* s : { &uniform, &up, &down, &threshold, &ramp })         // mover uno de estos es pasar a manual
        s->onValueChange = [this] { if (! loading) automatic.setToggleState (false, juce::dontSendNotification); changed(); };

    threshold.setTooltip (T ("Respecto al nivel de la voz. Lo que quede por debajo puede bajar, pero no subir."));
    protect.setButtonText (T ("No pasar de −1 dBFS de pico"));
    listen.setButtonText (T ("Vista previa (apagada: como estaba)"));
    listen.setToggleState (true, juce::dontSendNotification);
    protect.onClick = [this] { changed(); };
    asInMix.setButtonText (T ("Medir los clips mono como suenan en la mezcla (+3 dB)"));
    asInMix.setToggleState (Normalize::monoAsInMix, juce::dontSendNotification);
    asInMix.onClick = [this]
    {
        Normalize::saveMono (ctx.studio.getEngine().getPropertyStorage().getPropertiesFile(), asInMix.getToggleState());
        changed();
    };
    listen.onClick = [this] { preview (listen.getToggleState()); };
    apply.setButtonText ("Aplicar");
    cancel.setButtonText ("Cancelar");
    apply.setEnabled (false);
    MainKey::accept (apply);
    apply.onClick = [this] { finish (true); };
    MainKey::cancel (cancel);
    cancel.onClick = [this] { finish (false); };

    for (juce::Component* k : { (juce::Component*) &treatment, (juce::Component*) &presetMenu, (juce::Component*) &automatic, (juce::Component*) &preset, (juce::Component*) &breaths, (juce::Component*) &protect, (juce::Component*) &asInMix, (juce::Component*) &listen, (juce::Component*) &apply, (juce::Component*) &cancel })
        addAndMakeVisible (k);

    HelpCatalog::tag (*this, "edit.voiceLevel");
    HelpCatalog::tag (breaths, "edit.breaths");
    HelpCatalog::tag (automatic, "level.automatic");
    for (auto* k : { (juce::Component*) &treatment, (juce::Component*) &presetMenu }) HelpCatalog::tag (*k, "repair.preset");
    fillPresets();
    HelpCatalog::tag (asInMix, "edit.monoLoudness");
    refresh();
    setSize (560, 634);
    startTimerHz (20);
}

VoiceLevelPanel::~VoiceLevelPanel()
{
    job->cancel = true;
    pool.removeAllJobs (true, 10000);

    if (current == this)
        current = nullptr;
}

const VoiceLevelPanel::Target* VoiceLevelPanel::find (const te::Clip& c) const
{
    for (auto& t : targets)
        if (t.clip.get() == &c)
            return &t;

    return nullptr;
}

bool VoiceLevelPanel::owns (const te::Clip& c) const    { return ready && ! finished && find (c) != nullptr; }

std::vector<VoiceLevel::Breath> VoiceLevelPanel::breathsOf (const te::Clip& c) const
{
    auto t = ready ? find (c) : nullptr;
    return t != nullptr ? t->item.audio.breaths : std::vector<VoiceLevel::Breath>();
}

bool VoiceLevelPanel::toggleBreath (const te::Clip& c, double at)
{
    if (auto t = const_cast<Target*> (find (c)))
        for (auto& b : t->item.audio.breaths)
            if (at >= b.start && at < b.end)
            {
                b.on = ! b.on;
                preview (listen.getToggleState());
                return true;
            }

    return false;
}

void VoiceLevelPanel::addBreath (const te::Clip& c, double a, double b)
{
    auto t = const_cast<Target*> (find (c));

    if (t == nullptr)
        return;

    a = juce::jmax (a, t->item.audio.start);
    b = juce::jmin (b, t->item.audio.end);

    if (b - a < 0.03)
        return;

    auto& v = t->item.audio.breaths;
    v.erase (std::remove_if (v.begin(), v.end(), [&] (auto& x) { return x.end > a && x.start < b; }), v.end());     // la marca nueva manda
    v.push_back ({ a, b, true });
    std::sort (v.begin(), v.end(), [] (auto& x, auto& y) { return x.start < y.start; });
    preview (listen.getToggleState());
}

void VoiceLevelPanel::setSettings (const VoiceLevel::Settings& s)
{
    settings = s;
    refresh();
    preview (listen.getToggleState());
}

static const char* const family = "nivelar";
static juce::PropertiesFile& propertiesOf (AppContext& c)      { return c.studio.getEngine().getPropertyStorage().getPropertiesFile(); }

void VoiceLevelPanel::fillPresets()
{
    const juce::ScopedValueSetter<bool> svs (loading, true);
    treatment.clear (juce::dontSendNotification);
    int id = 1;
    treatment.addSectionHeading (T ("De fábrica"));
    for (auto& p : VoiceLevel::presets()) treatment.addItem (p.name, id++);
    const auto own = UserPresets::load (propertiesOf (ctx), family);
    if (! own.empty()) treatment.addSectionHeading (T ("Míos"));
    for (auto& p : own) treatment.addItem (p.name, id++);
    treatment.setTextWhenNothingSelected (T ("A mi manera"));
}

void VoiceLevelPanel::choosePreset (const juce::String& name)
{
    std::optional<VoiceLevel::Settings> s;

    for (auto& p : VoiceLevel::presets())
        if (p.name == name) s = p.settings;

    for (auto& p : UserPresets::load (propertiesOf (ctx), family))
        if (p.name == name) s = VoiceLevel::fromVar (p.values);

    if (s)
    {
        s->target = settings.target;        // el objetivo se elige aparte
        setSettings (*s);
    }
}

void VoiceLevelPanel::savePreset (const juce::String& name)
{
    if (UserPresets::save (propertiesOf (ctx), family, name, VoiceLevel::toVar (settings)))
    {
        fillPresets();
        refresh();
    }
}

void VoiceLevelPanel::deletePreset (const juce::String& name)
{
    UserPresets::remove (propertiesOf (ctx), family, name);
    fillPresets();
    refresh();
}

void VoiceLevelPanel::showPresetMenu()
{
    juce::PopupMenu m, erase;
    juce::Component::SafePointer<VoiceLevelPanel> safe (this);
    m.addItem (T ("Guardar estos ajustes…"), [safe]
    {
        if (safe == nullptr) return;
        auto* w = new juce::AlertWindow (T ("Guardar preajuste"), T ("Nombre:"), juce::MessageBoxIconType::NoIcon, safe.getComponent());
        w->addTextEditor ("nombre", {});
        w->addButton ("Guardar", 1, juce::KeyPress (juce::KeyPress::returnKey));
        w->addButton ("Cancelar", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        w->enterModalState (true, juce::ModalCallbackFunction::create ([safe, w] (int r)
        {
            if (r != 1 || safe == nullptr) return;
            const auto name = w->getTextEditorContents ("nombre").trim();
            auto save = [safe, name] { if (safe != nullptr) safe->savePreset (name); };
            if (UserPresets::exists (propertiesOf (safe->ctx), family, name))
                txs::danger (T ("Guardar preajuste"), T ("Ya hay uno tuyo que se llama «") + name + T ("». ¿Lo cambias por este?"), T ("Cambiarlo"), safe.getComponent(), save);
            else save();
        }), true);
    });

    for (auto& p : UserPresets::load (propertiesOf (ctx), family))
        erase.addItem (p.name, [safe, n = p.name] { if (safe != nullptr) safe->deletePreset (n); });

    m.addSubMenu (T ("Borrar"), erase, erase.getNumItems() > 0);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&presetMenu));
}

void VoiceLevelPanel::refresh()
{
    const juce::ScopedValueSetter<bool> svs (loading, true);
    automatic.setToggleState (settings.automatic, juce::dontSendNotification);
    int id = 0, n = 0;
    juce::String about;
    for (auto& p : VoiceLevel::presets()) { ++n; if (id == 0 && VoiceLevel::sameTreatment (settings, p.settings)) { id = n; about = p.note; } }
    for (auto& p : UserPresets::load (propertiesOf (ctx), family)) { ++n; if (id == 0 && VoiceLevel::sameTreatment (settings, VoiceLevel::fromVar (p.values))) id = n; }
    treatment.setSelectedId (id, juce::dontSendNotification);
    note.setText (about, juce::dontSendNotification);
    target.setValue (settings.target, juce::dontSendNotification);
    uniform.setValue (settings.uniformity, juce::dontSendNotification);
    up.setValue (settings.maxUp, juce::dontSendNotification);
    down.setValue (settings.maxDown, juce::dontSendNotification);
    threshold.setValue (settings.threshold, juce::dontSendNotification);
    ramp.setValue (settings.rampMs, juce::dontSendNotification);
    breathDb.setValue (settings.breathDb, juce::dontSendNotification);
    breaths.setSelectedId ((int) settings.breaths + 1, juce::dontSendNotification);
    protect.setToggleState (settings.protectPeaks, juce::dontSendNotification);
    preset.setSelectedId (settings.target == -23.0f ? 1 : settings.target == -18.0f ? 2 : 3, juce::dontSendNotification);
    breathDb.setEnabled (settings.breaths == VoiceLevel::Breaths::lower);
}

void VoiceLevelPanel::changed()
{
    if (loading)
        return;

    settings.target = (float) target.getValue();
    settings.uniformity = (float) uniform.getValue();
    settings.maxUp = (float) up.getValue();
    settings.maxDown = (float) down.getValue();
    settings.threshold = (float) threshold.getValue();
    settings.rampMs = (float) ramp.getValue();
    settings.breathDb = (float) breathDb.getValue();
    settings.breaths = (VoiceLevel::Breaths) (breaths.getSelectedId() - 1);
    settings.protectPeaks = protect.getToggleState();
    settings.automatic = automatic.getToggleState();
    refresh();
    waitTicks = 3;      // al arrastrar un control, se recalcula cuando se queda quieto
}

void VoiceLevelPanel::preview (bool on)
{
    if (! ready || finished || ctx.edit() != edit)
        return;

    waitTicks = 0;
    std::vector<VoiceLevel::Item> items;
    for (auto& t : targets) items.push_back (t.item);

    if (settings.automatic)
    {
        settings = VoiceLevel::suggest (items, settings);
        refresh();
    }

    auto r = VoiceLevel::compute (items, settings);
    apply.setEnabled (r.has_value());

    if (! r)
    {
        status.setText (T ("No se ha encontrado voz en lo seleccionado."), juce::dontSendNotification);
        return;
    }

    last = *r;

    write (on);

    auto num = [] (float v) { return juce::String (v, 1).replaceCharacter ('.', ',').replaceCharacter ('-', (juce::juce_wchar) 0x2212); };
    int marked = 0;
    for (auto& t : targets) marked += (int) t.item.audio.breaths.size();
    status.setText (juce::String (last.words) + (last.words == 1 ? " palabra" : " palabras") + " y " + juce::String (marked) + (marked == 1 ? T (" respiración") : " respiraciones")
                      + (last.breaths != marked ? " (" + juce::String (last.breaths) + " tratadas)" : juce::String())
                      + "\nDe " + num (last.before) + " a " + num (last.after) + " LUFS. Pico: " + num (last.peak) + " dBFS."
                      + (last.limited ? T ("\nNo llega al objetivo: el pico pasaría de −1 dBFS. Hace falta un limitador, o desmarcar la casilla.")
                                      : last.peak > 0.0f ? T ("\nEl pico pasa de 0 dBFS: puede saturar.") : juce::String()), juce::dontSendNotification);
    status.setColour (juce::Label::textColourId, last.limited || last.peak > 0.0f ? juce::Colour (0xffe0a040) : txui::text);

    if (onChange)
        onChange();
}

// Tracktion cierra el paso de deshacer 350 ms despues del ultimo cambio, asi que las pruebas de una persona quedan en varios.
// Se cuentan los seguidos, para quitarlos todos al cancelar o dejarlos en uno al aplicar.
void VoiceLevelPanel::write (bool on)
{
    auto& um = edit->getUndoManager();
    const bool top = steps > 0 && um.getUndoDescription() == T (undoName);      // si no, se ha hecho otra cosa entre medias
    const bool open = top && um.getNumActionsInCurrentTransaction() > 0;

    if (! top)  steps = 0;
    if (! open) um.beginNewTransaction (T (undoName));

    shown = true;

    for (size_t i = 0; i < targets.size(); ++i)
    {
        auto& c = *targets[i].clip;
        const auto& line = on ? last.clips[i].line : targets[i].item.line;
        const float gain = on ? last.clips[i].clipGain : targets[i].item.clipGain;
        ClipGain::setRanges (c, line);
        if (c.getGainDB() != gain) c.setGainDB (gain);
    }

    if (! open && um.getNumActionsInCurrentTransaction() > 0)
        ++steps;
}

bool VoiceLevelPanel::isOriginal() const
{
    return std::all_of (targets.begin(), targets.end(), [] (const Target& t)
    {
        const auto now = ClipGain::ranges (*t.clip);
        return std::abs (t.clip->getGainDB() - t.item.clipGain) < 0.001f
                 && std::equal (now.begin(), now.end(), t.item.line.begin(), t.item.line.end(), [] (auto& a, auto& b)
                                { return a.start == b.start && a.end == b.end && a.db == b.db && a.ramp == b.ramp; });
    });
}

void VoiceLevelPanel::rewind()
{
    auto& um = edit->getUndoManager();

    while (steps > 0 && ! isOriginal() && um.getUndoDescription() == T (undoName) && um.undo())
        --steps;

    steps = 0;
}

void VoiceLevelPanel::timerCallback()
{
    if (finished)
        return;

    // Sesion cerrada: no hay nada que devolver
    if (ctx.edit() != edit)
    {
        finished = true;
        return close();
    }

    if (! ready && job->done)
    {
        bool all = true;

        for (size_t i = 0; i < targets.size(); ++i)
        {
            all = all && job->audio[i].has_value();
            if (job->audio[i]) targets[i].item.audio = std::move (*job->audio[i]);
        }

        // Un archivo que no se puede leer no se toca
        for (size_t i = targets.size(); i-- > 0;)
            if (targets[i].item.audio.energy.empty())
                targets.erase (targets.begin() + (std::ptrdiff_t) i);

        ready = true;
        preview (listen.getToggleState());

        if (! all)
            status.setText (status.getText() + T ("\nHay clips que no se han podido leer: no se tocan."), juce::dontSendNotification);
    }

    if (waitTicks > 0 && --waitTicks == 0)
        preview (listen.getToggleState());
}

void VoiceLevelPanel::finish (bool keep)
{
    if (finished)
        return;

    if (keep)
    {
        preview (true);

        if (steps > 1)
        {
            rewind();
            write (true);
        }

        VoiceLevel::save (ctx.studio.getEngine().getPropertyStorage().getPropertiesFile(), settings);
    }
    else if (shown && ctx.edit() == edit)
    {
        rewind();
        if (! isOriginal()) write (false);      // se ha hecho otra cosa entre medias: se devuelve sin deshacerla
    }

    finished = true;

    if (ctx.edit() == edit && shown)
        edit->getUndoManager().beginNewTransaction();       // lo siguiente que se haga ya es otra cosa

    if (onChange)
        onChange();

    close();
}

void VoiceLevelPanel::close()
{
    stopTimer();

    if (current == this)
        current = nullptr;

    // Se cierra despues: puede venir de un boton de la propia ventana
    juce::MessageManager::callAsync ([w = juce::Component::SafePointer<juce::Component> (findParentComponentOfClass<juce::DialogWindow>())] { delete w.getComponent(); });
}

void VoiceLevelPanel::paint (juce::Graphics& g)     { g.fillAll (juce::Colour (0xff1b1e23)); }

void VoiceLevelPanel::resized()
{
    auto r = getLocalBounds().reduced (16, 12);
    auto line = [&r] (juce::Component& l, juce::Component& c)
    {
        auto row = r.removeFromTop (28);
        l.setBounds (row.removeFromLeft (165));
        c.setBounds (row.reduced (0, 1));
        r.removeFromTop (4);
    };
    {
        auto row = r.removeFromTop (28);
        treatmentLabel.setBounds (row.removeFromLeft (165));
        presetMenu.setBounds (row.removeFromRight (30).reduced (1));
        treatment.setBounds (row.reduced (0, 1));
        note.setBounds (r.removeFromTop (20).withTrimmedLeft (160));
        automatic.setBounds (r.removeFromTop (26));
        r.removeFromTop (6);
    }
    line (presetLabel, preset);
    line (targetLabel, target);
    line (uniformLabel, uniform);
    line (upLabel, up);
    line (downLabel, down);
    line (thresholdLabel, threshold);
    line (rampLabel, ramp);
    line (breathLabel, breaths);
    line (breathDbLabel, breathDb);
    protect.setBounds (r.removeFromTop (26));
    asInMix.setBounds (r.removeFromTop (26));
    listen.setBounds (r.removeFromTop (26));
    auto buttons = r.removeFromBottom (32);
    cancel.setBounds (buttons.removeFromRight (110).reduced (2));
    apply.setBounds (buttons.removeFromRight (110).reduced (2));
    hint.setBounds (r.removeFromBottom (36));
    status.setBounds (r);
}

} // namespace txs
