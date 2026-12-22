#include "VideoWindow.h"
#include "FloatingWindow.h"

namespace txs
{

static const char* tcKey = "txVideoTimecode";
static const char* fullKey = "txVideoFullScreen";       // «x y» en pixeles reales del monitor; vacio: en ventana

//==============================================================================
VideoView::VideoView (AppContext& c, Video::Player& p) : ctx (c), player (p)
{
    HelpCatalog::tag (*this, "video.view");
    setOpaque (true);
    showTc = ctx.studio.getEngine().getPropertyStorage().getPropertiesFile().getBoolValue (tcKey, false);
}

void VideoView::setTimecodeShown (bool b)
{
    showTc = b;
    ctx.studio.getEngine().getPropertyStorage().getPropertiesFile().setValue (tcKey, b);
    repaint();
}

std::int64_t VideoView::currentIndex() const
{
    auto e = ctx.edit();
    return e != nullptr ? Video::frameAt (Video::audibleTime (*e) - Video::start (*e), player.info()) : -1;
}

void VideoView::setMessage (const juce::String& m)
{
    message = m;
    shown = {};             // otro archivo: la imagen del anterior ya no vale
    wasInside = false;
    repaint();
}

void VideoView::update()
{
    if (onRefresh)
        onRefresh();

    auto e = ctx.edit();

    if (e == nullptr)
        return;

    const auto index = currentIndex();
    const bool inside = index >= 0 && index < player.info().frames;
    const auto frame = player.get (index, e->getTransport().isPlaying());
    const auto tc = SessionTc::format (*e, juce::jmax (0.0, Video::audibleTime (*e)));

    // Dentro del video y sin nada listo todavia: se deja lo que habia, sin destello negro
    const bool imageChanged = inside != wasInside || (inside && frame.index >= 0 && frame.index != shown.index);

    if (imageChanged)
    {
        wasInside = inside;

        if (! inside)
            shown = {};
        else if (frame.index >= 0)
            shown = frame;

        if (onFrame)
            onFrame (shown.image, tc);
    }

    const bool tcChanged = tc != timecode;
    timecode = tc;

    if (imageChanged || (showTc && tcChanged))
        repaint();
}

void VideoView::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colours::black);

    if (shown.image.isValid())
    {
        g.setImageResamplingQuality (juce::Graphics::mediumResamplingQuality);
        g.drawImage (shown.image, getLocalBounds().toFloat(), juce::RectanglePlacement::centred);
    }
    else if (! player.isOpen())
    {
        g.setColour (txui::dim);
        g.setFont (juce::FontOptions (15.0f));
        g.drawFittedText (message.isNotEmpty() ? message : T ("Sin vídeo. Archivo > Importar vídeo…"), getLocalBounds().reduced (20), juce::Justification::centred, 5);
    }

    if (showTc && timecode.isNotEmpty())
    {
        const float h = juce::jlimit (18.0f, 90.0f, (float) getHeight() * 0.07f);
        const juce::Font font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), h, juce::Font::bold));
        const auto box = juce::Rectangle<float> (juce::GlyphArrangement::getStringWidth (font, timecode) + h, h * 1.4f)
                             .withCentre ({ (float) getWidth() * 0.5f, (float) getHeight() - h * 1.3f });
        g.setColour (juce::Colours::black.withAlpha (0.65f));
        g.fillRoundedRectangle (box, h * 0.2f);
        g.setColour (juce::Colours::white);
        g.setFont (font);
        g.drawText (timecode, box, juce::Justification::centred, false);
    }
}

void VideoView::mouseDown (const juce::MouseEvent& m)
{
    if (! m.mods.isPopupMenu() || ! onMenu)
        return;

    juce::PopupMenu menu;
    onMenu (menu);
    menu.showMenuAsync (juce::PopupMenu::Options().withMousePosition());
}

void VideoView::mouseDoubleClick (const juce::MouseEvent&)
{
    if (onDoubleClick)
        onDoubleClick();
}

//==============================================================================
VideoWindow::VideoWindow (AppContext& c, Video::Player& p)
    : DocumentWindow (T ("Vídeo — ") + TXSTUDIO_PRODUCT_NAME, juce::Colours::black, DocumentWindow::allButtons, true),
      ctx (c), props (c.studio.getEngine().getPropertyStorage().getPropertiesFile()), view (c, p)
{
    setUsingNativeTitleBar (true);
    setResizable (true, false);
    setResizeLimits (240, 160, 10000, 10000);
    setContentNonOwned (&view, false);
    FloatingWindow::restoreState (*this, props, "video", { 960, 580 });
    normalBounds = getBounds();
    addKeyListener (ctx.commands.getKeyMappings());

    view.onDoubleClick = [this] { if (full) exitFull(); else setFullOnDisplay (-1); };
    view.onMenu = [this] (juce::PopupMenu& m)
    {
        const auto& displays = juce::Desktop::getInstance().getDisplays().displays;
        auto safe = juce::Component::SafePointer<VideoWindow> (this);

        for (int i = 0; i < displays.size(); ++i)
            m.addItem (T ("Pantalla completa en ") + displayName (i), [safe, i] { if (safe != nullptr) safe->setFullOnDisplay (i); });

        m.addItem (T ("Salir de pantalla completa (Esc)"), full, false, [safe] { if (safe != nullptr) safe->exitFull(); });
        m.addSeparator();
        m.addItem (T ("Timecode sobre la imagen"), true, view.isTimecodeShown(),
                   [safe] { if (safe != nullptr) safe->view.setTimecodeShown (! safe->view.isTimecodeShown()); });

        if (onMenu)
        {
            m.addSeparator();
            onMenu (m);
        }
    };

    restoring = false;

    // Si estaba a pantalla completa, vuelve a ese monitor; si ya no esta conectado, se queda en ventana
    const auto saved = juce::StringArray::fromTokens (props.getValue (fullKey), " ", {});

    if (saved.size() == 2)
        if (const int d = displayFor ({ saved[0].getIntValue(), saved[1].getIntValue() }); d >= 0)
            setFullOnDisplay (d);
}

VideoWindow::~VideoWindow()
{
    restoring = true;
    removeKeyListener (ctx.commands.getKeyMappings());
    clearContentComponent();
}

juce::String VideoWindow::displayName (int index)
{
    const auto& displays = juce::Desktop::getInstance().getDisplays().displays;

    if (! juce::isPositiveAndBelow (index, displays.size()))
        return {};

    const auto& d = displays.getReference (index);
    const auto area = d.totalArea.toDouble() * d.scale;
    return T ("el monitor ") + juce::String (index + 1) + " (" + juce::String (juce::roundToInt (area.getWidth())) + " x "
             + juce::String (juce::roundToInt (area.getHeight())) + (d.isMain ? T (", principal)") : juce::String (")"));
}

int VideoWindow::displayFor (juce::Point<int> topLeft)
{
    const auto& displays = juce::Desktop::getInstance().getDisplays().displays;

    for (int i = 0; i < displays.size(); ++i)
        if (displays.getReference (i).topLeftPhysical == topLeft)
            return i;

    return -1;
}

void VideoWindow::setChrome (bool on)
{
    setUsingNativeTitleBar (on);
    setTitleBarHeight (on ? 26 : 0);
    setResizable (on, false);
}

void VideoWindow::setFullOnDisplay (int index)
{
    auto& displays = juce::Desktop::getInstance().getDisplays();

    if (index < 0)
    {
        if (auto d = displays.getDisplayForRect (getBounds()))
            index = (int) (d - displays.displays.begin());
    }

    if (! juce::isPositiveAndBelow (index, displays.displays.size()))
        return;

    const auto d = displays.displays.getReference (index);
    restoring = true;

    if (! full)
        normalBounds = getBounds();

    full = true;
    setChrome (false);
    setBounds (d.totalArea);
    setAlwaysOnTop (true);
    restoring = false;
    props.setValue (fullKey, juce::String (d.topLeftPhysical.x) + " " + juce::String (d.topLeftPhysical.y));
}

void VideoWindow::exitFull()
{
    if (! full)
        return;

    restoring = true;
    full = false;
    setAlwaysOnTop (false);
    setChrome (true);
    setBounds (normalBounds);
    restoring = false;
    props.removeValue (fullKey);
    saveState();
}

bool VideoWindow::keyPressed (const juce::KeyPress& k)
{
    if (full && k == juce::KeyPress::escapeKey)
    {
        exitFull();
        return true;
    }

    return DocumentWindow::keyPressed (k);
}

void VideoWindow::saveState()
{
    if (! restoring && ! full && isOnDesktop())
        FloatingWindow::saveState (*this, props, "video");
}

} // namespace txs
