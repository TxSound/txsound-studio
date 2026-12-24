#pragma once

#include "AppContext.h"
#include "engine/Texts.h"

namespace txs
{
class EditView;

/** La pista de textos, debajo de la de video: cada frase es un bloque del color de su tipo. Se mueven y se recortan como los clips,
    y con doble clic se escribe encima. */
class TextLane : public juce::Component
{
public:
    TextLane (EditView&, AppContext&);
    ~TextLane() override;

    void sessionChanged();
    void refresh();                                     // el reloj de la edicion
    int wantedHeight() const;                           // 0: no se ve
    void resized() override;

    juce::Array<Texts::Item> selected() const;
    bool hasSelection() const                           { return ! selected().isEmpty(); }
    void select (const Texts::Item&, bool add);
    void deselect()                                     { chosen.clear(); }
    void removeSelected();                              // con su paso de deshacer

    Texts::Item addAt (double t);                       // uno vacio, listo para escribir
    void editText (const Texts::Item&);
    bool isEditing() const                              { return editor != nullptr; }

    std::function<void()> onStyleChange;                // como se ven se ha cambiado
    std::function<void()> onPanel;                      // abrir la ventana de textos

    static void addStyleItems (juce::PopupMenu&, juce::PropertiesFile&, std::function<void()> onChange);
    void addItemMenu (juce::PopupMenu&, const Texts::Item&, double t);

private:
    class Strip;
    class Header;

    EditView& owner;
    AppContext& ctx;
    juce::StringArray chosen;
    std::unique_ptr<Strip> strip;
    std::unique_ptr<Header> header;
    std::unique_ptr<juce::TextEditor> editor;
    juce::String editing, lastLook;
    float lastCursor = -1.0f;
    void closeEditor (bool keep);
};
} // namespace txs
