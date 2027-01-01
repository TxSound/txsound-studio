#include "FloatingWindow.h"
#include "PluginWindow.h"
#include "UiScale.h"

namespace txs
{

FloatingWindow::FloatingWindow (const juce::String& title, const juce::String& id, juce::PropertiesFile& props,
                                juce::ApplicationCommandManager& cm, juce::Rectangle<int> defaultSize)
    : DocumentWindow (title, juce::Colour (0xff0d0f12), DocumentWindow::allButtons, true),
      commands (cm)
{
    setUsingNativeTitleBar (true);
    setResizable (true, false);
    setResizeLimits (480, 320, 10000, 10000);
    addKeyListener (commands.getKeyMappings());
    keeper = keep (*this, props, id, defaultSize);
}

FloatingWindow::~FloatingWindow()
{
    keeper.reset();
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
    setContentNonOwned (c, false);
    if (! isFullScreen()) setBounds (bounds);        // el tamano lo manda la ventana, no la vista
}

std::unique_ptr<WindowKeeper> FloatingWindow::keep (juce::DocumentWindow& w, juce::PropertiesFile& props, const juce::String& id, juce::Rectangle<int> defaultSize)
{
    auto keeper = std::make_unique<WindowKeeper> (w, props, "txWindow2." + id, "txWindow." + id);
    if (keeper->restore()) return keeper;

    const auto screen = UiScale::screenFor (juce::TopLevelWindow::getActiveTopLevelWindow());
    const int width = juce::jmin (defaultSize.getWidth(), screen.getWidth() - 16), height = juce::jmin (defaultSize.getHeight(), screen.getHeight() - 40);
    w.centreWithSize (width, height);
    w.setBounds (w.getBounds().constrainedWithin (screen.withTrimmedTop (32).reduced (4)));
    keeper->setNormalBounds (w.getBounds());
    return keeper;
}

} // namespace txs
