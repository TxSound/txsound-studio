#include "ClipRepairPanel.h"
#include "MainKey.h"
#include "WindowPlace.h"
#include "Notice.h"
#include "UiScale.h"
#include "engine/UserPresets.h"

namespace txs
{

static ClipRepairPanel* current = nullptr;

struct ClipRepairPanel::Job
{
    std::atomic<bool> cancel { false }, done { false };
    bool searching = false;
    bool removed = false;                                       // tambien «solo lo que se quita»
    std::vector<std::optional<std::vector<Mark>>> marks;
    std::vector<juce::File> repaired, taken;
    juce::Array<juce::File> made;
    juce::String error;
    std::optional<float> chosen;                                // automatico: la sensibilidad que ha elegido
    std::vector<std::vector<float>> peaks;                      // solo la primera vez
};

namespace
{
    struct Window : juce::DialogWindow
    {
        Window (const juce::String& name, juce::LookAndFeel& l) : DialogWindow (name, juce::Colour (0xff1b1e23), true)
        {
            setLookAndFeel (&l);
            setUsingNativeTitleBar (true);
        }

        ~Window() override                          { setLookAndFeel (nullptr); }

        void closeButtonPressed() override
        {
            if (auto p = ClipRepairPanel::active())
                p->finish (false);
        }
    };

    /** Un archivo recien usado puede seguir abierto un momento. */
    void deleteLater (juce::Array<juce::File> files, int tries)
    {
        juce::Timer::callAfterDelay (1500, [files, tries]
        {
            juce::Array<juce::File> left;
            for (auto& f : files) if (! f.deleteFile()) left.add (f);
            if (! left.isEmpty() && tries > 1) deleteLater (left, tries - 1);
        });
    }
}

//==============================================================================
/** La onda de todo lo elegido, un clip detras de otro, con los clics. Pulsar lleva al mas cercano. */
struct ClipRepairPanel::Overview : public juce::Component
{
    static constexpr int columns = 700;

    explicit Overview (ClipRepairPanel& p) : owner (p) { HelpCatalog::tag (*this, "repair.overview"); }

    double total() const
    {
        double t = 0.0;
        for (auto& x : owner.targets) t += x.range.end - x.range.start;
        return juce::jmax (0.001, t);
    }

    /** x de un instante del archivo de ese clip. */
    float xOf (size_t target, double time) const
    {
        double before = 0.0;
        for (size_t i = 0; i < target; ++i) before += owner.targets[i].range.end - owner.targets[i].range.start;
        return (float) ((before + time - owner.targets[target].range.start) / total() * (getWidth() - 4)) + 2.0f;
    }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        txui::drawWell (g, r, 5.0f);
        const float mid = r.getCentreY(), half = r.getHeight() * 0.5f - 6.0f;

        for (size_t t = 0; t < owner.targets.size() && t < owner.peaks.size(); ++t)
        {
            const auto& p = owner.peaks[t];
            const float x1 = xOf (t, owner.targets[t].range.start), x2 = xOf (t, owner.targets[t].range.end);
            juce::Path wave;

            // Escala en raiz: los ruidos de boca y las pausas tambien se ven
            for (size_t i = 0; i < p.size(); ++i)
            {
                const float h = juce::jmax (0.5f, std::sqrt (juce::jmin (1.0f, p[i])) * half);
                wave.addRectangle (x1 + (x2 - x1) * (float) i / (float) p.size(), mid - h, juce::jmax (0.7f, (x2 - x1) / (float) p.size()), 2.0f * h);
            }

            g.setColour (juce::Colour (0xff4a6f86));
            g.fillPath (wave);

            if (t > 0)
            {
                g.setColour (txui::border.brighter (0.3f));
                g.drawVerticalLine ((int) x1, 3.0f, r.getHeight() - 3.0f);
            }
        }

        const auto all = owner.items();

        for (int i = 0; i < (int) all.size(); ++i)
        {
            const auto& m = all[(size_t) i];
            const float x = xOf (m.target, 0.5 * (m.mark.start + m.mark.end));
            g.setColour (m.mark.on ? txui::hot.withAlpha (0.85f) : txui::dim.withAlpha (0.6f));
            g.fillRect (x - 0.75f, 4.0f, 1.5f, r.getHeight() - 8.0f);

            if (i == owner.at)
            {
                g.setColour (juce::Colours::white);
                g.drawRect (x - 4.0f, 2.0f, 8.0f, r.getHeight() - 4.0f, 1.2f);
            }
        }

        if (owner.peaks.empty())
        {
            g.setColour (txui::dim);
            g.setFont (juce::FontOptions (13.0f));
            g.drawText (T ("Leyendo el audio…"), getLocalBounds(), juce::Justification::centred);
        }
    }

    void mouseDown (const juce::MouseEvent& e) override     { pick (e.position.x); }
    void mouseDrag (const juce::MouseEvent& e) override     { pick (e.position.x); }

    void pick (float x)
    {
        const auto all = owner.items();
        int best = -1;
        float distance = 0.0f;

        for (int i = 0; i < (int) all.size(); ++i)
            if (const float d = std::abs (xOf (all[(size_t) i].target, 0.5 * (all[(size_t) i].mark.start + all[(size_t) i].mark.end)) - x); best < 0 || d < distance)
            {
                best = i;
                distance = d;
            }

        if (best >= 0 && best != owner.at)
            owner.goTo (best);
    }

    ClipRepairPanel& owner;
};

/** El clic que se mira, de cerca: en ambar como estaba, en azul como queda. */
struct ClipRepairPanel::Detail : public juce::Component
{
    Detail() { HelpCatalog::tag (*this, "repair.detail"); setInterceptsMouseClicks (true, false); }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        txui::drawWell (g, r, 5.0f);
        g.setFont (juce::FontOptions (12.0f));

        if (before.empty())
        {
            g.setColour (txui::dim);
            g.drawText (text, getLocalBounds().reduced (10), juce::Justification::centred);
            return;
        }

        r = r.reduced (6.0f, 6.0f);
        const auto area = r.withTrimmedTop (16.0f);
        const float w = area.getWidth(), n = (float) before.size();
        g.setColour (txui::hot.withAlpha (0.14f));
        g.fillRect (area.getX() + w * (float) from / n, area.getY(), juce::jmax (1.0f, w * (float) (to - from) / n), area.getHeight());
        g.setColour (txui::border);
        g.drawHorizontalLine ((int) area.getCentreY(), area.getX(), area.getRight());

        float top = 1.0e-4f;
        for (auto* v : { &before, &after }) for (float x : *v) top = juce::jmax (top, std::abs (x));

        auto curve = [&] (const std::vector<float>& v, juce::Colour c, float thick)
        {
            juce::Path p;

            for (size_t i = 0; i < v.size(); ++i)
            {
                const juce::Point<float> q (area.getX() + w * (float) i / n, area.getCentreY() - v[i] / top * area.getHeight() * 0.47f);
                if (i == 0) p.startNewSubPath (q); else p.lineTo (q);
            }

            g.setColour (c);
            g.strokePath (p, juce::PathStrokeType (thick));
        };
        curve (before, juce::Colour (0xffe8a23a).withAlpha (after.empty() ? 0.95f : 0.75f), 1.2f);
        if (! after.empty()) curve (after, txui::accent, 1.7f);

        g.setColour (txui::text);
        g.drawText (text, r.removeFromTop (14.0f), juce::Justification::centredLeft);
        g.setColour (juce::Colour (0xffe8a23a));
        auto legend = getLocalBounds().toFloat().reduced (8.0f, 6.0f).removeFromTop (14.0f);
        g.drawText (T ("como queda"), legend.removeFromRight (76.0f), juce::Justification::centredRight, false);
        g.setColour (txui::accent);
        g.fillRect (legend.removeFromRight (0.0f));
    }

    std::vector<float> before, after;
    int from = 0, to = 0;
    juce::String text;
};

//==============================================================================
ClipRepairPanel* ClipRepairPanel::active()          { return current; }

void ClipRepairPanel::show (AppContext& c, ClipRepair::Kind kind, const juce::Array<te::AudioClipBase*>& clips, double from, double to, std::function<void()> onChange)
{
    if (current != nullptr)
        current->finish (false);

    if (clips.isEmpty() || c.edit() == nullptr)
        return;

    auto w = new Window (ClipRepair::nameOf (kind), c.lnf);
    auto p = new ClipRepairPanel (c, kind, clips, from, to, std::move (onChange));
    w->setContentOwned (UiScale::fitted (std::unique_ptr<juce::Component> (p), UiScale::screenFor (juce::TopLevelWindow::getActiveTopLevelWindow())).release(), true);
    w->centreWithSize (w->getWidth(), w->getHeight());
    w->setVisible (true);
    WindowPlace::keep (*w, "ClipRepairPanel");
}

ClipRepairPanel::ClipRepairPanel (AppContext& c, ClipRepair::Kind kind, const juce::Array<te::AudioClipBase*>& clips, double from, double to, std::function<void()> f)
    : ctx (c), onChange (std::move (f)), edit (c.edit())
{
    current = this;
    settings = ClipRepair::load (ctx.studio.getEngine().getPropertyStorage().getPropertiesFile(), kind);
    folder = ClipFormat::audioFolderOf (*edit);

    for (auto clip : clips)
    {
        const auto pos = clip->getPosition();
        const double a = juce::jmax (from, pos.getStart().inSeconds()), b = juce::jmin (to, pos.getEnd().inSeconds());

        if (b - a < 0.05)
            continue;

        const Range r { ClipGain::toSource (*clip, a), ClipGain::toSource (*clip, b) };
        const auto file = ClipFormat::ownFile (*clip);
        size_t i = 0;
        while (i < sources.size() && sources[i].file != file) ++i;
        if (i == sources.size()) sources.push_back ({ file });
        sources[i].ranges.push_back (r);
        targets.push_back ({ clip, i, r });
    }

    auto label = [this] (juce::Label& l, const juce::String& text)
    {
        l.setText (text, juce::dontSendNotification);
        addAndMakeVisible (l);
    };
    label (presetLabel, "Preajuste");
    label (strengthLabel, T ("Cuánto quitar"));
    label (note, {});
    note.setColour (juce::Label::textColourId, txui::dim);
    note.setFont (juce::FontOptions (12.0f));
    label (sensitivityLabel, "Sensibilidad");
    label (lengthLabel, T ("Duración máxima"));
    label (listenLabel, "Escuchar");
    label (status, "Buscando clics...");
    label (hint, T ("En la línea de tiempo salen en rojo: clic en uno para dejarlo o volver a repararlo; Alt + arrastrar para marcar otro."));
    hint.setColour (juce::Label::textColourId, txui::dim);
    hint.setFont (juce::FontOptions (12.0f));
    for (auto* l : { &status, &hint }) l->setJustificationType (juce::Justification::topLeft);

    auto slider = [this] (juce::Slider& s, double a, double b, double step, const char* unit)
    {
        s.setSliderStyle (juce::Slider::LinearHorizontal);
        s.setTextBoxStyle (juce::Slider::TextBoxRight, false, 78, 24);
        s.setRange (a, b, step);
        s.setTextValueSuffix (unit);
        s.onValueChange = [this] { changed(); };
        addAndMakeVisible (s);
    };
    slider (strength, -1.0, 1.0, 0.25, "");
    strength.setDoubleClickReturnValue (true, 0.0);
    strength.textFromValueFunction = [] (double v) { return v < -0.6 ? T ("Suave") : v < -0.1 ? T ("Algo menos") : v <= 0.1 ? T ("Normal") : v <= 0.6 ? T ("Algo más") : T ("A fondo"); };
    strength.updateText();
    slider (sensitivity, 0.0, 100.0, 1.0, " %");
    slider (length, 0.2, kind == ClipRepair::Kind::click ? 5.0 : 20.0, 0.1, " ms");
    sensitivity.onValueChange = [this] { if (! loading) automatic.setToggleState (false, juce::dontSendNotification); changed(); };     // moverla es pasar a manual
    automatic.setButtonText (T ("Automático"));
    automatic.onClick = [this] { changed(); };
    const juce::String names[] { "Reparado", T ("Como estaba"), "Solo lo que se quita" };

    for (int i = 0; i < 3; ++i)
    {
        listens[i].setButtonText (names[i]);
        listens[i].onClick = [this, i] { setListen ((Listen) i); };
        listens[i].setConnectedEdges ((i > 0 ? juce::Button::ConnectedOnLeft : 0) | (i < 2 ? juce::Button::ConnectedOnRight : 0));
        HelpCatalog::tag (listens[i], "edit.repairListen");
    }

    listens[0].setToggleState (true, juce::dontSendNotification);
    clickTab.setButtonText (ClipRepair::nameOf (ClipRepair::Kind::click));
    mouthTab.setButtonText (ClipRepair::nameOf (ClipRepair::Kind::mouth));
    clickTab.onClick = [this] { setKind (ClipRepair::Kind::click); };
    mouthTab.onClick = [this] { setKind (ClipRepair::Kind::mouth); };
    HelpCatalog::tag (clickTab, "edit.declick");
    HelpCatalog::tag (mouthTab, "edit.demouth");
    preset.onChange = [this] { if (! loading) choosePreset (preset.getText()); };
    presetMenu.setButtonText (juce::String::charToString (0x25be));
    presetMenu.setTooltip (T ("Guardar o borrar preajustes propios"));
    presetMenu.onClick = [this] { showPresetMenu(); };
    play.setButtonText (juce::String::charToString (0x25b6) + T ("  Oír este"));
    play.onClick = [this] { playAround(); };
    skip.onClick = [this] { toggleSelected(); };
    overview = std::make_unique<Overview> (*this);
    detail = std::make_unique<Detail>();
    previous.setButtonText ("< Anterior");
    next.setButtonText ("Siguiente >");
    previous.onClick = [this] { step (-1); };
    next.onClick = [this] { step (1); };
    apply.setButtonText ("Aplicar");
    cancel.setButtonText ("Cancelar");
    MainKey::accept (apply);
    apply.onClick = [this] { finish (true); };
    MainKey::cancel (cancel);
    cancel.onClick = [this] { finish (false); };

    for (juce::Component* k : { (juce::Component*) &clickTab, (juce::Component*) &mouthTab, (juce::Component*) &preset, (juce::Component*) &presetMenu, (juce::Component*) &automatic,
                                (juce::Component*) overview.get(), (juce::Component*) detail.get(), (juce::Component*) &listens[0], (juce::Component*) &listens[1], (juce::Component*) &listens[2],
                                (juce::Component*) &play, (juce::Component*) &skip, (juce::Component*) &previous, (juce::Component*) &next, (juce::Component*) &apply, (juce::Component*) &cancel })
        addAndMakeVisible (k);

    HelpCatalog::tag (*this, kind == ClipRepair::Kind::click ? "edit.declick" : "edit.demouth");
    for (auto* k : { (juce::Component*) &preset, (juce::Component*) &presetMenu })    HelpCatalog::tag (*k, "repair.preset");
    for (auto* k : { (juce::Component*) &automatic, (juce::Component*) &strength })   HelpCatalog::tag (*k, "repair.automatic");
    for (auto* k : { (juce::Component*) &play, (juce::Component*) &skip })            HelpCatalog::tag (*k, "repair.detail");
    fillPresets();
    refresh();
    setSize (760, 560);
    search();
    startTimerHz (20);
}

ClipRepairPanel::~ClipRepairPanel()
{
    if (job != nullptr)
        job->cancel = true;

    pool.removeAllJobs (true, 10000);

    if (current == this)
        current = nullptr;
}

//==============================================================================
const ClipRepairPanel::Target* ClipRepairPanel::find (const te::Clip& c) const
{
    for (auto& t : targets)
        if (t.clip.get() == &c)
            return &t;

    return nullptr;
}

bool ClipRepairPanel::owns (const te::Clip& c) const    { return ! finished && find (c) != nullptr; }
bool ClipRepairPanel::isReady() const                   { return ! finished && job == nullptr && searchTicks == 0 && renderTicks == 0; }

std::vector<ClipRepair::Mark> ClipRepairPanel::marksOf (const te::Clip& c) const
{
    std::vector<Mark> r;

    if (auto t = find (c))
        for (auto& m : sources[t->source].marks)
            if (m.end > t->range.start && m.start < t->range.end)
                r.push_back (m);

    return r;
}

int ClipRepairPanel::count (bool onlyOn) const
{
    int n = 0;
    for (auto& s : sources) for (auto& m : s.marks) n += m.on || ! onlyOn ? 1 : 0;
    return n;
}

bool ClipRepairPanel::toggle (const te::Clip& c, double where, double tolerance)
{
    auto t = find (c);

    if (t == nullptr)
        return false;

    Mark* nearest = nullptr;
    double best = tolerance;

    for (auto& m : sources[t->source].marks)
        if (const double d = juce::jmax (0.0, m.start - where, where - m.end); d <= best && (nearest == nullptr || d < best))
        {
            best = d;
            nearest = &m;
        }

    if (nearest == nullptr)
        return false;

    nearest->on = ! nearest->on;
    renderTicks = 6;
    report();
    return true;
}

void ClipRepairPanel::add (const te::Clip& c, double a, double b)
{
    auto t = find (c);

    if (t == nullptr)
        return;

    a = juce::jmax (a, t->range.start);
    b = juce::jmin (b, t->range.end);

    if (b <= a)
        return;

    if (b - a > ClipRepair::longest (settings.kind))
    {
        problem = T ("Es demasiado largo para rehacerlo: marca como mucho ") + juce::String (juce::roundToInt (ClipRepair::longest (settings.kind) * 1000.0)) + " ms.";
        return report();
    }

    auto& v = sources[t->source].marks;
    v.erase (std::remove_if (v.begin(), v.end(), [&] (auto& m) { return m.end > a && m.start < b; }), v.end());        // la marca nueva manda
    v.push_back ({ a, b, -1, 0.0f, true, true });
    ClipRepair::tidy (v);
    problem.clear();
    renderTicks = 2;
    report();
}

void ClipRepairPanel::setSettings (const ClickRepair::Settings& s)
{
    const auto kind = settings.kind;
    settings = s;
    settings.kind = kind;
    refresh();
    searchTicks = 1;
}

void ClipRepairPanel::setKind (ClipRepair::Kind k)
{
    if (finished || k == settings.kind)
        return;

    auto& p = ctx.studio.getEngine().getPropertyStorage().getPropertiesFile();
    ClipRepair::save (p, settings);
    settings = ClipRepair::load (p, k);
    for (auto& s : sources) s.marks.clear();        // las de antes son de otra clase de ruido
    at = -1;
    problem.clear();
    length.setRange (0.2, k == ClipRepair::Kind::click ? 5.0 : 20.0, 0.1);
    HelpCatalog::tag (*this, k == ClipRepair::Kind::click ? "edit.declick" : "edit.demouth");
    if (auto w = findParentComponentOfClass<juce::DialogWindow>()) w->setName (ClipRepair::nameOf (k));
    fillPresets();
    refresh();
    search();
}

void ClipRepairPanel::fillPresets()
{
    const juce::ScopedValueSetter<bool> svs (loading, true);
    preset.clear (juce::dontSendNotification);
    int id = 1;
    preset.addSectionHeading (T ("De fábrica"));
    for (auto& p : ClipRepair::presets (settings.kind)) preset.addItem (p.name, id++);
    const auto own = UserPresets::load (ctx.studio.getEngine().getPropertyStorage().getPropertiesFile(), ClipRepair::familyOf (settings.kind));

    if (! own.empty())
        preset.addSectionHeading (T ("Míos"));

    for (auto& p : own) preset.addItem (p.name, id++);
    preset.setTextWhenNothingSelected (T ("A mi manera"));
}

void ClipRepairPanel::choosePreset (const juce::String& name)
{
    std::optional<ClickRepair::Settings> s;

    for (auto& p : ClipRepair::presets (settings.kind))
        if (p.name == name) s = p.settings;

    for (auto& p : UserPresets::load (ctx.studio.getEngine().getPropertyStorage().getPropertiesFile(), ClipRepair::familyOf (settings.kind)))
        if (p.name == name) s = ClipRepair::fromVar (p.values, settings.kind);

    if (s)
        setSettings (*s);
}

void ClipRepairPanel::savePreset (const juce::String& name)
{
    if (UserPresets::save (ctx.studio.getEngine().getPropertyStorage().getPropertiesFile(), ClipRepair::familyOf (settings.kind), name, ClipRepair::toVar (settings)))
    {
        fillPresets();
        refresh();
    }
}

void ClipRepairPanel::deletePreset (const juce::String& name)
{
    UserPresets::remove (ctx.studio.getEngine().getPropertyStorage().getPropertiesFile(), ClipRepair::familyOf (settings.kind), name);
    fillPresets();
    refresh();
}

void ClipRepairPanel::showPresetMenu()
{
    juce::PopupMenu m, erase;
    juce::Component::SafePointer<ClipRepairPanel> safe (this);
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
            if (UserPresets::exists (safe->ctx.studio.getEngine().getPropertyStorage().getPropertiesFile(), ClipRepair::familyOf (safe->settings.kind), name))
                txs::danger (T ("Guardar preajuste"), T ("Ya hay uno tuyo que se llama «") + name + T ("». ¿Lo cambias por este?"), T ("Cambiarlo"), safe.getComponent(), save);
            else save();
        }), true);
    });

    for (auto& p : UserPresets::load (ctx.studio.getEngine().getPropertyStorage().getPropertiesFile(), ClipRepair::familyOf (settings.kind)))
        erase.addItem (p.name, [safe, n = p.name] { if (safe != nullptr) safe->deletePreset (n); });

    m.addSubMenu (T ("Borrar"), erase, erase.getNumItems() > 0);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&presetMenu));
}

void ClipRepairPanel::refresh()
{
    const juce::ScopedValueSetter<bool> svs (loading, true);
    clickTab.setToggleState (settings.kind == ClipRepair::Kind::click, juce::dontSendNotification);
    mouthTab.setToggleState (settings.kind == ClipRepair::Kind::mouth, juce::dontSendNotification);
    automatic.setToggleState (settings.automatic, juce::dontSendNotification);
    strength.setValue (settings.strength, juce::dontSendNotification);
    strength.setEnabled (settings.automatic);
    strengthLabel.setEnabled (settings.automatic);

    // El preajuste que coincide con lo que hay, o ninguno
    auto same = [this] (const ClickRepair::Settings& p)
    {
        return p.automatic == settings.automatic && std::abs (p.maxMs - settings.maxMs) < 0.05f
                 && (p.automatic ? std::abs (p.strength - settings.strength) < 0.01f : std::abs (p.sensitivity - settings.sensitivity) < 0.5f);
    };
    int id = 0, n = 0;
    juce::String about;
    for (auto& p : ClipRepair::presets (settings.kind)) { ++n; if (id == 0 && same (p.settings)) { id = n; about = p.note; } }
    for (auto& p : UserPresets::load (ctx.studio.getEngine().getPropertyStorage().getPropertiesFile(), ClipRepair::familyOf (settings.kind))) { ++n; if (id == 0 && same (ClipRepair::fromVar (p.values, settings.kind))) id = n; }
    preset.setSelectedId (id, juce::dontSendNotification);
    note.setText (about, juce::dontSendNotification);
    sensitivity.setValue (settings.sensitivity, juce::dontSendNotification);
    length.setValue (settings.maxMs, juce::dontSendNotification);
}

void ClipRepairPanel::changed()
{
    if (loading)
        return;

    settings.sensitivity = (float) sensitivity.getValue();
    settings.maxMs = (float) length.getValue();
    settings.automatic = automatic.getToggleState();
    settings.strength = (float) strength.getValue();
    refresh();
    searchTicks = 6;            // al arrastrar un control, se busca cuando se queda quieto
}

//==============================================================================
void ClipRepairPanel::search()
{
    if (job != nullptr)
        job->cancel = true;

    searchTicks = renderTicks = 0;
    job = std::make_shared<Job>();
    job->searching = true;
    std::vector<std::pair<juce::File, std::vector<Range>>> what;
    for (auto& s : sources) what.push_back ({ s.file, s.ranges });

    std::vector<std::pair<juce::File, Range>> shapes;
    if (peaks.empty()) for (auto& t : targets) shapes.push_back ({ sources[t.source].file, t.range });

    pool.addJob ([j = job, what, shapes, s = settings, &engine = ctx.studio.getEngine()]() mutable
    {
        double whole = 0.0;
        for (auto& [file, r] : shapes) whole += r.end - r.start;

        for (auto& [file, r] : shapes)
        {
            const int columns = juce::jmax (1, juce::roundToInt (Overview::columns * (r.end - r.start) / juce::jmax (0.001, whole)));
            std::vector<float> v ((size_t) columns, 0.0f);
            std::unique_ptr<juce::AudioFormatReader> in (file.existsAsFile() ? te::AudioFileUtils::createReaderFor (engine, file) : nullptr);

            for (int i = 0; i < columns && in != nullptr && ! j->cancel; ++i)
            {
                const auto a = (juce::int64) ((r.start + (r.end - r.start) * i / columns) * in->sampleRate), b = (juce::int64) ((r.start + (r.end - r.start) * (i + 1) / columns) * in->sampleRate);
                juce::Range<float> levels[8];
                const int chans = juce::jmin (8, (int) in->numChannels);
                in->readMaxLevels (juce::jmax ((juce::int64) 0, a), juce::jmax ((juce::int64) 1, b - a), levels, chans);
                for (int c = 0; c < chans; ++c) v[(size_t) i] = juce::jmax (v[(size_t) i], std::abs (levels[c].getStart()), std::abs (levels[c].getEnd()));
            }

            j->peaks.push_back (std::move (v));
        }

        // Automatico: cada grabacion con la suya (se ensena la de la primera)
        auto choose = [&] (const juce::File& file, const std::vector<Range>& ranges)
        {
            std::vector<std::pair<double, double>> parts;
            for (auto& r : ranges) parts.push_back ({ r.start, r.end });

            if (const auto v = ClipRepair::suggest (engine, file, parts, s.kind, s.strength, [&j] { return j->cancel.load(); }))
            {
                s.sensitivity = *v;
                if (! j->chosen) j->chosen = v;
            }
        };

        for (auto& [file, ranges] : what)
        {
            std::optional<std::vector<Mark>> all (std::vector<Mark> {});
            if (s.automatic) choose (file, ranges);

            for (auto& r : ranges)
            {
                auto found = ClipRepair::scan (engine, file, r.start, r.end, s, [&j] { return j->cancel.load(); });
                if (! found) { all.reset(); break; }
                all->insert (all->end(), found->begin(), found->end());
            }

            if (all) ClipRepair::tidy (*all);
            j->marks.push_back (std::move (all));
        }

        j->done = true;
    });
    report();
}

void ClipRepairPanel::searched()
{
    for (size_t i = 0; i < sources.size(); ++i)
    {
        auto& s = sources[i];

        if (i >= job->marks.size() || ! job->marks[i])
        {
            problem = T ("No se puede leer ") + s.file.getFileName();
            s.marks.clear();
            continue;
        }

        // Lo que se ha tocado a mano sigue como estaba
        auto fresh = std::move (*job->marks[i]);
        for (auto& old : s.marks)
        {
            if (old.byHand)
            {
                fresh.erase (std::remove_if (fresh.begin(), fresh.end(), [&] (auto& m) { return m.end > old.start && m.start < old.end; }), fresh.end());
                fresh.push_back (old);
            }
            else if (! old.on)
            {
                for (auto& m : fresh)
                    if (m.end > old.start && m.start < old.end) m.on = false;
            }
        }
        ClipRepair::tidy (fresh);
        s.marks = std::move (fresh);
    }

    if (! job->peaks.empty())
        peaks = std::move (job->peaks);

    if (settings.automatic && job->chosen)
    {
        settings.sensitivity = *job->chosen;
        refresh();
    }

    job = nullptr;
    at = items().empty() ? -1 : 0;
    render();
}

void ClipRepairPanel::render()
{
    if (job != nullptr)
        job->cancel = true;

    renderTicks = 0;
    job = std::make_shared<Job>();
    job->removed = listening == Listen::removed;
    std::vector<std::pair<juce::File, std::vector<Mark>>> what;
    for (auto& s : sources) what.push_back ({ s.file, s.marks });

    pool.addJob ([j = job, what, kind = settings.kind, dir = folder, &engine = ctx.studio.getEngine()]
    {
        for (auto& [file, marks] : what)
        {
            juce::File a, b;

            if (std::any_of (marks.begin(), marks.end(), [] (auto& m) { return m.on; }) && ! j->cancel)
            {
                auto stop = [&j] { return j->cancel.load(); };
                auto r = ClipRepair::write (engine, file, dir, marks, kind, false, a, stop);
                if (r.wasOk() && j->removed) r = ClipRepair::write (engine, file, dir, marks, kind, true, b, stop);
                for (auto* f : { &a, &b }) if (f->existsAsFile()) j->made.add (*f);
                if (r.failed() && ! j->cancel) j->error = r.getErrorMessage();
            }

            j->repaired.push_back (a);
            j->taken.push_back (b);
        }

        // Ya no lo quiere nadie: no puede quedar suelto
        if (j->cancel)
            for (auto& f : j->made) f.deleteFile();

        j->done = true;
    });
    report();
}

void ClipRepairPanel::rendered()
{
    auto old = made;
    swapBack();
    made = job->made;

    for (size_t i = 0; i < sources.size(); ++i)
    {
        sources[i].repaired = job->repaired[i];
        sources[i].removed = job->taken[i];
    }

    if (job->error.isNotEmpty()) problem = job->error;
    job = nullptr;
    listenTo (listening);
    discard (old);
    report();
}

//==============================================================================
void ClipRepairPanel::setListen (Listen l)
{
    listening = l;
    for (int i = 0; i < 3; ++i) listens[i].setToggleState (i == (int) l, juce::dontSendNotification);

    if (job != nullptr || searchTicks > 0 || renderTicks > 0)
        return;             // se pone solo al acabar

    if (l == Listen::removed && std::any_of (sources.begin(), sources.end(), [] (auto& s) { return s.repaired != juce::File() && s.removed == juce::File(); }))
        return render();

    listenTo (l);
}

void ClipRepairPanel::listenTo (Listen l)
{
    swapBack();

    // Se cuenta desde aqui y no desde que se abre: Tracktion puede estar acabando de colocar un clip recien puesto
    if (l != Listen::original && ! std::exchange (heard, true))
        unitsAtStart = edit->getUndoManager().getNumberOfUnitsTakenUpByStoredCommands();

    if (l != Listen::original)
        for (auto& t : targets)
        {
            const auto& s = sources[t.source];
            const auto& f = l == Listen::removed ? s.removed : s.repaired;

            if (f.existsAsFile())
                if (auto r = ClipFormat::replaceFile (*t.clip, s.file, f, nullptr, &swaps, &made); r.failed())
                    problem = r.getErrorMessage();
        }

    if (onChange)
        onChange();
}

void ClipRepairPanel::swapBack()
{
    ClipFormat::swapBack (*edit, swaps);
    swaps.clear();
}

/** Fuera los archivos de la escucha. Si mientras tanto se ha hecho algo mas en la sesion, se quedan: el historial de
    deshacer podria pedirlos. */
void ClipRepairPanel::discard (const juce::Array<juce::File>& files)
{
    if (files.isEmpty() || (heard && edit->getUndoManager().getNumberOfUnitsTakenUpByStoredCommands() != unitsAtStart))
        return;

    for (auto& f : files)
        ctx.studio.getEngine().getAudioFileManager().releaseFile (te::AudioFile (ctx.studio.getEngine(), f));

    deleteLater (files, 6);
}

std::vector<ClipRepairPanel::Item> ClipRepairPanel::items() const
{
    std::vector<Item> all;

    for (size_t i = 0; i < targets.size(); ++i)
        for (auto& m : marksOf (*targets[i].clip))
            all.push_back ({ ClipGain::toEdit (*targets[i].clip, m.start), i, m });

    std::sort (all.begin(), all.end(), [] (auto& a, auto& b) { return a.time < b.time; });
    return all;
}

void ClipRepairPanel::step (int direction)
{
    const int n = (int) items().size();

    if (n > 0)
        goTo (at < 0 ? (direction > 0 ? 0 : n - 1) : juce::jlimit (0, n - 1, at + direction));
}

void ClipRepairPanel::goTo (int index)
{
    const auto all = items();

    if (! juce::isPositiveAndBelow (index, (int) all.size()))
        return;

    at = index;
    edit->getTransport().setPosition (te::TimePosition::fromSeconds (juce::jmax (0.0, all[(size_t) at].time - 0.3)));
    problem.clear();
    report();
}

void ClipRepairPanel::toggleSelected()
{
    const auto all = items();

    if (juce::isPositiveAndBelow (at, (int) all.size()))
        toggle (*targets[all[(size_t) at].target].clip, 0.5 * (all[(size_t) at].mark.start + all[(size_t) at].mark.end), 0.0);
}

void ClipRepairPanel::playAround()
{
    auto& tr = edit->getTransport();

    if (playUntil >= 0.0)
    {
        playUntil = -1.0;
        tr.stop (false, false);
        return;
    }

    const auto all = items();

    if (! juce::isPositiveAndBelow (at, (int) all.size()) || tr.isRecording())
        return;

    if (tr.isPlaying()) tr.stop (false, false);
    tr.setPosition (te::TimePosition::fromSeconds (juce::jmax (0.0, all[(size_t) at].time - 0.5)));
    playUntil = all[(size_t) at].time + 0.6;
    tr.play (false);
}

/** Unos milisegundos a cada lado del clic que se mira, del archivo de antes y del reparado. */
void ClipRepairPanel::loadDetail()
{
    const auto all = items();
    detail->before.clear();
    detail->after.clear();
    detail->repaint();
    overview->repaint();
    const bool some = juce::isPositiveAndBelow (at, (int) all.size());
    play.setEnabled (some);
    skip.setEnabled (some);
    skip.setButtonText (some && ! all[(size_t) at].mark.on ? T ("Reparar este") : T ("Dejar este"));

    if (! some)
    {
        detail->text = job != nullptr ? T ("Buscando clics…") : T ("Aquí se ve de cerca cada clic, antes y después.");
        return;
    }

    const auto& m = all[(size_t) at].mark;
    const auto& s = sources[targets[all[(size_t) at].target].source];
    detail->text = juce::String (at + 1) + " de " + juce::String ((int) all.size()) + ":  " + juce::String ((m.end - m.start) * 1000.0, 1).replaceCharacter ('.', ',') + " ms"
                     + (m.byHand ? ", marcado a mano" : ", sobresale " + juce::String (juce::roundToInt (m.excessDb)) + " dB") + (m.on ? juce::String() : T (", no se repara"));

    const double around = juce::jmax (0.004, 2.0 * (m.end - m.start));
    auto load = [&] (const juce::File& f, std::vector<float>& to)
    {
        std::unique_ptr<juce::AudioFormatReader> r (f.existsAsFile() ? te::AudioFileUtils::createReaderFor (ctx.studio.getEngine(), f) : nullptr);

        if (r == nullptr || r->sampleRate <= 0.0)
            return;

        const auto a = juce::jmax ((juce::int64) 0, (juce::int64) ((m.start - around) * r->sampleRate));
        const int n = (int) (juce::jmin (r->lengthInSamples, (juce::int64) ((m.end + around) * r->sampleRate)) - a), c = juce::jmax (0, m.channel);

        if (n < 2 || c >= (int) r->numChannels)
            return;

        juce::AudioBuffer<float> b ((int) r->numChannels, n);
        r->read (b.getArrayOfWritePointers(), b.getNumChannels(), a, n);
        to.assign (b.getReadPointer (c), b.getReadPointer (c) + n);
        detail->from = (int) (m.start * r->sampleRate - (double) a);
        detail->to = (int) (m.end * r->sampleRate - (double) a);
    };
    load (s.file, detail->before);
    if (m.on) load (s.repaired, detail->after);
    if (detail->after.size() != detail->before.size()) detail->after.clear();
}

void ClipRepairPanel::report()
{
    const int all = count (false), on = count (true);
    const bool busy = job != nullptr;
    juce::String s;

    if (busy && job->searching)     s = T ("Buscando clics…");
    else if (all == 0)              s = T ("No se ha encontrado ninguno. Sube la sensibilidad, o márcalo a mano.");
    else                            s = (settings.automatic ? T ("Automático, al ") + juce::String (juce::roundToInt (settings.sensitivity)) + " %: " : juce::String())
                                      + juce::String (all) + (all == 1 ? " clic" : " clics") + (on != all ? ", " + juce::String (on) + T (" se reparan") : juce::String())
                                      + (busy ? T (". Preparando la escucha…") : juce::String ("."));

    status.setText (s + (problem.isNotEmpty() ? "\n" + problem : juce::String()), juce::dontSendNotification);
    apply.setEnabled (on > 0 && ! applyWhenReady);
    previous.setEnabled (all > 0);
    next.setEnabled (all > 0);
    at = juce::jmin (at, all - 1);
    if (at < 0 && all > 0) at = 0;
    loadDetail();

    if (onChange)
        onChange();
}

void ClipRepairPanel::timerCallback()
{
    if (finished)
        return;

    // Sesion cerrada: no hay nada que devolver
    if (ctx.edit() != edit)
    {
        finished = true;
        return close();
    }

    if (job != nullptr && job->done)
    {
        if (job->searching) searched();
        else                rendered();
    }

    if (playUntil >= 0.0)
    {
        auto& tr = edit->getTransport();

        if (! tr.isPlaying())
            playUntil = -1.0;
        else if (auto pc = tr.getCurrentPlaybackContext(); pc != nullptr && pc->getPosition().inSeconds() > playUntil)
        {
            playUntil = -1.0;
            tr.stop (false, false);
        }
    }

    if (searchTicks > 0 && --searchTicks == 0)          search();
    else if (renderTicks > 0 && --renderTicks == 0)     { if (job == nullptr || ! job->searching) render(); }

    if (applyWhenReady && isReady())
        leave (true);
}

//==============================================================================
void ClipRepairPanel::finish (bool keep)
{
    if (finished)
        return;

    // Aplicar con algo a medias: se espera a que este
    if (keep && ctx.edit() == edit && ! isReady())
    {
        applyWhenReady = true;
        return report();
    }

    leave (keep);
}

void ClipRepairPanel::leave (bool keep)
{
    finished = true;

    if (job != nullptr)
        job->cancel = true;

    if (ctx.edit() == edit)
    {
        swapBack();
        juce::Array<juce::File> unused (made);

        if (keep)
        {
            const bool untouched = ! heard || edit->getUndoManager().getNumberOfUnitsTakenUpByStoredCommands() == unitsAtStart;
            juce::Array<juce::File> used;
            edit->getUndoManager().beginNewTransaction (ClipRepair::nameOf (settings.kind));

            for (auto& t : targets)
            {
                const auto& s = sources[t.source];

                if (! s.repaired.existsAsFile())
                    continue;

                if (auto r = ClipRepair::apply (*t.clip, s.file, s.repaired); r.failed())
                    txs::notice (juce::MessageBoxIconType::WarningIcon, ClipRepair::nameOf (settings.kind), r.getErrorMessage());

                used.addIfNotAlreadyThere (s.repaired);
                used.addIfNotAlreadyThere (t.clip->getOriginalFile());      // la suma a mono, si la lleva
            }

            edit->getUndoManager().beginNewTransaction();
            ClipRepair::save (ctx.studio.getEngine().getPropertyStorage().getPropertiesFile(), settings);
            unused.removeValuesIn (used);
            if (untouched) unitsAtStart = edit->getUndoManager().getNumberOfUnitsTakenUpByStoredCommands();
        }

        discard (unused);
    }

    if (onChange)
        onChange();

    close();
}

void ClipRepairPanel::close()
{
    stopTimer();

    if (current == this)
        current = nullptr;

    // Se cierra despues: puede venir de un boton de la propia ventana
    juce::MessageManager::callAsync ([w = juce::Component::SafePointer<juce::Component> (findParentComponentOfClass<juce::DialogWindow>())] { delete w.getComponent(); });
}

void ClipRepairPanel::paint (juce::Graphics& g)     { g.fillAll (juce::Colour (0xff1b1e23)); }

void ClipRepairPanel::resized()
{
    auto r = getLocalBounds().reduced (16, 12);

    // Que se repara y con que preajuste
    auto row = r.removeFromTop (30);
    clickTab.setBounds (row.removeFromLeft (130).reduced (1));
    mouthTab.setBounds (row.removeFromLeft (130).reduced (1));
    row.removeFromLeft (20);
    presetLabel.setBounds (row.removeFromLeft (76));
    presetMenu.setBounds (row.removeFromRight (30).reduced (1));
    preset.setBounds (row.reduced (1));
    note.setBounds (r.removeFromTop (20).withTrimmedLeft (356));
    r.removeFromTop (2);

    overview->setBounds (r.removeFromTop (84));
    r.removeFromTop (6);
    detail->setBounds (r.removeFromTop (150));
    r.removeFromTop (6);

    row = r.removeFromTop (28);
    previous.setBounds (row.removeFromLeft (100).reduced (1));
    next.setBounds (row.removeFromLeft (100).reduced (1));
    row.removeFromLeft (10);
    play.setBounds (row.removeFromLeft (100).reduced (1));
    skip.setBounds (row.removeFromLeft (110).reduced (1));
    r.removeFromTop (10);

    // Ajustes: a la izquierda el automatico, a la derecha los de mano
    auto left = r.removeFromTop (60);
    auto right = left.removeFromRight (left.getWidth() / 2 - 8);
    left.removeFromRight (16);
    automatic.setBounds (left.removeFromTop (28));
    left.removeFromTop (4);
    strengthLabel.setBounds (left.removeFromLeft (110));
    strength.setBounds (left.reduced (0, 1));
    auto top = right.removeFromTop (28);
    right.removeFromTop (4);
    sensitivityLabel.setBounds (top.removeFromLeft (130));
    sensitivity.setBounds (top.reduced (0, 1));
    lengthLabel.setBounds (right.removeFromLeft (130));
    length.setBounds (right.reduced (0, 1));
    r.removeFromTop (10);

    auto bottom = r.removeFromBottom (32);
    cancel.setBounds (bottom.removeFromRight (105).reduced (1));
    apply.setBounds (bottom.removeFromRight (105).reduced (1));
    listenLabel.setBounds (bottom.removeFromLeft (70));
    for (int i = 0; i < 3; ++i) listens[i].setBounds (bottom.removeFromLeft (i == 2 ? 150 : 105).reduced (0, 1));
    r.removeFromBottom (6);
    hint.setBounds (r.removeFromBottom (20));
    status.setBounds (r);
}

} // namespace txs
