#include "OfflinePanel.h"
#include "WindowPlace.h"
#include "Notice.h"
#include "ClipRepairPanel.h"
#include "PluginHosting.h"
#include "PluginPicker.h"
#include "PluginWindow.h"
#include "UiScale.h"
#include "VoiceLevelPanel.h"
#include "engine/Basics.h"
#include "engine/PluginShelf.h"
#include "engine/PluginTypes.h"

namespace txs
{

static OfflinePanel* current = nullptr;
using Service = OfflineChain::Service;

namespace
{
struct Window : juce::DialogWindow
{
    explicit Window (juce::LookAndFeel& l) : DialogWindow (T ("Procesado offline directo"), juce::Colour (0xff1b1e23), true)
    {
        setLookAndFeel (&l);
        setUsingNativeTitleBar (true);
    }

    ~Window() override                      { setLookAndFeel (nullptr); }
    void closeButtonPressed() override      { if (auto p = OfflinePanel::active()) p->finish(); }
};

juce::String prints (const OfflineChain::Chain& k)
{
    return juce::JSON::toString (OfflineChain::toVar (k.steps), true) + "|" + juce::String (k.before, 3) + "|" + juce::String (k.after, 3);
}

juce::String idsOf (const OfflineChain::Chain& k)   { juce::String s; for (auto& x : k.steps) s << x.uid << ";"; return s; }

juce::Array<te::AudioClipBase*> audioClips (te::SelectionManager& sm)
{
    juce::Array<te::AudioClipBase*> r;
    for (auto c : sm.getItemsOfType<te::AudioClipBase>())
        if (dynamic_cast<te::AudioTrack*> (c->getTrack()) != nullptr) r.add (c);
    return r;
}

bool alive (const te::AudioClipBase& c)     { return c.getTrack() != nullptr && c.state.getParent().isValid(); }
} // namespace

//==============================================================================
/** Vigila si se toca algo en un plugin: sus parametros y lo que no lo es. */
struct OfflinePanel::Watch : juce::AudioProcessorListener
{
    explicit Watch (te::Plugin::Ptr p) : plugin (std::move (p))
    {
        if (auto x = dynamic_cast<te::ExternalPlugin*> (plugin.get())) if (auto i = x->getAudioPluginInstance()) i->addListener (this);
        values = basics();
    }

    ~Watch() override
    {
        if (plugin == nullptr) return;
        plugin->hideWindowForShutdown();
        if (auto x = dynamic_cast<te::ExternalPlugin*> (plugin.get())) if (auto i = x->getAudioPluginInstance()) i->removeListener (this);
    }

    void audioProcessorParameterChanged (juce::AudioProcessor*, int, float) override                { touched = true; }
    void audioProcessorChanged (juce::AudioProcessor*, const ChangeDetails& d) override             { if (d.programChanged || d.nonParameterStateChanged) touched = true; }

    juce::String basics() const
    {
        juce::String s;
        if (auto b = dynamic_cast<BasicPlugin*> (plugin.get())) for (int i = 0; i < (int) b->info().params.size(); ++i) s << b->get (i) << ";";
        return s;
    }

    /** Se ha tocado y ya se ha soltado. */
    bool settled()
    {
        if (auto v = basics(); v != values) { values = v; touched = true; }
        const bool showing = plugin->windowState != nullptr && plugin->windowState->isWindowShowing();
        if (wasShowing && ! showing) touched = true;        // al cerrar su ventana se mira siempre
        wasShowing = showing;
        const auto t = juce::Time::getMillisecondCounter();

        if (touched.exchange (false))
        {
            if (! waiting) first = t;
            waiting = true;
            last = t;
        }

        // Hay plugins que avisan sin parar (medidores): a los dos segundos se mira igual
        if (! waiting || juce::ModifierKeys::currentModifiers.isAnyMouseButtonDown() || (t - last < 350 && t - first < 2000)) return false;
        waiting = false;
        return true;
    }

    te::Plugin::Ptr plugin;
    std::atomic<bool> touched { false };
    juce::String values;
    juce::uint32 first = 0, last = 0;
    bool waiting = false, wasShowing = false;
};

//==============================================================================
struct OfflinePanel::Row : juce::Component
{
    Row (OfflinePanel& p, OfflineChain::Step s) : owner (p), step (std::move (s))
    {
        HelpCatalog::tag (*this, "offline.chain");
        off.setClickingTogglesState (true);
        off.setToggleState (step.on, juce::dontSendNotification);
        off.setTooltip (T ("Activo o apagado"));
        off.onClick = [this] { owner.setOn (step.uid, off.getToggleState()); };
        x.setButtonText (juce::String::charToString (0x00d7));
        x.setTooltip (T ("Quitar este paso"));
        x.onClick = [this] { juce::MessageManager::callAsync ([p = juce::Component::SafePointer<OfflinePanel> (&owner), id = step.uid] { if (p != nullptr) p->remove (id); }); };
        for (auto* b : std::initializer_list<juce::Button*> { &off, &x }) { addAndMakeVisible (b); HelpCatalog::tag (*b, "offline.chain"); b->setWantsKeyboardFocus (false); }
    }

    void paint (juce::Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat().reduced (1.0f, 2.0f);
        const bool on = owner.chosen == step.uid;
        g.setColour (on ? txui::accent.withAlpha (0.25f) : juce::Colour (0xff262b32));
        g.fillRoundedRectangle (r, 5.0f);
        g.setColour (on ? txui::accent : txui::border);
        g.drawRoundedRectangle (r, 5.0f, 1.0f);
        g.setColour (step.on ? txui::text : txui::dim.withAlpha (0.6f));
        g.setFont (juce::FontOptions (14.0f));
        auto t = getLocalBounds().withTrimmedLeft (34).withTrimmedRight (30);
        const auto extra = missing ? T ("no está") : step.summary();
        g.setColour (missing ? txui::hot : txui::dim);
        const int w = juce::jmin (t.getWidth() / 2, juce::roundToInt (juce::GlyphArrangement::getStringWidth (juce::Font (juce::FontOptions (12.5f)), extra)) + 8);
        g.setFont (juce::FontOptions (12.5f));
        g.drawText (extra, t.removeFromRight (w), juce::Justification::centredRight, true);
        g.setColour (step.on ? txui::text : txui::dim.withAlpha (0.6f));
        g.setFont (juce::FontOptions (14.0f));
        g.drawText (step.title(), t, juce::Justification::centredLeft, true);
    }

    void resized() override
    {
        off.setBounds (6, (getHeight() - 20) / 2, 24, 20);
        x.setBounds (getWidth() - 26, (getHeight() - 20) / 2, 20, 20);
    }

    void mouseDown (const juce::MouseEvent&) override           { juce::Component::SafePointer<Row> me (this); owner.select (step.uid); if (me != nullptr) startY = getY(); }
    void mouseDoubleClick (const juce::MouseEvent&) override    { owner.openWindow (step.uid); }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (std::abs (e.getDistanceFromDragStartY()) < 5 && ! dragging) return;
        dragging = true;
        toFront (false);
        setTopLeftPosition (getX(), juce::jlimit (0, juce::jmax (0, getParentHeight() - getHeight()), startY + e.getDistanceFromDragStartY()));
    }

    void mouseUp (const juce::MouseEvent&) override
    {
        if (std::exchange (dragging, false))
            juce::MessageManager::callAsync ([p = juce::Component::SafePointer<OfflinePanel> (&owner), id = step.uid, to = (getY() + getHeight() / 2) / getHeight()] { if (p != nullptr) p->move (id, to); });
    }

    OfflinePanel& owner;
    OfflineChain::Step step;
    bool missing = false, dragging = false;
    int startY = 0;
    juce::ToggleButton off;
    juce::TextButton x;
};

//==============================================================================
/** Los ajustes del paso elegido. */
struct OfflinePanel::Controls : juce::Component
{
    explicit Controls (OfflinePanel& p) : owner (p)
    {
        HelpCatalog::tag (*this, "offline.settings");
        open.setButtonText (T ("Abrir su ventana"));
        open.onClick = [this] { owner.openWindow (uid); };
        HelpCatalog::tag (open, "offline.settings");
        addChildComponent (open);
    }

    void show (const OfflineChain::Step* s)
    {
        const auto shape = s != nullptr ? s->uid + s->type : juce::String();

        if (shape != shown)
        {
            shown = shape;
            uid = s != nullptr ? s->uid : juce::String();
            lines.clear();
            open.setVisible (s != nullptr && s->isPlugin());

            if (s != nullptr)
                if (auto i = OfflineChain::infoOf (s->type))
                    for (auto& p : i->params)
                        lines.add (new Line (*this, p));
        }

        loading = true;
        if (s != nullptr)
            for (auto l : lines)
            {
                const float v = s->get (l->param.id);
                if (l->box != nullptr) l->box->setSelectedItemIndex ((int) v, juce::dontSendNotification);
                else                   l->slider->setValue (v, juce::dontSendNotification);
                const juce::String id (l->param.id);
                const bool manual = s->type == "level" ? s->get ("auto") > 0.5f : s->get ("auto") > 2.5f;
                const bool needed = id == "uniformity" || id == "sensitivity" || id == "maxMs" ? manual : id != "breathDb" || s->get ("breaths") == 1.0f;
                l->setEnabled (needed);
                l->setAlpha (needed ? 1.0f : 0.4f);
            }
        loading = false;
        resized();
    }

    struct Line : juce::Component
    {
        Line (Controls& c, const OfflineChain::Param& p) : param (p)
        {
            name.setText (T (p.name), juce::dontSendNotification);
            addAndMakeVisible (name);

            if (p.choices != nullptr)
            {
                box = std::make_unique<juce::ComboBox>();
                box->addItemList (juce::StringArray::fromTokens (T (p.choices), "|", {}), 1);
                box->onChange = [this, &c] { if (! c.loading) c.owner.setValue (c.uid, param.id, (float) box->getSelectedItemIndex()); };
                addAndMakeVisible (*box);
                HelpCatalog::tag (*box, "offline.settings");
            }
            else
            {
                slider = std::make_unique<juce::Slider> (juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight);
                slider->setRange (p.min, p.max, p.step);
                slider->setDoubleClickReturnValue (true, p.def);
                slider->setTextBoxStyle (juce::Slider::TextBoxRight, false, 80, 24);
                if (*p.unit != 0) slider->setTextValueSuffix (" " + juce::String (p.unit));
                slider->onValueChange = [this, &c] { if (! c.loading) c.owner.setValue (c.uid, param.id, (float) slider->getValue(), slider->isMouseButtonDown()); };
                slider->onDragEnd = [this, &c] { c.owner.setValue (c.uid, param.id, (float) slider->getValue()); };
                addAndMakeVisible (*slider);
                HelpCatalog::tag (*slider, "offline.settings");
            }

            c.addAndMakeVisible (this);
        }

        void resized() override
        {
            auto r = getLocalBounds();
            name.setBounds (r.removeFromLeft (120));
            if (box != nullptr) box->setBounds (r.reduced (0, 2));
            else                slider->setBounds (r);
        }

        OfflineChain::Param param;
        juce::Label name;
        std::unique_ptr<juce::ComboBox> box;
        std::unique_ptr<juce::Slider> slider;
    };

    void resized() override
    {
        auto r = getLocalBounds();
        open.setBounds (r.removeFromTop (30).removeFromLeft (160));
        if (! lines.isEmpty()) r = getLocalBounds();
        for (auto l : lines) { l->setBounds (r.removeFromTop (28)); r.removeFromTop (4); }
    }

    OfflinePanel& owner;
    juce::OwnedArray<Line> lines;
    juce::TextButton open;
    juce::String shown, uid;
    bool loading = false;
};

//==============================================================================
/** Los cuatro bancos. Clic: lo aplica. Boton derecho: guardar ahi la cadena de ahora, renombrar, mover o quitar. */
struct OfflinePanel::Favourites : juce::Component
{
    struct Button : juce::TextButton
    {
        std::function<void()> menu;
        void mouseDown (const juce::MouseEvent& e) override     { if (e.mods.isPopupMenu()) menu(); else juce::TextButton::mouseDown (e); }
    };

    explicit Favourites (OfflinePanel& p) : owner (p)
    {
        for (int i = 0; i < OfflineFavourites::banks; ++i)
        {
            auto b = tabs.add (new Button());
            b->onClick = [this, i] { choose (i); };
            b->menu = [this, i] { bankMenu (i); };
            addAndMakeVisible (b);
        }

        for (int i = 0; i < OfflineFavourites::slots; ++i)
        {
            auto b = buttons.add (new Button());
            b->onClick = [this, i]
            {
                if (const auto& f = OfflineFavourites::get (bank, i); f.name.isEmpty()) menu (i);
                else owner.favourite (bank, i, juce::ModifierKeys::currentModifiers.isAltDown());
            };
            b->menu = [this, i] { menu (i); };
            addAndMakeVisible (b);
        }

        for (auto b : tabs) { HelpCatalog::tag (*b, "offline.favourites"); b->setWantsKeyboardFocus (false); }
        for (auto b : buttons) { HelpCatalog::tag (*b, "offline.favourites"); b->setWantsKeyboardFocus (false); }
        choose (juce::jlimit (0, OfflineFavourites::banks - 1, properties().getIntValue ("txOfflineBank")));
    }

    juce::PropertiesFile& properties()  { return owner.ctx.studio.getEngine().getPropertyStorage().getPropertiesFile(); }

    void choose (int b)
    {
        bank = b;
        properties().setValue ("txOfflineBank", b);
        refresh();
    }

    void refresh()
    {
        for (int i = 0; i < tabs.size(); ++i)
        {
            tabs[i]->setButtonText (OfflineFavourites::bankName (i));
            tabs[i]->setToggleState (i == bank, juce::dontSendNotification);
        }

        for (int i = 0; i < buttons.size(); ++i)
        {
            const auto& f = OfflineFavourites::get (bank, i);
            buttons[i]->setButtonText (f.name.isEmpty() ? "+" : f.name);
            buttons[i]->setAlpha (f.name.isEmpty() ? 0.5f : 1.0f);
            juce::StringArray what;
            for (auto& s : f.steps) what.add (s.title() + (s.summary().isEmpty() ? juce::String() : " " + s.summary()));
            buttons[i]->setTooltip (f.name.isEmpty() ? T ("Libre: pulsa para guardar aquí la cadena de ahora") : f.clear ? T ("Quita todo el procesado del clip") : what.joinIntoString ("  >  "));
        }
    }

    void ask (const juce::String& title, const juce::String& text, std::function<void (juce::String)> done)
    {
        auto w = std::make_shared<juce::AlertWindow> (title, juce::String(), juce::MessageBoxIconType::NoIcon, &owner);
        w->addTextEditor ("name", text, T ("Nombre"));
        w->addButton (T ("Guardar"), 1, juce::KeyPress (juce::KeyPress::returnKey));
        w->addButton (T ("Cancelar"), 0, juce::KeyPress (juce::KeyPress::escapeKey));
        w->enterModalState (true, juce::ModalCallbackFunction::create ([w, done, me = juce::Component::SafePointer<Favourites> (this)] (int r)
        {
            const auto n = w->getTextEditorContents ("name").trim();
            w->setVisible (false);
            if (r == 1 && n.isNotEmpty() && me != nullptr) { done (n); me->refresh(); }
        }));
    }

    void menu (int slot)
    {
        const auto f = OfflineFavourites::get (bank, slot);
        const bool used = f.name.isNotEmpty();
        juce::PopupMenu m;
        m.addItem (used ? T ("Guardar aquí la cadena de ahora…") : T ("Guardar la cadena de ahora…"), ! owner.now.steps.empty() && ! owner.mixed, false,
                   [this, slot, f] { ask (T ("Favorito"), f.name, [this, slot] (auto n) { owner.saveFavourite (bank, slot, n); }); });
        if (! used)
            m.addItem (T ("Botón «Clear»: quitar todo el procesado"), [this, slot] { OfflineFavourites::set (bank, slot, { "Clear", {}, true }); refresh(); });

        if (used)
        {
            m.addItem (T ("Aplicar en lugar de lo que haya (Alt + clic)"), owner.numClips() > 0, false, [this, slot] { owner.favourite (bank, slot, true); });
            m.addSeparator();
            m.addItem (T ("Cambiar el nombre…"), [this, slot, f] { ask (T ("Favorito"), f.name, [this, slot, f] (auto n) { auto x = f; x.name = n; OfflineFavourites::set (bank, slot, x); }); });
            m.addItem (T ("Mover a la izquierda"), slot > 0, false, [this, slot] { OfflineFavourites::swap (bank, slot, slot - 1); refresh(); });
            m.addItem (T ("Mover a la derecha"), slot + 1 < OfflineFavourites::slots, false, [this, slot] { OfflineFavourites::swap (bank, slot, slot + 1); refresh(); });
            m.addSeparator();
            m.addItem (T ("Vaciar este botón"), [this, slot] { OfflineFavourites::set (bank, slot, {}); refresh(); });
        }

        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (buttons[slot]).withDeletionCheck (*this));
    }

    void bankMenu (int b)
    {
        juce::PopupMenu m;
        m.addItem (T ("Cambiar el nombre del banco…"), [this, b] { ask (T ("Banco de favoritos"), OfflineFavourites::bankName (b), [b] (auto n) { OfflineFavourites::renameBank (b, n); }); });
        m.addItem (T ("Dejar el banco como venía…"), [this, b]
        {
            juce::AlertWindow::showAsync (juce::MessageBoxOptions().withTitle (OfflineFavourites::bankName (b)).withMessage (T ("Se pierden los favoritos que hayas guardado en este banco."))
                                            .withButton (T ("Dejar como venía")).withButton (T ("Cancelar")).withAssociatedComponent (this),
                                          [b, me = juce::Component::SafePointer<Favourites> (this)] (int r) { if (r == 1 && me != nullptr) { OfflineFavourites::restore (b); me->refresh(); } });
        });
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (tabs[b]).withDeletionCheck (*this));
    }

    void resized() override
    {
        auto r = getLocalBounds();
        auto top = r.removeFromTop (24);
        for (auto t : tabs) { t->setBounds (top.removeFromLeft (110)); top.removeFromLeft (4); }
        r.removeFromTop (6);
        const int w = r.getWidth() / 5, h = r.getHeight() / 2;
        for (int i = 0; i < buttons.size(); ++i)
            buttons[i]->setBounds (juce::Rectangle<int> (r.getX() + (i % 5) * w, r.getY() + (i / 5) * h, w, h).reduced (2));
    }

    OfflinePanel& owner;
    juce::OwnedArray<Button> tabs, buttons;
    int bank = 0;
};

//==============================================================================
OfflinePanel* OfflinePanel::active()        { return current; }

void OfflinePanel::show (AppContext& c, const juce::Array<te::AudioClipBase*>& clips)
{
    if (c.edit() == nullptr) return;
    if (auto p = VoiceLevelPanel::active()) p->finish (false);
    if (auto p = ClipRepairPanel::active()) p->finish (false);

    if (current != nullptr)
    {
        current->setClips (clips);
        if (auto w = current->getTopLevelComponent()) w->toFront (true);
        return;
    }

    auto w = new Window (c.lnf);
    auto p = new OfflinePanel (c);
    w->setContentOwned (UiScale::fitted (std::unique_ptr<juce::Component> (p), UiScale::screenFor (juce::TopLevelWindow::getActiveTopLevelWindow())).release(), true);
    w->centreWithSize (w->getWidth(), w->getHeight());
    w->setVisible (true);
    WindowPlace::keep (*w, "OfflinePanel");
    p->setClips (clips);
}

OfflinePanel::OfflinePanel (AppContext& c) : ctx (c)
{
    current = this;
    HelpCatalog::tag (*this, "offline.chain");
    autoApply = ctx.studio.getEngine().getPropertyStorage().getPropertiesFile().getBoolValue ("txOfflineAuto", true);

    title.setFont (juce::FontOptions (16.0f, juce::Font::bold));
    stepTitle.setFont (juce::FontOptions (15.0f, juce::Font::bold));
    stepHelp.setFont (juce::FontOptions (12.5f));
    stepHelp.setColour (juce::Label::textColourId, txui::dim);
    stepHelp.setJustificationType (juce::Justification::topLeft);
    status.setColour (juce::Label::textColourId, txui::dim);
    status.setMinimumHorizontalScale (0.75f);
    beforeLabel.setText (T ("Margen antes"), juce::dontSendNotification);
    afterLabel.setText (T ("Después"), juce::dontSendNotification);
    for (auto* l : { &title, &status, &stepTitle, &stepHelp, &beforeLabel, &afterLabel }) addAndMakeVisible (l);

    list.setViewedComponent (&rows, false);
    list.setScrollBarsShown (true, false);
    addAndMakeVisible (list);
    controls = std::make_unique<Controls> (*this);
    favourites = std::make_unique<Favourites> (*this);
    addAndMakeVisible (*controls);
    addAndMakeVisible (*favourites);

    for (auto* s : { &before, &after })
    {
        s->setSliderStyle (juce::Slider::LinearHorizontal);
        s->setTextBoxStyle (juce::Slider::TextBoxRight, false, 62, 22);
        s->setRange (0.0, 10.0, 0.1);
        s->setSkewFactorFromMidPoint (1.5);
        s->setTextValueSuffix (" s");
        s->onDragEnd = [this] { setMargins (before.getValue(), after.getValue()); };
        s->onValueChange = [this, s] { if (! s->isMouseButtonDown()) setMargins (before.getValue(), after.getValue()); };
        HelpCatalog::tag (*s, "offline.margins");
        addAndMakeVisible (s);
    }

    auto button = [this] (juce::TextButton& b, const juce::String& text, const char* help, std::function<void()> f)
    {
        b.setButtonText (text);
        b.onClick = std::move (f);
        HelpCatalog::tag (b, help);
        addAndMakeVisible (b);
    };
    button (addStep, T ("+ Añadir"), "offline.add", [this] { showAddMenu(); });
    button (clearButton, T ("Quitar todo"), "offline.add", [this]
    {
        now.steps.clear();
        changed (true);
    });
    button (playButton, T ("Reproducir en bucle"), "offline.listen", [this] { loop (! wasLoop.on); });
    button (compareButton, T ("Oír como estaba"), "offline.listen", [this] { compare (! comparing); });
    button (applyButton, T ("Aplicar"), "offline.auto", [this] { apply(); });
    button (fixButton, T ("Fijar proceso"), "offline.fix", [this] { fix(); });
    button (closeButton, T ("Cerrar"), "offline.chain", [this] { finish(); });
    automatic.setButtonText (T ("Auto aplicar"));
    automatic.setToggleState (autoApply, juce::dontSendNotification);
    automatic.onClick = [this] { setAutoApply (automatic.getToggleState()); };
    HelpCatalog::tag (automatic, "offline.auto");
    addAndMakeVisible (automatic);

    OfflineChain::beforeSave = [this] { readPlugins (true); if (autoApply && dirty) commit(); leaveLive(); };
    setSize (820, 640);
    startTimerHz (12);
}

OfflinePanel::~OfflinePanel()
{
    stopTimer();
    OfflineChain::beforeSave = nullptr;
    leaveLive();
    if (current == this) current = nullptr;
}

void OfflinePanel::release()
{
    leaveLive();
    watches.clear();
    clips.clear();
    now = {};
    loaded.clear();
    juce::MessageManager::callAsync ([p = juce::Component::SafePointer<OfflinePanel> (this)] { if (p != nullptr) p->finish(); });
}

void OfflinePanel::finish()
{
    if (std::exchange (finished, true)) return;
    readPlugins (true);
    if (autoApply && dirty) commit();
    if (wasLoop.on) loop (false);
    leaveLive();
    watches.clear();
    clips.clear();
    if (auto s = Service::active()) s->check();
    close();
}

void OfflinePanel::close()
{
    if (auto w = findParentComponentOfClass<juce::DialogWindow>())
    {
        w->setVisible (false);
        juce::MessageManager::callAsync ([p = juce::Component::SafePointer<juce::Component> (w)] { delete p.getComponent(); });
    }
}

//==============================================================================
void OfflinePanel::setClips (const juce::Array<te::AudioClipBase*>& wanted)
{
    std::vector<te::AudioClipBase::Ptr> next;
    for (auto c : wanted) if (dynamic_cast<te::WaveAudioClip*> (c) != nullptr) next.push_back (c);
    if (next == clips) return;

    if (! clips.empty())
    {
        readPlugins (true);
        if (autoApply && dirty) commit();
        if (wasLoop.on) loop (false);
    }

    leaveLive();
    watches.clear();
    clips = std::move (next);
    chosen.clear();
    comparing = false;
    load();
}

void OfflinePanel::load()
{
    dirty = false;
    mixed = false;
    now = clips.empty() ? OfflineChain::Chain() : OfflineChain::get (*clips[0]);
    loaded = idsOf (now) + prints (now);

    for (auto& c : clips)
        if (auto k = OfflineChain::get (*c); prints (k) != prints (now)) mixed = true;

    if (mixed) now.steps.clear();
    if (find (chosen) == nullptr) chosen = now.steps.empty() ? juce::String() : now.steps.front().uid;
    syncPlugins();
    rebuild();
}

OfflineChain::Step* OfflinePanel::find (const juce::String& uid)
{
    for (auto& s : now.steps) if (s.uid == uid) return &s;
    return nullptr;
}

void OfflinePanel::changed (bool commitNow)
{
    dirty = true;
    if (commitNow && autoApply) commit();
    syncPlugins();
    rebuild();
}

void OfflinePanel::commit()
{
    if (clips.empty() || mixed) return;
    dirty = false;
    clips[0]->edit.getUndoManager().beginNewTransaction (T ("Procesado offline"));

    for (auto& c : clips)
        if (alive (*c))
            if (auto r = OfflineChain::set (*c, now); r.failed())
                status.setText (r.getErrorMessage(), juce::dontSendNotification);

    loaded = idsOf (now) + prints (now);
}

void OfflinePanel::apply()      { readPlugins (true); commit(); rebuild(); }

void OfflinePanel::setAutoApply (bool on)
{
    autoApply = on;
    automatic.setToggleState (on, juce::dontSendNotification);
    ctx.studio.getEngine().getPropertyStorage().getPropertiesFile().setValue ("txOfflineAuto", on);
    if (on && dirty) commit();
    rebuild();
}

void OfflinePanel::add (OfflineChain::Step s)
{
    if (clips.empty()) return;

    if (mixed)      // a cada uno, detras de lo suyo
    {
        clips[0]->edit.getUndoManager().beginNewTransaction (T ("Procesado offline"));
        for (auto& c : clips) { auto k = OfflineChain::get (*c); k.steps = OfflineChain::append (k.steps, { s }); OfflineChain::set (*c, k); }
        return load();
    }

    chosen = s.uid;
    now.steps.push_back (std::move (s));
    changed (true);
}

void OfflinePanel::addPlugin (te::Plugin::Ptr p)
{
    if (p == nullptr) return;
    const auto s = OfflineChain::makePlugin (*p);
    if (! mixed) watches[s.uid] = std::make_unique<Watch> (p);
    add (s);
    openWindow (s.uid);
}

void OfflinePanel::remove (const juce::String& uid)
{
    now.steps.erase (std::remove_if (now.steps.begin(), now.steps.end(), [&] (auto& s) { return s.uid == uid; }), now.steps.end());
    if (chosen == uid) chosen = now.steps.empty() ? juce::String() : now.steps.back().uid;
    changed (true);
}

void OfflinePanel::move (const juce::String& uid, int to)
{
    auto it = std::find_if (now.steps.begin(), now.steps.end(), [&] (auto& s) { return s.uid == uid; });
    if (it == now.steps.end()) return;
    const int from = (int) (it - now.steps.begin());
    to = juce::jlimit (0, (int) now.steps.size() - 1, to);
    if (from == to) return rebuild();
    auto s = std::move (*it);
    now.steps.erase (it);
    now.steps.insert (now.steps.begin() + to, std::move (s));
    changed (true);
}

void OfflinePanel::setOn (const juce::String& uid, bool on)
{
    if (auto s = find (uid)) { s->on = on; changed (true); }
}

void OfflinePanel::setValue (const juce::String& uid, const juce::String& param, float v, bool dragging)
{
    auto s = find (uid);
    if (s == nullptr) return;

    if (s->get (param.toRawUTF8()) != v)
    {
        s->values[param] = v;
        dirty = true;
        if (s->type == "normalise" && param == "mode")      // cada medida tiene su objetivo habitual
            s->values["target"] = Normalize::defaultTarget (v == 0.0f ? Normalize::Mode::lufs : v == 1.0f ? Normalize::Mode::peak : Normalize::Mode::rms);
        // La ganancia se oye al arrastrar
        if (live != nullptr && s->type == "gain") if (auto stage = live->find (uid)) stage->gain = juce::Decibels::decibelsToGain (v);
    }

    if (! dragging && dirty) changed (true);
    else if (dragging) for (auto r : items) if (r->step.uid == uid) { r->step = *s; r->repaint(); }
}

void OfflinePanel::setMargins (double a, double b)
{
    if (std::abs (a - now.before) < 0.001 && std::abs (b - now.after) < 0.001) return;
    now.before = a;
    now.after = b;
    if (! now.steps.empty()) changed (true);
}

void OfflinePanel::select (const juce::String& uid)
{
    chosen = uid;
    controls->show (find (uid));
    if (auto s = find (uid))
    {
        stepTitle.setText (s->title(), juce::dontSendNotification);
        auto i = OfflineChain::infoOf (s->type);
        stepHelp.setText (i != nullptr ? T (i->help) : pluginOf (uid) != nullptr ? T ("Lo que cambies en su ventana se oye al momento si está sonando. Al soltar, se recalcula el clip.")
                                                                                : T ("Este plugin no está en el equipo, o está desactivado en Ajustes > Plugins. El clip conserva lo último que se calculó."), juce::dontSendNotification);
    }
    else
    {
        stepTitle.setText ({}, juce::dontSendNotification);
        stepHelp.setText (clips.empty() ? T ("Elige un clip en Edición.") : mixed ? T ("Los clips elegidos llevan cadenas distintas. Los favoritos y lo que añadas van detrás de lo que tenga cada uno. Para editar una cadena, elige un solo clip.")
                                                                                 : T ("Añade un proceso o un plugin, o pulsa un favorito."), juce::dontSendNotification);
    }
    rows.repaint();
    for (auto r : items) r->repaint();
}

te::Plugin* OfflinePanel::pluginOf (const juce::String& uid) const
{
    auto w = watches.find (uid);
    return w != watches.end() && w->second != nullptr ? w->second->plugin.get() : nullptr;
}

void OfflinePanel::openWindow (const juce::String& uid)
{
    if (auto p = pluginOf (uid)) p->showWindowExplicitly();
}

void OfflinePanel::favourite (int bank, int slot, bool replaceAll)
{
    if (clips.empty()) return;
    readPlugins (true);
    if (dirty && autoApply) commit();
    const auto& f = OfflineFavourites::get (bank, slot);

    if (! mixed)
    {
        if (f.name.isEmpty()) return;
        now.steps = f.clear ? OfflineChain::Steps() : OfflineChain::append (replaceAll ? OfflineChain::Steps() : now.steps, f.steps);
        chosen = now.steps.empty() ? juce::String() : now.steps.back().uid;
        return changed (true);
    }

    juce::Array<te::AudioClipBase*> all;
    for (auto& c : clips) all.add (c.get());
    applyFavourite (ctx, all, bank, slot, replaceAll);
    load();
}

void OfflinePanel::applyFavourite (AppContext& ctx, const juce::Array<te::AudioClipBase*>& clips, int bank, int slot, bool replaceAll)
{
    const auto& f = OfflineFavourites::get (bank, slot);
    if (clips.isEmpty() || f.name.isEmpty() || ctx.edit() == nullptr) return;
    ctx.edit()->getUndoManager().beginNewTransaction (T ("Procesado offline: ") + f.name);
    juce::String problem;

    for (auto c : clips)
        if (dynamic_cast<te::WaveAudioClip*> (c) != nullptr)
        {
            auto k = OfflineChain::get (*c);
            k.steps = f.clear ? OfflineChain::Steps() : OfflineChain::append (replaceAll ? OfflineChain::Steps() : k.steps, f.steps);
            if (auto r = OfflineChain::set (*c, k); r.failed()) problem = r.getErrorMessage();
        }

    if (problem.isNotEmpty())
        txs::notice (juce::MessageBoxIconType::WarningIcon, f.name, problem);
}

void OfflinePanel::saveFavourite (int bank, int slot, const juce::String& name)
{
    readPlugins (true);
    OfflineFavourites::set (bank, slot, { name, now.steps, false });
    favourites->refresh();
}

void OfflinePanel::fix()
{
    if (clips.empty()) return;
    readPlugins (true);
    if (dirty) commit();
    leaveLive();
    if (auto s = Service::active()) s->check();

    for (auto& c : clips)
        if (auto s = Service::active(); s != nullptr && s->isPending (*c))
        {
            pending = true;             // en cuanto este hecho
            return report();
        }

    pending = false;
    clips[0]->edit.getUndoManager().beginNewTransaction (T ("Fijar proceso"));
    juce::String problem;
    for (auto& c : clips) if (! OfflineChain::get (*c).steps.empty()) if (auto r = OfflineChain::fix (*c); r.failed()) problem = r.getErrorMessage();
    load();
    status.setText (problem.isNotEmpty() ? problem : T ("Fijado: el clip se queda con este audio y la cadena vuelve a estar vacía."), juce::dontSendNotification);
}

void OfflinePanel::compare (bool original)
{
    comparing = original;
    if (live != nullptr) live->bypass = original;
    compareButton.setToggleState (original, juce::dontSendNotification);
    report();
}

void OfflinePanel::loop (bool on)
{
    auto e = ctx.edit();
    if (e == nullptr || (on && clips.empty()) || on == wasLoop.on) return;
    auto& tr = e->getTransport();

    if (on)
    {
        wasLoop = { true, tr.looping.get(), tr.getLoopRange() };
        auto range = clips[0]->getEditTimeRange();
        for (auto& c : clips) range = range.getUnionWith (c->getEditTimeRange());
        tr.setLoopRange (range);
        tr.looping = true;
        tr.setPosition (range.getStart());
        tr.play (false);
    }
    else
    {
        tr.stop (false, false);
        tr.looping = wasLoop.looping;
        tr.setLoopRange (wasLoop.range);
        wasLoop.on = false;
    }

    playButton.setToggleState (on, juce::dontSendNotification);
    playButton.setButtonText (on ? T ("Parar") : T ("Reproducir en bucle"));
}

//==============================================================================
void OfflinePanel::syncPlugins()
{
    auto e = ctx.edit();
    if (e == nullptr) return;

    for (auto i = watches.begin(); i != watches.end();)
        i = find (i->first) == nullptr ? (leaveLive(), watches.erase (i)) : std::next (i);

    for (auto& s : now.steps)
        if (s.isPlugin() && ! watches.count (s.uid))
        {
            te::Plugin::Ptr p;
            auto make = [&] { p = OfflineChain::createPlugin (*e, s); };
            if (s.plugin.contains ("type=\"vst\"")) PluginHosting::load (s.name, this, [&] { make(); });
            else                                   make();
            if (p != nullptr) watches[s.uid] = std::make_unique<Watch> (p);
        }
}

void OfflinePanel::readPlugins (bool all)
{
    bool any = false;

    for (auto& [uid, w] : watches)
        if (const bool ready = w->settled(); ready || (all && (w->touched || w->waiting || w->wasShowing)))
            if (auto s = find (uid))
            {
                w->waiting = false;
                if (auto state = OfflineChain::stateOf (*w->plugin); state != s->plugin) { s->plugin = state; any = true; }
            }

    if (any)
    {
        dirty = true;
        if (autoApply) commit();
        report();
    }
}

void OfflinePanel::updateLive()
{
    auto s = Service::active();
    size_t first = 0;
    while (first < now.steps.size() && ! now.steps[first].isPlugin()) ++first;
    const bool useful = s != nullptr && clips.size() == 1 && ! mixed && first < now.steps.size() && alive (*clips[0]);

    if (! useful) return leaveLive();
    auto& c = *clips[0];
    for (auto i = first; i < now.steps.size(); ++i) if (now.steps[i].isPlugin() && now.steps[i].on && pluginOf (now.steps[i].uid) == nullptr) return leaveLive();

    // Lo de antes del primer plugin suena ya hecho, de un archivo; desde ahi, en directo
    const OfflineChain::Steps prefix (now.steps.begin(), now.steps.begin() + (int) first);
    if (! OfflineChain::isActive (c) && std::any_of (prefix.begin(), prefix.end(), [] (auto& x) { return x.on; })) return leaveLive();
    const auto file = s->request (c, prefix, now.before, now.after);
    if (file == juce::File()) return;               // se esta haciendo: sigue lo que hubiera

    juce::String shape = file.getFullPathName();
    bool measures = false;

    // Esos, solo en el archivo. Y un plugin apagado no se queda en la cadena: seguiria contando su latencia
    auto skipped = [] (const OfflineChain::Step& x) { return x.type == "declick" || x.type == "demouth" || (x.isPlugin() && ! x.on); };

    for (auto i = first; i < now.steps.size(); ++i)
    {
        const auto& x = now.steps[i];
        if (skipped (x)) continue;
        shape << "|" << x.uid;
        measures = measures || (x.on && (x.type == "normalise" || x.type == "level"));
    }

    auto gain = ClipGain::find (c);

    if (live == nullptr || shape != liveShape || gain == nullptr || gain->getInsert() != live)
    {
        auto next = std::make_shared<OfflineChain::LiveChain>();

        for (auto i = first; i < now.steps.size(); ++i)
        {
            const auto& x = now.steps[i];
            if (skipped (x)) continue;
            auto stage = std::make_unique<OfflineChain::LiveChain::Stage>();
            stage->uid = x.uid;
            if (x.isPlugin()) stage->plugin = pluginOf (x.uid);
            stage->on = x.on;
            next->stages.push_back (std::move (stage));
        }

        const auto own = ClipFormat::ownFile (c);
        if (live == nullptr) beforeLive = own;
        gain = ClipGain::ensure (c);
        if (gain == nullptr) return;
        s->hold (&c);
        next->bypass = comparing;
        gain->setInsert (next);
        live = next;
        liveClip = &c;
        liveShape = shape;

        if (own != file) ClipFormat::replaceFile (c, own, file, nullptr);
        else             c.edit.restartPlayback();
    }

    // Valores: sin rehacer nada
    if (measures && ! s->hasAnalysis (c, now) && ! juce::ModifierKeys::currentModifiers.isAnyMouseButtonDown())
        s->request (c, now.steps, now.before, now.after, true);

    const auto found = s->analysisOf (c, now);

    for (auto& x : now.steps)
        if (auto stage = live->find (x.uid))
        {
            stage->on = x.on;
            if (x.type == "gain") stage->gain = juce::Decibels::decibelsToGain (x.get ("db"));
            if (x.type == "polarity") stage->gain = -1.0f;
            if (auto g = found.gains.find (x.uid); g != found.gains.end()) stage->gain = juce::Decibels::decibelsToGain (g->second);
            if (auto l = found.lines.find (x.uid); l != found.lines.end()) stage->setLine (ClipGain::toPoints (l->second));
        }
}

void OfflinePanel::leaveLive()
{
    if (live == nullptr) return;
    auto s = Service::active();

    if (liveClip != nullptr && alive (*liveClip))
    {
        if (auto g = ClipGain::find (*liveClip); g != nullptr && g->getInsert() == live) g->setInsert (nullptr);

        // Como estaba: si la cadena ha cambiado, el servicio pone enseguida lo nuevo
        if (const auto own = ClipFormat::ownFile (*liveClip); beforeLive.existsAsFile() && own != beforeLive) ClipFormat::replaceFile (*liveClip, own, beforeLive, nullptr);
        else                                                                                                 liveClip->edit.restartPlayback();
    }

    live = nullptr;
    liveClip = nullptr;
    liveShape.clear();
    if (s != nullptr) { s->hold (nullptr); s->check(); }
}

void OfflinePanel::timerCallback()
{
    if (finished || ctx.edit() == nullptr) return;

    // Sigue a la seleccion. Con nada elegido se queda con el que estaba, salvo que ya no exista
    if (auto chosenClips = audioClips (ctx.selection()); ! chosenClips.isEmpty()) setClips (chosenClips);
    if (std::any_of (clips.begin(), clips.end(), [] (auto& c) { return ! alive (*c); })) setClips ({});

    readPlugins (false);

    // Deshacer, u otra ventana, han cambiado la cadena
    if (! clips.empty() && ! mixed && ! dirty)
        if (auto k = OfflineChain::get (*clips[0]); idsOf (k) + prints (k) != loaded)
        {
            for (auto& s : k.steps)
                if (auto p = pluginOf (s.uid))
                    if (auto old = find (s.uid); old == nullptr || old->plugin != s.plugin)
                    {
                        p->restorePluginStateFromValueTree (juce::ValueTree::fromXml (s.plugin));
                        watches[s.uid]->touched = false;
                    }
            load();
        }

    updateLive();
    if (pending) fix();
    report();
    if (wasLoop.on && ! ctx.edit()->getTransport().isPlaying()) loop (false);
}

void OfflinePanel::report()
{
    auto s = Service::active();
    int waiting = 0;
    juce::String problem;
    if (s != nullptr) for (auto& c : clips) { waiting += s->isPending (*c) ? 1 : 0; if (problem.isEmpty()) problem = s->errorOf (*c); }

    juce::String t = clips.empty() ? juce::String() : problem.isNotEmpty() ? problem
                   : waiting > 0 ? T ("Calculando") + (waiting > 1 ? " " + juce::String (waiting) + " clips" : juce::String()) + T ("… ") + juce::String (juce::roundToInt (s->progress() * 100.0)) + " %"
                   : dirty ? T ("Cambios sin aplicar.") : now.steps.empty() && ! mixed ? T ("Sin procesar.") : T ("Hecho.");
    if (live != nullptr && waiting == 0) t << (comparing ? T ("  Suena como estaba.") : T ("  Suena en directo."));
    if (pending) t = T ("Calculando para fijarlo…");
    status.setText (t, juce::dontSendNotification);
    status.setColour (juce::Label::textColourId, problem.isNotEmpty() ? txui::hot : txui::dim);
    applyButton.setEnabled (dirty && ! autoApply);
    fixButton.setEnabled (! clips.empty() && (mixed || ! now.steps.empty()));
    compareButton.setEnabled (live != nullptr || comparing);
}

void OfflinePanel::rebuild()
{
    title.setText (clips.empty() ? T ("Ningún clip elegido") : clips.size() == 1 ? clips[0]->getName() : juce::String ((int) clips.size()) + " clips", juce::dontSendNotification);
    items.clear();
    int y = 0;
    const int w = juce::jmax (100, list.getWidth() - list.getScrollBarThickness());

    for (auto& s : now.steps)
    {
        auto r = items.add (new Row (*this, s));
        r->missing = s.isPlugin() && pluginOf (s.uid) == nullptr;
        r->setBounds (0, y, w, 36);
        rows.addAndMakeVisible (r);
        y += 36;
    }

    rows.setSize (w, y);
    before.setValue (now.before, juce::dontSendNotification);
    after.setValue (now.after, juce::dontSendNotification);
    addStep.setEnabled (! clips.empty());
    clearButton.setEnabled (! now.steps.empty());
    playButton.setEnabled (! clips.empty());
    select (chosen);
    report();
}

//==============================================================================
void OfflinePanel::showAddMenu()
{
    juce::PopupMenu m;
    m.addItem ("Plugin…", [this] { showPlugins(); });
    m.addSeparator();
    for (auto& i : OfflineChain::types()) m.addItem (T (i.name), [this, type = juce::String (i.type)] { add (OfflineChain::make (type)); });
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (addStep).withDeletionCheck (*this));
}

void OfflinePanel::showPlugins()
{
    std::vector<PluginPicker::Item> all;
    juce::Component::SafePointer<OfflinePanel> me (this);

    for (auto info : Basics::all())
        all.push_back ({ juce::String::fromUTF8 (info->name), "TxSound", PluginTypes::of (info->category, {}, false), PluginPicker::Kind::basic, [me, info]
        {
            if (me != nullptr) if (auto e = me->ctx.edit()) me->addPlugin (Basics::create (*e, info->type));
        }, juce::String::fromUTF8 (info->help) });

    for (auto& d : PluginShelf::available (ctx.studio.getEngine()))
    {
        if (d.isInstrument) continue;
        const bool own = d.manufacturerName.containsIgnoreCase ("TxSound") || d.name.startsWithIgnoreCase ("TxSound");
        all.push_back ({ d.name, d.manufacturerName.isEmpty() ? T ("(Sin fabricante)") : d.manufacturerName, PluginTypes::of (d), own ? PluginPicker::Kind::txsound : PluginPicker::Kind::vst3, [me, d]
        {
            if (me == nullptr) return;
            PluginHosting::load (d.name, me, [me, d]
            {
                if (me != nullptr) if (auto e = me->ctx.edit()) me->addPlugin (e->getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, d));
            });
        }, d.descriptiveName });
    }

    PluginPicker::show (ctx, addStep, T ("Añadir un plugin a la cadena"), std::move (all), {}, false);
}

//==============================================================================
void OfflinePanel::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff1b1e23));
    g.setColour (juce::Colour (0xff15181c));
    g.fillRoundedRectangle (list.getBounds().expanded (4).toFloat(), 6.0f);
    g.setColour (txui::border);
    g.drawHorizontalLine (favourites->getY() - 10, 14.0f, (float) getWidth() - 14.0f);
    if (items.isEmpty())
    {
        g.setColour (txui::dim.withAlpha (0.6f));
        g.setFont (juce::FontOptions (13.0f));
        g.drawFittedText (mixed ? T ("Cadenas distintas") : T ("Cadena vacía"), list.getBounds(), juce::Justification::centred, 1);
    }
}

void OfflinePanel::resized()
{
    auto r = getLocalBounds().reduced (14);
    auto top = r.removeFromTop (26);
    status.setBounds (top.removeFromRight (380));
    status.setJustificationType (juce::Justification::centredRight);
    title.setBounds (top);
    r.removeFromTop (8);

    auto bottom = r.removeFromBottom (30);
    closeButton.setBounds (bottom.removeFromRight (90));
    bottom.removeFromRight (8);
    fixButton.setBounds (bottom.removeFromRight (120));
    bottom.removeFromRight (8);
    applyButton.setBounds (bottom.removeFromRight (90));
    bottom.removeFromRight (8);
    automatic.setBounds (bottom.removeFromRight (120));
    playButton.setBounds (bottom.removeFromLeft (165));
    bottom.removeFromLeft (8);
    compareButton.setBounds (bottom.removeFromLeft (140));
    r.removeFromBottom (12);
    favourites->setBounds (r.removeFromBottom (102));
    r.removeFromBottom (22);

    auto left = r.removeFromLeft (330);
    auto add = left.removeFromBottom (28);
    addStep.setBounds (add.removeFromLeft (120));
    clearButton.setBounds (add.removeFromRight (110));
    left.removeFromBottom (10);
    list.setBounds (left.reduced (4));

    r.removeFromLeft (18);
    stepTitle.setBounds (r.removeFromTop (24));
    stepHelp.setBounds (r.removeFromTop (54));
    r.removeFromTop (6);
    auto margins = r.removeFromBottom (26);
    beforeLabel.setBounds (margins.removeFromLeft (92));
    before.setBounds (margins.removeFromLeft (140));
    margins.removeFromLeft (8);
    afterLabel.setBounds (margins.removeFromLeft (64));
    after.setBounds (margins);
    r.removeFromBottom (8);
    controls->setBounds (r);

    const int w = juce::jmax (100, list.getWidth() - list.getScrollBarThickness());
    for (auto i : items) i->setSize (w, i->getHeight());
    rows.setSize (w, rows.getHeight());
}

} // namespace txs
