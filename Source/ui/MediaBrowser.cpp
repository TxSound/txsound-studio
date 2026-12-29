#include "MediaBrowser.h"

namespace txs
{

static juce::String lengthText (double s)
{
    return s < 60.0 ? juce::String (s, 1).replaceCharacter ('.', ',') + " s" : juce::String::formatted ("%d:%02d", (int) s / 60, (int) s % 60);
}

//==============================================================================
/** La onda del elegido: bordes para recortar, tiradores de arriba para los fundidos, y clic para oir desde ahi. */
class MediaBrowser::Wave : public juce::Component,
                           private juce::ChangeListener
{
public:
    explicit Wave (MediaBrowser& o) : owner (o)
    {
        formats.registerBasicFormats();
        thumb.addChangeListener (this);
        HelpCatalog::tag (*this, "media.wave");
    }

    ~Wave() override                            { thumb.removeChangeListener (this); }

    void setFile (const juce::File& f)
    {
        if (f == file) return;
        file = f;
        thumb.setSource (f.existsAsFile() ? new juce::FileInputSource (f) : nullptr);
        repaint();
    }

    double total() const                        { return juce::jmax (0.001, thumb.getTotalLength()); }
    float x (double t) const                    { return 6.0f + (float) (t / total()) * (float) (getWidth() - 12); }
    double time (float px) const                { return juce::jlimit (0.0, total(), (px - 6.0f) / (double) juce::jmax (1, getWidth() - 12) * total()); }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colour (0xff101317));
        const auto& p = owner.piece;

        if (! file.existsAsFile())
        {
            g.setColour (txui::dim);
            g.setFont (juce::FontOptions (13.0f));
            g.drawText (T ("Elige un archivo para oírlo y recortarlo"), getLocalBounds(), juce::Justification::centred);
            return;
        }

        const auto area = getLocalBounds().reduced (6, 10);
        const float a = x (p.in), b = x (p.out), h = (float) getHeight();
        g.setColour (txui::accent.withAlpha (0.75f));
        thumb.drawChannels (g, area, 0.0, total(), 1.0f);
        g.setColour (juce::Colour (0xc0101317));                    // lo que se recorta
        g.fillRect (juce::Rectangle<float> (0.0f, 0.0f, a, h));
        g.fillRect (juce::Rectangle<float>::leftTopRightBottom (b, 0.0f, (float) getWidth(), h));

        g.setColour (juce::Colours::white.withAlpha (0.8f));        // fundidos
        g.drawLine (a, h - 4.0f, x (p.in + p.fadeIn), 5.0f, 1.4f);
        g.drawLine (x (p.out - p.fadeOut), 5.0f, b, h - 4.0f, 1.4f);
        for (float at : { x (p.in + p.fadeIn), x (p.out - p.fadeOut) }) g.fillRect (at - 4.0f, 1.0f, 8.0f, 8.0f);
        g.setColour (txui::accent);
        for (float at : { a, b }) g.fillRect (at - 1.0f, 0.0f, 2.0f, h);

        if (owner.preview.isPlaying())
        {
            g.setColour (juce::Colours::white);
            g.fillRect (x (owner.preview.getPosition()), 0.0f, 1.0f, h);
        }
    }

    enum class Grab { none, in, out, fadeIn, fadeOut };

    Grab grabAt (juce::Point<float> m) const
    {
        const auto& p = owner.piece;
        const auto close = [&m] (float at) { return std::abs (m.x - at) < 7.0f; };

        if (m.y < 14.0f)
        {
            // Los dos juntos en un borde: el que tiene sitio para moverse
            if (close (x (p.in + p.fadeIn)))    return Grab::fadeIn;
            if (close (x (p.out - p.fadeOut)))  return Grab::fadeOut;
        }
        return close (x (p.in)) ? Grab::in : close (x (p.out)) ? Grab::out : Grab::none;
    }

    void mouseMove (const juce::MouseEvent& e) override
    {
        const auto g = grabAt (e.position);
        setMouseCursor (g == Grab::none ? juce::MouseCursor::NormalCursor : g == Grab::in || g == Grab::out ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::PointingHandCursor);
    }

    void mouseDown (const juce::MouseEvent& e) override     { grab = file.existsAsFile() ? grabAt (e.position) : Grab::none; }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        auto p = owner.piece;
        const double t = time (e.position.x), least = 0.02;

        if (grab == Grab::in)               p.in = juce::jmin (t, p.out - least);
        else if (grab == Grab::out)         p.out = juce::jmax (t, p.in + least);
        else if (grab == Grab::fadeIn)      p.fadeIn = juce::jlimit (0.0, p.length() - p.fadeOut, t - p.in);
        else if (grab == Grab::fadeOut)     p.fadeOut = juce::jlimit (0.0, p.length() - p.fadeIn, p.out - t);
        else return;

        owner.setPiece (p);
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        if (grab == Grab::none && file.existsAsFile() && ! e.mouseWasDraggedSinceMouseDown())
            if (const double t = time (e.position.x); t >= owner.piece.in && t < owner.piece.out) owner.preview.play (t);
        grab = Grab::none;
    }

    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        auto p = owner.piece;
        const auto g = grabAt (e.position);
        if (g == Grab::in) p.in = 0.0;
        else if (g == Grab::out) p.out = total();
        else if (g == Grab::fadeIn) p.fadeIn = 0.0;
        else if (g == Grab::fadeOut) p.fadeOut = 0.0;
        else return;
        owner.setPiece (p);
    }

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override     { repaint(); }

    MediaBrowser& owner;
    juce::AudioFormatManager formats;
    juce::AudioThumbnailCache cache { 32 };
    juce::AudioThumbnail thumb { 256, formats, cache };
    juce::File file;
    Grab grab = Grab::none;
};

/** Para llevarse el trozo tal como esta en la onda. */
class MediaBrowser::Grip : public juce::Component
{
public:
    explicit Grip (MediaBrowser& o) : owner (o)
    {
        HelpCatalog::tag (*this, "media.drag");
        setMouseCursor (juce::MouseCursor::DraggingHandCursor);
    }

    void paint (juce::Graphics& g) override
    {
        const bool on = owner.piece.length() > 0.0;
        g.setColour (juce::Colour (0xff26323c));
        g.fillRoundedRectangle (getLocalBounds().toFloat().reduced (1.0f), 4.0f);
        g.setColour (on ? txui::accent : txui::border);
        g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (1.5f), 4.0f, 1.0f);
        g.setColour (on ? txui::text : txui::dim);
        g.setFont (juce::FontOptions (13.0f));
        g.drawText (T ("⠿  Arrastrar a la pista"), getLocalBounds(), juce::Justification::centred);
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (owner.piece.length() > 0.0 && e.getDistanceFromDragStart() > 5 && ! owner.isDragAndDropActive())
            owner.startDragging (owner.piece.toDrag(), this, juce::ScaledImage (createComponentSnapshot (getLocalBounds())), true);
    }

private:
    MediaBrowser& owner;
};

struct MediaBrowser::Folders : juce::ListBox,
                               private juce::ListBoxModel
{
    explicit Folders (MediaBrowser& o) : owner (o)
    {
        setModel (this);
        setRowHeight (24);
        setColour (juce::ListBox::backgroundColourId, juce::Colour (0xff1a1e23));
        HelpCatalog::tag (*this, "media.folders");
        refresh();
    }

    ~Folders() override                                             { setModel (nullptr); }

    void refresh()
    {
        paths = owner.index.getFolders();
        updateContent();
        selectRow (juce::jmax (0, paths.indexOf (owner.folder) + 1), true);
        repaint();
    }

    int getNumRows() override                                       { return paths.size() + 1; }

    void paintListBoxItem (int r, juce::Graphics& g, int w, int h, bool on) override
    {
        if (on) { g.setColour (txui::accent.withAlpha (0.25f)); g.fillRect (0, 0, w, h); }
        const bool there = r == 0 || juce::File (paths[r - 1]).isDirectory();
        g.setColour (there ? txui::text : txui::dim);
        g.setFont (juce::FontOptions (13.5f));
        g.drawText (r == 0 ? T ("Todas las carpetas") : juce::File (paths[r - 1]).getFileName() + (there ? juce::String() : T (" (no está)")), 8, 0, w - 12, h, juce::Justification::centredLeft, true);
    }

    juce::String getTooltipForRow (int r) override                  { return r > 0 ? paths[r - 1] : juce::String(); }

    void selectedRowsChanged (int r) override
    {
        const auto now = r > 0 ? paths[r - 1] : juce::String();
        if (r >= 0 && now != owner.folder) { owner.folder = now; owner.search(); }
    }

    MediaBrowser& owner;
    juce::StringArray paths;
};

//==============================================================================
MediaBrowser::MediaBrowser (AppContext& c, MediaIndex& i, std::function<juce::String (const MediaPiece&)> p)
    : ctx (c), index (i), place (std::move (p)), preview (c.studio.getEngine())
{
    auto& props = ctx.studio.getEngine().getPropertyStorage().getPropertiesFile();
    HelpCatalog::tag (*this, "media.browser");

    HelpCatalog::tag (text, "media.search");
    text.setTextToShowWhenEmpty (T ("Buscar por nombre o carpeta: puerta metal, risas…"), txui::dim);
    text.setFont (juce::FontOptions (15.0f));
    text.setIndents (8, 5);
    text.onTextChange = [this] { search(); };
    text.onReturnKey = [this] { if (! found.empty()) { choose (juce::jmax (0, list.getSelectedRow())); list.grabKeyboardFocus(); } };
    addAndMakeVisible (text);

    folders = std::make_unique<Folders> (*this);
    addAndMakeVisible (*folders);

    list.setModel (this);
    list.setRowHeight (22);
    list.setColour (juce::ListBox::backgroundColourId, juce::Colour (0xff15181c));
    HelpCatalog::tag (list, "media.list");
    addAndMakeVisible (list);

    const auto button = [this] (juce::Button& b, const juce::String& t, const char* help, std::function<void()> f)
    {
        b.setButtonText (t);
        b.setWantsKeyboardFocus (false);
        b.onClick = std::move (f);
        HelpCatalog::tag (b, help);
        addAndMakeVisible (b);
    };

    button (addButton, T ("Añadir carpeta…"), "media.folders", [this]
    {
        chooser = std::make_unique<juce::FileChooser> (T ("Carpeta de efectos, samples o músicas"), juce::File::getSpecialLocation (juce::File::userMusicDirectory));
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories, [safe = juce::Component::SafePointer<MediaBrowser> (this)] (const juce::FileChooser& fc)
        {
            if (safe != nullptr && fc.getResult().isDirectory()) { safe->index.addFolder (fc.getResult()); safe->folders->refresh(); }
        });
    });
    button (removeButton, T ("Quitar"), "media.folders", [this]
    {
        if (folder.isEmpty()) return;
        index.removeFolder (std::exchange (folder, {}));
        folders->refresh();
        search();
    });
    button (playButton, T ("Escuchar"), "media.play", [this] { toggle(); });
    button (placeButton, T ("Poner en el cursor"), "media.place", [this] { placeAtCursor(); });
    button (loopButton, T ("Bucle"), "media.play", [this] { preview.setLoop (loopButton.getToggleState()); });
    button (autoButton, T ("Oír al elegir"), "media.play", [this, &props] { props.setValue ("txMediaAuto", autoButton.getToggleState()); });
    autoButton.setToggleState (props.getBoolValue ("txMediaAuto", true), juce::dontSendNotification);

    level.setSliderStyle (juce::Slider::LinearHorizontal);
    level.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
    level.setRange (-40.0, 6.0, 0.5);
    level.setValue (props.getDoubleValue ("txMediaLevel", -6.0), juce::dontSendNotification);
    level.setDoubleClickReturnValue (true, -6.0);
    level.setPopupDisplayEnabled (true, true, this);
    level.setTextValueSuffix (" dB");
    level.setWantsKeyboardFocus (false);
    level.onValueChange = [this, &props] { preview.setLevel ((float) level.getValue()); props.setValue ("txMediaLevel", level.getValue()); };
    preview.setLevel ((float) level.getValue());
    HelpCatalog::tag (level, "media.play");
    addAndMakeVisible (level);

    status.setFont (juce::FontOptions (12.5f));
    status.setColour (juce::Label::textColourId, txui::dim);
    addAndMakeVisible (status);

    wave = std::make_unique<Wave> (*this);
    addAndMakeVisible (*wave);
    grip = std::make_unique<Grip> (*this);
    addAndMakeVisible (*grip);

    index.addChangeListener (this);
    index.refresh();                            // por si hay archivos nuevos
    search();
    setSize (860, 600);
    startTimerHz (25);
}

MediaBrowser::~MediaBrowser()
{
    index.removeChangeListener (this);
    list.setModel (nullptr);
}

void MediaBrowser::changeListenerCallback (juce::ChangeBroadcaster*)       { search(); }

void MediaBrowser::setSearch (const juce::String& s)    { text.setText (s, false); search(); }

void MediaBrowser::search()
{
    const auto before = piece.file.getFullPathName();
    found = index.find (text.getText(), folder);
    const juce::ScopedValueSetter<bool> s (changing, true);
    list.updateContent();
    list.deselectAllRows();

    for (int i = 0; i < (int) found.size(); ++i)
        if (found[(size_t) i].path == before) { list.selectRow (i, true); break; }

    list.repaint();
    updateStatus();
}

void MediaBrowser::updateStatus()
{
    if (juce::Time::getMillisecondCounter() < messageUntil)
        return;

    status.setText (index.getFolders().isEmpty() ? T ("Añade una carpeta para empezar.")
                      : (index.isScanning() ? T ("Leyendo carpetas: ") + juce::String (index.numSeen()) + T (" archivos…  ") : juce::String())
                          + juce::String ((int) found.size()) + (found.size() == 1 ? T (" archivo") : T (" archivos")) + (found.size() >= 5000 ? T (" (los primeros)") : juce::String()),
                    juce::dontSendNotification);
}

void MediaBrowser::timerCallback()
{
    if (preview.isPlaying() || playButton.getButtonText() != T ("Escuchar"))
        wave->repaint();

    playButton.setButtonText (preview.isPlaying() ? T ("Parar") : T ("Escuchar"));
    updateStatus();
}

MediaPiece MediaBrowser::pieceFor (const MediaIndex::Item& i) const
{
    if (auto e = edited.find (i.path); e != edited.end())
        return e->second;

    return { juce::File (i.path), 0.0, i.seconds, 0.0, 0.0 };
}

void MediaBrowser::choose (int row, bool listen)
{
    if (! juce::isPositiveAndBelow (row, (int) found.size()))
        return;

    {
        const juce::ScopedValueSetter<bool> s (changing, true);
        list.selectRow (row);
    }

    piece = pieceFor (found[(size_t) row]);
    preview.stop();
    preview.setPiece (piece);
    wave->setFile (piece.file);
    wave->repaint();
    grip->repaint();

    if (listen)
        preview.play();
}

void MediaBrowser::setPiece (const MediaPiece& p)
{
    piece = p;
    edited[p.file.getFullPathName()] = p;
    preview.setPiece (p);
    wave->repaint();
}

void MediaBrowser::toggle()
{
    if (preview.isPlaying())            preview.stop();
    else if (piece.length() > 0.0)      preview.play();
}

juce::String MediaBrowser::placeAtCursor()
{
    if (piece.length() <= 0.0)
        return {};

    const auto problem = place ? place (piece) : juce::String();

    if (problem.isNotEmpty())
    {
        status.setText (problem, juce::dontSendNotification);
        messageUntil = juce::Time::getMillisecondCounter() + 5000;
    }
    else
        preview.stop();

    return problem;
}

void MediaBrowser::selectedRowsChanged (int row)
{
    if (! changing && row >= 0)
        choose (row, autoButton.getToggleState());
}

void MediaBrowser::listBoxItemClicked (int row, const juce::MouseEvent&)
{
    // Otro clic en el mismo: vuelve a sonar
    if (juce::isPositiveAndBelow (row, (int) found.size()) && autoButton.getToggleState() && ! preview.isPlaying() && found[(size_t) row].path == piece.file.getFullPathName())
        preview.play();
}

juce::var MediaBrowser::getDragSourceDescription (const juce::SparseSet<int>& rows)
{
    if (rows.isEmpty() || ! juce::isPositiveAndBelow (rows[0], (int) found.size()))
        return {};

    preview.stop();
    return pieceFor (found[(size_t) rows[0]]).toDrag();
}

bool MediaBrowser::keyPressed (const juce::KeyPress& k)
{
    // La barra sola es del transporte, como en todas las ventanas
    if (k == juce::KeyPress (juce::KeyPress::spaceKey, juce::ModifierKeys::shiftModifier, 0)) { toggle(); return true; }
    if (k == juce::KeyPress::escapeKey)     { preview.stop(); return true; }
    return false;
}

void MediaBrowser::paintListBoxItem (int r, juce::Graphics& g, int w, int h, bool on)
{
    if (! juce::isPositiveAndBelow (r, (int) found.size()))
        return;

    const auto& i = found[(size_t) r];
    if (on) { g.setColour (txui::accent.withAlpha (0.25f)); g.fillRect (0, 0, w, h); }
    const int side = juce::jmin (260, w / 3);
    g.setFont (juce::FontOptions (13.5f));
    g.setColour (txui::text);
    g.drawText (i.name, 8, 0, w - side - 130, h, juce::Justification::centredLeft, true);
    g.setColour (txui::dim);
    g.setFont (juce::FontOptions (12.0f));
    g.drawText (lengthText (i.seconds), w - side - 116, 0, 58, h, juce::Justification::centredRight);
    g.drawText (i.channels == 1 ? T ("mono") : i.channels == 2 ? T ("est.") : juce::String (i.channels) + " c", w - side - 52, 0, 40, h, juce::Justification::centredLeft);
    g.drawText (i.folder, w - side, 0, side - 8, h, juce::Justification::centredLeft, true);
}

void MediaBrowser::paint (juce::Graphics& g)            { g.fillAll (juce::Colour (0xff15181c)); }

void MediaBrowser::resized()
{
    auto r = getLocalBounds().reduced (8);
    text.setBounds (r.removeFromTop (30));
    r.removeFromTop (6);
    auto bottom = r.removeFromBottom (30);
    placeButton.setBounds (bottom.removeFromRight (150));
    grip->setBounds (bottom.removeFromRight (190).withTrimmedRight (6));
    playButton.setBounds (bottom.removeFromLeft (92));
    loopButton.setBounds (bottom.removeFromLeft (80).withTrimmedLeft (6));
    autoButton.setBounds (bottom.removeFromLeft (118));
    level.setBounds (bottom.removeFromLeft (juce::jmin (130, bottom.getWidth())));
    r.removeFromBottom (6);
    wave->setBounds (r.removeFromBottom (120));
    status.setBounds (r.removeFromBottom (24));
    auto left = r.removeFromLeft (190);
    auto row = left.removeFromBottom (28).withTrimmedTop (4);
    removeButton.setBounds (row.removeFromRight (60).withTrimmedLeft (4));
    addButton.setBounds (row);
    folders->setBounds (left);
    list.setBounds (r.withTrimmedLeft (6));
}

} // namespace txs
