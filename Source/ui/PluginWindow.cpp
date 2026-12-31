#include "PluginWindow.h"
#include "KeyMenu.h"
#include "WindowOwner.h"
#include "BasicEditor.h"
#include "PluginShots.h"

namespace txs
{

#if JUCE_LINUX
 constexpr bool addToDesktopNow = false;
#else
 constexpr bool addToDesktopNow = true;
#endif

/** El editor con una barra encima para elegir la llave. Sigue el tamano del editor, que manda. */
struct PluginWindow::KeyFrame : public juce::Component,
                                private juce::Timer
{
    static constexpr int barHeight = 28;

    KeyFrame (te::Plugin& p, te::Plugin::EditorComponent& e) : plugin (p), editor (e)
    {
        key.setWantsKeyboardFocus (false);
        key.onClick = [this] { keyMenu (plugin).showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&key)); };
        HelpCatalog::tag (key, "mix.key");
        addAndMakeVisible (key);
        addAndMakeVisible (editor);
        timerCallback();
        childBoundsChanged (&editor);
        startTimerHz (5);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colour (0xff1b1e23));
    }

    void childBoundsChanged (juce::Component* c) override
    {
        if (c == &editor && ! busy)
            setSize (editor.getWidth(), editor.getHeight() + barHeight);
    }

    void resized() override
    {
        const juce::ScopedValueSetter<bool> s (busy, true);
        auto r = getLocalBounds();
        key.setBounds (r.removeFromTop (barHeight).reduced (4, 3).removeFromLeft (260));
        editor.setBounds (r);
    }

    void timerCallback() override
    {
        auto s = Sidechain::source (plugin);
        key.setButtonText (T ("Llave (sidechain): ") + (s != nullptr ? s->getName() : juce::String ("ninguna")));
    }

    /** Los limites del editor, contando la barra. */
    struct Limits : juce::ComponentBoundsConstrainer
    {
        explicit Limits (te::Plugin::EditorComponent& e) : editor (e) {}

        void checkBounds (juce::Rectangle<int>& b, const juce::Rectangle<int>& old, const juce::Rectangle<int>& area,
                          bool top, bool left, bool bottom, bool right) override
        {
            if (auto inner = editor.getBoundsConstrainer())
            {
                b.removeFromTop (barHeight);
                inner->checkBounds (b, old.withTrimmedTop (barHeight), area, top, left, bottom, right);
                b.setTop (b.getY() - barHeight);
            }
        }

        te::Plugin::EditorComponent& editor;
    };

    te::Plugin& plugin;
    te::Plugin::EditorComponent& editor;
    Limits limits { editor };
    juce::TextButton key;
    bool busy = false;
};

PluginWindow::PluginWindow (te::Plugin& p)
    : DocumentWindow (p.getName(), juce::Colours::black, DocumentWindow::closeButton, addToDesktopNow),
      plugin (p)
{
    getConstrainer()->setMinimumOnscreenAmounts (0x10000, 50, 30, 50);
    setResizeLimits (100, 50, 4000, 4000);
    setUsingNativeTitleBar (true);

    if (auto track = p.getOwnerTrack())
        setName (track->getName() + "  |  " + p.getName());

    recreateEditor();
    {
        const auto wanted = plugin.windowState->choosePositionForPluginWindow();
        juce::Array<juce::Rectangle<int>> others;

        for (auto w : windows())
            if (w->isVisible())
                others.add (w->getBounds());

        // Movida antes por el usuario: donde la dejo, salvo que ahora haya otra justo ahi
        bool same = false;
        for (auto& o : others) same = same || o.getPosition().getDistanceFrom (wanted) < 24;

        auto position = wanted;

        if (! plugin.windowState->lastWindowBounds || same)
            if (auto display = juce::Desktop::getInstance().getDisplays().getDisplayForPoint (wanted))
                position = freeSpot (display->userArea, wanted, getWidth(), getHeight() + 32, others);

        setBoundsConstrained (getLocalBounds() + position);
    }

   #if JUCE_LINUX
    setAlwaysOnTop (true);
    addToDesktop();
   #endif

    updateStoredBounds = true;
    windows().add (this);
}

juce::Array<PluginWindow*>& PluginWindow::windows()     { static juce::Array<PluginWindow*> w; return w; }
int PluginWindow::numOpen()                             { return windows().size(); }

static juce::Component::SafePointer<juce::Component>& mainWindow()   { static juce::Component::SafePointer<juce::Component> w; return w; }

juce::Component* PluginWindow::getMainWindow()     { return mainWindow(); }

void PluginWindow::setMainWindow (juce::Component* w)
{
    mainWindow() = w;
    for (auto p : windows()) WindowOwner::set (*p, w);
}

void PluginWindow::bringAllToFront()
{
    for (auto w : windows())
        if (w->isVisible() && ! w->isMinimised())
            w->toFront (false);
}

void PluginWindow::closeAll()
{
    for (auto w : juce::Array<PluginWindow*> (windows()))
        w->userTriedToCloseWindow();
}

juce::Point<int> PluginWindow::freeSpot (juce::Rectangle<int> screen, juce::Point<int> preferred, int w, int h, const juce::Array<juce::Rectangle<int>>& others)
{
    const auto isFree = [&] (juce::Rectangle<int> r)
    {
        for (auto& o : others)
            if (o.expanded (4).intersects (r))
                return false;

        return screen.contains (r);
    };

    if (isFree ({ preferred.x, preferred.y, w, h }))
        return preferred;

    juce::Point<int> best;
    double nearest = 1.0e9;

    // Al lado, encima o debajo de alguna de las que hay
    for (auto& o : others)
        for (auto p : { juce::Point<int> (o.getRight() + 12, o.getY()), { o.getX() - w - 12, o.getY() }, { o.getX(), o.getBottom() + 12 }, { o.getX(), o.getY() - h - 12 } })
            if (isFree ({ p.x, p.y, w, h }))
                if (const double d = p.getDistanceFrom (preferred); d < nearest) { nearest = d; best = p; }

    if (nearest < 1.0e9)
        return best;

    auto p = preferred;

    for (int i = 0; i < 40; ++i)
    {
        bool taken = false;
        for (auto& o : others) taken = taken || o.getPosition().getDistanceFrom (p) < 24;
        if (! taken) break;
        p += juce::Point<int> (32, 32);
        if (p.y + h / 2 > screen.getBottom() || p.x + w / 2 > screen.getRight()) p = screen.getPosition() + juce::Point<int> (40 + 16 * i, 40);
    }

    return p;
}

PluginWindow::~PluginWindow()
{
    updateStoredBounds = false;
    windows().removeFirstMatchingValue (this);

    // Al cerrar una, Windows pasa a la ventana de Studio de detras y la pone encima de las otras de plugins
    if (! windows().isEmpty())
        for (int ms : { 30, 200 })
            juce::Timer::callAfterDelay (ms, [] { if (juce::Process::isForegroundProcess() && juce::ModalComponentManager::getInstance()->getNumModalComponents() == 0) bringAllToFront(); });

    plugin.edit.flushPluginStateIfNeeded (plugin);
    setEditor (nullptr);
}

void PluginWindow::show()
{
    WindowOwner::set (*this, mainWindow());
    setVisible (true);
    toFront (false);
    setBoundsConstrained (getBounds());
}

void PluginWindow::setEditor (std::unique_ptr<te::Plugin::EditorComponent> newEditor)
{
    setConstrainer (nullptr);
    clearContentComponent();
    frame.reset();
    editor.reset();

    if (newEditor != nullptr)
    {
        editor = std::move (newEditor);

        if (Sidechain::canReceive (plugin))
        {
            frame = std::make_unique<KeyFrame> (plugin, *editor);
            setContentNonOwned (frame.get(), true);
        }
        else
        {
            setContentNonOwned (editor.get(), true);
        }
    }

    setResizable (editor == nullptr || editor->allowWindowResizing(), false);

    if (editor != nullptr && editor->allowWindowResizing())
    {
        auto own = editor->getBoundsConstrainer();
        setConstrainer (own != nullptr && frame != nullptr ? &frame->limits : own);
    }
}

std::unique_ptr<juce::Component> PluginWindow::create (te::Plugin& plugin)
{
    if (auto ext = dynamic_cast<te::ExternalPlugin*> (&plugin))
        if (ext->getAudioPluginInstance() == nullptr)
            return nullptr;

    auto w = std::make_unique<PluginWindow> (plugin);

    if (w->getEditor() == nullptr)
        return {};

    w->show();
    PluginShots::windowOpened (*w, *w->getEditor(), plugin);
    return w;
}

namespace
{
    /** Editor generico (un deslizador por parametro) para los plugins internos sin interfaz propia. */
    struct GenericEditor : public te::Plugin::EditorComponent,
                           private juce::Timer
    {
        explicit GenericEditor (te::Plugin& p)
        {
            for (auto param : p.getAutomatableParameters())
            {
                auto row = std::make_unique<Row>();
                row->param = param;
                row->label.setText (param->getParameterName(), juce::dontSendNotification);
                auto range = param->getValueRange();
                row->slider.setRange (range.getStart(), range.getEnd(), 0.0);
                row->slider.setValue (param->getCurrentValue(), juce::dontSendNotification);
                row->slider.setSliderStyle (juce::Slider::LinearHorizontal);
                row->slider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 90, 20);
                row->slider.textFromValueFunction = [pp = param] (double v)
                {
                    auto s = pp->valueToString ((float) v);

                    if (s.containsOnly ("-0123456789.") && s.length() > 7)
                        s = juce::String (v, std::abs (v) >= 100.0 ? 0 : 2);

                    return s + (pp->getLabel().isNotEmpty() ? " " + pp->getLabel() : juce::String());
                };
                row->slider.onValueChange = [r = row.get()] { r->param->setParameter ((float) r->slider.getValue(), juce::sendNotification); };
                row->slider.onDragStart = [p = param] { p->parameterChangeGestureBegin(); };
                row->slider.onDragEnd = [p = param] { p->parameterChangeGestureEnd(); };
                addAndMakeVisible (row->label);
                addAndMakeVisible (row->slider);
                rows.push_back (std::move (row));
            }

            setSize (460, juce::jmax (60, 12 + (int) rows.size() * 30));
            startTimerHz (20);
        }

        bool allowWindowResizing() override                          { return true; }
        juce::ComponentBoundsConstrainer* getBoundsConstrainer() override { return nullptr; }

        void paint (juce::Graphics& g) override { g.fillAll (juce::Colour (0xff1b1e23)); }

        void resized() override
        {
            auto r = getLocalBounds().reduced (6);

            for (auto& row : rows)
            {
                auto line = r.removeFromTop (30);
                row->label.setBounds (line.removeFromLeft (140));
                row->slider.setBounds (line);
            }
        }

        void timerCallback() override
        {
            for (auto& row : rows)
                if (! row->slider.isMouseButtonDown())
                    row->slider.setValue (row->param->getCurrentValue(), juce::dontSendNotification);
        }

        struct Row
        {
            te::AutomatableParameter::Ptr param;
            juce::Label label;
            juce::Slider slider;
        };

        std::vector<std::unique_ptr<Row>> rows;
    };
}

void PluginWindow::recreateEditor()
{
    setEditor (nullptr);

    auto ed = plugin.createEditor();

    if (auto basic = dynamic_cast<BasicPlugin*> (&plugin))
        ed = createBasicEditor (*basic);

    if (ed == nullptr && dynamic_cast<te::ExternalPlugin*> (&plugin) == nullptr)
        ed = std::make_unique<GenericEditor> (plugin);

    setEditor (std::move (ed));
}

void PluginWindow::recreateEditorAsync()
{
    setEditor (nullptr);

    juce::Timer::callAfterDelay (50, [sp = juce::Component::SafePointer<PluginWindow> (this)]
    {
        if (sp != nullptr)
            sp->recreateEditor();
    });
}

void PluginWindow::moved()
{
    if (updateStoredBounds)
    {
        plugin.windowState->lastWindowBounds = getBounds();
        plugin.edit.pluginChanged (plugin);
    }
}

} // namespace txs
