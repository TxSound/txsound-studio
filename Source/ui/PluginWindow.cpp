#include "PluginWindow.h"

namespace txs
{

#if JUCE_LINUX
 constexpr bool addToDesktopNow = false;
#else
 constexpr bool addToDesktopNow = true;
#endif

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
    setBoundsConstrained (getLocalBounds() + plugin.windowState->choosePositionForPluginWindow());

   #if JUCE_LINUX
    setAlwaysOnTop (true);
    addToDesktop();
   #endif

    updateStoredBounds = true;
}

PluginWindow::~PluginWindow()
{
    updateStoredBounds = false;
    plugin.edit.flushPluginStateIfNeeded (plugin);
    setEditor (nullptr);
}

void PluginWindow::show()
{
    setVisible (true);
    toFront (false);
    setBoundsConstrained (getBounds());
}

void PluginWindow::setEditor (std::unique_ptr<te::Plugin::EditorComponent> newEditor)
{
    setConstrainer (nullptr);
    editor.reset();

    if (newEditor != nullptr)
    {
        editor = std::move (newEditor);
        setContentNonOwned (editor.get(), true);
    }

    setResizable (editor == nullptr || editor->allowWindowResizing(), false);

    if (editor != nullptr && editor->allowWindowResizing())
        setConstrainer (editor->getBoundsConstrainer());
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
