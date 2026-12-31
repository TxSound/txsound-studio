#include "WindowPlace.h"
#include "PluginWindow.h"
#include "WindowOwner.h"

namespace txs::WindowPlace
{
namespace
{
juce::PropertiesFile* props = nullptr;

/** Se borra con su ventana. */
struct Keeper final : juce::ComponentListener
{
    Keeper (juce::ResizableWindow& w, juce::String k) : window (w), key (std::move (k)) { w.addComponentListener (this); }

    void componentMovedOrResized (juce::Component&, bool, bool) override
    {
        if (props == nullptr || ! window.isShowing() || window.isMinimised()) return;
        const auto b = window.getBounds();
        props->setValue (key, juce::String (b.getX()) + " " + juce::String (b.getY()) + (window.isResizable() ? " " + juce::String (b.getWidth()) + " " + juce::String (b.getHeight()) : juce::String()));
    }

    void componentBeingDeleted (juce::Component&) override     { delete this; }

    juce::ResizableWindow& window;
    const juce::String key;
};

struct Owners final : juce::FocusChangeListener
{
    Owners()                { juce::Desktop::getInstance().addFocusChangeListener (this); }
    ~Owners() override      { juce::Desktop::getInstance().removeFocusChangeListener (this); }

    void globalFocusChanged (juce::Component* c) override
    {
        auto* top = c != nullptr ? c->getTopLevelComponent() : nullptr;
        auto* main = PluginWindow::getMainWindow();
        if (main == nullptr || top == nullptr || top == main || ! top->isOnDesktop() || WindowOwner::get (*top) != nullptr) return;
        if (dynamic_cast<juce::DialogWindow*> (top) != nullptr || dynamic_cast<juce::AlertWindow*> (top) != nullptr) WindowOwner::set (*top, main);
    }
};

std::unique_ptr<Owners> owners;
} // namespace

void install (juce::PropertiesFile* p)
{
    props = p;
    if (p != nullptr && owners == nullptr) owners = std::make_unique<Owners>();
    if (p == nullptr) owners.reset();
}

void keep (juce::ResizableWindow& w, const juce::String& id)
{
    const auto key = "txPlace." + id.retainCharacters ("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789");
    const auto saved = juce::StringArray::fromTokens (props != nullptr ? props->getValue (key) : juce::String(), " ", {});

    if (saved.size() >= 2)
    {
        auto b = w.getBounds().withPosition (saved[0].getIntValue(), saved[1].getIntValue());
        if (w.isResizable() && saved.size() >= 4) b.setSize (juce::jmax (200, saved[2].getIntValue()), juce::jmax (120, saved[3].getIntValue()));

        // En una pantalla que ya no esta, o casi fuera: como si fuera la primera vez. Si solo asoma, se mete dentro
        for (auto& d : juce::Desktop::getInstance().getDisplays().displays)
            if (d.userArea.contains (b.getCentre()))
            {
                const auto area = d.userArea;
                b.setSize (juce::jmin (b.getWidth(), area.getWidth()), juce::jmin (b.getHeight(), area.getHeight() - 32));
                b.setPosition (juce::jlimit (area.getX(), area.getRight() - b.getWidth(), b.getX()), juce::jlimit (area.getY() + 32, juce::jmax (area.getY() + 32, area.getBottom() - b.getHeight()), b.getY()));
                w.setBounds (b);
                break;
            }
    }

    if (auto* main = PluginWindow::getMainWindow()) WindowOwner::set (w, main);
    new Keeper (w, key);
}
} // namespace txs::WindowPlace
