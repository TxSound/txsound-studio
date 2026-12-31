#include "FloatingWindow.h"
#include "PluginWindow.h"
#include "UiScale.h"

namespace txs
{

static juce::String keyFor (const juce::String& id)  { return "txWindow." + id; }

FloatingWindow::FloatingWindow (const juce::String& title, const juce::String& windowId, juce::PropertiesFile& p,
                                juce::ApplicationCommandManager& cm, juce::Rectangle<int> defaultSize)
    : DocumentWindow (title, juce::Colour (0xff0d0f12), DocumentWindow::allButtons, true),
      id (windowId), props (p), commands (cm)
{
    setUsingNativeTitleBar (true);
    setResizable (true, false);
    setResizeLimits (480, 320, 10000, 10000);
    addKeyListener (commands.getKeyMappings());
    restoreState (*this, props, id, defaultSize);
    restoring = false;
}

FloatingWindow::~FloatingWindow()
{
    removeKeyListener (commands.getKeyMappings());
    clearContentComponent();
}

void FloatingWindow::activeWindowStatusChanged()
{
    DocumentWindow::activeWindowStatusChanged();
    if (isActiveWindow()) PluginWindow::bringAllToFront();
}

void FloatingWindow::setView (juce::Component* c)
{
    const auto bounds = getBounds();
    restoring = true;
    setContentNonOwned (c, false);
    setBounds (bounds);        // el tamano lo manda la ventana, no la vista
    restoring = false;
}

void FloatingWindow::saveState()
{
    if (! restoring && isOnDesktop())
        saveState (*this, props, id);
}

void FloatingWindow::saveState (juce::DocumentWindow& w, juce::PropertiesFile& props, const juce::String& id)
{
    props.setValue (keyFor (id), w.getWindowStateAsString());
}

void FloatingWindow::restoreState (juce::DocumentWindow& w, juce::PropertiesFile& props, const juce::String& id,
                                   juce::Rectangle<int> defaultSize)
{
    const auto state = props.getValue (keyFor (id));

    if (state.isNotEmpty() && w.restoreWindowStateFromString (state))
    {
        // Si el monitor donde estaba ya no esta conectado, al principal
        auto& displays = juce::Desktop::getInstance().getDisplays();
        const auto centre = w.getBounds().getCentre();
        bool visible = false;

        for (auto& d : displays.displays)
            if (d.userArea.contains (centre))
                visible = true;

        if (visible)
        {
            // En una pantalla mas pequena que la de antes, o con mas escala, entera dentro
            if (const auto screen = UiScale::screenFor (&w); ! w.isFullScreen() && (w.getWidth() > screen.getWidth() || w.getHeight() > screen.getHeight() - 32))
                w.setBounds (w.getBounds().withSize (juce::jmin (w.getWidth(), screen.getWidth() - 16), juce::jmin (w.getHeight(), screen.getHeight() - 40)).constrainedWithin (screen.withTrimmedTop (32).reduced (4)));
            return;
        }
    }

    const auto screen = UiScale::screenFor (juce::TopLevelWindow::getActiveTopLevelWindow());
    const int width = juce::jmin (defaultSize.getWidth(), screen.getWidth() - 16), height = juce::jmin (defaultSize.getHeight(), screen.getHeight() - 40);
    w.centreWithSize (width, height);
    w.setBounds (w.getBounds().constrainedWithin (screen.withTrimmedTop (32).reduced (4)));
}

} // namespace txs
