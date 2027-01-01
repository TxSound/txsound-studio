#include "VideoWindow.h"
#include "FloatingWindow.h"
#include "TextLane.h"

namespace txs
{

static const char* tcKey = "txVideoTimecode";
static const char* tcStyleKey = "txVideoTcStyle";       // «clase arriba tamano»
static const char* fullKey = "txVideoFullScreen";       // «x y» en pixeles reales del monitor; vacio: en ventana

//==============================================================================
VideoTc::Style VideoTc::load (juce::PropertiesFile& p)
{
    Style s;
    s.on = p.getBoolValue (tcKey, false);

    if (const auto v = juce::StringArray::fromTokens (p.getValue (tcStyleKey), " ", {}); v.size() == 3)
    {
        s.kind = (Kind) juce::jlimit (0, 2, v[0].getIntValue());
        s.top = v[1] == "1";
        s.size = juce::jlimit (0, 2, v[2].getIntValue());
    }

    return s;
}

void VideoTc::save (juce::PropertiesFile& p, const Style& s)
{
    p.setValue (tcKey, s.on);
    p.setValue (tcStyleKey, juce::String ((int) s.kind) + (s.top ? " 1 " : " 0 ") + juce::String (s.size));
}

juce::String VideoTc::text (const te::Edit& e, double time, const Video::Clip& c, Kind kind)
{
    if (kind == Kind::session)
        return SessionTc::format (e, juce::jmax (0.0, time));

    if (! c.isValid())
        return {};

    const auto& rate = SessionTc::rate (e);
    const double inside = time - c.start() + (kind == Kind::file ? c.offset() : 0.0);
    const auto from = kind == Kind::file ? tc::parse (c.startTc().toStdString(), rate).value_or (0) : 0;
    return tc::toString (from + tc::secondsToFrame (juce::jmax (0.0, inside), rate), rate);
}

void VideoTc::addToMenu (juce::PopupMenu& m, juce::PropertiesFile& p, std::function<void()> onChange)
{
    const auto now = load (p);
    auto set = [&p, onChange] (auto change) { return [&p, onChange, change] { auto s = load (p); change (s); s.on = true; save (p, s); if (onChange) onChange(); }; };

    m.addItem (T ("Timecode sobre la imagen"), true, now.on, [&p, onChange] { auto s = load (p); s.on = ! s.on; save (p, s); if (onChange) onChange(); });

    juce::PopupMenu how;
    how.addSectionHeader (T ("Qué timecode"));
    how.addItem (T ("El de la sesión"), true, now.kind == Kind::session, set ([] (Style& s) { s.kind = Kind::session; }));
    how.addItem (T ("Desde cero en cada clip"), true, now.kind == Kind::clip, set ([] (Style& s) { s.kind = Kind::clip; }));
    how.addItem (T ("El de origen del archivo"), true, now.kind == Kind::file, set ([] (Style& s) { s.kind = Kind::file; }));
    how.addSectionHeader (T ("Dónde"));
    how.addItem ("Abajo", true, ! now.top, set ([] (Style& s) { s.top = false; }));
    how.addItem ("Arriba", true, now.top, set ([] (Style& s) { s.top = true; }));
    how.addSectionHeader (T ("Tamaño"));

    for (auto [i, name] : { std::pair (0, T ("Pequeño")), { 1, T ("Normal") }, { 2, T ("Grande") } })
        how.addItem (name, true, now.size == i, set ([i = i] (Style& s) { s.size = i; }));

    m.addSubMenu (T ("Cómo es el timecode"), how);
}

//==============================================================================
VideoView::VideoView (AppContext& c, Video::Deck& d)
    : ctx (c), props (c.studio.getEngine().getPropertyStorage().getPropertiesFile()), deck (d), textStyle (Texts::Style::load (props)), tcStyle (VideoTc::load (props))
{
    HelpCatalog::tag (*this, "video.view");
    setOpaque (true);
}

void VideoView::setTimecodeShown (bool b)
{
    tcStyle.on = b;
    VideoTc::save (props, tcStyle);
    update();
}

void VideoView::reloadTimecodeStyle()
{
    tcStyle = VideoTc::load (props);
    burned = {};
    update();
    repaint();
}

void VideoView::reloadTextStyle()
{
    textStyle = Texts::Style::load (props);
    update();
    repaint();
}

void VideoView::update()
{
    auto e = ctx.edit();

    if (e == nullptr)
        return;

    const double now = Video::audibleTime (*e);
    const auto picture = deck.at (*e, now, e->getTransport().isPlaying());
    const auto tc = SessionTc::format (*e, juce::jmax (0.0, now));
    const auto id = picture.clip.id();
    const auto& frame = picture.frame;
    const bool inside = picture.clip.isValid() && picture.message.isEmpty();
    const auto look = Texts::lookAt (*e, now, textStyle);
    const bool textsChanged = std::exchange (shownTexts, look) != look;
    const bool nothing = Video::clips (*e).isEmpty() && Texts::items (*e).isEmpty();
    textsAt = now;
    clip = picture.clip;

    // Dentro del video y sin nada listo todavia: se deja lo que habia, sin destello negro
    bool imageChanged = inside != wasInside || (inside && frame.index >= 0 && (frame.index != shown.index || id != shownClip));

    if (imageChanged)
    {
        wasInside = inside;

        if (! inside)
            shown = {};
        else if (frame.index >= 0)
        {
            shown = frame;
            shownClip = id;
        }
    }

    // A Connect va con los textos puestos: el locutor los lee sobre la imagen
    if ((imageChanged || textsChanged) && onFrame)
        onFrame (look.isEmpty() ? shown.image : Texts::burn (shown.image, *e, now, textStyle), tc);

    imageChanged = imageChanged || textsChanged;

    imageChanged = imageChanged || picture.message != message || nothing != empty;
    message = picture.message;
    empty = nothing;

    const auto text = tcStyle.on && ! nothing ? VideoTc::text (*e, now, clip, tcStyle.kind) : juce::String();

    if (std::exchange (burned, text) != text || imageChanged)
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
    else if (empty || message.isNotEmpty())
    {
        g.setColour (txui::dim);
        g.setFont (juce::FontOptions (15.0f));
        g.drawFittedText (message.isNotEmpty() ? message : T ("Sin vídeo. Archivo > Importar > Importar vídeo…"), getLocalBounds().reduced (20), juce::Justification::centred, 5);
    }

    if (auto e = ctx.edit(); e != nullptr && shownTexts.isNotEmpty())
    {
        const auto all = getLocalBounds().toFloat();
        const auto image = shown.image.isValid() ? shown.image.getBounds().toFloat() : juce::Rectangle<float> (1280.0f, 720.0f);
        Texts::draw (g, juce::RectanglePlacement (juce::RectanglePlacement::centred).appliedTo (image, all), *e, textsAt, textStyle);
    }

    if (burned.isNotEmpty())
    {
        const float scale[] { 0.045f, 0.07f, 0.11f };
        const float h = juce::jlimit (12.0f, 160.0f, (float) getHeight() * scale[tcStyle.size]);
        const juce::Font font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), h, juce::Font::bold));
        const auto box = juce::Rectangle<float> (juce::GlyphArrangement::getStringWidth (font, burned) + h, h * 1.4f)
                             .withCentre ({ (float) getWidth() * 0.5f, tcStyle.top ? h * 1.3f : (float) getHeight() - h * 1.3f });
        g.setColour (juce::Colours::black.withAlpha (0.65f));
        g.fillRoundedRectangle (box, h * 0.2f);
        g.setColour (juce::Colours::white);
        g.setFont (font);
        g.drawText (burned, box, juce::Justification::centred, false);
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
static juce::Point<int> fullAt (const juce::PropertiesFile& props)
{
    const auto t = juce::StringArray::fromTokens (props.getValue (fullKey), " ", {});
    return t.size() == 2 ? juce::Point<int> (t[0].getIntValue(), t[1].getIntValue()) : juce::Point<int> (INT_MIN, INT_MIN);
}

VideoWindow::VideoWindow (AppContext& c, Video::Deck& d)
    : DocumentWindow (T ("Vídeo — ") + TXSTUDIO_PRODUCT_NAME, juce::Colours::black, DocumentWindow::allButtons, true),
      ctx (c), props (c.studio.getEngine().getPropertyStorage().getPropertiesFile()), view (c, d)
{
    setUsingNativeTitleBar (true);
    setResizable (true, false);
    setResizeLimits (240, 160, 10000, 10000);
    setContentNonOwned (&view, false);
    keeper = FloatingWindow::keep (*this, props, "video", { 960, 580 });
    keeper->isPaused = [this] { return full; };
    keeper->onScreensChanged = [this]
    {
        // El monitor donde estaba entera se ha apagado: en ventana, pero sin olvidarlo. Al volver, vuelve
        if (full && displayFor (fullAt (props)) < 0) { leaveFull(); keeper->restore(); }
        returnToFull();
    };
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
        VideoTc::addToMenu (m, props, [safe] { if (safe != nullptr) { safe->view.reloadTimecodeStyle(); safe->ctx.commands.commandStatusChanged(); } });

        juce::PopupMenu texts;
        TextLane::addStyleItems (texts, props, [safe] { if (safe != nullptr) safe->view.reloadTextStyle(); });
        m.addSubMenu (T ("Textos sobre la imagen"), texts);

        if (onMenu)
        {
            m.addSeparator();
            onMenu (m);
        }
    };

    returnToFull();
}


/** Si estaba a pantalla completa, vuelve a ese monitor; si no esta conectado, se queda en ventana. */
void VideoWindow::returnToFull()
{
    if (! props.containsKey (fullKey)) return;
    if (const int d = displayFor (fullAt (props)); d >= 0) setFullOnDisplay (d);
}

VideoWindow::~VideoWindow()
{
    keeper->saveNow();
    keeper.reset();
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

    if (! full)
    {
        keeper->saveNow();
        wasMaximised = isVisible() && isFullScreen();
        if (wasMaximised) setFullScreen (false);
        else if (isVisible()) keeper->setNormalBounds (getBounds());
    }

    full = true;
    setChrome (false);
    setBounds (d.totalArea);
    setAlwaysOnTop (true);
    props.setValue (fullKey, juce::String (d.topLeftPhysical.x) + " " + juce::String (d.topLeftPhysical.y));
}

void VideoWindow::exitFull()
{
    if (! full)
        return;

    props.removeValue (fullKey);
    leaveFull();
}

void VideoWindow::leaveFull()
{
    full = false;
    setAlwaysOnTop (false);
    setChrome (true);

    // A su sitio, tambien si cae en un monitor con otra escala: Windows le cambia el tamano por el camino, y hay que ponerla dos veces
    const auto back = keeper->normalBounds();
    setBounds (back);
    if (getBounds() != back) setBounds (back);
    if (std::exchange (wasMaximised, false)) setFullScreen (true);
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

} // namespace txs
