#include "MainKey.h"

namespace txs::MainKey
{
namespace
{
const juce::Identifier acceptId ("txAccepts"), cancelId ("txCancels"), keepsId ("txKeepsKeys");

juce::Button* find (juce::Component& c, const juce::Identifier& id)
{
    for (auto* child : c.getChildren())
    {
        if (! child->isVisible()) continue;
        if (auto* b = dynamic_cast<juce::Button*> (child); b != nullptr && b->getProperties()[id]) return b;
        if (auto* b = find (*child, id)) return b;
    }
    return nullptr;
}

/** El campo en el que se escribe se queda la tecla: varias lineas, o una cifra que se da por buena con Intro. */
bool fieldWants (juce::Component* focused, bool enter)
{
    auto* text = dynamic_cast<juce::TextEditor*> (focused);
    if (text == nullptr) return false;
    if (enter && (text->isMultiLine() || text->onReturnKey != nullptr)) return true;
    if (! enter && text->onEscapeKey != nullptr) return true;
    return dynamic_cast<juce::Label*> (text->getParentComponent()) != nullptr;      // tambien el de un desplegable que se escribe
}
}

void accept (juce::Button& b, bool yes)     { b.getProperties().set (acceptId, yes); }
void cancel (juce::Button& b)               { b.getProperties().set (cancelId, true); }

bool press (juce::Component& inside, const juce::KeyPress& k)
{
    const bool enter = k == juce::KeyPress (juce::KeyPress::returnKey);
    if (! enter && k != juce::KeyPress (juce::KeyPress::escapeKey)) return false;

    auto* top = inside.getTopLevelComponent();
    if (auto* modal = juce::Component::getCurrentlyModalComponent(); modal != nullptr && modal != top && ! modal->isParentOf (top) && ! top->isParentOf (modal)) return false;
    if (auto* modal = juce::Component::getCurrentlyModalComponent(); modal != nullptr && modal->getName() == "menu") return false;

    auto* focused = juce::Component::getCurrentlyFocusedComponent();
    if (focused != nullptr && focused != top && ! top->isParentOf (focused)) focused = nullptr;
    for (auto* c = focused; c != nullptr; c = c->getParentComponent()) if (c->getProperties()[keepsId]) return false;
    if (fieldWants (focused, enter)) return false;

    auto* b = find (*top, enter ? acceptId : cancelId);
    if (b == nullptr || ! b->isEnabled() || ! b->isShowing() || b->isCurrentlyBlockedByAnotherModalComponent()) return false;
    b->triggerClick();
    return true;
}
}
