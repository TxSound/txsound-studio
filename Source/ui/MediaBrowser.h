#pragma once

#include "AppContext.h"
#include "engine/MediaPreview.h"

namespace txs
{

/**
    Navegador de medios (0.54): carpetas de efectos, samples y musicas del usuario, con buscador. Se escucha con un clic, se recorta
    y se le ponen fundidos en la onda de abajo, y se arrastra a la linea de tiempo (o «Poner en el cursor»). El archivo original no
    cambia: a la sesion va una copia entera, y el recorte y los fundidos son del clip.
*/
class MediaBrowser : public juce::Component,
                     public juce::DragAndDropContainer,
                     private juce::ListBoxModel,
                     private juce::ChangeListener,
                     private juce::Timer
{
public:
    /** place: poner un trozo en la pista elegida, en el cursor. Devuelve por que no se puede, o nada. */
    MediaBrowser (AppContext&, MediaIndex&, std::function<juce::String (const MediaPiece&)> place);
    ~MediaBrowser() override;

    void resized() override;
    void paint (juce::Graphics&) override;

    void setSearch (const juce::String&);
    int numShown() const                        { return (int) found.size(); }
    const MediaIndex::Item& shown (int i) const { return found[(size_t) i]; }
    void choose (int row, bool listen = true);
    void setPiece (const MediaPiece&);          // recorte y fundidos del elegido
    MediaPiece getPiece() const                 { return piece; }
    MediaPreview& getPreview()                  { return preview; }
    juce::String placeAtCursor();

private:
    class Wave;
    class Grip;
    struct Folders;

    int getNumRows() override                   { return (int) found.size(); }
    void paintListBoxItem (int, juce::Graphics&, int, int, bool) override;
    void listBoxItemClicked (int row, const juce::MouseEvent&) override;
    void listBoxItemDoubleClicked (int, const juce::MouseEvent&) override   { placeAtCursor(); }
    void returnKeyPressed (int) override        { placeAtCursor(); }
    void selectedRowsChanged (int) override;
    juce::var getDragSourceDescription (const juce::SparseSet<int>&) override;
    bool keyPressed (const juce::KeyPress&) override;
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void timerCallback() override;

    void search();
    void toggle();                              // escuchar o parar
    void updateStatus();
    MediaPiece pieceFor (const MediaIndex::Item&) const;

    AppContext& ctx;
    MediaIndex& index;
    std::function<juce::String (const MediaPiece&)> place;
    MediaPreview preview;
    std::vector<MediaIndex::Item> found;
    std::map<juce::String, MediaPiece> edited;      // lo recortado en esta ventana, por archivo
    MediaPiece piece;
    juce::String folder;
    bool changing = false;
    juce::uint32 messageUntil = 0;

    juce::TextEditor text;
    juce::ListBox list;
    std::unique_ptr<Folders> folders;
    juce::TextButton addButton, removeButton, playButton, placeButton;
    juce::ToggleButton loopButton, autoButton;
    juce::Slider level;
    juce::Label status;
    std::unique_ptr<Wave> wave;
    std::unique_ptr<Grip> grip;
    std::unique_ptr<juce::FileChooser> chooser;
};

} // namespace txs
