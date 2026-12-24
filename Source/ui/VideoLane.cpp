#include "VideoLane.h"
#include "EditView.h"
#include "VideoImport.h"
#include "VideoWindow.h"
#include "engine/VideoFile.h"
#include "engine/Clipboard.h"

namespace txs
{

static const juce::Identifier txVideoHeight ("txVideoHeight");
static const juce::Colour videoColour { 0xff8f7ae0 };

//==============================================================================
juce::Image VideoThumbs::get (const juce::File& f, std::int64_t frame)
{
    const auto key = keyOf (f, frame);

    {
        const juce::ScopedLock sl (lock);

        if (auto it = images.find (key); it != images.end())
            return it->second;

        // Se vuelve a pedir mientras se siga viendo: asi lo que esta a la vista va siempre por delante
        std::erase_if (queue, [&] (auto& r) { return r.frame == frame && r.file == f; });
        queue.push_back ({ f, frame });

        if (queue.size() > maxQueue)
            queue.erase (queue.begin());
    }

    if (! isThreadRunning())
        startThread (juce::Thread::Priority::low);

    notify();
    return {};
}

void VideoThumbs::clear()
{
    stopThread (10000);
    const juce::ScopedLock sl (lock);
    queue.clear();
    images.clear();
    order.clear();
    average = 0.0f;
}

void VideoThumbs::run()
{
    std::unique_ptr<Video::Source> source;
    juce::File file;
    int idle = 0;

    while (! threadShouldExit())
    {
        Request r;

        {
            const juce::ScopedLock sl (lock);

            if (! queue.empty())
            {
                r = queue.back();
                queue.pop_back();
            }
        }

        if (r.file == juce::File())
        {
            if (++idle > 4)                 // un rato sin nada que hacer: suelta el archivo y se va
                return;

            wait (500);
            continue;
        }

        idle = 0;

        if (r.file != file)
        {
            juce::String error;
            file = r.file;
            source = VideoFile::open (file, error, 256, 144);
        }

        const auto before = juce::Time::getMillisecondCounterHiRes();
        const auto image = source != nullptr ? source->frame (juce::jlimit ((std::int64_t) 0, juce::jmax ((std::int64_t) 0, source->info().frames - 1), r.frame)) : juce::Image();
        const float spent = (float) (juce::Time::getMillisecondCounterHiRes() - before);
        average = average + (spent - average) * 0.15f;      // hacen falta unas cuantas lentas: una suelta no cuenta
        const juce::ScopedLock sl (lock);
        const auto key = keyOf (r.file, r.frame);

        if (images.emplace (key, image).second)
            order.push_back (key);

        if (order.size() > maxImages)
        {
            images.erase (order.front());
            order.pop_front();
        }

        ++count;
    }
}

//==============================================================================
//  Cabecera
//==============================================================================
class VideoLane::Header : public juce::Component
{
public:
    explicit Header (VideoLane& o) : lane (o)
    {
        HelpCatalog::tag (*this, "video.track");
        HelpCatalog::tag (window, "video.view");
        HelpCatalog::tag (timecode, "video.timecode");

        for (auto* b : { &window, static_cast<juce::TextButton*> (&timecode) })
        {
            b->setClickingTogglesState (false);
            b->setWantsKeyboardFocus (false);
            b->setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xff3a6ea5));
            addAndMakeVisible (b);
        }

        window.onClick = [this] { lane.ctx.commands.invokeDirectly (Cmd::videoWindow, true); };
        timecode.onClick = [this] { lane.ctx.commands.invokeDirectly (Cmd::videoTimecode, true); };
        timecode.onMenu = [this]
        {
            juce::PopupMenu m;
            addTimecode (m);
            m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&timecode));
        };
    }

    void update()
    {
        auto& p = lane.ctx.studio.getEngine().getPropertyStorage().getPropertiesFile();
        window.setToggleState (p.getBoolValue ("txVideoShown", false), juce::dontSendNotification);
        timecode.setToggleState (VideoTc::load (p).on, juce::dontSendNotification);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colour (0xff20242a));
        g.setGradientFill (juce::ColourGradient (videoColour.withAlpha (0.22f), 0.0f, 0.0f, videoColour.withAlpha (0.0f), (float) getWidth() * 0.85f, 0.0f, false));
        g.fillRect (getLocalBounds());
        g.setColour (videoColour);
        g.fillRect (0, 0, 8, getHeight() - 1);
        g.setColour (txui::text);
        g.setFont (juce::FontOptions (14.0f, juce::Font::bold));
        g.drawText (T ("Vídeo"), 16, 4, 120, 20, juce::Justification::centredLeft);
        g.setColour (txui::border);
        g.drawHorizontalLine (getHeight() - 1, 0.0f, (float) getWidth());
    }

    void resized() override
    {
        auto r = getLocalBounds().withTrimmedLeft (12).withTrimmedRight (8).removeFromBottom (getHeight() - (getHeight() < 54 ? 20 : 26)).removeFromTop (24);
        window.setBounds (r.removeFromLeft (82).reduced (2, 1));
        timecode.setBounds (r.removeFromLeft (44).reduced (2, 1));
    }

    void mouseMove (const juce::MouseEvent& m) override
    {
        setMouseCursor (onEdge (m.y) ? juce::MouseCursor::UpDownResizeCursor : juce::MouseCursor::NormalCursor);
    }

    void mouseDown (const juce::MouseEvent& m) override
    {
        from = ! m.mods.isPopupMenu() && onEdge (m.y) ? getHeight() : 0;

        if (! m.mods.isPopupMenu())
            return;

        juce::PopupMenu menu;
        menu.addItem (T ("Importar vídeo…"), [this] { lane.ctx.commands.invokeDirectly (Cmd::importVideo, true); });
        menu.addSeparator();
        addTimecode (menu);
        menu.addSeparator();
        juce::PopupMenu heights;
        for (auto [text, h] : { std::pair (T ("Pequeña"), 46), { T ("Normal"), 66 }, { T ("Grande"), 110 }, { T ("Muy grande"), 180 } })
            heights.addItem (text, true, getHeight() == h, [this, h = h] { lane.setLaneHeight (h); });
        menu.addSubMenu (T ("Altura (o arrastra el borde de abajo)"), heights);
        auto& p = lane.ctx.studio.getEngine().getPropertyStorage().getPropertiesFile();
        juce::PopupMenu thumbs;
        const auto now = VideoThumbs::load (p);
        for (auto [text, u] : { std::pair (lane.thumbs.isTooSlow() ? T ("Automáticas (ahora no: este vídeo cuesta demasiado)") : T ("Automáticas (no mientras se graba)"), VideoThumbs::Use::automatic),
                                { T ("Siempre"), VideoThumbs::Use::always }, { T ("Nunca"), VideoThumbs::Use::never } })
            thumbs.addItem (text, true, now == u, [this, u = u]
            {
                VideoThumbs::save (lane.ctx.studio.getEngine().getPropertyStorage().getPropertiesFile(), u);
                lane.lastLook = {};
            });
        menu.addSubMenu (T ("Miniaturas de fotogramas"), thumbs);
        menu.addItem (T ("Ocultar la pista de vídeo"), [this] { lane.ctx.commands.invokeDirectly (Cmd::videoTrack, true); });
        menu.showMenuAsync (juce::PopupMenu::Options().withMousePosition());
    }

    void mouseDrag (const juce::MouseEvent& m) override     { if (from > 0) lane.setLaneHeight (from + m.getDistanceFromDragStartY()); }

private:
    bool onEdge (int y) const                               { return y >= getHeight() - 5; }

    void addTimecode (juce::PopupMenu& m)
    {
        VideoTc::addToMenu (m, lane.ctx.studio.getEngine().getPropertyStorage().getPropertiesFile(),
                            [this] { update(); if (lane.onTimecodeChange) lane.onTimecodeChange(); });
    }

    struct MenuButton : juce::TextButton
    {
        using TextButton::TextButton;
        std::function<void()> onMenu;
        void mouseDown (const juce::MouseEvent& m) override { if (m.mods.isPopupMenu() && onMenu) onMenu(); else TextButton::mouseDown (m); }
    };

    VideoLane& lane;
    juce::TextButton window { "Ventana" };
    MenuButton timecode { "TC" };
    int from = 0;
};

//==============================================================================
//  Los clips
//==============================================================================
class VideoLane::Strip : public juce::Component
{
public:
    explicit Strip (VideoLane& o) : lane (o), view (o.owner) { HelpCatalog::tag (*this, "video.track"); }

    juce::Rectangle<float> boundsOf (const Video::Clip& c) const
    {
        const float x1 = view.timeToX (c.start()), x2 = view.timeToX (c.end());
        return { x1, 2.0f, juce::jmax (2.0f, x2 - x1), (float) getHeight() - 5.0f };
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colour (0xff15181c));
        auto e = lane.ctx.edit();

        if (e == nullptr)
            return;

        const auto clips = Video::clips (*e);

        if (clips.isEmpty())
        {
            g.setColour (txui::dim);
            g.setFont (juce::FontOptions (13.0f));
            g.drawText (T ("Suelta aquí un vídeo, o Archivo > Importar vídeo…"), getLocalBounds().reduced (12, 0), juce::Justification::centredLeft);
        }

        for (auto& c : clips)
            drawClip (g, *e, c);

        if (view.isVideoInRange())
        {
            const auto b = view.selectionBounds();
            const auto r = juce::Rectangle<float>::leftTopRightBottom (view.timeToX (b.start), 0.0f, view.timeToX (b.end), (float) getHeight() - 1.0f);
            g.setColour (juce::Colours::white.withAlpha (0.25f));
            g.fillRect (r);
            g.setColour (juce::Colours::white.withAlpha (0.8f));
            g.fillRect (r.withWidth (1.0f));
            g.fillRect (r.withLeft (r.getRight() - 1.0f));
        }

        g.setColour (txui::border);
        g.drawHorizontalLine (getHeight() - 1, 0.0f, (float) getWidth());

        const float px = view.timeToX (e->getTransport().getPosition().inSeconds());
        g.setColour (e->getTransport().isRecording() ? txui::hot : txui::accent);
        g.fillRect (px - 0.5f, 0.0f, 1.5f, (float) getHeight());
    }

    void drawClip (juce::Graphics& g, te::Edit& e, const Video::Clip& c)
    {
        auto r = boundsOf (c);

        if (r.getRight() < 0.0f || r.getX() > (float) getWidth())
            return;

        const bool chosen = lane.chosen.contains (c.id()), on = c.isOn();
        const auto colour = on ? videoColour : juce::Colour (0xff5a5f69);
        const auto full = r;
        g.setColour (juce::Colour (0xff1d1a2b));
        g.fillRoundedRectangle (r, 4.0f);

        auto title = r.removeFromTop (15.0f);
        drawFilm (g, e, c, r, on);
        g.setColour (colour);
        g.fillRoundedRectangle (title, 4.0f);
        g.fillRect (title.withTrimmedTop (8.0f));

        int under = 0;
        for (auto& o : Video::clips (e))
        {
            if (o == c) break;
            under += o.start() < c.end() - 1.0e-6 && o.end() > c.start() + 1.0e-6 ? 1 : 0;
        }

        auto text = title.withLeft (juce::jmax (0.0f, title.getX())).reduced (5.0f, 0.0f);
        g.setColour (juce::Colours::black.withAlpha (0.85f));
        g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
        g.drawText ((on ? juce::String() : T ("[oculto]  ")) + c.name()
                      + (under > 0 ? T ("   · tapa ") + juce::String (under) + (under == 1 ? T (" versión") : " versiones") : juce::String())
                      + (chosen ? "   " + SessionTc::format (e, juce::jmax (0.0, c.start())) : juce::String()),
                    text, juce::Justification::centredLeft, true);

        g.setColour (chosen ? juce::Colours::white : colour.withAlpha (0.9f));
        g.drawRoundedRectangle (full, 4.0f, chosen ? 2.0f : 1.0f);
    }

    /** Tira de imagenes: cada una, la del instante donde empieza. */
    void drawFilm (juce::Graphics& g, te::Edit& e, const Video::Clip& c, juce::Rectangle<float> r, bool on)
    {
        const auto use = VideoThumbs::load (lane.ctx.studio.getEngine().getPropertyStorage().getPropertiesFile());

        if (use == VideoThumbs::Use::never || (use == VideoThumbs::Use::automatic && (e.getTransport().isRecording() || lane.thumbs.isTooSlow())))
            return;

        const auto info = c.info();
        const auto file = Video::fileOf (e, c);

        if (r.getHeight() < 12.0f || r.getWidth() < 6.0f)
            return;

        const float aspect = info.width > 0 && info.height > 0 ? (float) info.width / (float) info.height : 16.0f / 9.0f;
        const float w = r.getHeight() * aspect;
        const double pps = view.timeToX (1.0) - view.timeToX (0.0), frame = 1.0 / info.fps();
        double octave = 1.0;
        while (octave * pps < w) octave *= 2.0;
        while (octave * 0.5 * pps >= w) octave *= 0.5;
        double step = octave;                       // de w / pps a un cuarto mas: sin huecos y sin cambiar a cada pixel
        for (double part : { 0.875, 0.75, 0.625 }) if (octave * part * pps >= w) step = octave * part;
        step = juce::jmax (step, frame);
        const float tile = juce::jmin (w * 1.3f, (float) (step * pps));

        juce::Graphics::ScopedSaveState save (g);
        g.reduceClipRegion (r.getSmallestIntegerContainer());
        g.setOpacity (on ? 1.0f : 0.25f);
        const double from = juce::jmax (c.offset(), c.offset() + view.xToTime (0.0f) - c.start()),
                     to = juce::jmin (c.offset() + c.length(), c.offset() + view.xToTime ((float) getWidth()) - c.start());

        for (auto n = (std::int64_t) std::floor (from / step); (double) n * step < to; ++n)
        {
            const double s = (double) n * step;

            juce::Graphics::ScopedSaveState one (g);
            g.reduceClipRegion (juce::Rectangle<float> (view.timeToX (c.start() + s - c.offset()), r.getY(), tile, r.getHeight()).getSmallestIntegerContainer());

            if (auto image = lane.thumbs.get (file, Video::frameAt (s, info)); image.isValid())
                g.drawImage (image, juce::Rectangle<float> (view.timeToX (c.start() + s - c.offset()), r.getY(), tile, r.getHeight()), juce::RectanglePlacement::fillDestination);
        }
    }

    //==========================================================================
    enum class Mode { none, move, trimStart, trimEnd, range };
    struct Hit { Video::Clip clip; Mode mode = Mode::none; };

    Hit at (juce::Point<float> p) const
    {
        if (auto e = lane.ctx.edit())
        {
            const auto clips = Video::clips (*e);

            for (int i = clips.size(); --i >= 0;)
                if (const auto r = boundsOf (clips[i]); r.contains (p))
                {
                    const float edge = juce::jmin (7.0f, r.getWidth() / 4.0f);
                    return { clips[i], p.x < r.getX() + edge ? Mode::trimStart : p.x > r.getRight() - edge ? Mode::trimEnd : Mode::move };
                }
        }

        return {};
    }

    void mouseMove (const juce::MouseEvent& m) override
    {
        const auto h = at (m.position);
        HelpCatalog::tag (*this, h.mode == Mode::none ? "video.track" : "video.clip");
        setMouseCursor (h.mode == Mode::none ? juce::MouseCursor::IBeamCursor : h.mode == Mode::move ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::LeftRightResizeCursor);
    }

    void mouseDown (const juce::MouseEvent& m) override
    {
        auto e = lane.ctx.edit();
        mode = Mode::none;
        dragged = false;

        if (e == nullptr)
            return;

        const auto h = at (m.position);
        const double t = juce::jmax (0.0, view.xToTime (m.position.x));
        grabTime = view.xToTime (m.position.x);
        view.setVideoActive (true);

        // Clic derecho dentro del tramo: el menu actua sobre el
        if (m.mods.isPopupMenu() && h.mode != Mode::none && view.isVideoInRange() && t >= view.selectionBounds().start && t < view.selectionBounds().end)
            return showMenu (h.clip, t);

        view.clearTimeSelection();

        // En un hueco, o con Alt sobre un clip: coloca el cursor y, arrastrando, elige un tramo
        if (h.mode == Mode::none || (h.mode == Mode::move && m.mods.isAltDown() && ! m.mods.isPopupMenu()))
        {
            lane.deselect();
            lane.ctx.selection().deselectAll();

            if (m.mods.isPopupMenu())
            {
                juce::PopupMenu menu;
                menu.addItem (T ("Importar vídeo…"), [this] { lane.ctx.commands.invokeDirectly (Cmd::importVideo, true); });
                menu.addItem (T ("Ocultar la pista de vídeo"), [this] { lane.ctx.commands.invokeDirectly (Cmd::videoTrack, true); });
                return menu.showMenuAsync ({});
            }

            start = view.snap (*e, t, m.mods);
            mode = Mode::range;
            e->getTransport().setPosition (te::TimePosition::fromSeconds (start));
            return repaint();
        }

        const bool was = lane.chosen.contains (h.clip.id());

        if (! m.mods.isPopupMenu() && (m.mods.isShiftDown() || m.mods.isCommandDown()))
        {
            if (was) lane.chosen.removeString (h.clip.id());
            else     lane.select (h.clip, true);
            return repaint();
        }

        if (! was)
        {
            lane.ctx.selection().deselectAll();
            lane.select (h.clip, false);
        }

        repaint();

        if (m.mods.isPopupMenu())
            return showMenu (h.clip, juce::jmax (0.0, view.xToTime (m.position.x)));

        clip = h.clip;
        mode = h.mode;
        start = clip.start();
        end = clip.end();
        lane.beginCarry();
        audio = mode == Mode::move ? ClipOps::movable (lane.ctx.selection()) : ClipOps::Clips();
        audioStart = ClipOps::startOf (audio);
        carried = Automation::ClipMove (audio);
        e->getUndoManager().beginNewTransaction (mode == Mode::move ? T ("Mover clip de vídeo") : T ("Recortar clip de vídeo"));
    }

    void mouseDrag (const juce::MouseEvent& m) override
    {
        auto e = lane.ctx.edit();

        if (e == nullptr || mode == Mode::none || (mode != Mode::range && ! clip.isValid()) || (! dragged && std::abs (m.getDistanceFromDragStartX()) < 3))
            return;

        dragged = true;
        const auto p = view.toLanes (*this, m.getPosition());
        view.scrollForDrag (p, view.toLanes (*this, m.getMouseDownPosition()), true, mode == Mode::range && p.y > 0);

        if (mode == Mode::range)        // hacia abajo, tambien las pistas de audio por las que pasa
        {
            view.selectOverVideo (start, view.snap (*e, juce::jmax (0.0, view.xToTime (m.position.x)), m.mods), p.y);
            return repaint();
        }

        const double dt = view.xToTime (m.position.x) - grabTime;
        auto placed = [&] (double t) { return Video::toFrame (*e, view.snap (*e, t, m.mods)); };

        if (mode == Mode::move)
        {
            // Nada antes del principio de la sesion (salvo lo que ya estuviera)
            double first = audio.isEmpty() ? lane.carried.empty() ? start : std::numeric_limits<double>::max() : audioStart;
            for (auto& [c, s] : lane.carried) first = juce::jmin (first, s);
            const double delta = juce::jmax (placed (start + dt) - start, juce::jmin (0.0, -first));
            lane.carryBy (delta);

            if (! audio.isEmpty())
                ClipOps::moveTo (audio, audioStart + delta);
        }
        else if (mode == Mode::trimStart)   Video::trimStart (*e, clip, juce::jmax (placed (start + dt), juce::jmin (0.0, start)));
        else                                Video::trimEnd (*e, clip, placed (end + dt));

        repaint();
    }

    void mouseUp (const juce::MouseEvent& m) override
    {
        if (auto e = lane.ctx.edit(); e != nullptr && clip.isValid() && ! m.mods.isPopupMenu())
        {
            if (dragged && mode == Mode::move)
            {
                Video::bringToFront (*e, clip);         // lo que se coloca queda a la vista
                carried.apply();
            }
            else if (! dragged && mode != Mode::none && ! m.mods.isShiftDown() && ! m.mods.isCommandDown())
            {
                lane.ctx.selection().deselectAll();
                lane.select (clip, false);
            }
        }

        if (auto e = lane.ctx.edit(); e != nullptr && mode == Mode::range && view.isVideoInRange() && ! e->getTransport().isPlaying())
            e->getTransport().setPosition (te::TimePosition::fromSeconds (view.selectionBounds().start));

        audio.clear();
        carried = {};
        clip = {};
        mode = Mode::none;
        repaint();
    }

    void mouseDoubleClick (const juce::MouseEvent& m) override
    {
        if (at (m.position).mode != Mode::none && ! lane.ctx.studio.getEngine().getPropertyStorage().getPropertiesFile().getBoolValue ("txVideoShown", false))
            lane.ctx.commands.invokeDirectly (Cmd::videoWindow, true);
    }

    void clear()
    {
        audio.clear();
        carried = {};
        clip = {};
        mode = Mode::none;
    }

    //==========================================================================
    void showMenu (Video::Clip c, double t)
    {
        auto e = lane.ctx.edit();
        auto safe = juce::Component::SafePointer<Strip> (this);

        // Al elegir, la sesion puede ser otra o el clip ya no estar
        auto act = [safe, e] (const juce::String& name, Video::Clip on, std::function<void (te::Edit&, Video::Clip)> f)
        {
            return [safe, e, name, on, f]
            {
                if (safe == nullptr || safe->lane.ctx.edit() != e || ! on.isValid()) return;
                e->getUndoManager().beginNewTransaction (name);
                f (*e, on);
                safe->repaint();
            };
        };

        juce::PopupMenu menu;
        menu.addSectionHeader (c.name() + "   " + SessionTc::format (*e, juce::jmax (0.0, c.start())));

        if (const auto here = Video::clipsAt (*e, t); here.size() > 1)
        {
            juce::PopupMenu versions;
            const auto seen = Video::clipAt (*e, t);

            for (auto& v : here)
                versions.addItem (v.name() + "   " + SessionTc::format (*e, juce::jmax (0.0, v.start())), true, v == seen, act (T ("Elegir versión"), v, [safe] (te::Edit& ed, Video::Clip x)
                {
                    Video::setOn (ed, x, true);
                    Video::bringToFront (ed, x);
                    safe->lane.select (x, false);
                }));

            menu.addSubMenu (T ("Versiones aquí"), versions);
            menu.addSeparator();
        }

        menu.addItem (T ("Colocar en TC…"), [safe] { if (safe != nullptr) safe->view.spotSelection(); });
        const auto origin = Video::originStart (*e, c.info());
        menu.addItem (origin ? T ("Colocar en su TC de origen (") + c.startTc() + ")" : T ("Colocar en su TC de origen (no lleva)"), origin.has_value(), false,
                      act (T ("Colocar vídeo"), c, [origin] (te::Edit& ed, Video::Clip x) { Video::setStart (ed, x, *origin + x.offset()); }));
        menu.addItem (T ("Mover al cursor (su inicio)"), [safe] { if (safe != nullptr) safe->view.moveClipsTo (EditView::Place::cursor); });
        menu.addItem (T ("Ciclo a la selección"), [safe] { if (safe != nullptr) safe->view.loopToSelection(); });
        menu.addSeparator();
        menu.addItem (T ("Copiar"), [safe] { if (safe != nullptr) safe->view.copySelection(); });
        menu.addItem (T ("Cortar"), [safe] { if (safe != nullptr) safe->view.cutSelection(); });
        menu.addItem (T ("Pegar en el cursor"), ! Clipboard::isEmpty(), false, [safe] { if (safe != nullptr) safe->view.paste(); });
        menu.addSeparator();
        menu.addItem (T ("Duplicar"), [safe] { if (safe != nullptr) safe->view.duplicateSelection (1); });
        menu.addItem (T ("Duplicar varias veces…"), [safe] { if (safe != nullptr) safe->view.askDuplicate(); });
        menu.addItem (T ("Dividir en el cursor"), [safe] { if (safe != nullptr) safe->view.splitAtCursor(); });
        menu.addItem (T ("Cortar desde el inicio del clip hasta el cursor"), [safe] { if (safe != nullptr) safe->view.trimToCursor (true); });
        menu.addItem (T ("Cortar desde el cursor hasta el final del clip"), [safe] { if (safe != nullptr) safe->view.trimToCursor (false); });
        menu.addSeparator();
        menu.addItem (T ("Renombrar…"), [safe, c] { if (safe != nullptr && c.isValid()) safe->rename (c); });
        menu.addItem (T ("Ocultar su imagen (se ve lo de debajo)"), true, ! c.isOn(), act (T ("Ocultar clip de vídeo"), c, [] (te::Edit& ed, Video::Clip x) { Video::setOn (ed, x, ! x.isOn()); }));
        menu.addItem (T ("Convertir a un formato cómodo para editar"), ! c.info().intra && Video::fileOf (*e, c).existsAsFile(), false,
                      [safe, c] { if (safe != nullptr && c.isValid()) VideoImport::convert (safe->lane.ctx, c, {}); });
        menu.addItem (T ("Abrir la carpeta del archivo"), Video::fileOf (*e, c).existsAsFile(), false, [f = Video::fileOf (*e, c)] { f.revealToUser(); });
        menu.addSeparator();
        menu.addItem (T ("Quitar de la sesión (el archivo se conserva)"), [safe] { if (safe != nullptr) safe->view.deleteSelection(); });
        menu.showMenuAsync ({});
    }

    void rename (Video::Clip c)
    {
        auto* w = new juce::AlertWindow (T ("Renombrar el clip de vídeo"), {}, juce::MessageBoxIconType::NoIcon);
        w->addTextEditor ("name", c.name(), "Nombre");
        w->addButton (T ("Aceptar"), 1, juce::KeyPress (juce::KeyPress::returnKey));
        w->addButton (T ("Cancelar"), 0, juce::KeyPress (juce::KeyPress::escapeKey));
        w->setLookAndFeel (&lane.ctx.lnf);
        w->enterModalState (true, juce::ModalCallbackFunction::create ([safe = juce::Component::SafePointer<Strip> (this), w, c] (int result)
        {
            if (result != 1 || safe == nullptr || ! c.isValid() || safe->lane.ctx.edit() == nullptr) return;
            auto& ed = *safe->lane.ctx.edit();
            ed.getUndoManager().beginNewTransaction (T ("Renombrar clip de vídeo"));
            Video::setName (ed, c, w->getTextEditorContents ("name"));
            safe->repaint();
        }), true);
    }

private:
    VideoLane& lane;
    EditView& view;
    Video::Clip clip;
    Mode mode = Mode::none;
    bool dragged = false;
    double start = 0.0, end = 0.0, audioStart = 0.0, grabTime = 0.0;
    ClipOps::Clips audio;               // los de audio elegidos a la vez: van con el
    Automation::ClipMove carried;
};

//==============================================================================
//  La pista
//==============================================================================
VideoLane::VideoLane (EditView& o, AppContext& c) : owner (o), ctx (c)
{
    strip = std::make_unique<Strip> (*this);
    header = std::make_unique<Header> (*this);
    addAndMakeVisible (*strip);
    addAndMakeVisible (*header);
    setInterceptsMouseClicks (false, true);
}

VideoLane::~VideoLane() = default;

void VideoLane::sessionChanged()
{
    chosen.clear();
    carried.clear();
    strip->clear();
    thumbs.clear();
    lastLook = {};
}

int VideoLane::wantedHeight() const
{
    auto e = ctx.edit();
    return e != nullptr && Video::isTrackShown (*e) ? juce::jlimit (minHeight, maxHeight, (int) e->state.getProperty (txVideoHeight, defaultHeight)) : 0;
}

void VideoLane::setLaneHeight (int h)
{
    if (auto e = ctx.edit())
        e->state.setProperty (txVideoHeight, juce::jlimit (minHeight, maxHeight, h), nullptr);

    owner.resized();
}

void VideoLane::paint (juce::Graphics&) {}

void VideoLane::resized()
{
    auto r = getLocalBounds();
    header->setBounds (r.removeFromLeft (EditView::headerWidth).withTrimmedRight (1));
    strip->setBounds (r);
}

void VideoLane::refresh()
{
    auto e = ctx.edit();

    if (e == nullptr || getHeight() == 0)
        return;

    if (tick++ % 8 == 0)
        header->update();

    // La imagen solo se repinta entera si algo cambia; con el cursor en marcha, su franja
    juce::String look;
    look << owner.xToTime (0.0f) << "|" << owner.timeToX (1.0) << "|" << thumbs.ready() << "|" << chosen.joinIntoString (",") << (e->getTransport().isRecording() ? "R" : "");
    for (auto& c : Video::clips (*e))
        look << "|" << c.id() << c.name() << c.start() << "," << c.offset() << "," << c.length() << (c.isOn() ? "" : "x") << c.state["file"].toString();

    const float x = owner.timeToX (e->getTransport().getPosition().inSeconds());

    if (look != lastLook)
        strip->repaint();
    else if (std::abs (x - lastCursor) > 0.05f)
        for (float at : { x, lastCursor })
            strip->repaint ((int) at - 2, 0, 5, strip->getHeight());

    lastLook = look;
    lastCursor = x;
}

juce::Array<Video::Clip> VideoLane::selected() const
{
    juce::Array<Video::Clip> r;

    if (auto e = ctx.edit(); e != nullptr && ! chosen.isEmpty())
        for (auto& c : Video::clips (*e))
            if (chosen.contains (c.id()))
                r.add (c);

    return r;
}

void VideoLane::deselect()                              { chosen.clear(); }
void VideoLane::select (const Video::Clip& c, bool add) { if (! add) chosen.clear(); chosen.addIfNotAlreadyThere (c.id()); }

double VideoLane::selectionStart() const
{
    double t = std::numeric_limits<double>::max();
    const auto s = selected();
    for (auto& c : s) t = juce::jmin (t, c.start());
    return s.isEmpty() ? 0.0 : t;
}

double VideoLane::selectionEnd() const
{
    double t = 0.0;
    for (auto& c : selected()) t = juce::jmax (t, c.end());
    return t;
}

void VideoLane::beginCarry()
{
    carried.clear();
    for (auto& c : selected()) carried.push_back ({ c, c.start() });
}

void VideoLane::carryBy (double seconds)
{
    if (auto e = ctx.edit())
        for (auto& [c, s] : carried)
            if (c.isValid())
                Video::setStart (*e, c, std::abs (seconds) < 1.0e-9 ? s : Video::toFrame (*e, s + seconds));
}

void VideoLane::removeSelected()
{
    if (auto e = ctx.edit())
        for (auto& c : selected())
            Video::remove (*e, c);

    chosen.clear();
}

} // namespace txs
