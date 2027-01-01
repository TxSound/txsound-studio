#include "WindowPlace.h"
#include "PluginWindow.h"
#include "WindowMemory.h"
#include "WindowOwner.h"

namespace txs::WindowPlace
{
namespace
{
juce::PropertiesFile* props = nullptr;

/** Se borra con su ventana. */
struct Keeper final : juce::ComponentListener
{
    Keeper (juce::ResizableWindow& w, const juce::String& id) : keeper (w, *props, "txPlace2." + id, "txPlace." + id)
    {
        keeper.restore();
        w.addComponentListener (this);
    }

    void componentBeingDeleted (juce::Component&) override     { delete this; }

    WindowKeeper keeper;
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
    if (props != nullptr) new Keeper (w, id.retainCharacters ("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789"));
    if (auto* main = PluginWindow::getMainWindow()) WindowOwner::set (w, main);
}
} // namespace txs::WindowPlace
