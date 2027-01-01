#include "engine/Listen.h"
#include "engine/Reference.h"
#include "EditView.h"
#include "TrackActions.h"
#include "SilencePanel.h"
#include "VoiceSplitPanel.h"
#include "SyncPanel.h"
#include "MusicPanel.h"
#include "engine/PieceCopy.h"
#include "FormatCheck.h"
#include "Notice.h"
#include "TrackList.h"
#include "InstrumentPanel.h"
#include "InputMonitorButton.h"
#include "VoiceLevelPanel.h"
#include "ClipRepairPanel.h"
#include "OfflinePanel.h"
#include "PluginCatalog.h"
#include "engine/Templates.h"
#include "SyncKey.h"
#include "engine/VideoFile.h"
#include "engine/TrackHelpers.h"
#include "engine/Markers.h"
#include "Dialogs.h"
#include "MarkerWindow.h"
#include "engine/Routing.h"
#include "engine/Solo.h"
#include "engine/TrackMatch.h"
#include "CommentBox.h"
#include "GroupsUi.h"
#include "TrackLevel.h"
#include "TrackMatchPanel.h"
#include "engine/Normalize.h"
#include "engine/ClipGain.h"
#include "engine/ClipOps.h"
#include "engine/Clipboard.h"
#include "engine/ClipFormat.h"
#include "engine/Folders.h"
#include "engine/Grid.h"
#include "engine/SpeechSegments.h"
#include "engine/Takes.h"
#include "engine/PreRecord.h"
#include "SoloButton.h"
#include "TrackColours.h"

namespace txs
{

//==============================================================================
//  Regla
//==============================================================================
class EditView::Ruler : public juce::Component, public juce::TooltipClient
{
public:
    explicit Ruler (EditView& o) : owner (o) { HelpCatalog::tag (*this, "edit.ruler"); }

    // Franjas de arriba abajo: marcadores, marcadores de ciclo, zona de ciclo, rejilla
    static constexpr int markerH = 20, cycleH = 18, loopY = markerH + cycleH, loopH = 9, gridY = loopY + loopH + 1;

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colour (0xff15181c));
        auto e = owner.ctx.edit();

        if (e == nullptr)
            return;

        // Marcadores
        g.setColour (juce::Colour (0xff101215));
        g.fillRect (0, 0, getWidth(), loopY);
        g.setFont (juce::FontOptions (11.0f, juce::Font::bold));

        // Vacias, dicen para que son
        const auto all = Markers::getAll (*e), cycles = Markers::getCycles (*e);
        g.setColour (txui::dim.withAlpha (0.55f));
        if (all.size() == cycles.size()) g.drawText (T ("Doble clic para poner un marcador"), 10, 0, 300, markerH, juce::Justification::centredLeft);
        if (cycles.isEmpty())            g.drawText (T ("Arrastra para poner un marcador de ciclo"), 10, markerH, 300, cycleH, juce::Justification::centredLeft);
        g.setColour (txui::border.withAlpha (0.7f));
        g.drawHorizontalLine (markerH, 0.0f, (float) getWidth());

        for (auto m : cycles)
            paintCycle (g, *e, *m);

        for (auto m : all)
        {
            if (Markers::isCycle (*m)) continue;

            const float x = owner.timeToX (Markers::timeOf (*m));
            if (x < -200.0f || x > (float) getWidth()) continue;

            const bool dragging = m == dragMarker.get();
            juce::Path flag;
            flag.addTriangle (x, 0.0f, x + 8.0f, 0.0f, x, 10.0f);
            g.setColour (dragging ? TrackColours::of (*m).brighter (0.5f) : TrackColours::of (*m));
            g.fillPath (flag);
            g.drawVerticalLine ((int) x, 0.0f, (float) markerH);
            g.setColour (txui::text);
            const auto label = dragging ? m->getName() + "  " + SessionTc::formatAs (*e, Markers::timeOf (*m), SessionTc::display (*e)) : m->getName();
            g.drawText (label, (int) x + 10, 1, 220, markerH - 2, juce::Justification::centredLeft, true);

            if (Markers::note (*m).isNotEmpty())
                paintNote (g, x + 14.0f + juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), label), 4.0f);
        }

        // Zona de ciclo
        auto& tr = e->getTransport();
        auto loop = tr.getLoopRange();

        if (loop.getLength() > te::TimeDuration())
        {
            const float x1 = owner.timeToX (loop.getStart().inSeconds());
            const float x2 = owner.timeToX (loop.getEnd().inSeconds());
            g.setColour ((tr.looping ? txui::accent : Recorder::isPunchOn (*e) ? txui::hot : txui::dim).withAlpha (0.35f));
            g.fillRect (juce::Rectangle<float> (x1, (float) loopY, x2 - x1, (float) loopH));
        }

        // Rejilla: compases, timecode o minutos:segundos, segun el contador
        const double tStart = juce::jmax (0.0, owner.xToTime (0.0f));
        const double tEnd = owner.xToTime ((float) getWidth());
        g.setFont (juce::FontOptions (11.0f));

        for (auto& line : owner.gridLines (*e, tStart, tEnd, 90.0f))
        {
            const float x = owner.timeToX (line.time);
            g.setColour (txui::dim.withAlpha (line.major ? 0.8f : 0.35f));
            g.drawVerticalLine ((int) x, (float) (line.major ? gridY : gridY + 10), (float) getHeight());

            if (line.major && line.label.isNotEmpty())
            {
                g.setColour (txui::text);
                g.drawText (line.label, (int) x + 3, gridY, 90, 14, juce::Justification::left);
            }
        }

        g.setColour (txui::border);
        g.drawHorizontalLine (loopY, 0.0f, (float) getWidth());
        g.drawHorizontalLine (getHeight() - 1, 0.0f, (float) getWidth());

        // Cursor
        const float px = owner.timeToX (gesture == Gesture::head ? headTo : tr.getPosition().inSeconds());
        juce::Path tri;
        tri.addTriangle (px - 6.0f, (float) getHeight() - 10.0f, px + 6.0f, (float) getHeight() - 10.0f, px, (float) getHeight());
        g.setColour (txui::accent);
        g.fillPath (tri);
    }

    void paintCycle (juce::Graphics& g, te::Edit& e, te::MarkerClip& m)
    {
        const float x1 = owner.timeToX (Markers::timeOf (m)), x2 = owner.timeToX (Markers::endOf (m));
        if (x2 < 0.0f || x1 > (float) getWidth()) return;

        const bool dragging = &m == dragMarker.get();
        const auto r = juce::Rectangle<float> (x1, (float) markerH + 1.0f, juce::jmax (2.0f, x2 - x1), (float) cycleH - 2.0f);
        const auto colour = TrackColours::of (m);
        g.setColour (colour.withAlpha (dragging ? 0.6f : 0.32f));
        g.fillRoundedRectangle (r, 3.0f);
        g.setColour (colour.withAlpha (0.85f));
        g.drawRoundedRectangle (r, 3.0f, owner.isCyclePicked (m) ? 2.5f : 1.0f);

        // El nombre se queda a la vista aunque el inicio este fuera
        auto text = r.withLeft (juce::jmax (0.0f, x1)).reduced (5.0f, 0.0f);
        const auto label = dragging ? m.getName() + "  " + SessionTc::formatAs (e, Markers::timeOf (m), SessionTc::display (e)) + " - " + SessionTc::formatAs (e, Markers::endOf (m), SessionTc::display (e)) : m.getName();

        if (Markers::note (m).isNotEmpty() && text.getWidth() > 24.0f)
            paintNote (g, text.removeFromRight (10.0f).getX(), r.getY() + 2.0f);

        g.setColour (txui::text);
        if (text.getWidth() > 8.0f)
            g.drawText (label, text, juce::Justification::centredLeft, true);
    }

    /** Una hojita: el marcador lleva anotacion (se lee al pasar el raton). */
    static void paintNote (juce::Graphics& g, float x, float y)
    {
        g.setColour (txui::text.withAlpha (0.75f));
        g.drawRect (x, y, 9.0f, 10.0f, 1.0f);
        for (float line : { 3.0f, 5.0f, 7.0f })
            g.fillRect (x + 2.0f, y + line - 0.5f, 5.0f, 1.0f);
    }

    enum class Part { none, start, body, end };

    /** Marcador de ciclo bajo el raton y por donde se coge. El que empieza mas tarde se pinta encima y gana. */
    te::MarkerClip* cycleAt (te::Edit& e, int x, Part& part)
    {
        te::MarkerClip* found = nullptr;
        part = Part::none;

        for (auto m : Markers::getCycles (e))
        {
            const float x1 = owner.timeToX (Markers::timeOf (*m)), x2 = owner.timeToX (Markers::endOf (*m)), fx = (float) x;
            const float grip = juce::jlimit (1.0f, 5.0f, (x2 - x1) * 0.25f);

            if (fx < x1 - 3.0f || fx > x2 + 3.0f) continue;
            found = m;
            part = fx < x1 + grip ? Part::start : fx > x2 - grip ? Part::end : Part::body;
        }

        return found;
    }

    /** El que hay en ese punto, simple o de ciclo. */
    te::MarkerClip* anyMarkerAt (te::Edit& e, juce::Point<int> p)
    {
        Part part;
        return p.y < markerH ? markerAt (e, p.x) : p.y < loopY ? cycleAt (e, p.x, part) : nullptr;
    }

    juce::String getTooltip() override
    {
        auto e = owner.ctx.edit();
        auto m = e != nullptr && dragMarker == nullptr ? anyMarkerAt (*e, getMouseXYRelative()) : nullptr;
        if (m == nullptr) return {};
        const auto note = Markers::note (*m);
        return note.isEmpty() ? m->getName() : m->getName() + "\n" + note;
    }

    void mouseMove (const juce::MouseEvent& m) override
    {
        Part part = Part::none;
        if (auto e = owner.ctx.edit(); e != nullptr && m.y >= markerH && m.y < loopY)
            cycleAt (*e, m.x, part);

        setMouseCursor (part == Part::start || part == Part::end || onHead (m.getPosition()) ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::NormalCursor);
    }

    /** El triangulo del cursor: se coge y se arrastra. */
    bool onHead (juce::Point<int> p) const
    {
        auto e = owner.ctx.edit();
        return e != nullptr && p.y >= getHeight() - 12 && std::abs ((float) p.x - owner.timeToX (e->getTransport().getPosition().inSeconds())) <= 8.0f;
    }

    te::MarkerClip* markerAt (te::Edit& e, int x)
    {
        // El de mas a la derecha gana (se pinta encima); la bandera ocupa ~10 px a la derecha de su linea
        te::MarkerClip* found = nullptr;
        for (auto m : Markers::getAll (e))
        {
            if (Markers::isCycle (*m)) continue;
            const float mx = owner.timeToX (Markers::timeOf (*m));
            if ((float) x >= mx - 3.0f && (float) x <= mx + 10.0f)
                found = m;
        }
        return found;
    }

    void mouseDown (const juce::MouseEvent& m) override
    {
        auto e = owner.ctx.edit();
        if (e == nullptr) return;

        dragMarker = nullptr;
        movedMarker = false;
        gesture = Gesture::none;
        zoomFrom = owner.pixelsPerSecond;
        zoomAnchor = juce::jmax (0.0, owner.xToTime ((float) m.x));
        grabTime = owner.xToTime ((float) m.x);
        dragPart = Part::none;

        if (m.y >= markerH && m.y < loopY)
        {
            if (auto mk = cycleAt (*e, m.x, dragPart))
            {
                if (m.mods.isPopupMenu())
                    return owner.showMarkerMenu (*mk);

                dragMarker = mk;
                markerOrig = Markers::timeOf (*mk);
                endOrig = Markers::endOf (*mk);
                e->getUndoManager().beginNewTransaction (T ("Mover marcador de ciclo"));
                e->getTransport().setPosition (te::TimePosition::fromSeconds (dragPart == Part::end ? endOrig : markerOrig));
                owner.pickCycle (dragPart == Part::body ? mk : nullptr);
                return;
            }

            if (m.mods.isPopupMenu())
            {
                juce::PopupMenu menu;
                menu.addItem (T ("Nuevo marcador de ciclo (de la selección o la zona de ciclo)"), [this] { owner.addCycleMarker(); });
                menu.showMenuAsync ({});
                return;
            }

            gesture = Gesture::newCycle;
        }

        if (! m.mods.isPopupMenu() && onHead (m.getPosition()))
        {
            gesture = Gesture::head;
            headFrom = headTo = e->getTransport().getPosition().inSeconds();
            return;
        }

        if (! m.mods.isPopupMenu()) owner.pickCycle (nullptr);

        if (m.y < markerH)
        {
            if (auto mk = markerAt (*e, m.x))
            {
                if (m.mods.isPopupMenu())
                    return owner.showMarkerMenu (*mk);

                dragMarker = mk;
                markerOrig = Markers::timeOf (*mk);
                e->getUndoManager().beginNewTransaction (T ("Mover marcador"));
                e->getTransport().setPosition (te::TimePosition::fromSeconds (markerOrig));
                return;
            }

            if (m.mods.isPopupMenu())
            {
                const double t = owner.snap (*e, juce::jmax (0.0, owner.xToTime ((float) m.x)), m.mods);
                juce::PopupMenu menu;
                menu.addItem (T ("Nuevo marcador aquí"), [this, t]
                {
                    if (auto ed = owner.ctx.edit())
                    {
                        ed->getUndoManager().beginNewTransaction (T ("Nuevo marcador"));
                        Markers::add (*ed, t);
                    }
                });
                menu.showMenuAsync ({});
                return;
            }
        }

        dragStart = owner.snap (*e, juce::jmax (0.0, owner.xToTime ((float) m.x)), m.mods);
        e->getTransport().setPosition (te::TimePosition::fromSeconds (dragStart));
    }

    void mouseDrag (const juce::MouseEvent& m) override
    {
        auto e = owner.ctx.edit();
        if (e == nullptr) return;

        if (dragMarker != nullptr)
        {
            if (std::abs (m.getDistanceFromDragStartX()) < 3 && ! movedMarker) return;
            movedMarker = true;
            owner.scrollForDrag (m.getPosition(), m.getMouseDownPosition(), true, false);

            if (dragPart != Part::none)
                return dragCycle (*e, m);

            const double t = owner.snap (*e, juce::jmax (0.0, markerOrig + owner.xToTime ((float) m.x) - grabTime), m.mods);
            Markers::move (*dragMarker, t);
            e->getTransport().setPosition (te::TimePosition::fromSeconds (t));
            repaint();
            return;
        }

        // El cursor, por su triangulo. Sonando, se queda donde va y salta al soltarlo
        if (gesture == Gesture::head)
        {
            const int ax = std::abs (m.getDistanceFromDragStartX()), ay = std::abs (m.getDistanceFromDragStartY());
            if (! movedMarker && juce::jmax (ax, ay) < 3) return;
            if (! movedMarker && ay > ax)
            {
                gesture = Gesture::zoom;            // hacia arriba o abajo es el zoom de siempre, tambien sobre el triangulo
                setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
                return mouseDrag (m);
            }
            movedMarker = true;
            owner.scrollForDrag (m.getPosition(), m.getMouseDownPosition(), true, false);
            headTo = owner.snap (*e, juce::jmax (0.0, headFrom + owner.xToTime ((float) m.x) - grabTime), m.mods);
            if (! e->getTransport().isPlaying()) e->getTransport().setPosition (te::TimePosition::fromSeconds (headTo));
            repaint();
            return;
        }

        // La primera direccion manda: en vertical, zoom (abajo acerca; a los lados desplaza); en horizontal, ciclo
        const int dx = m.getDistanceFromDragStartX(), dy = m.getDistanceFromDragStartY();

        // En un hueco de la franja de marcadores de ciclo: se crea uno con lo que se arrastra
        if (gesture == Gesture::newCycle)
        {
            const double to = owner.snap (*e, juce::jmax (0.0, owner.xToTime ((float) m.x)), m.mods);
            if (std::abs (dx) < 5 || std::abs (to - dragStart) < 1.0e-6) return;

            e->getUndoManager().beginNewTransaction (T ("Nuevo marcador de ciclo"));
            dragMarker = Markers::addCycle (*e, juce::jmin (dragStart, to), juce::jmax (dragStart, to));
            markerOrig = endOrig = dragStart;
            dragPart = dx > 0 ? Part::end : Part::start;
            movedMarker = true;
            repaint();
            return;
        }

        if (gesture == Gesture::none && juce::jmax (std::abs (dx), std::abs (dy)) > 4)
        {
            gesture = std::abs (dy) > std::abs (dx) ? Gesture::zoom : Gesture::loop;
            if (gesture == Gesture::zoom) setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
        }

        if (gesture == Gesture::zoom)
            return owner.zoomTo (zoomFrom * std::pow (2.0, dy / 45.0), zoomAnchor, (float) m.x);

        if (gesture == Gesture::loop)
            owner.scrollForDrag (m.getPosition(), m.getMouseDownPosition(), true, false);

        const double t = owner.snap (*e, juce::jmax (0.0, owner.xToTime ((float) m.x)), m.mods);

        if (gesture == Gesture::loop && std::abs (t - dragStart) > 1.0e-6)
        {
            auto a = te::TimePosition::fromSeconds (juce::jmin (t, dragStart));
            auto b = te::TimePosition::fromSeconds (juce::jmax (t, dragStart));
            e->getTransport().setLoopRange ({ a, b });
        }
    }

    void dragCycle (te::Edit& e, const juce::MouseEvent& m)
    {
        const double delta = owner.xToTime ((float) m.x) - grabTime;
        double a = markerOrig, b = endOrig;

        if (dragPart == Part::body)
        {
            a = owner.snap (e, juce::jmax (0.0, markerOrig + delta), m.mods);
            b = a + (endOrig - markerOrig);
        }
        else
        {
            // Si un borde cruza al otro, se dan la vuelta
            auto& edge = dragPart == Part::start ? a : b;
            edge = owner.snap (e, juce::jmax (0.0, edge + delta), m.mods);
            if (a > b) std::swap (a, b);
            if (b - a < 1.0e-6) return;
        }

        Markers::setRange (*dragMarker, a, b);
        repaint();
    }

    void mouseUp (const juce::MouseEvent&) override
    {
        if (auto e = owner.ctx.edit(); e != nullptr && gesture == Gesture::head && movedMarker && ! e->getTransport().isRecording())
            e->getTransport().setPosition (te::TimePosition::fromSeconds (headTo));

        dragMarker = nullptr;
        dragPart = Part::none;
        gesture = Gesture::none;
        setMouseCursor (juce::MouseCursor::NormalCursor);
        repaint();
    }

    void mouseDoubleClick (const juce::MouseEvent& m) override
    {
        if (auto e = owner.ctx.edit())
        {
            if (auto mk = anyMarkerAt (*e, m.getPosition()))
                owner.editMarker (*mk);
            else if (m.y < markerH)
                owner.addMarkerAtCursor();      // el primer clic ya ha llevado el cursor ahi
        }
    }

private:
    EditView& owner;
    double dragStart = 0.0, markerOrig = 0.0, endOrig = 0.0, grabTime = 0.0;
    Part dragPart = Part::none;
    Markers::Ptr dragMarker;
    bool movedMarker = false;
    enum class Gesture { none, loop, zoom, newCycle, head } gesture = Gesture::none;
    double headFrom = 0.0, headTo = 0.0;
    double zoomFrom = 40.0, zoomAnchor = 0.0;
};

//==============================================================================
//  Cabecera de pista
//==============================================================================
class EditView::TrackHeader : public juce::Component,
                              public juce::TooltipClient,
                              private juce::Timer
{
public:
    TrackHeader (EditView& o, te::AudioTrack& t) : owner (o), track (&t)
    {
        HelpCatalog::tag (*this, "track.header");
        getProperties().set ("txTrack", t.itemID.toString());       // para que el Asistente la encuentre

        name.setText (t.getName(), juce::dontSendNotification);
        name.setEditable (false, true, false);
        name.setFont (juce::FontOptions (14.0f, juce::Font::bold));
        name.setColour (juce::Label::textColourId, txui::text);
        name.onTextChange = [this] { if (track != nullptr) track->setName (name.getText()); };
        name.setInterceptsMouseClicks (false, true);
        addAndMakeVisible (name);

        if (Routing::isKeyOnly (t))
            format.setText (T ("LLAVE · NO SUENA"), juce::dontSendNotification);
        else if (Routing::isNoOutput (t))
            format.setText (T ("SIN SALIDA · NO SUENA"), juce::dontSendNotification);
        else if (Listen::is (t))
            format.setText (T ("SOLO ESCUCHA") + (Listen::isSharedByConnect (t) ? T (" · Y CONNECT") : juce::String()), juce::dontSendNotification);
        else if (Reference::is (t))
            format.setText (T ("REFERENCIA ") + Reference::letter (Reference::slotOf (t)) + T (" · SOLO ESCUCHA"), juce::dontSendNotification);
        else switch (Routing::kind (t))
        {
            case Routing::Kind::fx:          format.setText (T ("FX · ESTÉREO"), juce::dontSendNotification); break;
            case Routing::Kind::group:       format.setText (Folders::isFolder (t) ? T ("CARPETA · BUS") : T ("GRUPO · ESTÉREO"), juce::dontSendNotification); break;
            case Routing::Kind::instrument:  format.setText (T ("INSTRUMENTO"), juce::dontSendNotification); break;
            case Routing::Kind::audio:       format.setText (TrackHelpers::isStereo (t) ? T ("ESTÉREO") : "MONO", juce::dontSendNotification); break;
        }
        format.setFont (juce::FontOptions (10.0f));
        format.setColour (juce::Label::textColourId, Routing::isNoOutput (t) ? txui::hot : txui::dim);
        format.setInterceptsMouseClicks (false, false);
        addAndMakeVisible (format);

        if (Folders::isFolder (t))
        {
            HelpCatalog::tag (fold, "track.folder");
            fold.setWantsKeyboardFocus (false);
            fold.setButtonText (Folders::isCollapsed (t) ? T ("▶") : T ("▼"));
            fold.onClick = [this] { Folders::setCollapsed (*track, ! Folders::isCollapsed (*track)); };
            addAndMakeVisible (fold);
        }

        addChildComponent (groups);
        groups.update();
        addChildComponent (comment);
        meter.look = [this] { return MeterStyle::look ({ &track->edit, track.get() }); };
        meter.onMenu = [this] { MeterStyle::showMenu (owner.ctx, { &track->edit, track.get() }, meter); };
        HelpCatalog::tag (meter, "mix.meter");
        addAndMakeVisible (meter);
        HelpCatalog::tag (unit, "meter.unit");
        unit.onClick = [this] { MeterStyle::showUnits (owner.ctx, { &track->edit, track.get() }, unit); };
        addAndMakeVisible (unit);

        for (int i = 0; i < Automation::lanes (t).size(); ++i)
            addAndMakeVisible (laneHeaders.add (new AutoLaneHeader (t, i)));

        addAndMakeVisible (autoMode);
        autoShow.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xff3a6ea5));
        autoShow.setToggleState (! laneHeaders.isEmpty(), juce::dontSendNotification);
        autoShow.onClick = [this] { Automation::toggleLanes (*track); };
        HelpCatalog::tag (autoShow, "auto.show");

        for (juce::TextButton* b : { &arm, static_cast<juce::TextButton*> (&solo), &mute, &autoShow })
        {
            b->setClickingTogglesState (false);
            b->setWantsKeyboardFocus (false);
            addAndMakeVisible (b);
        }

        // FX y grupos no graban; un instrumento graba lo que se toca
        arm.setVisible (Routing::isSourceTrack (t));

        if (InputMonitorButton::canMonitor (t))
        {
            monitor = std::make_unique<InputMonitorButton> (t);
            monitor->peers = [this] { return peers (TrackGroups::arm); };
            addAndMakeVisible (*monitor);
        }

        if (TrackHelpers::isInstrumentTrack (t))
        {
            midi = std::make_unique<MidiButton> (owner.ctx, t);
            addAndMakeVisible (*midi);
        }

        arm.setColour (juce::TextButton::buttonOnColourId, txui::hot);

        mute.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xff4f8be0));
        HelpCatalog::tag (arm, "track.arm");

        HelpCatalog::tag (mute, "track.mute");

        // Con varias pistas elegidas, los botones van a todas; con Alt, solo a esta
        arm.onClick  = [this]
        {
            const bool on = ! TrackHelpers::isArmed (*track);
            for (auto t : peers (TrackGroups::arm))
                if (Routing::isSourceTrack (*t))
                    TrackHelpers::setArmed (*t, on);
        };
        solo.peers = [this] { return peers (TrackGroups::solo); };

        mute.onClick = [this]
        {
            const bool was = track->isMuted (false);
            for (auto t : peers (TrackGroups::mute))
                if (t->isMuted (false) == was)
                    Automation::pressMute (*t);
            timerCallback();
        };

        if (Reference::is (t))          // ni se graba ni entra en el solo: se elige en el Control Room
            for (juce::Component* b : std::initializer_list<juce::Component*> { &arm, &solo, &mute, monitor.get() })
                if (b != nullptr) b->setVisible (false);

        startTimerHz (10);
        timerCallback();
    }

    void paint (juce::Graphics& g) override
    {
        const bool selected = owner.isTrackSelected (*track);
        const auto colour = TrackColours::of (*track);
        g.setColour (selected ? juce::Colour (0xff2c323b) : juce::Colour (0xff20242a));
        g.fillRect (getLocalBounds());
        // Tinte del color de la pista y franja ancha a la izquierda
        g.setGradientFill (juce::ColourGradient (colour.withAlpha (selected ? 0.30f : 0.20f), 0.0f, 0.0f,
                                                 colour.withAlpha (0.0f), (float) getWidth() * 0.85f, 0.0f, false));
        g.fillRect (getLocalBounds());
        g.setColour (colour);
        g.fillRect (0, 0, 8, getHeight() - 1);

        if (selected && owner.selectedTracks.size() > 1)        // varias: que se vea bien cuales
        {
            g.setColour (txui::accent);
            g.drawRect (getLocalBounds().withTrimmedBottom (1), owner.selectedTrackID == track->itemID ? 2 : 1);
        }

        // Dentro de carpetas: una franja del color de cada una
        int x = 8 + (Folders::depth (*track) - 1) * indent;
        for (auto p = Folders::parentOf (*track); p != nullptr && x >= 8; p = Folders::parentOf (*p), x -= indent)
        {
            g.setColour (TrackColours::of (*p).withAlpha (0.75f));
            g.fillRect (x + 3, 0, 4, getHeight());
        }

        // Nombres de los carriles de tomas
        if (takes > 0)
        {
            g.setFont (juce::FontOptions (11.0f));
            g.setColour (txui::dim);
            for (int i = 0; i < takes; ++i)
                g.drawText (T ("Toma ") + juce::String (i + 1), 0, trackH (*track) + i * takeHeight, getWidth() - 10, takeHeight,
                            juce::Justification::centredRight);
        }

        g.setColour (txui::border);
        g.drawHorizontalLine (getHeight() - 1, 0.0f, (float) getWidth());
    }

    void resized() override
    {
        const int h = trackH (*track);
        auto r = getLocalBounds().withHeight (h).reduced (10, h < 70 ? 1 : 6);
        r.removeFromRight (2);
        meter.setBounds (r.removeFromRight (meterWidth).withTrimmedBottom (h < 70 ? 3 : 0));
        r.removeFromRight (4);
        r.removeFromLeft (2 + juce::jmin (5, Folders::depth (*track)) * indent);
        auto top = r.removeFromTop (24);

        // En que mide el medidor y sus grupos: en la linea del formato o, si es baja, en la del nombre
        auto place = [this] (juce::Rectangle<int>& row)
        {
            unit.setBounds (row.removeFromRight (unitWidth).withSizeKeepingCentre (unitWidth, 14));
            row.removeFromRight (3);
            if (groups.isVisible()) { groups.setBounds (row.removeFromRight (GroupsUi::Chip::width).withSizeKeepingCentre (GroupsUi::Chip::width, 18)); row.removeFromRight (2); }
        };
        if (h < 80) place (top);

        if (fold.isVisible()) fold.setBounds (top.removeFromLeft (24).reduced (1, 2));
        if (midi != nullptr) midi->setBounds (top.removeFromRight (30).reduced (2));
        name.setBounds (top);
        format.setVisible (h >= 80);
        if (format.isVisible())
        {
            auto line = r.removeFromTop (16);
            place (line);
            format.setBounds (line);
        }
        auto buttons = r.removeFromTop (26);

        arm.setBounds (buttons.removeFromLeft (monitor != nullptr ? 28 : 31).reduced (2, 1));
        if (monitor != nullptr) monitor->setBounds (buttons.removeFromLeft (28).reduced (2, 1));

        for (juce::TextButton* b : { static_cast<juce::TextButton*> (&solo), &mute })
            b->setBounds (buttons.removeFromLeft (monitor != nullptr ? 28 : 31).reduced (2, 1));

        autoShow.setBounds (buttons.removeFromRight (24).reduced (1));
        autoMode.setBounds (buttons.reduced (1));

        comment.setVisible (r.getHeight() >= 24);
        comment.setBounds (r.withTrimmedTop (4));

        for (int i = 0; i < laneHeaders.size(); ++i)
            laneHeaders[i]->setBounds (8, trackH (*track) + takes * takeHeight + i * autoHeight, getWidth() - 8, autoHeight);
    }

    void setTakes (int n)       { if (takes != n) { takes = n; resized(); repaint(); } }

    juce::String getTooltip() override      { return track->getName(); }

    /** Lo que tendria que medir la cabecera para que el nombre se lea entero. */
    int wantedWidth() const
    {
        return getWidth() - name.getWidth() + juce::roundToInt (std::ceil (juce::GlyphArrangement::getStringWidth (name.getFont(), track->getName()))) + 14;
    }

    /** Borde de abajo de la pista (encima de sus carriles): cambia su altura. */
    bool onEdge (int y) const           { return std::abs (y - (trackH (*track) - 3)) <= 4; }

    void mouseMove (const juce::MouseEvent& m) override
    {
        setMouseCursor (onEdge (m.y) ? juce::MouseCursor::UpDownResizeCursor : juce::MouseCursor::NormalCursor);
    }

    void mouseDown (const juce::MouseEvent& m) override
    {
        resizeFrom = ! m.mods.isPopupMenu() && onEdge (m.y) ? trackH (*track) : 0;
        narrowOnUp = moved = false;

        if (resizeFrom == 0 && ! m.mods.isPopupMenu() && (m.mods.isCommandDown() || m.mods.isShiftDown()))
        {
            if (m.mods.isShiftDown()) owner.selectTracksTo (*track);
            else                      owner.toggleTrackSelection (*track);
            return;
        }

        // Una de las elegidas: se conservan todas, para arrastrarlas o para el menu. Un clic sin arrastrar deja solo esta
        if (owner.selectedTracks.size() > 1 && owner.isTrackSelected (*track))
            narrowOnUp = ! m.mods.isPopupMenu() && resizeFrom == 0;
        else
            owner.selectTrack (track.get());

        if (! m.mods.isPopupMenu())
            return;

        const auto all = owner.tracksFor (*track);
        juce::Array<te::AudioTrack::Ptr> set;
        for (auto s : all) set.add (s);
        const bool several = set.size() > 1;

        juce::PopupMenu menu;
        if (several)
            menu.addSectionHeader (juce::String (set.size()) + T (" pistas elegidas"));

        TrackColours::addToMenu (menu, *track, this, all);
        menu.addItem (T ("Editor de canal…"), ! several, false, [safe = juce::Component::SafePointer<TrackHeader> (this)]
        {
            if (safe == nullptr) return;
            safe->owner.selectTrack (safe->track.get());
            safe->owner.ctx.commands.invokeDirectly (Cmd::channelEditor, true);
        });

        menu.addItem (T ("Renombrar…"), ! several, false, [safe = juce::Component::SafePointer<TrackHeader> (this)]
        {
            if (safe != nullptr)
                safe->name.showEditor();
        });

        menu.addSeparator();
        auto t = track;
        auto begin = [t] (const char* what) { t->edit.getUndoManager().beginNewTransaction (T (what)); };

        if (Routing::isGroup (*track) && ! Folders::isFolder (*track))
            menu.addItem (T ("Convertir en carpeta (mete dentro sus pistas)"), [t, begin] { begin ("Convertir en carpeta"); Folders::makeFolder (*t); });

        juce::PopupMenu folders;
        for (auto f : te::getAudioTracks (track->edit))
            if (Folders::isFolder (*f) && std::none_of (all.begin(), all.end(), [f] (auto s) { return f == s || Folders::isInside (*f, *s); }))
                folders.addItem (f->getName(), true, Folders::parentOf (*track) == f,
                                 [set, begin, dest = te::AudioTrack::Ptr (f)] { begin ("Mover a carpeta"); for (auto& s : topLevel (set)) Folders::moveInto (*s, dest.get()); });

        if (folders.getNumItems() > 0) folders.addSeparator();
        folders.addItem (T ("Una carpeta nueva"), [set, begin, o = juce::Component::SafePointer<EditView> (&owner)]
        {
            begin ("Meter en una carpeta nueva");
            const auto top = topLevel (set);
            auto first = top.getFirst();

            if (auto f = Folders::add (first->edit))
            {
                auto tracks = te::getAudioTracks (first->edit);
                const int i = tracks.indexOf (first.get());
                Folders::move (*f, i > 0 ? tracks[i - 1] : nullptr, Folders::parentOf (*first));
                for (auto& s : top) Folders::moveInto (*s, f);
                if (o != nullptr) { o->rebuildIfNeeded(); o->selectTrack (f); }
            }
        });

        menu.addSubMenu (T ("Mover a la carpeta"), folders);
        menu.addItem (T ("Sacar de la carpeta"), std::any_of (all.begin(), all.end(), [] (auto s) { return Folders::parentOf (*s) != nullptr; }), false, [set, begin]
        {
            begin ("Sacar de la carpeta");
            const auto top = topLevel (set);
            for (int i = top.size(); --i >= 0;)         // cada una queda justo detras de la carpeta: del final al principio, para no cambiar su orden
                if (Folders::parentOf (*top[i]) != nullptr)
                    Folders::moveInto (*top[i], nullptr);
        });

        int takes = 0;
        for (auto c : track->getClips()) takes = juce::jmax (takes, Takes::count (*c));
        menu.addSeparator();
        menu.addItem (T ("Mostrar las tomas en carriles"), takes > 0, areTakesShown (*track), [t, set] { const bool on = ! areTakesShown (*t); for (auto& s : set) showTakes (*s, on); });

        juce::PopupMenu heights;
        for (auto [text, h] : { std::pair (T ("Pequeña"), 54), { T ("Normal"), 86 }, { T ("Grande"), 140 }, { T ("Muy grande"), 240 } })
            heights.addItem (text, true, trackH (*track) == h, [set, h = h, o = juce::Component::SafePointer<EditView> (&owner)] { for (auto& s : set) setTrackH (*s, h); if (o != nullptr) o->rebuildIfNeeded(); });
        heights.addSeparator();
        heights.addItem (T ("Todas como esta"), [h = trackH (*track), o = juce::Component::SafePointer<EditView> (&owner)] { if (o != nullptr) o->setAllTrackHeights (h); });
        menu.addSubMenu (T ("Altura (o arrastra el borde de abajo)"), heights);
        menu.addItem (T ("Mostrar la automatización en carriles"), true, ! Automation::lanes (*track).isEmpty(), [t, set]
        {
            const bool shown = ! Automation::lanes (*t).isEmpty();
            for (auto& s : set) if (shown == ! Automation::lanes (*s).isEmpty()) Automation::toggleLanes (*s);
        });
        menu.addSeparator();
        TrackActions::addToMenu (menu, owner.ctx, owner.tracksFor (*track));
        GroupsUi::addToMenu (menu, owner.ctx, *track, all);
        menu.addSeparator();
        menu.addItem (T ("Quitar todos los plugins"), std::any_of (all.begin(), all.end(), [] (auto s) { return ! TrackHelpers::getInserts (s->pluginList).isEmpty(); }), false,
                      [o = juce::Component::SafePointer<EditView> (&owner)] { if (o != nullptr) o->removePlugins(); });
        menu.addItem (several ? T ("Ocultar las ") + juce::String (set.size()) + T (" pistas") : T ("Ocultar la pista"), [o = juce::Component::SafePointer<EditView> (&owner)] { if (o != nullptr) o->hideSelectedTracks(); });
        menu.addItem (T ("Ocultar solo en Edición"), [set, o = juce::Component::SafePointer<EditView> (&owner)]
        {
            for (auto& s : set) Folders::setHidden (*s, Folders::View::edit, true);
            if (o != nullptr) o->visibilityChanged();
        });
        menu.addItem (T ("Lista de pistas…"), [o = juce::Component::SafePointer<EditView> (&owner)] { if (o != nullptr) o->showTrackList(); });
        menu.addItem (T ("Seleccionar todas las pistas"), [o = juce::Component::SafePointer<EditView> (&owner)] { if (o != nullptr) o->selectAllTracks(); });
        menu.addItem (several ? T ("Eliminar las ") + juce::String (set.size()) + T (" pistas") : T ("Eliminar la pista"), [o = juce::Component::SafePointer<EditView> (&owner)] { if (o != nullptr) o->deleteSelectedTrack(); });
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&name));
    }

    // Arrastrar la cabecera: reordenar la pista o meterla en una carpeta
    void mouseDrag (const juce::MouseEvent& m) override
    {
        if (resizeFrom > 0)
        {
            const int h = resizeFrom + m.getDistanceFromDragStartY();

            if (m.mods.isAltDown() || m.mods.isCommandDown()) owner.setAllTrackHeights (h);     // todas a la vez
            else
            {
                for (auto t : owner.tracksFor (*track)) setTrackH (*t, h);      // todas las elegidas, a la misma
                owner.rebuildIfNeeded();
            }
            return;
        }

        if (m.mods.isPopupMenu() || (owner.drop.row < 0 && std::abs (m.getDistanceFromDragStartY()) < 6))
            return;

        moved = true;
        setMouseCursor (juce::MouseCursor::DraggingHandCursor);
        const int y = getY() + m.y;             // antes de desplazar: esta cabecera tambien se mueve
        owner.scrollForDrag ({ 0, y }, { 0, getY() + m.getMouseDownY() }, false, true);
        owner.drop = owner.dropAt (juce::jlimit (0, juce::jmax (0, owner.lanesHeight() - 1), y) + owner.scrollY, *track);
        owner.repaint();
    }

    void mouseUp (const juce::MouseEvent&) override
    {
        setMouseCursor (juce::MouseCursor::NormalCursor);

        if (std::exchange (narrowOnUp, false) && ! moved)
            owner.selectTrack (track.get());

        if (const auto d = std::exchange (owner.drop, {}); d.row >= 0)
        {
            owner.repaint();
            // Al terminar el evento: al mover la pista las cabeceras se crean de nuevo
            juce::MessageManager::callAsync ([o = juce::Component::SafePointer<EditView> (&owner), t = track, d]
                                             { if (o != nullptr && t != nullptr && o->ctx.edit() == &t->edit) o->dropTrack (*t, d); });
        }
    }

    void mouseDoubleClick (const juce::MouseEvent&) override
    {
        name.showEditor();
    }

    te::AudioTrack* getTrack() const { return track.get(); }

    /** Quita las que ya van dentro de una carpeta que tambien esta. */
    static juce::Array<te::AudioTrack::Ptr> topLevel (const juce::Array<te::AudioTrack::Ptr>& set)
    {
        juce::Array<te::AudioTrack::Ptr> r;

        for (auto& t : set)
            if (std::none_of (set.begin(), set.end(), [&] (auto& f) { return f != t && Folders::isInside (*t, *f); }))
                r.add (t);

        return r;
    }

private:
    juce::Array<te::AudioTrack*> peers (TrackGroups::Link what) const     { return owner.peersFor (*track, what); }

    struct UnitChip : juce::Component
    {
        std::function<void()> onClick;
        const MeterStyle::Unit* shown = nullptr;
        UnitChip()                                              { setMouseCursor (juce::MouseCursor::PointingHandCursor); setRepaintsOnMouseActivity (true); }
        void paint (juce::Graphics& g) override                 { if (shown != nullptr) LevelMeter::paintUnit (g, getLocalBounds().toFloat(), *shown, isMouseOver()); }
        void mouseDown (const juce::MouseEvent&) override       { if (onClick) onClick(); }
        void set (const MeterStyle::Unit* u)                    { if (std::exchange (shown, u) != u) repaint(); }
    };

    void timerCallback() override
    {
        if (track == nullptr)
            return;

        arm.setToggleState (TrackHelpers::isArmed (*track), juce::dontSendNotification);
        if (monitor != nullptr) monitor->update();
        solo.update();
        mute.setToggleState (track->isMuted (false), juce::dontSendNotification);
        autoMode.update();
        if (groups.update()) resized();
        if (comment.isVisible()) comment.update();

        const auto l = MeterStyle::look ({ &track->edit, track.get() });
        level.detector.setOwnKind (l.own ? std::optional (l.unit->kind) : std::nullopt);
        unit.set (l.unit);

        if (midi != nullptr)            // lo que falta para que suene, a la vista
        {
            const auto m = MidiIn::missing (*track);
            format.setText (shortStatus (m), juce::dontSendNotification);
            format.setColour (juce::Label::textColourId, m == MidiIn::Missing::nothing ? txui::dim : juce::Colour (0xffe8a23a));
        }

        if (const bool m = ! track->isMuted (false) && Automation::isAutoMuted (*track); m != autoMuted)
        {
            autoMuted = m;      // callada por la automatizacion: la M a media luz
            if (m)  mute.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff35537c));
            else    mute.removeColour (juce::TextButton::buttonColourId);
        }

        for (auto h : laneHeaders)
            h->update();

        if (! name.isBeingEdited() && name.getText() != track->getName())
            name.setText (track->getName(), juce::dontSendNotification);

        if (auto c = TrackColours::of (*track); c != lastColour)
        {
            lastColour = c;
            repaint();
            owner.repaint();   // clips y carriles con el color nuevo
        }
    }

    EditView& owner;
    te::AudioTrack::Ptr track;
    juce::Label name, format;
    std::unique_ptr<MidiButton> midi;       // solo en las de instrumento
    std::unique_ptr<InputMonitorButton> monitor;    // solo en las de audio
    static constexpr int indent = 9;
    juce::TextButton arm { "R" }, mute { "M" }, fold, autoShow { "A" };
    SoloButton solo { *track };
    AutoModeButton autoMode { [this] { return track != nullptr ? &track->edit : nullptr; }, track.get() };
    juce::OwnedArray<AutoLaneHeader> laneHeaders;
    static constexpr int meterWidth = 12, unitWidth = 38;
    LevelMeter meter;
    TrackLevel level { *track, meter };
    UnitChip unit;
    GroupsUi::Chip groups { owner.ctx, *track };
    CommentBox comment { *track };
    int takes = 0, resizeFrom = 0;
    bool autoMuted = false, narrowOnUp = false, moved = false;
    juce::Colour lastColour;
};

/** Borde derecho de las cabeceras: arrastrarlo las ensancha. Doble clic: al nombre mas largo. */
class EditView::HeaderGrip : public juce::Component
{
public:
    explicit HeaderGrip (EditView& o) : owner (o)
    {
        setMouseCursor (juce::MouseCursor::LeftRightResizeCursor);
        setRepaintsOnMouseActivity (true);
        HelpCatalog::tag (*this, "track.width");
    }

    void paint (juce::Graphics& g) override
    {
        if (! isMouseOverOrDragging()) return;
        g.setColour (txui::accent.withAlpha (0.8f));
        g.fillRect (getWidth() - 3, 0, 2, getHeight());
    }

    void mouseDown (const juce::MouseEvent&) override           { from = headerWidth; }
    void mouseDrag (const juce::MouseEvent& m) override         { if (m.mouseWasDraggedSinceMouseDown()) owner.setHeaderWidth (from + m.getEventRelativeTo (&owner).getDistanceFromDragStartX()); }
    void mouseDoubleClick (const juce::MouseEvent&) override    { owner.fitHeaderWidth(); }

private:
    EditView& owner;
    int from = 0;
};

//==============================================================================
//  Linea de tiempo con los clips
//==============================================================================
class EditView::Lanes : public juce::Component
{
public:
    explicit Lanes (EditView& o) : owner (o) { HelpCatalog::tag (*this, "edit.lane"); }

    enum class Mode { none, cursor, move, trimStart, trimEnd, fadeIn, fadeOut, gain, gainPoint, mark };

    //==========================================================================
    int trackIndexAt (int y) const
    {
        return owner.rowAt (y + owner.scrollY);
    }

    juce::Rectangle<float> clipBounds (te::Clip& c, int trackIndex) const
    {
        auto pos = c.getPosition();
        const float x1 = owner.timeToX (pos.getStart().inSeconds());
        const float x2 = owner.timeToX (pos.getEnd().inSeconds());
        const float y = (float) (owner.rowTop (trackIndex) - owner.scrollY);
        return { x1, y + 3.0f, juce::jmax (2.0f, x2 - x1), (float) trackH (*owner.tracks[trackIndex]) - 7.0f };
    }

    te::SmartThumbnail* thumbnailFor (te::AudioClipBase& clip)
    {
        auto key = clip.itemID.toString();
        auto file = clip.getPlaybackFile();

        if (file.getFile() == juce::File() || ! file.isValid())
            return nullptr;

        auto& entry = thumbs[key];

        if (entry.thumb == nullptr)
        {
            entry.thumb = std::make_unique<te::SmartThumbnail> (clip.edit.engine, file, *this, &clip.edit);
            entry.file = file.getFile();
        }
        else if (entry.file != file.getFile())
        {
            entry.thumb->setNewFile (file);
            entry.file = file.getFile();
        }

        return entry.thumb.get();
    }

    //==========================================================================
    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colour (0xff121417));
        auto e = owner.ctx.edit();

        if (e == nullptr)
            return;

        auto& tracks = owner.tracks;
        auto& sel = owner.ctx.selection();

        // Fondo de pistas y lineas de compas
        for (int i = 0; i < tracks.size(); ++i)
        {
            const int y = owner.rowTop (i) - owner.scrollY, h = owner.rowHeight (i);

            if (y > getHeight() || y + h < 0)
                continue;

            const bool selected = owner.isTrackSelected (*tracks[i]);
            g.setColour (selected ? juce::Colour (0xff1a1e24) : juce::Colour (0xff15181c));
            g.fillRect (0, y, getWidth(), h - 1);
            g.setColour (TrackColours::of (*tracks[i]).withAlpha (selected ? 0.07f : 0.04f));
            g.fillRect (0, y, getWidth(), h - 1);
            g.setColour (txui::border.withAlpha (0.6f));
            g.drawHorizontalLine (y + h - 1, 0.0f, (float) getWidth());
        }

        drawBarLines (g, *e);

        // Marcadores: linea fina en todas las pistas
        for (auto mk : Markers::getAll (*e))
        {
            g.setColour (TrackColours::of (*mk).withAlpha (0.4f));
            g.drawVerticalLine ((int) owner.timeToX (Markers::timeOf (*mk)), 0.0f, (float) getHeight());
            if (Markers::isCycle (*mk))
                g.drawVerticalLine ((int) owner.timeToX (Markers::endOf (*mk)), 0.0f, (float) getHeight());
        }

        // Clips
        for (int i = 0; i < tracks.size(); ++i)
        {
            const int y = owner.rowTop (i) - owner.scrollY, h = owner.rowHeight (i);

            if (y > getHeight() || y + h < 0)
                continue;

            for (auto c : tracks[i]->getClips())
            {
                auto ac = dynamic_cast<te::AudioClipBase*> (c);
                auto mc = dynamic_cast<te::MidiClip*> (c);

                if (ac == nullptr && mc == nullptr)
                    continue;

                const auto own = ClipOps::colour (*c);
                const auto colour = own.isTransparent() ? TrackColours::of (*tracks[i]) : own;
                const bool leaving = trackShift != 0 && block.contains (c);     // se va a otra pista: aqui, su sombra

                if (leaving) g.beginTransparencyLayer (0.3f);
                if (ac != nullptr) drawClip (g, *ac, i, sel.isSelected (c), colour);
                else               drawMidiClip (g, *mc, i, sel.isSelected (c), colour);
                if (c->isMuted())  drawMuted (g, *c, i);
                if (leaving) g.endTransparencyLayer();

                if (ac != nullptr && owner.takesHeight (i) > 0)
                    drawTakes (g, *ac, i, colour);
            }
        }

        // Clips que se estan llevando a otra pista: se ven donde van a caer
        if (trackShift != 0)
            for (auto c : block)
            {
                const int row = joinRow >= 0 ? joinRow : destinationRow (*c);

                if (! juce::isPositiveAndBelow (row, tracks.size()))
                    continue;

                // Dos mono a una estereo: cada uno en su canal
                if (joinRow >= 0)
                {
                    const bool right = ClipFormat::goesRight (*c, block);
                    auto r = clipBounds (*c, row);
                    r = right ? r.removeFromBottom (r.getHeight() * 0.5f - 1.0f) : r.removeFromTop (r.getHeight() * 0.5f - 1.0f);
                    const auto colour = TrackColours::of (*tracks[row]);
                    g.setColour (colour.withAlpha (0.85f));
                    g.fillRoundedRectangle (r, 4.0f);
                    g.setColour (juce::Colours::white);
                    g.drawRoundedRectangle (r, 4.0f, 2.0f);
                    g.setColour (TrackColours::textOn (colour));
                    g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
                    g.drawText ((right ? "R   " : "L   ") + c->getName(), r.reduced (6.0f, 0.0f), juce::Justification::centredLeft, true);
                    continue;
                }

                const auto own = ClipOps::colour (*c);
                const auto colour = ! shiftAllowed ? txui::hot : own.isTransparent() ? TrackColours::of (*tracks[row]) : own;

                if (auto ac = dynamic_cast<te::AudioClipBase*> (c))    drawClip (g, *ac, row, true, colour);
                else if (auto mc = dynamic_cast<te::MidiClip*> (c))    drawMidiClip (g, *mc, row, true, colour);

                if (! shiftAllowed)
                {
                    const auto r = clipBounds (*c, row);
                    g.setColour (juce::Colours::black.withAlpha (0.55f));
                    g.fillRoundedRectangle (r, 4.0f);
                    g.setColour (txui::hot);
                    g.drawRoundedRectangle (r, 4.0f, 2.0f);
                    g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
                    g.drawFittedText (T ("Aquí no caben"), r.getSmallestIntegerContainer().reduced (4), juce::Justification::centred, 2);
                }
                else if (ClipFormat::needsMono (*c, *tracks[row]))
                {
                    const auto r = clipBounds (*c, row).withTrimmedTop (18.0f).reduced (6.0f, 0.0f).withHeight (16.0f).withWidth (86.0f);
                    g.setColour (juce::Colours::black.withAlpha (0.6f));
                    g.fillRoundedRectangle (r, 3.0f);
                    g.setColour (juce::Colours::white);
                    g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
                    g.drawText (T ("L+R a mono"), r, juce::Justification::centred, false);
                }
            }

        // Arrastrando un clip: donde cae su inicio, en todas las pistas
        if (te::Clip* const moving = midiClip != nullptr ? static_cast<te::Clip*> (midiClip.get()) : dragClip.get(); moving != nullptr && mode == Mode::move && dragging)
        {
            g.setColour (juce::Colours::white.withAlpha (0.5f));
            g.drawVerticalLine (juce::roundToInt (owner.timeToX (moving->getPosition().getStart().inSeconds())), 0.0f, (float) getHeight());
        }

        autoEditor.paint (g, getWidth(), getHeight());

        // Tramo seleccionado
        if (owner.hasTimeSelection())
        {
            const float x1 = owner.timeToX (owner.range.start), x2 = owner.timeToX (owner.range.end);

            for (int i = 0; i < tracks.size(); ++i)
                if (owner.rangeTracks.contains (tracks[i]->itemID))
                {
                    const auto r = juce::Rectangle<float>::leftTopRightBottom (x1, (float) (owner.rowTop (i) - owner.scrollY), x2,
                                                                               (float) (owner.rowTop (i) - owner.scrollY + trackH (*tracks[i]) - 1));
                    g.setColour (juce::Colours::white.withAlpha (0.20f));
                    g.fillRect (r);
                    g.setColour (juce::Colours::white.withAlpha (0.75f));
                    g.fillRect (r.withWidth (1.0f));
                    g.fillRect (r.withLeft (r.getRight() - 1.0f));
                }
        }

        // Grabacion en curso
        auto& tc = e->getTransport();

        if (! tc.isRecording())
        {
            liveThumbs.clear();
        }
        else
        {
            auto rec = owner.ctx.studio.getRecorder();
            double end = tc.getPosition().inSeconds();
            if (Recorder::isPunchOn (*e)) end = juce::jmin (end, tc.getLoopRange().getEnd().inSeconds());
            const float x1 = owner.timeToX (rec != nullptr ? rec->drawnFrom() : tc.getTimeWhenStarted().inSeconds());
            const float x2 = owner.timeToX (end);

            for (int i = 0; i < tracks.size() && x2 > x1; ++i)
            {
                if (! TrackHelpers::isArmed (*tracks[i]))
                    continue;

                auto r = juce::Rectangle<float> (x1, (float) (owner.rowTop (i) - owner.scrollY) + 3.0f,
                                                 juce::jmax (1.0f, x2 - x1), (float) trackH (*tracks[i]) - 7.0f);
                g.setColour (txui::hot.withAlpha (0.35f));
                g.fillRoundedRectangle (r, 4.0f);
                drawLiveWave (g, *tracks[i], r.withTrimmedTop (14.0f));
                g.setColour (txui::hot);
                g.drawRoundedRectangle (r, 4.0f, 1.5f);
                g.drawText (T ("Grabando…"), r.reduced (6.0f, 4.0f), juce::Justification::topLeft);
            }
        }

        // Zona de ciclo
        auto loop = tc.getLoopRange();

        if ((tc.looping || Recorder::isPunchOn (*e)) && loop.getLength() > te::TimeDuration())
        {
            g.setColour ((tc.looping ? txui::accent : txui::hot).withAlpha (0.06f));
            const float x1 = owner.timeToX (loop.getStart().inSeconds());
            const float x2 = owner.timeToX (loop.getEnd().inSeconds());
            g.fillRect (juce::Rectangle<float> (x1, 0.0f, x2 - x1, (float) getHeight()));
        }

        // Cursor de reproduccion
        const float px = owner.timeToX (tc.getPosition().inSeconds());
        g.setColour (tc.isRecording() ? txui::hot : txui::accent);
        g.fillRect (px - 0.5f, 0.0f, 1.5f, (float) getHeight());
    }

    /** Lo que se lleva grabado en esta vuelta, segun llega. */
    void drawLiveWave (juce::Graphics& g, te::AudioTrack& track, juce::Rectangle<float> r)
    {
        const auto live = Recorder::live (track);

        if (! live)
            return;

        // Se guarda mientras dure la grabacion: solo se puede soltar desde este hilo
        liveThumbs[live->wave->file.getFullPathName()] = live->wave;

        const double total = live->wave->thumb->getTotalLength();
        const double cursor = track.edit.getTransport().getPosition().inSeconds();
        const auto visible = r.getSmallestIntegerContainer().getIntersection (getLocalBounds());
        const double t1 = live->at + owner.xToTime ((float) visible.getX()) - cursor;
        const double from = juce::jmax (0.0, t1), to = juce::jmin (t1 + visible.getWidth() / owner.pixelsPerSecond, total);

        if (visible.isEmpty() || to <= from)
            return;

        g.setColour (juce::Colours::white.withAlpha (0.85f));
        live->wave->thumb->drawChannels (g, visible.withX (visible.getX() + juce::roundToInt ((from - t1) * owner.pixelsPerSecond))
                                                   .withWidth (juce::jmax (1, juce::roundToInt ((to - from) * owner.pixelsPerSecond))),
                                         from, to, 1.0f);
    }

    void drawBarLines (juce::Graphics& g, te::Edit& e)
    {
        const double tStart = juce::jmax (0.0, owner.xToTime (0.0f));
        const double tEnd = owner.xToTime ((float) getWidth());
        g.setColour (juce::Colours::white.withAlpha (0.05f));

        for (auto& line : owner.gridLines (e, tStart, tEnd, 90.0f))
            if (line.major || SessionTc::display (e) == SessionTc::Display::bars)
                g.drawVerticalLine ((int) owner.timeToX (line.time), 0.0f, (float) getHeight());
    }

    //==========================================================================
    /** Un clip callado: apagado y con su icono, un altavoz tachado. */
    void drawMuted (juce::Graphics& g, te::Clip& clip, int row)
    {
        const auto r = clipBounds (clip, row);
        if (r.getRight() < 0 || r.getX() > (float) getWidth()) return;
        g.setColour (juce::Colour (0xff15181c).withAlpha (0.66f));
        g.fillRoundedRectangle (r, 4.0f);

        if (r.getWidth() < 20.0f || r.getHeight() < 34.0f) return;
        const auto b = juce::Rectangle<float> (juce::jmax (r.getX() + 4.0f, juce::jmin (4.0f, r.getRight() - 24.0f)), r.getY() + 17.0f, 18.0f, 16.0f);
        g.setColour (juce::Colour (0xff4f8be0));
        g.fillRoundedRectangle (b, 3.0f);
        juce::Path p;
        p.addRectangle (b.getX() + 3.5f, b.getCentreY() - 2.0f, 3.0f, 4.0f);
        p.addTriangle (b.getX() + 5.0f, b.getCentreY(), b.getX() + 10.0f, b.getY() + 3.0f, b.getX() + 10.0f, b.getBottom() - 3.0f);
        g.setColour (juce::Colours::white);
        g.fillPath (p);
        g.drawLine (b.getX() + 11.5f, b.getCentreY() - 2.5f, b.getRight() - 2.0f, b.getCentreY() + 2.5f, 1.4f);
        g.drawLine (b.getX() + 11.5f, b.getCentreY() + 2.5f, b.getRight() - 2.0f, b.getCentreY() - 2.5f, 1.4f);
    }

    // Clips MIDI de las pistas de instrumento: se ven sus notas; se mueven, se recortan, se dividen y se copian como los de audio

    void drawMidiClip (juce::Graphics& g, te::MidiClip& clip, int trackIndex, bool selected, juce::Colour colour)
    {
        auto r = clipBounds (clip, trackIndex);

        if (r.getRight() < 0 || r.getX() > (float) getWidth())
            return;

        g.setColour (colour.withMultipliedBrightness (0.45f).withAlpha (selected ? 0.8f : 0.62f));
        g.fillRoundedRectangle (r, 4.0f);

        if (selected)
        {
            g.setColour (juce::Colours::white);
            g.drawRoundedRectangle (r.reduced (0.75f), 4.0f, 1.5f);
        }

        auto titleBar = r.removeFromTop (15.0f);
        g.setColour (colour);
        g.fillRoundedRectangle (titleBar, 4.0f);
        g.fillRect (titleBar.withTrimmedTop (8.0f));
        g.setColour (TrackColours::textOn (colour));
        g.setFont (juce::FontOptions (11.0f));
        g.drawText ("MIDI  " + clip.getName() + (selected ? "   " + SessionTc::format (clip.edit, clip.getPosition().getStart().inSeconds()) : juce::String()),
                    titleBar.reduced (5.0f, 0.0f), juce::Justification::centredLeft, true);

        const auto& notes = clip.getSequence().getNotes();

        if (notes.isEmpty())
            return;

        int low = 127, high = 0;
        for (auto n : notes) { low = juce::jmin (low, n->getNoteNumber()); high = juce::jmax (high, n->getNoteNumber()); }
        low = juce::jmax (0, juce::jmin (low - 1, (low + high) / 2 - 6));          // al menos una octava: una nota sola no llena el clip
        high = juce::jmax (high + 1, low + 12);

        const auto area = r.reduced (0.0f, 3.0f);
        const float step = area.getHeight() / (float) (high - low + 1);
        const juce::Graphics::ScopedSaveState state (g);
        g.reduceClipRegion (r.getSmallestIntegerContainer());

        for (auto n : notes)
        {
            const auto time = n->getEditTimeRange (clip);
            const float x1 = owner.timeToX (time.getStart().inSeconds()), x2 = owner.timeToX (time.getEnd().inSeconds());
            g.setColour (colour.brighter (0.9f).withAlpha (0.55f + 0.45f * (float) n->getVelocity() / 127.0f));
            g.fillRect (x1, area.getY() + (float) (high - n->getNoteNumber()) * step, juce::jmax (1.5f, x2 - x1 - 0.5f), juce::jmax (1.5f, step - 0.5f));
        }
    }

    te::MidiClip* midiAt (juce::Point<int> p)
    {
        const int row = trackIndexAt (p.y);

        if (! juce::isPositiveAndBelow (row, owner.tracks.size()) || p.y + owner.scrollY - owner.rowTop (row) >= trackH (*owner.tracks[row]))
            return nullptr;

        const auto& clips = owner.tracks[row]->getClips();

        for (int i = clips.size(); --i >= 0;)
            if (auto mc = dynamic_cast<te::MidiClip*> (clips[i]); mc != nullptr && clipBounds (*mc, row).contains (p.toFloat()))
                return mc;

        return nullptr;
    }

    Mode midiModeAt (te::MidiClip& c, juce::Point<int> p)
    {
        const auto r = clipBounds (c, trackIndexAt (p.y));
        const float edge = juce::jmin (7.0f, r.getWidth() / 4.0f);
        return (float) p.x < r.getX() + edge ? Mode::trimStart : (float) p.x > r.getRight() - edge ? Mode::trimEnd : Mode::move;
    }

    void midiDown (te::Edit& e, te::MidiClip& clip, const juce::MouseEvent& m)
    {
        auto& sel = owner.ctx.selection();
        const bool popup = m.mods.isPopupMenu();

        if (popup && owner.hasTimeSelection() && owner.xToTime ((float) m.x) >= owner.range.start && owner.xToTime ((float) m.x) < owner.range.end)
            return showMidiMenu (clip);

        owner.clearTimeSelection();

        if (! m.mods.isShiftDown() && ! m.mods.isCommandDown() && ! sel.isSelected (&clip))
            owner.video->deselect();

        dragTrackIndex = trackIndexAt (m.y);
        owner.selectTrack (owner.tracks[dragTrackIndex]);
        followSolo (dragTrackIndex, m);
        marked = {};
        mode = midiModeAt (clip, m.getPosition());

        if (mode == Mode::move && m.mods.isAltDown() && ! popup)
        {
            sel.deselectAll();
            return placeCursor (e, m);
        }

        if (! popup && (m.mods.isShiftDown() || m.mods.isCommandDown()))
        {
            if (sel.isSelected (&clip)) sel.deselect (&clip);
            else                      { sel.addToSelection (&clip); owner.addLinkedClips(); }
            mode = Mode::none;
            return repaint();
        }

        if (! ((popup || mode == Mode::move) && sel.isSelected (&clip)))
        {
            sel.selectOnly (&clip);
            owner.addLinkedClips();
        }

        if (popup)
        {
            mode = Mode::none;
            return showMidiMenu (clip);
        }

        midiClip = &clip;
        const auto pos = clip.getPosition();
        origStart = pos.getStart().inSeconds();
        origEnd = pos.getEnd().inSeconds();
        origOffset = pos.getOffset().inSeconds();
        block = ClipOps::movable (sel);
        blockOffset = origStart - ClipOps::startOf (block);
        carried = Automation::ClipMove (block);
        holdCompanions (clip);
        owner.video->beginCarry();
        e.getUndoManager().beginNewTransaction ("Editar clip");
        repaint();
    }

    void midiDrag (const juce::MouseEvent& m)
    {
        if (std::abs (m.getDistanceFromDragStartX()) < 3 && std::abs (m.getDistanceFromDragStartY()) < 3 && ! m.mouseWasDraggedSinceMouseDown())
            return;

        owner.scrollForDrag (m.getPosition(), m.getMouseDownPosition(), true, mode == Mode::move);
        const double dt = owner.xToTime ((float) m.x) - grabTime;
        auto snapped = [&] (double t) { return owner.snap (midiClip->edit, t, m.mods); };

        if (mode == Mode::move)
        {
            inSync = SyncKey::isDown (m.mods);
            ClipOps::moveTo (block, (inSync ? origStart : snapped (origStart + dt)) - blockOffset);
            owner.video->carryBy (ClipOps::startOf (block) - (origStart - blockOffset));
            dragging = true;
            updateShift (m.y);
        }
        else if (mode == Mode::trimStart)
        {
            midiClip->setStart (te::TimePosition::fromSeconds (juce::jlimit (juce::jmax (0.0, origStart - origOffset), origEnd - 0.02, snapped (origStart + dt))), true, false);
        }
        else if (mode == Mode::trimEnd)
        {
            midiClip->setEnd (te::TimePosition::fromSeconds (juce::jmax (origStart + 0.02, snapped (origEnd + dt))), true);
        }

        moveCompanions (*midiClip);
        repaint();
    }

    void midiUp (const juce::MouseEvent& m)
    {
        const te::Clip::Ptr clip = midiClip.get();

        if (mode == Mode::move && ! m.mouseWasDraggedSinceMouseDown())
        {
            owner.video->deselect();
            if (block.size() > 1) { owner.ctx.selection().selectOnly (clip.get()); owner.addLinkedClips(); }
        }

        if (mode == Mode::move && trackShift != 0 && shiftAllowed)
        {
            std::vector<ClipFormat::Move> moves;
            for (auto c : block) moves.push_back ({ c, owner.tracks[destinationRow (*c)] });

            if (const auto r = ClipFormat::move (moves); r.failed())
                txs::notice (juce::MessageBoxIconType::WarningIcon, T ("Mover clips"), r.getErrorMessage());

            if (auto t = dynamic_cast<te::AudioTrack*> (clip->getTrack()))
                owner.selectTrack (t);
        }

        if (mode == Mode::move)
            carried.apply();

        trackShift = 0;
        joinRow = -1;
        dragging = inSync = false;
        carried = {};
        midiClip = nullptr;
        companions.clear();
        block.clear();
        mode = Mode::none;
        repaint();
    }

    void showMidiMenu (te::MidiClip& clip)
    {
        juce::PopupMenu menu;
        menu.addSectionHeader (clip.getName() + "   " + juce::String (clip.getSequence().getNumNotes()) + T (" notas"));
        menu.addItem (T ("Ciclo a la selección"), [this] { owner.loopToSelection(); });
        TrackColours::addToMenu (menu, ClipOps::movable (owner.ctx.selection()));
        addMuteItem (menu, clip);
        menu.addSeparator();
        menu.addItem (T ("Copiar"), [this] { owner.copySelection(); });
        menu.addItem (T ("Cortar"), [this] { owner.cutSelection(); });
        menu.addItem (T ("Pegar en el cursor"), ! Clipboard::isEmpty(), false, [this] { owner.paste(); });
        menu.addItem (T ("Duplicar"), [this] { owner.duplicateSelection (1); });
        menu.addSeparator();
        menu.addItem (T ("Eliminar clip"), [this] { owner.deleteSelection(); });
        menu.showMenuAsync ({});
    }

    //==========================================================================
    void drawClip (juce::Graphics& g, te::AudioClipBase& clip, int trackIndex, bool selected, juce::Colour colour)
    {
        auto r = clipBounds (clip, trackIndex);

        if (r.getRight() < 0 || r.getX() > (float) getWidth())
            return;

        if (colour.isTransparent())
            colour = txui::accent;

        g.setColour (colour.withMultipliedBrightness (0.55f).withAlpha (selected ? 0.75f : 0.62f));
        g.fillRoundedRectangle (r, 4.0f);

        // Nombre sobre una barra del color de la pista
        auto titleBar = r.removeFromTop (15.0f);
        g.setColour (colour);
        g.fillRoundedRectangle (titleBar, 4.0f);
        g.fillRect (titleBar.withTrimmedTop (8.0f));
        g.setColour (TrackColours::textOn (colour));
        g.setFont (juce::FontOptions (11.0f));
        // Seleccionado o arrastrandose: su TC de inicio (para colocar a ojo y comprobar el spot)
        juce::String processed;

        if (OfflineChain::isActive (clip))      // fx: lleva cadena; …: calculandose; !: no se ha podido
        {
            auto s = OfflineChain::Service::active();
            processed = s != nullptr && s->errorOf (clip).isNotEmpty() ? "[fx !]  " : s != nullptr && s->isPending (clip) ? T ("[fx …]  ") : juce::String ("[fx]  ");
        }

        const auto name = processed + (ClipGain::isInverted (clip) ? T ("Ø  ") : juce::String())
                        + (ClipFormat::isFolded (clip) ? "[" + ClipFormat::monoName (ClipFormat::monoOf (clip)) + "]  " : juce::String()) + clip.getName();
        const auto title = selected || &clip == dragClip.get()
                         ? name + (inSync && &clip == dragClip.get() ? T ("   EN SINCRONÍA ") : juce::String ("   ")) + SessionTc::format (clip.edit, clip.getPosition().getStart().inSeconds())
                         : name;
        g.drawText (title, titleBar.reduced (5.0f, 0.0f), juce::Justification::centredLeft, true);

        // Forma de onda
        if (auto thumb = thumbnailFor (clip))
        {
            auto pos = clip.getPosition();
            const double speed = clip.getSpeedRatio();
            const auto srcStart = te::TimePosition::fromSeconds (pos.getOffset().inSeconds() * speed);
            const auto srcEnd = srcStart + te::TimeDuration::fromSeconds (pos.getLength().inSeconds() * speed);
            const float gain = juce::Decibels::decibelsToGain (clip.getGainDB()) * (ClipGain::isInverted (clip) ? -1.0f : 1.0f);

            auto waveArea = r.reduced (0.0f, 2.0f).getSmallestIntegerContainer();
            auto visible = waveArea.getIntersection (getLocalBounds());

            if (! visible.isEmpty() && ! thumb->isGeneratingProxy())
            {
                // Solo se dibuja la parte visible
                const double secsPerPx = (srcEnd - srcStart).inSeconds() / juce::jmax (1, waveArea.getWidth());
                const auto visStart = srcStart + te::TimeDuration::fromSeconds ((visible.getX() - waveArea.getX()) * secsPerPx);
                const auto visEnd = visStart + te::TimeDuration::fromSeconds (visible.getWidth() * secsPerPx);
                g.setColour (juce::Colours::white.withAlpha (0.78f));
                drawWave (g, *thumb, visible, visStart, visEnd, gain, ClipGain::ranges (clip));
            }
        }

        drawGainLine (g, clip, r.reduced (0.0f, 2.0f));

        // Fundidos
        auto full = clipBounds (clip, trackIndex);
        const float fin = (float) (clip.getFadeIn().inSeconds() * owner.pixelsPerSecond);
        const float fout = (float) (clip.getFadeOut().inSeconds() * owner.pixelsPerSecond);
        g.setColour (juce::Colours::black.withAlpha (0.35f));

        if (fin > 1.0f)
        {
            juce::Path p;
            p.startNewSubPath (full.getX(), full.getY());
            p.lineTo (full.getX() + fin, full.getY());
            p.lineTo (full.getX(), full.getBottom());
            p.closeSubPath();
            g.fillPath (p);
            g.setColour (juce::Colours::white.withAlpha (0.8f));
            g.drawLine (full.getX(), full.getBottom(), full.getX() + fin, full.getY(), 1.2f);
            g.setColour (juce::Colours::black.withAlpha (0.35f));
        }

        if (fout > 1.0f)
        {
            juce::Path p;
            p.startNewSubPath (full.getRight(), full.getY());
            p.lineTo (full.getRight() - fout, full.getY());
            p.lineTo (full.getRight(), full.getBottom());
            p.closeSubPath();
            g.fillPath (p);
            g.setColour (juce::Colours::white.withAlpha (0.8f));
            g.drawLine (full.getRight() - fout, full.getY(), full.getRight(), full.getBottom(), 1.2f);
        }

        // Asas de fundido
        g.setColour (juce::Colours::white.withAlpha (0.9f));
        g.fillRect (juce::Rectangle<float> (full.getX() + fin - 3.0f, full.getY(), 6.0f, 6.0f));
        g.fillRect (juce::Rectangle<float> (full.getRight() - fout - 3.0f, full.getY(), 6.0f, 6.0f));

        g.setColour (selected ? juce::Colours::white : colour.withAlpha (0.9f));
        g.drawRoundedRectangle (full, 4.0f, selected ? 2.0f : 1.0f);
    }

    //==========================================================================
    // Linea de ganancia y tomas

    /** Cada canal en su franja, sin salirse de ella aunque la onda este aumentada. flipped: polaridad invertida. */
    void drawLanes (juce::Graphics& g, te::SmartThumbnail& thumb, juce::Rectangle<int> area, te::TimeRange time, float gain, bool flipped)
    {
        const float zoom = gain * EditView::waveZoom (*owner.ctx.edit());

        for (int c = 0, n = thumb.getNumChannels(); c < n; ++c)
        {
            const auto lane = juce::Rectangle<int>::leftTopRightBottom (area.getX(), area.getY() + c * area.getHeight() / n,
                                                                        area.getRight(), area.getY() + (c + 1) * area.getHeight() / n);
            juce::Graphics::ScopedSaveState save (g);
            g.reduceClipRegion (lane);

            // Rectificada: las dos mitades hacia arriba, desde el borde de abajo. Cada una se dibuja con el doble de alto y el centro ahi
            if (EditView::isWaveRectified (*owner.ctx.edit()))
            {
                const auto tall = lane.withHeight (lane.getHeight() * 2);
                thumb.drawChannel (g, tall, time, c, zoom);
                g.addTransform (juce::AffineTransform::verticalFlip ((float) (tall.getY() + tall.getBottom())));
                g.reduceClipRegion (tall.withTrimmedTop (lane.getHeight()));
                thumb.drawChannel (g, tall, time, c, zoom);
                continue;
            }

            if (flipped)
                g.addTransform (juce::AffineTransform::verticalFlip ((float) (lane.getY() + lane.getBottom())));

            thumb.drawChannel (g, lane, time, c, zoom);
        }
    }

    /** Forma de onda con la ganancia de cada tramo: se dibuja por trozos, cada uno con la suya. */
    void drawWave (juce::Graphics& g, te::SmartThumbnail& thumb, juce::Rectangle<int> area,
                   te::TimePosition from, te::TimePosition to, float gain, const std::vector<ClipGain::Range>& ranges)
    {
        const double a = from.inSeconds(), b = to.inSeconds();
        std::vector<double> cuts { a };

        for (auto& r : ranges)
            for (double t : { r.start, r.end })
                if (t > cuts.back() && t < b)
                    cuts.push_back (t);

        cuts.push_back (b);
        auto xOf = [&] (double t) { return area.getX() + juce::roundToInt ((t - a) / juce::jmax (1.0e-9, b - a) * area.getWidth()); };

        for (size_t i = 0; i + 1 < cuts.size(); ++i)
        {
            const auto slice = juce::Rectangle<int>::leftTopRightBottom (xOf (cuts[i]), area.getY(), xOf (cuts[i + 1]), area.getBottom());

            if (slice.isEmpty())
                continue;

            const float db = ClipGain::at (ranges, (cuts[i] + cuts[i + 1]) * 0.5);
            juce::Graphics::ScopedSaveState save (g);
            g.reduceClipRegion (slice);
            drawLanes (g, thumb, area, { from, to }, std::abs (gain) * juce::Decibels::decibelsToGain (db), gain < 0.0f);
        }
    }

    /** 0 dB en el centro; arriba, hasta +18; abajo, hasta -30 (lo que baje mas queda en el borde). */
    static float gainToY (float db, juce::Rectangle<float> area)
    {
        const float half = area.getHeight() * 0.5f - 2.0f;
        return area.getCentreY() - (db >= 0.0f ? db / ClipGain::maxDb : juce::jmax (-1.0f, db / 30.0f)) * half;
    }

    /** De-click o De-mouth click abiertos: los clics. Sin relleno, los que se dejan. */
    /** «Detectar silencio» abierto: lo que se separaria o se quitaria, sombreado. */
    void drawSilences (juce::Graphics& g, te::AudioClipBase& clip, juce::Rectangle<float> area)
    {
        auto* p = SilencePanel::active();
        if (p == nullptr) return;
        for (auto& s : p->silencesOf (clip))
        {
            const float x1 = juce::jmax (area.getX(), owner.timeToX (ClipGain::toEdit (clip, s.start))), x2 = juce::jmin (area.getRight(), owner.timeToX (ClipGain::toEdit (clip, s.end)));
            if (x2 <= x1) continue;
            g.setColour (juce::Colours::black.withAlpha (0.6f));
            g.fillRect (x1, area.getY(), x2 - x1, area.getHeight());
            g.setColour (txui::hot);
            g.fillRect (x1, area.getY(), 1.0f, area.getHeight());
            g.fillRect (x2 - 1.0f, area.getY(), 1.0f, area.getHeight());
        }
    }

    void drawClicks (juce::Graphics& g, te::AudioClipBase& clip, juce::Rectangle<float> area)
    {
        auto p = ClipRepairPanel::active();

        if (p == nullptr || ! p->owns (clip))
            return;

        juce::Graphics::ScopedSaveState save (g);
        g.reduceClipRegion (area.getSmallestIntegerContainer());

        for (auto& m : p->marksOf (clip))
        {
            const float x1 = owner.timeToX (ClipGain::toEdit (clip, m.start)), x2 = owner.timeToX (ClipGain::toEdit (clip, m.end));

            if (x2 < area.getX() || x1 > area.getRight())
                continue;

            const auto r = juce::Rectangle<float> (x1, area.getY(), juce::jmax (1.5f, x2 - x1), area.getHeight());
            juce::Path flag;            // arriba, para verlo y acertar aunque el clic mida menos que un pixel
            flag.addTriangle (r.getCentreX() - 4.5f, area.getY(), r.getCentreX() + 4.5f, area.getY(), r.getCentreX(), area.getY() + 8.0f);

            if (m.on)
            {
                g.setColour (clickColour.withAlpha (0.55f));
                g.fillRect (r);
                g.setColour (clickColour);
                g.fillPath (flag);
            }
            else
            {
                g.setColour (clickColour.withAlpha (0.25f));
                g.fillRect (r);
                g.setColour (clickColour.withAlpha (0.8f));
                g.strokePath (flag, juce::PathStrokeType (1.0f));
            }
        }
    }

    /** «Nivelar voz» abierto: las respiraciones, de otro color. Sin relleno, las que se han desmarcado. */
    void drawBreaths (juce::Graphics& g, te::AudioClipBase& clip, juce::Rectangle<float> area)
    {
        auto p = VoiceLevelPanel::active();

        if (p == nullptr || ! p->owns (clip))
            return;

        juce::Graphics::ScopedSaveState save (g);
        g.reduceClipRegion (area.getSmallestIntegerContainer());

        for (auto& b : p->breathsOf (clip))
        {
            const float x1 = owner.timeToX (ClipGain::toEdit (clip, b.start)), x2 = owner.timeToX (ClipGain::toEdit (clip, b.end));
            const auto r = juce::Rectangle<float>::leftTopRightBottom (x1, area.getY() + 1.0f, juce::jmax (x1 + 2.0f, x2), area.getBottom() - 1.0f);

            if (b.on)
            {
                g.setColour (breathColour.withAlpha (0.38f));
                g.fillRect (r);
            }

            g.setColour (breathColour.withAlpha (b.on ? 0.95f : 0.6f));
            g.drawRect (r, 1.0f);
        }
    }

    /** Punto de la linea de ganancia cerca de ahi, o -1. Solo si estan lo bastante separados para cogerlos. */
    juce::Rectangle<float> gainArea (te::AudioClipBase& c, int trackIndex) const    { return clipBounds (c, trackIndex).withTrimmedTop (15.0f).reduced (0.0f, 2.0f); }

    int gainPointAt (te::AudioClipBase& clip, int trackIndex, juce::Point<float> at)
    {
        const auto area = gainArea (clip, trackIndex);
        const auto points = ClipGain::toPoints (ClipGain::ranges (clip));
        int best = -1;
        float nearest = 7.0f;

        for (int i = 0; i < (int) points.size(); ++i)
        {
            const juce::Point<float> p (owner.timeToX (ClipGain::toEdit (clip, points[(size_t) i].time)), gainToY (points[(size_t) i].db, area));

            if (const float d = p.getDistanceFrom (at); d < nearest && area.expanded (1.0f).contains (p))
            {
                nearest = d;
                best = i;
            }
        }

        return best;
    }

    void drawGainLine (juce::Graphics& g, te::AudioClipBase& clip, juce::Rectangle<float> area)
    {
        drawBreaths (g, clip, area);
        drawClicks (g, clip, area);
        drawSilences (g, clip, area);

        if (mode == Mode::mark && marked.clip == &clip && ! owner.gainTool.on)
        {
            g.setColour (juce::Colours::white.withAlpha (0.3f));
            g.fillRect (juce::Rectangle<float>::leftTopRightBottom (owner.timeToX (ClipGain::toEdit (clip, marked.start)), area.getY(), owner.timeToX (ClipGain::toEdit (clip, marked.end)), area.getBottom()));
        }

        const auto ranges = ClipGain::ranges (clip);
        const bool on = owner.gainTool.on;

        if (! on && ranges.empty())
            return;

        juce::Graphics::ScopedSaveState save (g);
        g.reduceClipRegion (area.getSmallestIntegerContainer());

        if (on && hover.clip == &clip && hover.end > hover.start)
        {
            const float x1 = owner.timeToX (ClipGain::toEdit (clip, hover.start));
            const float x2 = owner.timeToX (ClipGain::toEdit (clip, hover.end));
            g.setColour (gainColour.withAlpha (mode == Mode::gain ? 0.28f : 0.18f));
            g.fillRect (juce::Rectangle<float>::leftTopRightBottom (x1, area.getY(), juce::jmax (x1 + 1.0f, x2), area.getBottom()));
        }

        const auto points = ClipGain::toPoints (ranges);
        const auto pos = clip.getPosition();
        const double s0 = ClipGain::toSource (clip, pos.getStart().inSeconds()), s1 = ClipGain::toSource (clip, pos.getEnd().inSeconds());
        juce::Path line;
        line.startNewSubPath (area.getX(), gainToY (ClipGain::interpolate (points, s0), area));

        for (auto& p : points)
            if (p.time > s0 && p.time < s1)
                line.lineTo (owner.timeToX (ClipGain::toEdit (clip, p.time)), gainToY (p.db, area));

        line.lineTo (area.getRight(), gainToY (ClipGain::interpolate (points, s1), area));
        g.setColour (gainColour.withAlpha (on ? 0.95f : 0.4f));
        g.strokePath (line, juce::PathStrokeType (on ? 1.6f : 1.0f));

        if (! on)
            return;

        // Los puntos: se arrastran, y con doble clic se quita su tramo
        for (size_t i = 0; i < points.size(); ++i)
        {
            const float x = owner.timeToX (ClipGain::toEdit (clip, points[i].time));

            if (x < area.getX() || x > area.getRight() || (points.size() > 2 && i % 2 == 0 && i + 1 < points.size()
                  && owner.timeToX (ClipGain::toEdit (clip, points[i + 1].time)) - x < 1.5f && owner.pixelsPerSecond < 60.0))
                continue;

            g.fillEllipse (juce::Rectangle<float> (5.0f, 5.0f).withCentre ({ x, gainToY (points[i].db, area) }));
        }

        g.setFont (juce::FontOptions (10.0f, juce::Font::bold));

        for (auto& r : ranges)
        {
            const float x1 = owner.timeToX (ClipGain::toEdit (clip, r.start)), x2 = owner.timeToX (ClipGain::toEdit (clip, r.end));

            if (x2 - x1 > 26.0f)
                g.drawText (dbText (r.db), juce::Rectangle<float> (x1, r.db >= 0.0f ? area.getBottom() - 13.0f : area.getY() + 1.0f, x2 - x1, 12.0f),
                            juce::Justification::centred, false);
        }

        if (hover.clip == &clip && hover.waiting)
            g.drawText (T ("Buscando las sílabas…"), area.reduced (6.0f, 2.0f), juce::Justification::bottomLeft);
    }

    static juce::String dbText (float db)       { return (db > 0.0f ? "+" : "") + juce::String (db, 1); }

    juce::Rectangle<float> takeBounds (te::Clip& c, int trackIndex, int take) const
    {
        auto r = clipBounds (c, trackIndex);
        return { r.getX(), (float) (owner.rowTop (trackIndex) - owner.scrollY + trackH (*owner.tracks[trackIndex]) + take * takeHeight) + 1.0f,
                 r.getWidth(), (float) takeHeight - 3.0f };
    }

    void drawTakes (juce::Graphics& g, te::AudioClipBase& clip, int trackIndex, juce::Colour colour)
    {
        const auto takes = Takes::list (clip);
        const int current = Takes::current (clip);
        const auto pos = clip.getPosition();
        const auto from = te::TimePosition::fromSeconds (pos.getOffset().inSeconds());

        for (int i = 0; i < (int) takes.size(); ++i)
        {
            auto r = takeBounds (clip, trackIndex, i);

            if (r.getRight() < 0.0f || r.getX() > (float) getWidth())
                continue;

            const bool playing = i == current;
            g.setColour (colour.withMultipliedBrightness (0.5f).withAlpha (playing ? 0.75f : 0.28f));
            g.fillRoundedRectangle (r, 3.0f);
            auto& entry = thumbs[takes[(size_t) i].file.getFullPathName() + "#" + clip.itemID.toString()];

            if (entry.thumb == nullptr && takes[(size_t) i].file.existsAsFile())
            {
                entry.file = takes[(size_t) i].file;
                entry.thumb = std::make_unique<te::SmartThumbnail> (clip.edit.engine, te::AudioFile (clip.edit.engine, entry.file), *this, &clip.edit);
            }

            if (entry.thumb != nullptr)
            {
                auto wave = r.reduced (0.0f, 1.0f).getSmallestIntegerContainer();
                auto visible = wave.getIntersection (getLocalBounds());

                if (! visible.isEmpty() && ! entry.thumb->isGeneratingProxy())
                {
                    const double perPx = pos.getLength().inSeconds() / juce::jmax (1, wave.getWidth());
                    const auto a = from + te::TimeDuration::fromSeconds ((visible.getX() - wave.getX()) * perPx);
                    g.setColour (juce::Colours::white.withAlpha (playing ? 0.8f : 0.35f));
                    drawLanes (g, *entry.thumb, visible, { a, a + te::TimeDuration::fromSeconds (visible.getWidth() * perPx) }, 1.0f, false);
                }
            }

            g.setColour (playing ? juce::Colours::white : colour.withAlpha (0.5f));
            g.drawRoundedRectangle (r, 3.0f, playing ? 1.5f : 0.8f);
        }
    }

    /** Silabas y palabras de un archivo: se buscan una vez, en segundo plano. nullptr mientras tanto. */
    const Speech::Analysis* speechOf (const juce::File& file)
    {
        auto& entry = speech[file.getFullPathName()];

        if (entry == nullptr)
        {
            entry = std::make_shared<SpeechEntry>();
            analyser.addJob ([this, file, result = entry]
            {
                juce::AudioFormatManager fm;
                fm.registerBasicFormats();

                if (std::unique_ptr<juce::AudioFormatReader> reader { fm.createReaderFor (file) })
                    result->analysis = Speech::analyse (Speech::envelope (*reader, [this] { return closing.load(); }));

                result->ready = true;
            });
        }

        return entry->ready ? &entry->analysis : nullptr;
    }

    /** Tramo que se edita en ese punto: el marcado a mano, la silaba o palabra, o uno que ya tenga ganancia. */
    void updateHover (te::AudioClipBase* clip, float x, bool otherLevel)
    {
        hover = {};

        if (clip == nullptr)
            return;

        const double t = ClipGain::toSource (*clip, owner.xToTime (x));
        const auto pos = clip->getPosition();
        const double s0 = ClipGain::toSource (*clip, pos.getStart().inSeconds()), s1 = ClipGain::toSource (*clip, pos.getEnd().inSeconds());
        hover.clip = clip;

        auto use = [&] (double a, double b) { hover.start = juce::jmax (a, s0); hover.end = juce::jmin (b, s1); };

        if (marked.clip == clip && t >= marked.start && t < marked.end)
            return use (marked.start, marked.end);

        if (auto a = speechOf (clip->getOriginalFile()))
        {
            if (auto s = Speech::find (owner.gainTool.syllables != otherLevel ? a->syllables : a->words, t))
                return use (s->start, s->end);
        }
        else
        {
            hover.waiting = true;
        }

        for (auto& r : ClipGain::ranges (*clip))
            if (t >= r.start && t < r.end)
                return use (r.start, r.end);
    }

    //==========================================================================
    struct Hit
    {
        te::AudioClipBase* clip = nullptr;
        int trackIndex = -1;
        Mode mode = Mode::cursor;
        int take = -1;              // carril de tomas
    };

    Hit hitTestClip (juce::Point<int> p)
    {
        Hit h;
        h.trackIndex = trackIndexAt (p.y);

        if (! juce::isPositiveAndBelow (h.trackIndex, owner.tracks.size()))
            return h;

        auto clips = owner.tracks[h.trackIndex]->getClips();

        if (const int below = p.y + owner.scrollY - owner.rowTop (h.trackIndex) - trackH (*owner.tracks[h.trackIndex]); below >= owner.takesHeight (h.trackIndex) && below >= 0)
        {
            return h;       // carriles de automatizacion
        }
        else if (below >= 0)
        {
            const int lane = below / takeHeight;

            for (auto c : clips)
                if (auto ac = dynamic_cast<te::AudioClipBase*> (c); ac != nullptr && lane < Takes::count (*ac))
                    if (auto r = clipBounds (*ac, h.trackIndex); (float) p.x >= r.getX() && (float) p.x < r.getRight())
                    {
                        h.clip = ac;
                        h.take = lane;
                        h.mode = Mode::none;
                    }

            return h;
        }

        for (int i = clips.size(); --i >= 0;)
        {
            auto ac = dynamic_cast<te::AudioClipBase*> (clips[i]);

            if (ac == nullptr)
                continue;

            auto r = clipBounds (*ac, h.trackIndex);

            if (! r.contains (p.toFloat()))
                continue;

            h.clip = ac;
            const float fin = (float) (ac->getFadeIn().inSeconds() * owner.pixelsPerSecond);
            const float fout = (float) (ac->getFadeOut().inSeconds() * owner.pixelsPerSecond);
            const float edge = juce::jmin (7.0f, r.getWidth() / 4.0f);
            const bool top = (float) p.y < r.getY() + 14.0f;

            if (top && std::abs ((float) p.x - (r.getX() + fin)) < 8.0f)           h.mode = Mode::fadeIn;
            else if (top && std::abs ((float) p.x - (r.getRight() - fout)) < 8.0f) h.mode = Mode::fadeOut;
            else if ((float) p.x < r.getX() + edge)                                h.mode = Mode::trimStart;
            else if ((float) p.x > r.getRight() - edge)                            h.mode = Mode::trimEnd;
            else if (owner.gainTool.on && (float) p.y > r.getY() + 15.0f)          h.mode = Mode::gain;
            else                                                                   h.mode = Mode::move;
            return h;
        }

        return h;
    }

    /** Lo que la barra de ayuda explica segun donde esta el raton. */
    const char* helpFor (const Hit& h, juce::Point<int> p)
    {
        if (h.take >= 0)                                        return "edit.take";
        if (h.clip == nullptr)                                  return "edit.lane";
        if (h.mode == Mode::fadeIn || h.mode == Mode::fadeOut)  return "edit.fade";
        if (h.mode == Mode::gain)                               return "edit.gainLine";

        int here = 0;

        for (auto c : owner.tracks[h.trackIndex]->getClips())
            if (auto ac = dynamic_cast<te::AudioClipBase*> (c))
                here += clipBounds (*ac, h.trackIndex).contains (p.toFloat()) ? 1 : 0;

        return here > 1 ? "edit.crossfade" : "edit.clip";
    }

    void mouseMove (const juce::MouseEvent& m) override
    {
        if (juce::MouseCursor c; autoEditor.mouseMove (m, c))
        {
            hover = {};
            HelpCatalog::tag (*this, "auto.lane");
            return setMouseCursor (c);
        }

        if (auto mc = midiAt (m.getPosition()))
        {
            hover = {};
            HelpCatalog::tag (*this, "edit.midiClip");
            return setMouseCursor (midiModeAt (*mc, m.getPosition()) == Mode::move ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::LeftRightResizeCursor);
        }

        auto h = hitTestClip (m.getPosition());
        HelpCatalog::tag (*this, helpFor (h, m.getPosition()));
        updateHover (h.mode == Mode::gain ? h.clip : nullptr, (float) m.x, m.mods.isShiftDown());

        if (h.take >= 0)
            return setMouseCursor (juce::MouseCursor::PointingHandCursor);

        switch (h.mode)
        {
            case Mode::gain:      setMouseCursor (m.mods.isAltDown() ? juce::MouseCursor::IBeamCursor
                                                  : gainPointAt (*h.clip, h.trackIndex, m.position) >= 0 ? juce::MouseCursor::UpDownLeftRightResizeCursor
                                                  : hover.end > hover.start ? juce::MouseCursor::UpDownResizeCursor
                                                                            : juce::MouseCursor::IBeamCursor); break;
            case Mode::trimStart:
            case Mode::trimEnd:   setMouseCursor (juce::MouseCursor::LeftRightResizeCursor); break;
            case Mode::fadeIn:
            case Mode::fadeOut:   setMouseCursor (juce::MouseCursor::CrosshairCursor); break;
            case Mode::move:      setMouseCursor (juce::MouseCursor::DraggingHandCursor); break;
            default:              setMouseCursor (juce::MouseCursor::IBeamCursor); break;
        }
    }

    void mouseExit (const juce::MouseEvent&) override       { if (mode != Mode::gain) hover = {}; }

    void mouseDoubleClick (const juce::MouseEvent& m) override
    {
        if (autoEditor.mouseDoubleClick (m))
            return repaint();

        auto h = hitTestClip (m.getPosition());

        if (h.mode != Mode::gain || h.clip == nullptr)
            return;

        // Doble clic en un punto: fuera su tramo
        if (const int point = gainPointAt (*h.clip, h.trackIndex, m.position); point >= 0 && (VoiceLevelPanel::active() == nullptr || ! VoiceLevelPanel::active()->owns (*h.clip)))
        {
            auto ranges = ClipGain::ranges (*h.clip);
            int i = ClipGain::rangeOfPoint (ranges, point);
            if (i < 0) i = ClipGain::rangeOfPoint (ranges, point % 2 == 0 ? point + 1 : point - 1);     // el de al lado, si el suyo ya esta a 0 dB

            if (i >= 0)
            {
                h.clip->edit.getUndoManager().beginNewTransaction (T ("Quitar punto de ganancia"));
                ranges.erase (ranges.begin() + i);
                ClipGain::setRanges (*h.clip, ranges);
                return repaint();
            }
        }

        if (auto p = VoiceLevelPanel::active(); p != nullptr && p->owns (*h.clip))
            return;

        updateHover (h.clip, (float) m.x, m.mods.isShiftDown());

        if (hover.end > hover.start && ClipGain::hasAny (*h.clip))
        {
            h.clip->edit.getUndoManager().beginNewTransaction (T ("Quitar ganancia de tramo"));
            ClipGain::setRange (*h.clip, hover.start, hover.end, 0.0f);
        }
    }

    void placeCursor (te::Edit& e, const juce::MouseEvent& m)
    {
        mode = Mode::cursor;
        rangeFrom = owner.snap (e, juce::jmax (0.0, owner.xToTime ((float) m.x)), m.mods);
        rangeRow = trackIndexAt (m.y);
        e.getTransport().setPosition (te::TimePosition::fromSeconds (owner.snap (e, juce::jmax (0.0, owner.xToTime ((float) m.x)), m.mods)));
        repaint();
    }

    void mouseDown (const juce::MouseEvent& m) override
    {
        auto e = owner.ctx.edit();

        if (e == nullptr)
            return;

        if (! m.mods.isPopupMenu()) owner.pickCycle (nullptr);
        mode = Mode::none;
        dragClip = nullptr;
        midiClip = nullptr;
        grabTime = owner.xToTime ((float) m.x);
        owner.setVideoActive (false);
        owner.texts->deselect();

        if (autoEditor.mouseDown (m))
            return repaint();

        if (auto mc = midiAt (m.getPosition()))
            return midiDown (*e, *mc, m);

        auto h = hitTestClip (m.getPosition());

        // Clic derecho dentro del tramo seleccionado: el menu actua sobre el
        if (m.mods.isPopupMenu() && owner.hasTimeSelection() && h.clip != nullptr
             && owner.clipsInSelection().contains (h.clip) && owner.xToTime ((float) m.x) >= owner.range.start && owner.xToTime ((float) m.x) < owner.range.end)
            return showClipMenu (*h.clip);

        owner.clearTimeSelection();

        if (! m.mods.isShiftDown() && ! m.mods.isCommandDown() && (h.clip == nullptr || ! owner.ctx.selection().isSelected (h.clip)))
            owner.video->deselect();

        if (juce::isPositiveAndBelow (h.trackIndex, owner.tracks.size()))
            owner.selectTrack (owner.tracks[h.trackIndex]);

        if (h.clip != nullptr) followSolo (h.trackIndex, m);

        if (h.clip == nullptr)
        {
            owner.ctx.selection().deselectAll();
            marked = {};
            placeCursor (*e, m);

            if (m.mods.isPopupMenu())       // en vacio: pegar ahi
            {
                mode = Mode::none;
                juce::PopupMenu menu;
                menu.addItem (T ("Pegar aquí"), ! Clipboard::isEmpty(), false, [this] { owner.paste(); });
                menu.addItem (T ("Importar audio…"), [this] { owner.importAudio(); });
                menu.showMenuAsync ({});
            }

            return;
        }

        // Carril de tomas: clic para que suene esa
        if (h.take >= 0)
        {
            if (m.mods.isPopupMenu())
                return showClipMenu (*h.clip);

            e->getUndoManager().beginNewTransaction (T ("Elegir toma"));
            Takes::select (*h.clip, h.take);
            return repaint();
        }

        // Reparando: el raton marca y desmarca clics
        if (auto p = ClipRepairPanel::active(); p != nullptr && p->owns (*h.clip) && ! m.mods.isPopupMenu() && (h.mode == Mode::move || h.mode == Mode::gain)
             && (float) m.y > clipBounds (*h.clip, h.trackIndex).getY() + 15.0f)
        {
            const double t = ClipGain::toSource (*h.clip, owner.xToTime ((float) m.x));

            if (m.mods.isAltDown())
            {
                dragClip = h.clip;
                mode = Mode::mark;
                markFrom = t;
                marked = {};
                return;
            }

            if (p->toggle (*h.clip, t, 5.0 / owner.pixelsPerSecond * h.clip->getSpeedRatio()))
                return repaint();
        }

        // Linea de ganancia: arrastrar arriba o abajo el tramo senalado
        if (h.mode == Mode::gain && ! m.mods.isPopupMenu())
        {
            auto voice = VoiceLevelPanel::active();
            const bool levelling = voice != nullptr && voice->owns (*h.clip);

            // Mientras se nivela, el clic marca y desmarca respiraciones; la linea la escribe la ventana
            if (levelling && ! m.mods.isAltDown())
            {
                if (! voice->toggleBreath (*h.clip, ClipGain::toSource (*h.clip, owner.xToTime ((float) m.x))))
                    placeCursor (*e, m);

                return repaint();
            }

            if (dragPoint = levelling || m.mods.isAltDown() ? -1 : gainPointAt (*h.clip, h.trackIndex, m.position); dragPoint >= 0)
            {
                owner.ctx.selection().selectOnly (h.clip);
                dragClip = h.clip;
                mode = Mode::gainPoint;
                origRanges = ClipGain::ranges (*h.clip);
                e->getUndoManager().beginNewTransaction (T ("Mover punto de ganancia"));
                return;
            }

            if (! owner.ctx.selection().isSelected (h.clip))
                owner.ctx.selection().selectOnly (h.clip);

            if (m.mods.isAltDown())
            {
                dragClip = h.clip;
                mode = Mode::mark;
                markFrom = ClipGain::toSource (*h.clip, owner.xToTime ((float) m.x));
                marked = {};
                return;
            }

            updateHover (h.clip, (float) m.x, m.mods.isShiftDown());

            if (hover.end <= hover.start)       // una pausa: coloca el cursor
            {
                marked = {};
                return placeCursor (*e, m);
            }

            dragClip = h.clip;
            mode = Mode::gain;
            origDb = ClipGain::at (ClipGain::ranges (*h.clip), (hover.start + hover.end) * 0.5);
            e->getUndoManager().beginNewTransaction (T ("Ganancia de tramo"));
            return repaint();
        }

        auto& sel = owner.ctx.selection();

        // Alt + arrastrar sobre un clip: seleccionar un tramo
        if (h.mode == Mode::move && m.mods.isAltDown() && ! m.mods.isPopupMenu())
        {
            sel.deselectAll();
            return placeCursor (*e, m);
        }

        // Mayus o Ctrl + clic: anade o quita el clip de la seleccion (varios clips para colocar o hacer ciclo)

        // Perfil de Nuendo: Ctrl + clic hace lo mismo, pero al soltar: si se arrastra, es para llevarlo a otra pista en sincronia
        toggleOnUp = SyncKey::usesCtrl() && m.mods.isCommandDown() && ! m.mods.isShiftDown() && ! m.mods.isPopupMenu() && h.mode == Mode::move;

        if (! toggleOnUp && (m.mods.isShiftDown() || m.mods.isCommandDown()))
        {
            if (sel.isSelected (h.clip)) sel.deselect (h.clip);
            else                       { sel.addToSelection (h.clip); owner.addLinkedClips(); }
            mode = Mode::none;
            repaint();
            return;
        }

        // Clic derecho sobre un clip ya seleccionado: el menu actua sobre toda la seleccion
        // Tambien al arrastrar un clip de una seleccion: se mueven todos (si solo se hace clic, queda ese)
        if (! toggleOnUp && ! ((m.mods.isPopupMenu() || h.mode == Mode::move) && sel.isSelected (h.clip)))
        {
            sel.selectOnly (h.clip);
            owner.addLinkedClips();
        }

        if (m.mods.isPopupMenu())
        {
            showClipMenu (*h.clip);
            return;
        }

        dragClip = h.clip;
        mode = h.mode;
        dragTrackIndex = h.trackIndex;
        auto pos = h.clip->getPosition();
        origStart = pos.getStart().inSeconds();
        origEnd = pos.getEnd().inSeconds();
        origOffset = pos.getOffset().inSeconds();
        origFadeIn = h.clip->getFadeIn().inSeconds();
        origFadeOut = h.clip->getFadeOut().inSeconds();
        block = toggleOnUp && ! sel.isSelected (h.clip) ? ClipOps::Clips { h.clip } : ClipOps::movable (sel);
        blockOffset = origStart - ClipOps::startOf (block);
        carried = Automation::ClipMove (block);
        holdCompanions (*h.clip);
        owner.video->beginCarry();
        e->getUndoManager().beginNewTransaction ("Editar clip");
        repaint();
    }

    void mouseDrag (const juce::MouseEvent& m) override
    {
        if (autoEditor.mouseDrag (m))
            return repaint();

        if (midiClip != nullptr)
            return midiDrag (m);

        if (auto e = owner.ctx.edit(); e != nullptr && mode == Mode::cursor && std::abs (m.getDistanceFromDragStartX()) >= 3)
        {
            owner.scrollForDrag (m.getPosition(), m.getMouseDownPosition(), true, true);
            const double t = owner.snap (*e, juce::jmax (0.0, owner.xToTime ((float) m.x)), m.mods);
            const int a = rangeRow, b = trackIndexAt (juce::jlimit (0, getHeight() - 1, m.y));

            if (a < 0)
                return;

            owner.range = { juce::jmin (rangeFrom, t), juce::jmax (rangeFrom, t) };
            owner.rangeTracks.clear();

            for (int i = juce::jmin (a, b < 0 ? a : b); i <= juce::jmax (a, b); ++i)
                owner.rangeTracks.add (owner.tracks[i]->itemID);

            owner.addLinkedRange();
            return repaint();
        }

        if (dragClip == nullptr || mode == Mode::none || mode == Mode::cursor)
            return;

        if (mode == Mode::gain)
        {
            const float step = m.mods.isCommandDown() ? 0.03f : 0.2f;       // dB por pixel; Ctrl: ajuste fino
            const float db = juce::jlimit (ClipGain::minDb, ClipGain::maxDb, origDb - (float) m.getDistanceFromDragStartY() * step);
            ClipGain::setRange (*dragClip, hover.start, hover.end, std::round (db * 10.0f) * 0.1f);
            return repaint();
        }

        if (mode == Mode::gainPoint)
        {
            const auto points = ClipGain::toPoints (origRanges);

            if (! juce::isPositiveAndBelow (dragPoint, (int) points.size()))
                return;

            const auto& p = points[(size_t) dragPoint];
            const float step = m.mods.isCommandDown() ? 0.03f : 0.2f;
            if (std::abs (m.getDistanceFromDragStartX()) >= 4) owner.scrollForDrag (m.getPosition(), m.getMouseDownPosition(), true, false);
            const double dt = owner.xToTime ((float) m.x) - grabTime;
            ClipGain::setRanges (*dragClip, ClipGain::movePoint (origRanges, dragPoint, p.time + (std::abs (dt * owner.pixelsPerSecond) < 4.0 ? 0.0 : dt * dragClip->getSpeedRatio()),
                                                                 std::round ((p.db - (float) m.getDistanceFromDragStartY() * step) * 10.0f) * 0.1f));
            return repaint();
        }

        if (mode == Mode::mark)
        {
            owner.scrollForDrag (m.getPosition(), m.getMouseDownPosition(), true, false);
            const double t = ClipGain::toSource (*dragClip, owner.xToTime ((float) m.x));
            marked = { dragClip.get(), juce::jmin (t, markFrom), juce::jmax (t, markFrom) };
            hover = marked;
            return repaint();
        }

        if (std::abs (m.getDistanceFromDragStartX()) < 3 && std::abs (m.getDistanceFromDragStartY()) < 3 && ! m.mouseWasDraggedSinceMouseDown())
            return;

        if (std::exchange (toggleOnUp, false) && ! owner.ctx.selection().isSelected (dragClip.get()))
            owner.ctx.selection().selectOnly (dragClip.get());

        owner.scrollForDrag (m.getPosition(), m.getMouseDownPosition(), true, mode == Mode::move);
        const double dt = owner.xToTime ((float) m.x) - grabTime;       // cuenta tambien lo que se haya desplazado la vista
        auto snapped = [&] (double t) { return owner.snap (dragClip->edit, t, m.mods); };
        const double len = origEnd - origStart;
        const double srcLen = dragClip->getSourceLength().inSeconds() / juce::jmax (0.0001, dragClip->getSpeedRatio());

        switch (mode)
        {
            case Mode::move:
            {
                // El clip arrastrado cae en la rejilla; los demas seleccionados conservan su distancia
                // En sincronia: solo cambia de pista, y vuelve a su sitio exacto aunque ya se hubiera movido
                inSync = SyncKey::isDown (m.mods);
                ClipOps::moveTo (block, (inSync ? origStart : snapped (origStart + dt)) - blockOffset);
                owner.video->carryBy (ClipOps::startOf (block) - (origStart - blockOffset));
                dragging = true;
                updateShift (m.y);
                break;
            }
            case Mode::trimStart:
            {
                const double wanted = snapped (origStart + dt);

                // Mas alla del principio del archivo: lo que sono antes de grabar
                if (wanted < origStart - origOffset - 0.001 && origStart - origOffset > 0.0)
                    if (auto w = dynamic_cast<te::WaveAudioClip*> (dragClip.get()); w != nullptr && PreRecord::seconds (*w) > 0.0)
                    {
                        juce::MouseCursor::showWaitCursor();
                        const juce::ScopeGuard cursor { [] { juce::MouseCursor::hideWaitCursor(); } };
                        origOffset += PreRecord::reveal (*w);
                    }

                const double minStart = juce::jmax (0.0, origStart - origOffset);
                const double ns = juce::jlimit (minStart, origEnd - 0.01, wanted);
                dragClip->setStart (te::TimePosition::fromSeconds (ns), true, false);
                break;
            }
            case Mode::trimEnd:
            {
                const double maxEnd = srcLen > 0.0 ? origStart + (srcLen - origOffset) : origEnd + 3600.0;
                const double ne = juce::jlimit (origStart + 0.01, maxEnd, snapped (origEnd + dt));
                dragClip->setEnd (te::TimePosition::fromSeconds (ne), true);
                break;
            }
            case Mode::fadeIn:
            {
                const double f = juce::jlimit (0.0, len - origFadeOut, origFadeIn + dt);
                dragClip->setFadeIn (te::TimeDuration::fromSeconds (f));
                break;
            }
            case Mode::fadeOut:
            {
                const double f = juce::jlimit (0.0, len - origFadeIn, origFadeOut - dt);
                dragClip->setFadeOut (te::TimeDuration::fromSeconds (f));
                break;
            }
            case Mode::gain:
            case Mode::gainPoint:
            case Mode::mark:
            case Mode::none:
            case Mode::cursor:
                break;
        }

        moveCompanions (*dragClip);
        repaint();
    }

    //==========================================================================
    // Grupos enlazados: recortar o fundir un clip hace lo mismo en los que estan en su sitio en las otras pistas del grupo
    struct Companion { te::Clip::Ptr clip; double start, end, offset, in, out; };
    std::vector<Companion> companions;

    static te::TimeDuration fadeOf (te::Clip& c, bool in)
    {
        auto* a = dynamic_cast<te::AudioClipBase*> (&c);
        return a == nullptr ? te::TimeDuration() : in ? a->getFadeIn() : a->getFadeOut();
    }

    void holdCompanions (te::Clip& lead)
    {
        companions.clear();
        if (mode != Mode::trimStart && mode != Mode::trimEnd && mode != Mode::fadeIn && mode != Mode::fadeOut) return;
        for (auto* c : owner.linkedWith (lead))
            companions.push_back ({ c, c->getPosition().getStart().inSeconds(), c->getPosition().getEnd().inSeconds(), c->getPosition().getOffset().inSeconds(),
                                    fadeOf (*c, true).inSeconds(), fadeOf (*c, false).inSeconds() });
    }

    void moveCompanions (te::Clip& lead)
    {
        const auto now = lead.getPosition();
        for (auto& c : companions)
        {
            auto* audio = dynamic_cast<te::AudioClipBase*> (c.clip.get());
            const double len = c.end - c.start;

            if (mode == Mode::trimStart)
                c.clip->setStart (te::TimePosition::fromSeconds (juce::jlimit (juce::jmax (0.0, c.start - c.offset), c.end - 0.01, c.start + now.getStart().inSeconds() - origStart)), true, false);
            else if (mode == Mode::trimEnd)
            {
                const double src = audio != nullptr ? audio->getSourceLength().inSeconds() / juce::jmax (0.0001, audio->getSpeedRatio()) : 0.0;
                c.clip->setEnd (te::TimePosition::fromSeconds (juce::jlimit (c.start + 0.01, src > 0.0 ? c.start + src - c.offset : c.end + 3600.0, c.end + now.getEnd().inSeconds() - origEnd)), true);
            }
            else if (mode == Mode::fadeIn && audio != nullptr)
                audio->setFadeIn (te::TimeDuration::fromSeconds (juce::jlimit (0.0, len - c.out, fadeOf (lead, true).inSeconds())));
            else if (mode == Mode::fadeOut && audio != nullptr)
                audio->setFadeOut (te::TimeDuration::fromSeconds (juce::jlimit (0.0, len - c.in, fadeOf (lead, false).inSeconds())));
        }
    }

    /** «El solo sigue al clip»: un clic normal en un clip de otra pista le pasa el solo. */
    void followSolo (int row, const juce::MouseEvent& m)
    {
        if (owner.soloFollows && ! m.mods.isPopupMenu() && ! m.mods.isAnyModifierKeyDown() && juce::isPositiveAndBelow (row, owner.tracks.size()))
            Solo::follow (*owner.tracks[row]);
    }

    void addMuteItem (juce::PopupMenu& menu, te::Clip& clip)
    {
        menu.addItem (clip.isMuted() ? T ("Volver a oír el clip") : T ("Mute del clip"), true, clip.isMuted(), [this] { owner.muteSelection(); });
    }

    void mouseUp (const juce::MouseEvent& m) override
    {
        if (autoEditor.mouseUp (m))
            return repaint();

        if (midiClip != nullptr)
            return midiUp (m);

        // Alt + arrastrar con «Nivelar voz» abierto: una respiracion marcada a mano
        if (auto p = VoiceLevelPanel::active(); mode == Mode::mark && p != nullptr && dragClip != nullptr && p->owns (*dragClip))
        {
            p->addBreath (*dragClip, marked.start, marked.end);
            marked = hover = {};
        }

        if (auto p = ClipRepairPanel::active(); mode == Mode::mark && p != nullptr && dragClip != nullptr && p->owns (*dragClip))
        {
            p->add (*dragClip, marked.start, marked.end);
            marked = hover = {};
        }

        if (std::exchange (toggleOnUp, false) && dragClip != nullptr)
        {
            auto& sel = owner.ctx.selection();
            if (sel.isSelected (dragClip.get())) sel.deselect (dragClip.get());
            else                               { sel.addToSelection (dragClip.get()); owner.addLinkedClips(); }
        }
        else if (dragClip != nullptr && mode == Mode::move && ! m.mouseWasDraggedSinceMouseDown())
        {
            owner.video->deselect();
            if (block.size() > 1) { owner.ctx.selection().selectOnly (dragClip.get()); owner.addLinkedClips(); }
        }

        if (dragClip != nullptr && mode == Mode::move && trackShift != 0 && shiftAllowed)
        {
            // Cambio de pista, todos a la vez y cada uno con la conversion que le toque
            juce::MouseCursor::showWaitCursor();        // un estereo largo tarda un momento
            auto result = juce::Result::ok();

            if (joinRow >= 0)
            {
                auto track = owner.tracks[joinRow];
                const bool takes = std::any_of (block.begin(), block.end(), [] (auto c) { return Takes::count (*c) > 0; });
                ClipOps::Clips made;
                result = ClipFormat::join (block, *track, made);

                if (result.wasOk())
                {
                    owner.ctx.selection().deselectAll();
                    for (auto c : made) owner.ctx.selection().addToSelection (c);
                    owner.selectTrack (track);
                    carried = {};
                    owner.showNotice (takes ? T ("Unidos en un clip estéreo (solo la toma elegida)") : T ("Unidos en un clip estéreo: L y R"));
                }
            }
            else
            {
                std::vector<ClipFormat::Move> moves;

                for (auto c : block)
                    moves.push_back ({ c, owner.tracks[destinationRow (*c)] });

                const bool toMono = std::any_of (moves.begin(), moves.end(), [] (auto& m) { return ClipFormat::needsMono (*m.clip, *m.track); });
                result = ClipFormat::move (moves);

                if (auto t = dynamic_cast<te::AudioTrack*> (dragClip->getTrack()))
                    owner.selectTrack (t);

                if (toMono && result.wasOk())
                    owner.showNotice (T ("Convertido a mono. Clic derecho > Canal en mono: L+R, solo L o solo R"));
            }

            juce::MouseCursor::hideWaitCursor();

            if (result.failed())
                txs::notice (juce::MessageBoxIconType::WarningIcon, T ("Mover clips"), result.getErrorMessage());
        }

        trackShift = 0;
        joinRow = -1;
        dragging = inSync = false;

        if (mode == Mode::cursor && owner.hasTimeSelection())
            if (auto e = owner.ctx.edit(); e != nullptr && ! e->getTransport().isPlaying())
                e->getTransport().setPosition (te::TimePosition::fromSeconds (owner.range.start));

        if (dragClip != nullptr && mode == Mode::move)
            carried.apply();

        carried = {};
        dragClip = nullptr;
        companions.clear();
        block.clear();
        mode = Mode::none;
        repaint();
    }

    /** Pistas que pueden llevar clips, por orden de pantalla: grupos, FX y carpetas se saltan al subir o bajar. */
    juce::Array<int> clipRows() const
    {
        juce::Array<int> r;

        for (int i = 0; i < owner.tracks.size(); ++i)
            if (Routing::isSourceTrack (*owner.tracks[i]))
                r.add (i);

        return r;
    }

    int destinationRow (te::Clip& c) const
    {
        const auto rows = clipRows();
        const int at = rows.indexOf (owner.tracks.indexOf (dynamic_cast<te::AudioTrack*> (c.getTrack())));
        return at >= 0 && juce::isPositiveAndBelow (at + trackShift, rows.size()) ? rows[at + trackShift] : -1;
    }

    void updateShift (int y)
    {
        const auto rows = clipRows();
        const int target = rows.indexOf (trackIndexAt (juce::jlimit (0, getHeight() - 1, y))), from = rows.indexOf (dragTrackIndex);

        if (target >= 0 && from >= 0)           // sobre un grupo o fuera de las pistas: se queda en la ultima valida
            trackShift = target - from;

        // Dos clips mono de dos pistas sobre una estereo: se unen, uno en L y otro en R
        const int over = trackShift != 0 && juce::isPositiveAndBelow (from + trackShift, rows.size()) ? rows[from + trackShift] : -1;
        joinRow = over >= 0 && TrackHelpers::isStereo (*owner.tracks[over]) && ClipFormat::canJoin (block) ? over : -1;

        shiftAllowed = trackShift == 0 || joinRow >= 0
                         || std::all_of (block.begin(), block.end(), [this] (te::Clip* c)
                            {
                                const int row = destinationRow (*c);        // las notas, solo donde haya un instrumento que las toque
                                return row >= 0 && (dynamic_cast<te::MidiClip*> (c) == nullptr || TrackHelpers::isInstrumentTrack (*owner.tracks[row]));
                            });
    }

    void showClipMenu (te::AudioClipBase& clip)
    {
        juce::PopupMenu menu;
        menu.addSectionHeader (clip.getName() + "   " + SessionTc::format (clip.edit, clip.getPosition().getStart().inSeconds()));
        menu.addItem (T ("Colocar en TC…"), [this] { owner.spotSelection(); });
        menu.addItem (T ("Colocar en su TC de origen (BWF)"), SessionTc::fileOriginSeconds (clip.getOriginalFile()).has_value(),
                      false, [this] { owner.spotSelectionToOrigin(); });

        juce::PopupMenu moveMenu;
        moveMenu.addItem (T ("Al cursor (su inicio)"), [this] { owner.moveClipsTo (Place::cursor); });
        moveMenu.addItem (T ("Al cursor (su final)"), [this] { owner.moveClipsTo (Place::endAtCursor); });
        moveMenu.addItem (T ("Al inicio de la sesión"), [this] { owner.moveClipsTo (Place::start); });
        moveMenu.addItem (T ("Al final (tras el último clip)"), [this] { owner.moveClipsTo (Place::end); });
        moveMenu.addSeparator();

        const auto markers = Markers::getAll (clip.edit);
        if (markers.isEmpty())
            moveMenu.addItem (T ("(sin marcadores)"), false, false, [] {});

        for (auto mk : markers)
            moveMenu.addItem (T ("Al marcador: ") + mk->getName() + "   " + SessionTc::formatAs (clip.edit, Markers::timeOf (*mk), SessionTc::display (clip.edit)),
                              [this, t = Markers::timeOf (*mk)] { owner.moveClipsTo (t); });

        menu.addSubMenu (T ("Mover"), moveMenu);
        menu.addItem (T ("Ciclo a la selección"), [this] { owner.loopToSelection(); });
        TrackColours::addToMenu (menu, ClipOps::movable (owner.ctx.selection()));
        addMuteItem (menu, clip);

        // Un estereo en pista mono: que canal suena
        {
            juce::PopupMenu mono;
            const bool folded = ClipFormat::isFolded (clip);

            for (auto [m, text] : { std::pair (ClipFormat::Mono::sum, T ("Suma de los dos, (L+R)/2")), { ClipFormat::Mono::left, T ("Solo L") }, { ClipFormat::Mono::right, T ("Solo R") } })
                mono.addItem (text, true, folded && ClipFormat::monoOf (clip) == m, [this, m = m] { owner.setMonoChannel (m); });

            menu.addSubMenu (T ("Canal en mono"), mono, folded);
        }

        if (const auto takes = Takes::list (clip); ! takes.empty())
        {
            juce::PopupMenu takeMenu;
            te::Clip::Ptr c (&clip);

            for (int i = 0; i < (int) takes.size(); ++i)
                takeMenu.addItem (takes[(size_t) i].name + "   (" + juce::String (takes[(size_t) i].length, 1) + " s)", true, i == Takes::current (clip), [c, i]
                {
                    c->edit.getUndoManager().beginNewTransaction (T ("Elegir toma"));
                    Takes::select (*c, i);
                });

            takeMenu.addSeparator();
            if (auto t = dynamic_cast<te::AudioTrack*> (clip.getTrack()))
                takeMenu.addItem (T ("Mostrar las tomas en carriles"), true, areTakesShown (*t),
                                  [t = te::AudioTrack::Ptr (t)] { showTakes (*t, ! areTakesShown (*t)); });
            takeMenu.addItem (T ("Dejar solo esta toma (los archivos se conservan)"), [c]
            {
                c->edit.getUndoManager().beginNewTransaction (T ("Dejar una toma"));
                Takes::flatten (*c);
            });
            menu.addSubMenu (T ("Tomas"), takeMenu);
        }

        menu.addSeparator();
        menu.addItem (T ("Copiar"), [this] { owner.copySelection(); });
        menu.addItem (T ("Cortar"), [this] { owner.cutSelection(); });
        menu.addItem (T ("Pegar en el cursor"), ! Clipboard::isEmpty(), false, [this] { owner.paste(); });
        menu.addSeparator();
        if (const double s = PreRecord::seconds (clip); s > 0.0)
        {
            te::Clip::Ptr c (&clip);
            menu.addItem (T ("Mostrar lo que sonó antes (") + juce::String (juce::roundToInt (s)) + " s)", [this, c]
            {
                auto w = dynamic_cast<te::WaveAudioClip*> (c.get());
                if (w == nullptr) return;
                c->edit.getUndoManager().beginNewTransaction (T ("Lo que sonó antes"));
                juce::MouseCursor::showWaitCursor();
                const juce::ScopeGuard cursor { [] { juce::MouseCursor::hideWaitCursor(); } };
                if (PreRecord::reveal (*w) > 0.0)
                    c->setStart (te::TimePosition::fromSeconds (juce::jmax (0.0, (c->getPosition().getStart() - c->getPosition().getOffset()).inSeconds())), true, false);
                else
                    txs::notice (juce::MessageBoxIconType::WarningIcon, T ("Lo que sonó antes"), T ("No se encuentra o no se puede escribir en la carpeta Audio de la sesión."));
                repaint();
            });
        }

        menu.addItem (T ("Duplicar"), [this] { owner.duplicateSelection (1); });
        menu.addItem (T ("Duplicar varias veces…"), [this] { owner.askDuplicate(); });
        menu.addItem (T ("Dividir en el cursor"), [this] { owner.splitAtCursor(); });
        menu.addItem (T ("Cortar desde el inicio del clip hasta el cursor"), [this] { owner.trimToCursor (true); });
        menu.addItem (T ("Cortar desde el cursor hasta el final del clip"), [this] { owner.trimToCursor (false); });
        juce::PopupMenu favourites;

        for (int b = 0; b < OfflineFavourites::banks; ++b)
        {
            juce::PopupMenu bank;
            for (int i = 0; i < OfflineFavourites::slots; ++i)
                if (const auto& f = OfflineFavourites::get (b, i); f.name.isNotEmpty())
                    bank.addItem (f.name, [this, b, i] { OfflinePanel::applyFavourite (owner.ctx, owner.getSelectedClips(), b, i); });
            if (bank.getNumItems() > 0) favourites.addSubMenu (OfflineFavourites::bankName (b), bank);
        }

        menu.addSeparator();
        menu.addItem (T ("Procesado offline directo… (F7)"), [this] { owner.offlineProcess(); });
        menu.addSubMenu (T ("Favoritos de procesado"), favourites);
        menu.addSeparator();
        menu.addItem (T ("Normalizar clip…"), [this] { owner.normaliseSelection(); });
        menu.addItem (T ("Nivelar voz…"), [this] { owner.levelVoice(); });
        menu.addItem (T ("Detectar silencio…"), [this] { owner.detectSilence(); });
        menu.addItem (T ("Sincronizar tomas…"), owner.getSelectedClips().size() > 1, false, [this] { owner.syncTakes(); });
        menu.addItem (T ("Ajustar música a una duración…"), owner.getSelectedClips().size() == 1, false, [this] { owner.fitMusic(); });
        menu.addItem (T ("Repartir locución grabada…"), owner.getSelectedClips().size() == 1, false, [this] { owner.splitVoice(); });

        juce::PopupMenu repairMenu;
        repairMenu.addItem (T ("De-click… (chasquidos, cortes)"), [this] { owner.repairClicks (ClipRepair::Kind::click); });
        repairMenu.addItem (T ("De-mouth click… (ruidos de boca)"), [this] { owner.repairClicks (ClipRepair::Kind::mouth); });
        repairMenu.addSeparator();
        repairMenu.addItem (T ("Volver al audio sin reparar"), ClipRepair::originalOf (clip) != juce::File(), false, [this] { owner.unrepair(); });
        menu.addSubMenu ("Reparar", repairMenu);
        menu.addItem (T ("Quitar fundidos"), [this, c = te::AudioClipBase::Ptr (&clip)]
        {
            c->edit.getUndoManager().beginNewTransaction ("Quitar fundidos");
            auto all = owner.linkedWith (*c);
            all.add (c.get());
            for (auto* x : all)
                if (auto* a = dynamic_cast<te::AudioClipBase*> (x)) { a->setFadeIn ({}); a->setFadeOut ({}); }
        });

        juce::PopupMenu gainMenu;

        for (float db : { -6.0f, -3.0f, -1.0f, 1.0f, 3.0f, 6.0f })
            gainMenu.addItem ((db > 0 ? "+" : "") + juce::String (db, 0) + " dB", [c = te::AudioClipBase::Ptr (&clip), db]
            {
                c->edit.getUndoManager().beginNewTransaction ("Ganancia de clip");
                c->setGainDB (c->getGainDB() + db);
            });

        menu.addItem (T ("Invertir la polaridad"), true, ClipGain::isInverted (clip), [this] { owner.invertPolarity(); });
        gainMenu.addItem (T ("Restablecer (0 dB)"), [c = te::AudioClipBase::Ptr (&clip)] { c->setGainDB (0.0f); });
        menu.addSubMenu (T ("Ganancia de clip (actual ") + Fmt::db (clip.getGainDB()) + " dB)", gainMenu);
        menu.addItem (T ("Ver la línea de ganancia"), true, owner.gainTool.on, [this] { owner.toggleGainLine(); });
        menu.addItem (T ("Quitar la ganancia por sílabas y palabras"), ClipGain::hasAny (clip), false, [c = te::Clip::Ptr (&clip)]
        {
            c->edit.getUndoManager().beginNewTransaction (T ("Quitar línea de ganancia"));
            ClipGain::clear (*c);
        });
        menu.addSeparator();
        menu.addItem (T ("Eliminar clip"), [this] { owner.deleteSelection(); });
        menu.showMenuAsync ({});
    }

private:
    struct ThumbEntry
    {
        std::unique_ptr<te::SmartThumbnail> thumb;
        juce::File file;
    };

    struct SpeechEntry
    {
        std::atomic<bool> ready { false };
        Speech::Analysis analysis;
    };

    /** Tramo de un clip en segundos de su archivo. clip solo se compara: no se usa si el clip ya no existe. */
    struct Span
    {
        const te::AudioClipBase* clip = nullptr;
        double start = 0.0, end = 0.0;
        bool waiting = false;       // todavia buscando las silabas
    };

    const juce::Colour gainColour { 0xffffd54a }, breathColour { 0xffb07cff }, clickColour { 0xffff5a4e };
    int dragPoint = -1;             // punto de la linea de ganancia que se arrastra
    std::vector<ClipGain::Range> origRanges;

    EditView& owner;
    std::map<juce::String, ThumbEntry> thumbs;
    std::map<juce::String, std::shared_ptr<SpeechEntry>> speech;
    Span hover, marked;
    double markFrom = 0.0, rangeFrom = 0.0, grabTime = 0.0;     // grabTime: el instante que se agarro
    int rangeRow = -1;
    std::map<juce::String, te::RecordingThumbnailManager::Thumbnail::Ptr> liveThumbs;
    float origDb = 0.0f;
    ClipOps::Clips block;           // clips que se mueven juntos en este arrastre
    double blockOffset = 0.0;       // del principio del bloque al clip arrastrado
    Automation::ClipMove carried;   // la automatizacion que se llevan
    AutoLaneEditor autoEditor { owner };

    te::AudioClipBase::Ptr dragClip;
    te::MidiClip::Ptr midiClip;     // o este: solo se arrastra uno de los dos
    Mode mode = Mode::none;
    int dragTrackIndex = -1, trackShift = 0;    // trackShift: pistas que sube o baja lo que se arrastra
    int joinRow = -1;               // pista estereo en la que se van a unir como L y R, o -1
    bool shiftAllowed = true, dragging = false, inSync = false, toggleOnUp = false;
    double origStart = 0, origEnd = 0, origOffset = 0, origFadeIn = 0, origFadeOut = 0;

    std::atomic<bool> closing { false };
    juce::ThreadPool analyser { 1 };        // el ultimo: se detiene antes de destruir lo demas

public:
    ~Lanes() override
    {
        closing = true;
        analyser.removeAllJobs (true, 10000);
    }

    void clearThumbnails()
    {
        thumbs.clear();
        liveThumbs.clear();
        hover = marked = {};
        dragClip = nullptr;
        midiClip = nullptr;
        companions.clear();
        block.clear();
        carried = {};
        autoEditor.clear();
    }

    bool deleteAutomationRange()    { return autoEditor.deleteRange(); }
};

//==============================================================================
//  EditView
//==============================================================================
EditView::EditView (AppContext& c) : ctx (c)
{
    ruler = std::make_unique<Ruler> (*this);
    lanes = std::make_unique<Lanes> (*this);
    video = std::make_unique<VideoLane> (*this, ctx);
    addChildComponent (*video);
    texts = std::make_unique<TextLane> (*this, ctx);
    addChildComponent (*texts);
    addAndMakeVisible (info);
    addAndMakeVisible (toolbar);
    toolbar.onRectify = [this] { toggleWaveRectified(); };
    toolbar.onGainChange = [this]
    {
        ctx.studio.getEngine().getPropertyStorage().getPropertiesFile().setValue ("txGainSyllables", gainTool.syllables);
        lanes->repaint();
    };
    gainTool.syllables = ctx.studio.getEngine().getPropertyStorage().getPropertiesFile().getBoolValue ("txGainSyllables", false);
    addAndMakeVisible (*ruler);
    markerHeader = std::make_unique<MarkerHeader> (ctx, Ruler::markerH, Ruler::cycleH);
    addAndMakeVisible (*markerHeader);
    addAndMakeVisible (*lanes);
    addAndMakeVisible (headerHolder);
    auto& props = ctx.studio.getEngine().getPropertyStorage().getPropertiesFile();
    headerWidth = juce::jlimit (minHeaderWidth, maxHeaderWidth, props.getIntValue ("txHeaderWidth", usualHeaderWidth));
    soloFollows = props.getBoolValue ("txSoloFollows", false);
    addAndMakeVisible (hScroll);
    addAndMakeVisible (vScroll);
    headerGrip = std::make_unique<HeaderGrip> (*this);
    addAndMakeVisible (*headerGrip);
    hScroll.addListener (this);
    vScroll.addListener (this);
    hScroll.setAutoHide (false);
    vScroll.setAutoHide (false);

    const auto m = ctx.studio.getEngine().getPropertyStorage().getPropertiesFile().getValue ("txScrollMode", "page");
    scrollMode = m == "continuous" ? ScrollMode::continuous : m == "none" ? ScrollMode::none : ScrollMode::page;
    startTimerHz (60);
}

EditView::~EditView()
{
    hScroll.removeListener (this);
    vScroll.removeListener (this);
}

void EditView::editChanged()
{
    headers.clear();
    tracks.clear();
    autoLanes.clear();
    trackSignature = {};
    selectedTrackID = {};
    selectedTracks.clear();
    carriedTracks.clear();
    clearTimeSelection();
    lanes->clearThumbnails();
    video->sessionChanged();
    texts->sessionChanged();
    viewStart = 0.0;
    scrollY = 0;
    rebuildIfNeeded();
    repaint();
}

void EditView::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff121417));
    g.setColour (txui::border);
    g.drawVerticalLine (headerWidth - 1, 0.0f, (float) getHeight());
}

void EditView::resized()
{
    auto r = getLocalBounds();
    info.setBounds (r.removeFromTop (infoHeight));
    toolbar.setBounds (r.removeFromTop (toolbarHeight * EditToolbar::rowsFor (r.getWidth())));
    auto bottom = r.removeFromBottom (scrollSize);
    bottom.removeFromLeft (headerWidth);
    hScroll.setBounds (bottom.withTrimmedRight (scrollSize));
    const int videoHeight = video->wantedHeight(), textHeight = texts->wantedHeight();
    vScroll.setBounds (r.removeFromRight (scrollSize).withTrimmedTop (rulerHeight + videoHeight + textHeight));

    auto top = r.removeFromTop (rulerHeight);
    markerHeader->setBounds (top.removeFromLeft (headerWidth).withTrimmedRight (1));
    ruler->setBounds (top);
    video->setVisible (videoHeight > 0);
    video->setBounds (r.removeFromTop (videoHeight));
    texts->setVisible (textHeight > 0);
    texts->setBounds (r.removeFromTop (textHeight));

    const auto side = r.removeFromLeft (headerWidth);
    headerHolder.setBounds (side);
    headerGrip->setBounds (side.withLeft (side.getRight() - 6).withTop (video->getY()));
    lanes->setBounds (r);

    for (int i = 0; i < headers.size(); ++i)
    {
        headers[i]->setTakes (rowTakes[i]);
        headers[i]->setBounds (0, rowTop (i) - scrollY, headerWidth - 1, rowHeight (i));
    }

    updateScrollBars();
}

void EditView::setHeaderWidth (int w)
{
    w = juce::jlimit (minHeaderWidth, maxHeaderWidth, w);
    if (w == headerWidth) return;
    headerWidth = w;
    ctx.studio.getEngine().getPropertyStorage().getPropertiesFile().setValue ("txHeaderWidth", w);
    resized();
    video->resized();
    texts->resized();
    repaint();
}

void EditView::fitHeaderWidth()
{
    int w = usualHeaderWidth;
    for (auto h : headers) w = juce::jmax (w, h->wantedWidth() + 1);
    setHeaderWidth (w);
}

void EditView::toggleGroups()
{
    if (auto e = ctx.edit()) showNotice (GroupsUi::toggleAll (*e));
}

void EditView::setSoloFollowing (bool on)
{
    soloFollows = on;
    ctx.studio.getEngine().getPropertyStorage().getPropertiesFile().setValue ("txSoloFollows", on);
}

static const juce::Identifier txHeight ("txHeight");

int EditView::trackH (const te::AudioTrack& t)
{
    return juce::jlimit (minTrackHeight, maxTrackHeight, (int) t.state.getProperty (txHeight, defaultTrackHeight));
}

void EditView::setTrackH (te::AudioTrack& t, int h)
{
    // Cosa de la vista: se guarda con la sesion, sin paso de deshacer
    t.state.setProperty (txHeight, juce::jlimit (minTrackHeight, maxTrackHeight, h), nullptr);
}

void EditView::setAllTrackHeights (int h)
{
    if (auto e = ctx.edit())
        for (auto t : te::getAudioTracks (*e))
            setTrackH (*t, h);

    rebuildIfNeeded();
}

void EditView::stepTrackHeights (bool taller)
{
    auto t = getSelectedTrack();
    const int now = t != nullptr ? trackH (*t) : defaultTrackHeight, steps[] { 54, 86, 140, 240, 360 };
    int next = now;

    if (taller)
    {
        for (int s : steps) if (s > now) { next = s; break; }
    }
    else
    {
        for (int s : steps) if (s < now) next = s;
    }

    // Con varias elegidas, solo esas
    if (const auto chosen = getSelectedTracks(); chosen.size() > 1)
    {
        for (auto c : chosen) setTrackH (*c, next);
        return rebuildIfNeeded();
    }

    setAllTrackHeights (next);
}

static const juce::Identifier txWaveZoom ("txWaveZoom");

float EditView::waveZoom (const te::Edit& e)            { return juce::jlimit (0.5f, 32.0f, (float) e.state.getProperty (txWaveZoom, 1.0f)); }
juce::String EditView::waveZoomText (float z)           { return T ("×") + juce::String (z, z == std::round (z) ? 0 : 1).replaceCharacter ('.', ','); }

void EditView::setWaveZoom (te::Edit& e, float z)
{
    if (z == 1.0f)  e.state.removeProperty (txWaveZoom, nullptr);
    else            e.state.setProperty (txWaveZoom, z, nullptr);
}

static const juce::Identifier txWaveRectified ("txWaveRectified");
bool EditView::isWaveRectified (const te::Edit& e)     { return e.state[txWaveRectified]; }

void EditView::toggleWaveRectified()
{
    auto* e = ctx.edit();
    if (e == nullptr) return;
    if (isWaveRectified (*e)) e->state.removeProperty (txWaveRectified, nullptr); else e->state.setProperty (txWaveRectified, true, nullptr);
    toolbar.refresh();
    lanes->repaint();
}

void EditView::stepWaveZoom (int step)
{
    auto e = ctx.edit();

    if (e == nullptr)
        return;

    int best = 1;
    for (int i = 0; i < (int) std::size (waveZooms) && step != 0; ++i)
        if (std::abs (waveZooms[i] - waveZoom (*e)) < std::abs (waveZooms[best] - waveZoom (*e)))
            best = i;

    const float z = step == 0 ? 1.0f : waveZooms[juce::jlimit (0, (int) std::size (waveZooms) - 1, best + step)];
    setWaveZoom (*e, z);
    toolbar.refresh();
    showNotice (z == 1.0f ? T ("Onda a su tamaño real") : T ("Onda ") + waveZoomText (z) + T (": solo la vista, el nivel no cambia"));
    lanes->repaint();
}

void EditView::zoomTo (double pps, double anchorTime, float x)
{
    pixelsPerSecond = juce::jlimit (2.0, 2000.0, pps);
    viewStart = juce::jmax (0.0, anchorTime - x / pixelsPerSecond);
    resized();
    repaint();
}

void EditView::jumpToEdge (bool forward)
{
    auto e = ctx.edit();
    auto t = getSelectedTrack();

    if (e == nullptr || t == nullptr)
        return;

    auto to = ClipOps::nextEdge ({ t }, e->getTransport().getPosition().inSeconds(), forward);

    if ((video->hasSelection() || videoActive) && getSelectedClips().isEmpty())     // en la pista de video, los suyos
    {
        const double now = e->getTransport().getPosition().inSeconds();
        to = {};

        for (auto& c : Video::clips (*e))
            for (double edge : { c.start(), c.end() })
                if (forward ? edge > now + 0.0005 && (! to || edge < *to) : edge >= 0.0 && edge < now - 0.0005 && (! to || edge > *to))
                    to = edge;
    }

    if (to)
    {
        e->getTransport().setPosition (te::TimePosition::fromSeconds (*to));
        revealCursor();
    }
    else
    {
        showNotice (forward ? T ("No hay más clips a la derecha en esta pista") : T ("No hay más clips a la izquierda en esta pista"));
    }
}

void EditView::rebuildIfNeeded()
{
    auto e = ctx.edit();
    juce::String sig;
    juce::Array<te::AudioTrack*> newTracks;

    if (e != nullptr)
    {
        newTracks = Folders::visibleTracks (*e);

        for (auto t : newTracks)
            sig << t->itemID.toString() << (Folders::isFolder (*t) ? (Folders::isCollapsed (*t) ? "+" : "-") : "") << Folders::depth (*t) << (Reference::is (*t) ? "r" : Listen::is (*t) ? (Listen::isSharedByConnect (*t) ? "E" : "e") : "")
                << (Routing::isNoOutput (*t) ? "x" : Routing::isKeyOnly (*t) ? "k" : "") << (TrackHelpers::isStereo (*t) ? "2" : "1") << Automation::lanes (*t).joinIntoString ("|") << ";";
    }

    // Altura de cada fila: crece con los carriles de tomas y de automatizacion
    juce::Array<int> tops { 0 }, takeCounts;

    for (auto t : newTracks)
    {
        int takes = 0;

        if (areTakesShown (*t))
            for (auto c : t->getClips())
                takes = juce::jmax (takes, Takes::count (*c));

        takeCounts.add (takes);
        tops.add (tops.getLast() + trackH (*t) + takes * takeHeight + Automation::lanes (*t).size() * autoHeight);
    }

    markerHeader->setHiddenTracks (e != nullptr ? Folders::numHidden (*e) : 0);

    if (sig == trackSignature)
    {
        if (tops != rowTops || takeCounts != rowTakes)
        {
            rowTops = tops;
            rowTakes = takeCounts;
            updateAutoLanes();
            resized();
        }
        else if (++laneTick % 30 == 0)
        {
            updateAutoLanes();      // por si se ha quitado o puesto un plugin
        }

        return;
    }

    // Una cabecera que se esta arrastrando o renombrando no se destruye a media accion
    for (auto h : headers)
        if (h->isMouseButtonDown (true))
            return;

    rowTops = tops;
    rowTakes = takeCounts;

    trackSignature = sig;
    tracks = newTracks;
    headers.clear();

    for (auto t : tracks)
        headerHolder.addAndMakeVisible (headers.add (new TrackHeader (*this, *t)));

    // Una pista que ya no se ve (borrada o en una carpeta plegada) deja de estar elegida
    selectedTracks.removeIf ([this] (te::EditItemID id) { return std::none_of (tracks.begin(), tracks.end(), [id] (auto t) { return t->itemID == id; }); });

    if (getSelectedTrack() == nullptr && ! tracks.isEmpty())
        selectedTrackID = selectedTracks.isEmpty() ? tracks.getFirst()->itemID : selectedTracks.getFirst();

    selectedTracks.addIfNotAlreadyThere (selectedTrackID);

    updateAutoLanes();
    resized();
}

void EditView::updateAutoLanes()
{
    if (lanes->isMouseButtonDown())     // no a media edicion
        return;

    autoLanes.clear();

    for (int i = 0; i < tracks.size(); ++i)
    {
        const auto keys = Automation::lanes (*tracks[i]);

        if (keys.isEmpty())
            continue;

        const auto items = Automation::items (tracks[i]->edit, tracks[i]);

        for (int n = 0; n < keys.size(); ++n)
        {
            AutoLane l { {}, keys[n], tracks[i], rowTop (i) + trackH (*tracks[i]) + takesHeight (i) + n * autoHeight };

            for (auto& item : items)
                if (Automation::key (*item.param) == l.key)
                    l.item = item;

            autoLanes.push_back (std::move (l));
        }
    }
}

juce::Point<int> EditView::toLanes (const juce::Component& from, juce::Point<int> p) const       { return lanes->getLocalPoint (&from, p); }

int EditView::lanesHeight() const          { return lanes->getHeight(); }

bool EditView::isMonitoringInput() const
{
    auto t = getSelectedTrack();
    return t != nullptr && InputMonitorButton::canMonitor (*t) && InputMonitor::mode (*t) == InputMonitor::Mode::input;
}

void EditView::toggleInputMonitor()
{
    auto t = getSelectedTrack();

    if (t == nullptr)
        return showNotice (T ("Elige antes una pista de audio."));

    const auto m = isMonitoringInput() ? InputMonitor::Mode::automatic : InputMonitor::Mode::input;

    for (auto p : tracksFor (*t))
        if (InputMonitorButton::canMonitor (*p))
            InputMonitor::setMode (*p, m);
}

bool EditView::scrollForDrag (juce::Point<int> at, juce::Point<int> from, bool sideways, bool upDown)
{
    juce::Component::beginDragAutoRepeat (30);          // con el raton quieto siguen llegando avisos
    const double now = juce::Time::getMillisecondCounterHiRes();
    const double seconds = juce::jlimit (0.0, 0.06, (now - lastDragScroll) * 0.001);
    lastDragScroll = now;

    // Pixeles por segundo. Al empezar cerca de un borde no se mueve hasta que se va hacia el
    auto speed = [] (int p, int start, int size)
    {
        constexpr int edge = 14;
        const int over = p < edge && p < start - 6 ? p - edge : p > size - edge && p > start + 6 ? p - (size - edge) : 0;
        return over == 0 ? 0.0 : (over > 0 ? 1.0 : -1.0) * juce::jmin (3000.0, 260.0 + 14.0 * std::abs (over));
    };

    const double oldStart = viewStart;
    const int oldY = scrollY, maxY = juce::jmax (0, contentHeight() + defaultTrackHeight - lanes->getHeight());

    if (sideways)
        viewStart = juce::jmax (0.0, viewStart + speed (at.x, from.x, lanes->getWidth()) * seconds / pixelsPerSecond);

    if (upDown)
        if (const double v = speed (at.y, from.y, lanes->getHeight()); v != 0.0)
            scrollY = juce::jlimit (0, juce::jmax (maxY, scrollY), scrollY + juce::roundToInt (v * seconds));

    if (viewStart == oldStart && scrollY == oldY)
        return false;

    resized();
    repaint();
    return true;
}

void EditView::updateScrollBars()
{
    double total = 120.0;

    if (auto e = ctx.edit())
        total = juce::jmax (total, e->getLength().inSeconds() + 30.0, Video::end (*e) + 30.0);

    const double visible = lanes->getWidth() / pixelsPerSecond;
    hScroll.setRangeLimits (0.0, juce::jmax (total, viewStart + visible));
    hScroll.setCurrentRange (viewStart, visible, juce::dontSendNotification);

    const int contentH = contentHeight() + defaultTrackHeight;
    vScroll.setRangeLimits (0.0, juce::jmax (contentH, lanes->getHeight()));
    vScroll.setCurrentRange (scrollY, lanes->getHeight(), juce::dontSendNotification);
}

void EditView::scrollBarMoved (juce::ScrollBar* bar, double start)
{
    if (bar == &hScroll)
        viewStart = start;
    else
        scrollY = (int) start;

    resized();
    repaint();
}

void EditView::timerCallback()
{
    rebuildIfNeeded();
    watchChoice();

    // Desplazamiento automatico durante la reproduccion
    if (auto e = ctx.edit())
    {
        auto& tc = e->getTransport();


        // Pista seleccionada desde una controladora (boton SELECT): se refleja en pantalla
        if (auto a = Automation::of (*e))
            a->screenTrack = selectedTrackID;

        if (auto t = ctx.selection().getFirstItemOfType<te::AudioTrack>(); t != nullptr && t->itemID != selectedTrackID)
            selectTrack (t);

        const double pos = tc.getPosition().inSeconds();
        const double visible = lanes->getWidth() / pixelsPerSecond;
        const double now = juce::Time::getMillisecondCounterHiRes() * 0.001;

        // Salto del cursor (contador, marcador, inicio...): si queda fuera de la vista, se centra en el.
        // Al reproducir el cursor avanza como mucho lo transcurrido; mas que eso (o hacia atras) es un salto.
        const double expected = tc.isPlaying() ? (now - lastCursorStamp) * 1.5 + 0.05 : 0.0005;
        const bool jumped = lastCursor >= 0.0 && (pos < lastCursor - 0.0005 || pos > lastCursor + expected);
        lastCursor = pos;
        lastCursorStamp = now;

        if (jumped && ! lanes->isMouseButtonDown() && ! ruler->isMouseButtonDown())
            revealCursor();

        if (tc.isPlaying() && ! lanes->isMouseButtonDown() && visible > 0.0)
        {
            if (scrollMode == ScrollMode::continuous)
            {
                // Cursor estacionario: fijo en el centro y la linea de tiempo pasando por debajo
                const double target = juce::jmax (0.0, pos - visible * 0.5);

                if (std::abs (target - viewStart) * pixelsPerSecond >= 0.5)
                {
                    viewStart = target;
                    updateScrollBars();
                }
            }
            else if (scrollMode == ScrollMode::page && (pos > viewStart + visible * 0.95 || pos < viewStart))
            {
                viewStart = juce::jmax (0.0, pos - visible * 0.05);
                updateScrollBars();
            }
        }
    }

    // Fundidos cruzados automaticos en todos los clips (tambien en las tomas recien grabadas)
    if (++crossfadeTick % 30 == 0)
        for (auto t : tracks)
            for (auto c : t->getClips())
                if (auto ac = dynamic_cast<te::AudioClipBase*> (c))
                    if (ac->getAutoCrossfade() == Recorder::isLayered (*ac))    // grabado en Mezclar: suenan los dos
                        ac->state.setProperty (te::IDs::autoCrossfade, ! Recorder::isLayered (*ac), nullptr);      // sin deshacer: no lo ha hecho el usuario

    ruler->repaint();
    lanes->repaint();

    if (video->wantedHeight() != video->getHeight() || texts->wantedHeight() != texts->getHeight())      // el primer clip, deshacer, otra altura...
    {
        resized();
        repaint();
    }

    video->refresh();
    texts->refresh();

    if (notice.isNotEmpty() && juce::Time::getMillisecondCounter() > noticeUntil)
    {
        notice = {};
        repaint();
    }
}

te::AudioClipBase* EditView::clipUnder (juce::Point<int> p) const   { return lanes->getLocalBounds().contains (p) ? lanes->hitTestClip (p).clip : nullptr; }

void EditView::wheelGain (te::AudioClipBase& clip, float delta, bool fine)
{
    gainWheel += delta;
    if (std::abs (gainWheel) < 0.12f) return;           // una rueda de precision manda muchos avisos pequenos
    const float step = (std::exchange (gainWheel, 0.0f) > 0.0f ? 1.0f : -1.0f) * (fine ? 0.1f : 0.5f);

    // Si es uno de los elegidos, a todos
    juce::Array<te::AudioClipBase*> clips { &clip };
    if (ctx.selection().isSelected (&clip))
        for (auto* c : ctx.selection().getItemsOfType<te::AudioClipBase>()) clips.addIfNotAlreadyThere (c);

    juce::Array<te::EditItemID> ids;
    for (auto* c : clips) ids.add (c->itemID);
    const auto now = juce::Time::getMillisecondCounter();
    if (now - gainWheelTime > 1000 || ids != gainWheelClips || clip.edit.getUndoManager().getCurrentTransactionName() != T ("Ganancia de clip")) clip.edit.getUndoManager().beginNewTransaction (T ("Ganancia de clip"));
    gainWheelTime = now;
    gainWheelClips = ids;

    for (auto* c : clips) c->setGainDB (juce::jlimit (-60.0f, 24.0f, std::round ((c->getGainDB() + step) * 10.0f) / 10.0f));
    const float db = clip.getGainDB();
    showNotice (T ("Ganancia del clip: ") + (db > 0.04f ? "+" : "") + juce::String (db, 1).replaceCharacter ('.', ',') + " dB" + (clips.size() > 1 ? T ("  ·  a los ") + juce::String (clips.size()) + T (" elegidos") : juce::String()));
    info.refresh();
    lanes->repaint();
}

void EditView::detectSilence()
{
    const auto clips = clipsInSelection();
    if (clips.isEmpty()) return showNotice (T ("Selecciona uno o varios clips"));
    if (auto* p = ClipRepairPanel::active()) p->finish (false);
    if (auto* p = VoiceLevelPanel::active()) p->finish (false);
    const auto r = selectionBounds();
    SilencePanel::show (ctx, clips, r.start, r.end, [view = juce::Component::SafePointer<EditView> (this)] { if (view != nullptr) view->lanes->repaint(); });
}

void EditView::fitMusic()
{
    if (ctx.edit() == nullptr) return;
    if (OfflineChain::beforeSave) OfflineChain::beforeSave();
    const auto clips = getSelectedClips();
    if (clips.size() > 1) return txs::notice (juce::MessageBoxIconType::InfoIcon, T ("Ajustar música"), T ("Elige un solo clip de música, o ninguno para usar un archivo."));
    MusicPanel::choose (ctx, clips.isEmpty() ? nullptr : clips.getFirst());
}

void EditView::splitVoice()
{
    if (ctx.edit() == nullptr) return;
    if (OfflineChain::beforeSave) OfflineChain::beforeSave();
    const auto clips = getSelectedClips();
    VoiceSplitPanel::show (ctx, clips.size() == 1 ? dynamic_cast<te::AudioClipBase*> (clips.getFirst()) : nullptr);
}

void EditView::syncTakes()
{
    if (ctx.edit() == nullptr) return;
    if (auto* p = ClipRepairPanel::active()) p->finish (false);
    if (auto* p = VoiceLevelPanel::active()) p->finish (false);
    if (auto* p = SilencePanel::active()) p->finish (false);
    if (OfflineChain::beforeSave) OfflineChain::beforeSave();       // lo que se este oyendo en directo, a su archivo
    SyncPanel::show (ctx, getSelectedClips());
}

//==============================================================================
//  Piezas: el tramo de un marcador de ciclo con todo lo suyo
//==============================================================================
te::MarkerClip* EditView::pieceAtCursor()
{
    auto* e = ctx.edit();
    if (e == nullptr) return nullptr;
    const double t = e->getTransport().getPosition().inSeconds();
    te::MarkerClip* best = nullptr;
    for (auto* m : Markers::getAll (*e))           // el mas corto de los que lo cubren
        if (Markers::isCycle (*m) && t >= Markers::timeOf (*m) - 0.001 && t < Markers::endOf (*m)
             && (best == nullptr || Markers::endOf (*m) - Markers::timeOf (*m) < Markers::endOf (*best) - Markers::timeOf (*best))) best = m;
    if (best == nullptr) showNotice (T ("Pon antes el cursor dentro de un marcador de ciclo"));
    return best;
}

void EditView::putPiece (te::MarkerClip& mk, double to, const juce::String& undoName)
{
    auto* e = ctx.edit();
    if (e == nullptr) return;
    juce::StringArray names;
    for (auto* m : Markers::getAll (*e)) names.add (m->getName());
    auto name = mk.getName() + T (" (copia)");
    for (int i = 2; names.contains (name); ++i) name = mk.getName() + T (" (copia ") + juce::String (i) + ")";

    e->getUndoManager().beginNewTransaction (undoName);
    juce::MouseCursor::showWaitCursor();
    const double length = Markers::endOf (mk) - Markers::timeOf (mk);
    const auto r = PieceCopy::copyTo (*e, Markers::timeOf (mk), Markers::endOf (mk), to, name);
    juce::MouseCursor::hideWaitCursor();
    if (r.failed()) return showNotice (r.getErrorMessage());
    if (! e->getTransport().isPlaying())
    {
        e->getTransport().setPosition (te::TimePosition::fromSeconds (to));
        revealCursor();
    }
    showNotice (T ("Copiada en ") + SessionTc::format (*e, to) + " - " + SessionTc::format (*e, to + length));
    ruler->repaint();
    lanes->repaint();
}

void EditView::copyPiece (te::MarkerClip* m)
{
    if (m == nullptr) m = pieceAtCursor();
    if (m == nullptr) return;
    copiedPiece = m->itemID;
    copiedFrom = ctx.studio.getSessionFile();
    showNotice (T ("Pieza copiada: ") + m->getName() + T (". Pon el cursor donde la quieras y elige «Pegar la pieza en el cursor»"));
}

void EditView::pastePiece()
{
    auto* e = ctx.edit();
    if (e == nullptr) return;
    te::MarkerClip* m = nullptr;
    if (copiedFrom == ctx.studio.getSessionFile())         // el mismo numero, en otra sesion, es otra pieza
        for (auto* x : Markers::getAll (*e)) if (x->itemID == copiedPiece) m = x;
    if (m == nullptr) return showNotice (T ("No hay ninguna pieza copiada"));

    const double to = Grid::snap (*e, e->getTransport().getPosition().inSeconds());
    if (! PieceCopy::isUsed (*e, to, to + Markers::endOf (*m) - Markers::timeOf (*m))) return putPiece (*m, to, T ("Pegar pieza"));

    txs::danger (T ("Pegar pieza"), T ("En ese sitio ya hay algo, en alguna pista. La pieza lo sustituye."), T ("Pegar"), this,
        [safe = juce::Component::SafePointer<EditView> (this), k = Markers::Ptr (m), to, e]
        {
            if (safe != nullptr && safe->ctx.edit() == e) safe->putPiece (*k, to, T ("Pegar pieza"));
        });
}

void EditView::duplicatePiece (te::MarkerClip* m)
{
    if (m == nullptr) m = pieceAtCursor();
    if (m == nullptr) return;
    auto& e = m->edit;
    const double length = Markers::endOf (*m) - Markers::timeOf (*m);

    // El primer sitio libre de audio, video, textos y otras piezas, en un segundo justo del TC
    double to = Markers::endOf (*m);
    for (int i = 0; i < 100000; ++i)
    {
        const double whole = Grid::nearest (e, to, Grid::Unit::seconds);
        to = whole < to - 0.001 ? Grid::step (e, whole, Grid::Unit::seconds, 1) : whole;
        bool taken = PieceCopy::isUsed (e, to, to + length);
        for (auto* x : Markers::getAll (e)) taken = taken || (Markers::isCycle (*x) && Markers::endOf (*x) > to + 0.001 && Markers::timeOf (*x) < to + length - 0.001);
        if (! taken) break;
        to += 1.0;
    }
    putPiece (*m, to, T ("Duplicar pieza"));
}

//==============================================================================
void EditView::mouseWheelMove (const juce::MouseEvent& m, const juce::MouseWheelDetails& w)
{
    if (m.mods.isCommandDown() && m.mods.isAltDown())
    {
        // Una rueda de precision manda muchos avisos pequenos: un paso cada tanto
        waveWheel += w.deltaY;

        if (std::abs (waveWheel) >= 0.12f)
            stepWaveZoom (std::exchange (waveWheel, 0.0f) > 0.0f ? 1 : -1);

        return;
    }

    // Alt + rueda sobre un clip: su ganancia. Con Mayus, fina
    if (m.mods.isAltDown() && ! m.mods.isCommandDown())
    {
        if (auto* c = clipUnder (m.getEventRelativeTo (lanes.get()).getPosition()))
            wheelGain (*c, std::abs (w.deltaY) >= std::abs (w.deltaX) ? w.deltaY : w.deltaX, m.mods.isShiftDown());
        return;
    }

    if (m.mods.isCommandDown())
    {
        const double anchor = xToTime ((float) m.getEventRelativeTo (lanes.get()).x);
        const double factor = w.deltaY > 0 ? 1.25 : 0.8;
        pixelsPerSecond = juce::jlimit (2.0, 2000.0, pixelsPerSecond * factor);
        viewStart = juce::jmax (0.0, anchor - m.getEventRelativeTo (lanes.get()).x / pixelsPerSecond);
    }
    else if (m.mods.isShiftDown() || std::abs (w.deltaX) > std::abs (w.deltaY))
    {
        const float d = std::abs (w.deltaX) > 0.0f ? w.deltaX : w.deltaY;
        viewStart = juce::jmax (0.0, viewStart - d * 300.0 / pixelsPerSecond);
    }
    else
    {
        const int maxY = juce::jmax (0, contentHeight() + defaultTrackHeight - lanes->getHeight());
        scrollY = juce::jlimit (0, maxY, scrollY - juce::roundToInt (w.deltaY * 200.0f));
    }

    resized();
    repaint();
}

//==============================================================================
te::AudioTrack* EditView::getSelectedTrack() const
{
    for (auto t : tracks)
        if (t->itemID == selectedTrackID)
            return t;

    return nullptr;
}

void EditView::selectTrack (te::AudioTrack* t)
{
    selectedTrackID = t != nullptr ? t->itemID : te::EditItemID();
    selectedTracks.clear();
    carriedTracks.clear();

    if (t != nullptr)
    {
        selectedTracks.add (selectedTrackID);
        carryLinked (*t);
    }

    // Si una controladora habia seleccionado otra pista, la seleccion de pantalla manda
    for (auto other : ctx.selection().getItemsOfType<te::AudioTrack>())
        if (other != t)
            ctx.selection().deselect (other);

    for (auto h : headers)
        h->repaint();

    lanes->repaint();
}

/** Las de su grupo, si enlaza la seleccion y se ven. */
void EditView::carryLinked (te::AudioTrack& t)
{
    if (TrackGroups::isAlone()) return;
    for (auto* x : TrackGroups::linked (t, TrackGroups::select))
        if (x != &t && tracks.contains (x) && selectedTracks.addIfNotAlreadyThere (x->itemID))
            carriedTracks.add (x->itemID);
}

juce::Array<te::AudioTrack*> EditView::withLinked (juce::Array<te::AudioTrack*> from, TrackGroups::Link what) const
{
    auto r = from;
    for (auto* t : from)
        for (auto* x : TrackGroups::linked (*t, what)) r.addIfNotAlreadyThere (x);
    return r;
}

juce::Array<te::AudioTrack*> EditView::peersFor (te::AudioTrack& t, TrackGroups::Link what) const
{
    if (TrackGroups::isAlone()) return { &t };

    // Lo que solo esta elegido porque lo ha elegido su grupo no cuenta: manda lo que enlace cada grupo
    juce::Array<te::AudioTrack*> chosen;
    if (isTrackSelected (t) && ! carriedTracks.contains (t.itemID))
        for (auto* x : getSelectedTracks()) if (! carriedTracks.contains (x->itemID)) chosen.add (x);
    chosen.addIfNotAlreadyThere (&t);
    return withLinked (chosen, what);
}

/** Los que estan en el mismo sitio que ese clip en las otras pistas de su grupo. */
ClipOps::Clips EditView::linkedWith (te::Clip& c) const
{
    ClipOps::Clips r;
    auto* t = dynamic_cast<te::AudioTrack*> (c.getTrack());
    if (t == nullptr) return r;
    const auto p = c.getPosition();

    for (auto* x : TrackGroups::linked (*t, TrackGroups::edit))
        if (x != t)
            for (auto* o : x->getClips())
                if (std::abs ((o->getPosition().getStart() - p.getStart()).inSeconds()) < 0.002 && std::abs ((o->getPosition().getEnd() - p.getEnd()).inSeconds()) < 0.002)
                    r.add (o);
    return r;
}

void EditView::addLinkedClips()
{
    if (auto e = ctx.edit(); e == nullptr || ! TrackGroups::anyOn (*e)) return;
    for (auto* c : ClipOps::movable (ctx.selection()))
        for (auto* o : linkedWith (*c))
            if (! ctx.selection().isSelected (o)) ctx.selection().addToSelection (o);
}

void EditView::addLinkedRange()
{
    if (auto e = ctx.edit(); e != nullptr && TrackGroups::anyOn (*e))
        for (auto* t : withLinked (tracksInRange(), TrackGroups::edit)) rangeTracks.addIfNotAlreadyThere (t->itemID);
}

juce::Array<te::AudioTrack*> EditView::getSelectedTracks() const
{
    juce::Array<te::AudioTrack*> r;

    for (auto t : tracks)
        if (isTrackSelected (*t))
            r.add (t);

    return r;
}

juce::Array<te::AudioTrack*> EditView::tracksFor (te::AudioTrack& t) const
{
    return isTrackSelected (t) ? getSelectedTracks() : juce::Array<te::AudioTrack*> { &t };
}

void EditView::toggleTrackSelection (te::AudioTrack& t)
{
    auto now = selectedTracks;

    if (! now.contains (t.itemID))
    {
        const auto was = carriedTracks;
        selectTrack (&t);
        for (auto& id : now) if (selectedTracks.addIfNotAlreadyThere (id) && was.contains (id)) carriedTracks.add (id);
    }
    else if (now.size() > 1)            // siempre queda una
    {
        now.removeFirstMatchingValue (t.itemID);
        const auto main = selectedTrackID == t.itemID ? now.getLast() : selectedTrackID;
        auto was = carriedTracks;
        was.removeFirstMatchingValue (main);
        for (auto x : tracks) if (x->itemID == main) selectTrack (x);
        selectedTracks = now;
        carriedTracks = was;
    }

    for (auto h : headers) h->repaint();
    lanes->repaint();
}

void EditView::selectTracksTo (te::AudioTrack& t)
{
    const int a = tracks.indexOf (getSelectedTrack()), b = tracks.indexOf (&t);

    if (a < 0 || b < 0)
        return selectTrack (&t);

    selectTrack (tracks[a]);            // la principal no cambia: otro Mayus + clic amplia o reduce desde ella
    for (int i = juce::jmin (a, b); i <= juce::jmax (a, b); ++i)
    {
        selectedTracks.addIfNotAlreadyThere (tracks[i]->itemID);
        carriedTracks.removeFirstMatchingValue (tracks[i]->itemID);
    }
}

void EditView::stepTrack (int by)
{
    if (tracks.isEmpty()) return;
    const int now = tracks.indexOf (getSelectedTrack());
    auto* next = tracks[now < 0 ? 0 : juce::jlimit (0, tracks.size() - 1, now + by)];
    selectTrack (next);
    scrollToTrack (*next);
}

void EditView::selectAllClips()
{
    auto* e = ctx.edit();
    if (e == nullptr) return;
    clearTimeSelection();
    auto& s = ctx.selection();
    s.deselectAll();
    for (auto* t : te::getAudioTracks (*e))
        for (auto* c : t->getClips()) s.addToSelection (*c);
    lanes->repaint();
}

void EditView::selectAllTracks()
{
    if (getSelectedTrack() == nullptr)
        return;

    for (auto t : tracks)
        selectedTracks.addIfNotAlreadyThere (t->itemID);

    for (auto h : headers) h->repaint();
    lanes->repaint();
}

juce::Array<te::AudioClipBase*> EditView::getSelectedClips() const
{
    juce::Array<te::AudioClipBase*> result;

    for (auto s : ctx.selection().getSelectedObjects())
        if (auto c = dynamic_cast<te::AudioClipBase*> (s))
            result.add (c);

    return result;
}

void EditView::setTimeSelection (double a, double b)
{
    auto e = ctx.edit();

    if (e == nullptr)
        return;

    if (rangeTracks.isEmpty() && ! rangeVideo)
    {
        rangeVideo = video->hasSelection();

        for (auto c : ClipOps::movable (ctx.selection()))
            if (auto t = c->getTrack())
                rangeTracks.addIfNotAlreadyThere (t->itemID);

        if (rangeTracks.isEmpty() && ! rangeVideo)
            for (auto t : getSelectedTracks())
                rangeTracks.add (t->itemID);

        addLinkedRange();
    }

    ctx.selection().deselectAll();
    video->deselect();
    range = { juce::jmax (0.0, juce::jmin (a, b)), juce::jmax (a, b) };
    lanes->repaint();
}

void EditView::selectOverVideo (double from, double to, int y)
{
    range = { juce::jmax (0.0, juce::jmin (from, to)), juce::jmax (from, to) };
    rangeVideo = true;
    rangeTracks.clear();

    for (int i = 0; y >= 0 && i < tracks.size() && rowTop (i) - scrollY <= y; ++i)
        rangeTracks.add (tracks[i]->itemID);

    lanes->repaint();
    video->repaint();
}

juce::Array<Video::Clip> EditView::videoInSelection() const
{
    if (! hasTimeSelection())
        return video->selected();

    juce::Array<Video::Clip> r;

    if (auto e = ctx.edit(); e != nullptr && rangeVideo)
        for (auto& c : Video::clips (*e))
            if (c.start() < range.end - 1.0e-6 && c.end() > range.start + 1.0e-6)
                r.add (c);

    return r;
}

juce::Array<Video::Clip> EditView::videosAtCursor() const
{
    auto r = video->selected();

    if (auto e = ctx.edit(); e != nullptr && r.isEmpty() && videoActive && ClipOps::movable (ctx.selection()).isEmpty())
        if (const auto c = Video::clipAt (*e, e->getTransport().getPosition().inSeconds()); c.isValid())
            r.add (c);

    return r;
}

void EditView::pickCycle (te::MarkerClip* m)
{
    pickedCycle = m != nullptr ? m->itemID : te::EditItemID();
    ruler->repaint();
    watchChoice();
}

void EditView::watchChoice()
{
    auto* e = ctx.edit();
    if (e == nullptr) return;
    juce::String s;
    if (pickedCycle.isValid()) s << "c" << pickedCycle.toString();
    else if (hasTimeSelection()) s << "t" << range.start << " " << range.end;
    else for (auto* c : ClipOps::movable (ctx.selection())) s << " " << c->itemID.toString();
    if (s == choiceNow) return;
    choiceNow = s;
    pickedAt = e->getTransport().getPosition().inSeconds();
}

std::optional<Recorder::Span> EditView::chosenSpan()
{
    watchChoice();
    auto* e = ctx.edit();
    if (e == nullptr) return {};
    Recorder::Span s;
    s.moved = std::abs (e->getTransport().getPosition().inSeconds() - pickedAt) > 0.002;

    if (pickedCycle.isValid())
        for (auto* m : Markers::getCycles (*e))
            if (m->itemID == pickedCycle)
            {
                s.start = Markers::timeOf (*m);
                s.end = Markers::endOf (*m);
                s.record = true;
                return s;
            }

    if (! hasTimeSelection() && ClipOps::movable (ctx.selection()).isEmpty()) return {};
    const auto b = selectionBounds();
    s.start = b.start;
    s.end = b.end;

    // Grabar encima, solo si lo elegido esta en una pista armada
    if (hasTimeSelection()) { for (auto* t : tracksInRange()) s.record = s.record || TrackHelpers::isArmed (*t); }
    else for (auto* c : ClipOps::movable (ctx.selection()))
        if (auto* t = dynamic_cast<te::AudioTrack*> (c->getTrack())) s.record = s.record || TrackHelpers::isArmed (*t);

    return s;
}

EditView::Bounds EditView::selectionBounds() const
{
    // Un tramo todavia vacio (escrito solo el inicio) tambien cuenta: se espera su final
    if (! rangeTracks.isEmpty() || rangeVideo)
        return range;

    Bounds b;
    const auto clips = ClipOps::movable (ctx.selection());

    for (int i = 0; i < clips.size(); ++i)
    {
        const auto p = clips[i]->getPosition();
        b.start = i == 0 ? p.getStart().inSeconds() : juce::jmin (b.start, p.getStart().inSeconds());
        b.end = juce::jmax (b.end, p.getEnd().inSeconds());
    }

    if (video->hasSelection())
    {
        b.start = clips.isEmpty() ? video->selectionStart() : juce::jmin (b.start, video->selectionStart());
        b.end = juce::jmax (b.end, video->selectionEnd());
        return b;
    }

    if (clips.isEmpty())
        if (auto e = ctx.edit())
            b.start = b.end = e->getTransport().getPosition().inSeconds();

    return b;
}

juce::Array<te::AudioTrack*> EditView::tracksInRange() const
{
    juce::Array<te::AudioTrack*> r;

    if (auto e = ctx.edit())
        for (auto t : te::getAudioTracks (*e))
            if (rangeTracks.contains (t->itemID))
                r.add (t);

    return r;
}

juce::Array<te::AudioClipBase*> EditView::clipsInSelection() const
{
    if (! hasTimeSelection())
        return getSelectedClips();

    juce::Array<te::AudioClipBase*> r;

    for (auto c : ClipOps::within (tracksInRange(), range.start, range.end))
        if (auto ac = dynamic_cast<te::AudioClipBase*> (c))
            r.add (ac);

    return r;
}

ClipOps::Clips EditView::allInSelection() const
{
    return hasTimeSelection() ? ClipOps::within (tracksInRange(), range.start, range.end) : ClipOps::movable (ctx.selection());
}

ClipOps::Clips EditView::clipsToEdit()
{
    auto e = ctx.edit();

    if (e == nullptr)
        return {};

    if (! hasTimeSelection())
        return ClipOps::movable (ctx.selection());

    // Separa lo que hay dentro y lo deja seleccionado, para seguir trabajando con ello
    auto clips = ClipOps::isolate (*e, tracksInRange(), range.start, range.end);
    juce::Array<Video::Clip> pictures;

    for (auto c : videoInSelection())       // los de video, a cuadros
    {
        const double a = Video::toFrame (*e, range.start), b = Video::toFrame (*e, range.end);
        if (a > c.start() + 1.0e-6) c = Video::split (*e, c, a);
        if (c.isValid() && b < c.end() - 1.0e-6) Video::split (*e, c, b);
        if (c.isValid()) pictures.add (c);
    }

    clearTimeSelection();
    ctx.selection().deselectAll();
    video->deselect();
    for (auto& c : pictures) video->select (c, true);

    for (auto c : clips)
        ctx.selection().addToSelection (c);

    return clips;
}

void EditView::invertPolarity()
{
    auto e = ctx.edit();

    if (e == nullptr || clipsInSelection().isEmpty())
        return;

    e->getUndoManager().beginNewTransaction (T ("Invertir polaridad"));
    const auto clips = clipsToEdit();
    const bool all = std::all_of (clips.begin(), clips.end(), [] (te::Clip* c) { return ClipGain::isInverted (*c); });

    for (auto c : clips)
        ClipGain::setInverted (*c, ! all);

    info.refresh();
    lanes->repaint();
}

void EditView::muteSelection()
{
    auto e = ctx.edit();

    if (e == nullptr)
        return;

    if (allInSelection().isEmpty())
        return showNotice (T ("Elige antes uno o varios clips, o un tramo"));

    e->getUndoManager().beginNewTransaction (T ("Mute de clip"));
    const auto clips = clipsToEdit();
    const bool all = std::all_of (clips.begin(), clips.end(), [] (te::Clip* c) { return c->isMuted(); });

    for (auto c : clips)
    {
        c->setMuted (! all);
        c->state.removeProperty ("txIdentifiedMute", &e->getUndoManager());        // desde ahora lo decide quien edita, no «Identificar»
    }

    lanes->repaint();
}

void EditView::setSelectionGain (float db)
{
    auto e = ctx.edit();

    if (e == nullptr || clipsInSelection().isEmpty())
        return;

    e->getUndoManager().beginNewTransaction (T ("Ganancia de clip"));

    for (auto c : clipsToEdit())
        if (auto ac = dynamic_cast<te::AudioClipBase*> (c))
            ac->setGainDB (db);

    lanes->repaint();
}

void EditView::splitAtCursor()
{
    auto e = ctx.edit();

    if (e == nullptr)
        return;

    if (hasTimeSelection())
    {
        e->getUndoManager().beginNewTransaction ("Dividir");
        clipsToEdit();
        return;
    }

    const auto t = e->getTransport().getPosition();
    const auto clips = clipsAtCursor();
    const auto pictures = videosAtCursor();

    e->getUndoManager().beginNewTransaction ("Dividir");

    for (auto c : clips)
        if (c->getPosition().time.contains (t) && c->getPosition().getStart() != t)
            if (auto track = dynamic_cast<te::ClipTrack*> (c->getTrack()))
                track->splitClip (*c, t);

    for (auto& c : pictures)
        Video::split (*e, c, Video::toFrame (*e, t.inSeconds()));

    ClipGain::makeUnique (*e);
    ctx.selection().deselectAll();
}

ClipOps::Clips EditView::clipsAtCursor() const
{
    auto clips = ClipOps::movable (ctx.selection());

    if (auto e = ctx.edit(); e != nullptr && clips.isEmpty() && ! video->hasSelection() && ! videoActive)
        if (auto selected = getSelectedTrack())
            for (auto* track : TrackGroups::linked (*selected, TrackGroups::edit))
                for (auto c : track->getClips())
                    if (c->getPosition().time.contains (e->getTransport().getPosition()))
                        clips.add (c);

    return clips;
}

void EditView::trimToCursor (bool start)
{
    auto e = ctx.edit();

    if (e == nullptr)
        return;

    const auto t = e->getTransport().getPosition();
    ClipOps::Clips clips;
    juce::Array<Video::Clip> videos;

    for (auto c : clipsAtCursor())
        if (t > c->getPosition().getStart() && t < c->getPosition().getEnd())
            clips.add (c);

    for (auto& v : videosAtCursor())
        if (t.inSeconds() > v.start() && t.inSeconds() < v.end())
            videos.add (v);

    if (clips.isEmpty() && videos.isEmpty())
        return showNotice (T ("Pon el cursor dentro del clip que quieras recortar"));

    e->getUndoManager().beginNewTransaction (start ? T ("Cortar hasta el inicio") : T ("Cortar hasta el final"));

    for (auto c : clips)
    {
        if (start) c->setStart (t, true, false);
        else       c->setEnd (t, true);
    }

    for (auto& v : videos)
    {
        if (start) Video::trimStart (*e, v, Video::toFrame (*e, t.inSeconds()));
        else       Video::trimEnd (*e, v, Video::toFrame (*e, t.inSeconds()));
    }

    lanes->repaint();
}

void EditView::goToClip (bool end)
{
    auto e = ctx.edit();

    if (e == nullptr)
        return;

    auto b = selectionBounds();

    if (! hasTimeSelection() && ClipOps::movable (ctx.selection()).isEmpty() && ! video->hasSelection())
    {
        const auto under = clipsAtCursor();
        const auto picture = videosAtCursor();

        if (under.isEmpty() && picture.isEmpty())
            return showNotice (T ("Elige un clip o pon el cursor encima"));

        if (under.isEmpty()) b = { picture.getFirst().start(), picture.getFirst().end() };
        else b = { under.getLast()->getPosition().getStart().inSeconds(), under.getLast()->getPosition().getEnd().inSeconds() };
    }

    e->getTransport().setPosition (te::TimePosition::fromSeconds (juce::jmax (0.0, end ? b.end : b.start)));
    revealCursor();
}

bool EditView::copySelection()
{
    auto e = ctx.edit();

    if (e == nullptr)
        return false;

    const auto clips = allInSelection();
    const bool isRange = hasTimeSelection();

    if (Clipboard::copy (*e, clips, videoInSelection(),
                         isRange ? std::optional<Clipboard::Span> ({ range.start, range.end }) : std::nullopt))
        return true;

    showNotice (T ("Selecciona antes un tramo o uno o varios clips"));
    return false;
}

void EditView::duplicateSelection (int times, Repeats::Spacing spacing)
{
    auto e = ctx.edit();

    if (e == nullptr || times < 1)
        return;

    const auto clips = allInSelection();
    const auto pictures = videoInSelection();

    if (clips.isEmpty() && pictures.isEmpty())
        return showNotice (T ("Selecciona antes un tramo o uno o varios clips"));

    const bool isRange = hasTimeSelection();
    const auto b = selectionBounds();
    const double length = b.end - b.start;
    const auto at = Repeats::starts (*e, b.start, length, times, spacing);
    if (at.empty())
        return showNotice (T ("Con esa separación las copias no avanzan"));

    const Clipboard::Keeper keeper;             // lo que el usuario tuviera copiado se queda como estaba

    if (! Clipboard::copy (*e, clips, pictures, isRange ? std::optional<Clipboard::Span> ({ b.start, b.end }) : std::nullopt))
        return;

    auto* own = clips.isEmpty() ? getSelectedTrack() : dynamic_cast<te::AudioTrack*> (clips.getFirst()->getTrack());
    Clipboard::Pasted made;
    e->getUndoManager().beginNewTransaction (times == 1 ? T ("Duplicar") : T ("Duplicar varias veces"));

    for (int i = 1; i <= times; ++i)
    {
        Clipboard::Pasted one;

        if (const auto r = Clipboard::paste (*e, own, at[(size_t) i - 1], one); r.failed())
        {
            showNotice (r.getErrorMessage());
            break;
        }

        made = one;
    }

    if (made.audio.isEmpty() && made.video.isEmpty())
        return;

    ctx.selection().deselectAll();
    video->deselect();

    if (isRange)            // el tramo pasa a la ultima copia: duplicar otra vez sigue desde ahi
    {
        range = { made.end - length, made.end };
    }
    else
    {
        for (auto c : made.audio) ctx.selection().addToSelection (c);
        for (auto& v : made.video) video->select (v, true);
    }

    if (times > 1)
        showNotice (juce::String (times) + T (" copias"));

    lanes->repaint();
}

void EditView::askDuplicate()
{
    if (ctx.edit() == nullptr)
        return;

    if (allInSelection().isEmpty() && videoInSelection().isEmpty())
        return showNotice (T ("Selecciona antes un tramo o uno o varios clips"));

    static int last = 4, unit = 0, from = 0;
    static juce::String gap ("0");
    auto* w = new juce::AlertWindow (T ("Duplicar varias veces"), T ("Las copias van en las mismas pistas y sustituyen a lo que haya en ese sitio. Si empiezan antes de que acabe la anterior, la cortan."),
                                     juce::MessageBoxIconType::NoIcon);
    w->addTextEditor ("times", juce::String (last), T ("Cuántas copias"));
    w->getTextEditor ("times")->setInputRestrictions (3, "0123456789");
    w->getTextEditor ("times")->selectAll();
    w->addTextEditor ("gap", gap, T ("Separación entre copias (0: seguidas)"));
    w->getTextEditor ("gap")->setInputRestrictions (9, "0123456789,.");
    w->addComboBox ("unit", { T ("Segundos"), T ("Cuadros"), T ("Compases") });
    w->getComboBoxComponent ("unit")->setSelectedItemIndex (unit, juce::dontSendNotification);
    w->addComboBox ("from", { T ("Del final de una al principio de la siguiente"), T ("De principio a principio") });
    w->getComboBoxComponent ("from")->setSelectedItemIndex (from, juce::dontSendNotification);
    w->addButton (T ("Duplicar"), 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton (T ("Cancelar"), 0, juce::KeyPress (juce::KeyPress::escapeKey));
    w->setLookAndFeel (&ctx.lnf);
    w->enterModalState (true, juce::ModalCallbackFunction::create ([safe = juce::Component::SafePointer<EditView> (this), w] (int result)
    {
        if (const int n = w->getTextEditorContents ("times").getIntValue(); result == 1 && safe != nullptr && n > 0)
        {
            gap = w->getTextEditorContents ("gap");
            unit = w->getComboBoxComponent ("unit")->getSelectedItemIndex();
            from = w->getComboBoxComponent ("from")->getSelectedItemIndex();
            safe->duplicateSelection (last = juce::jmin (n, 200), { gap.replaceCharacter (',', '.').getDoubleValue(), (Repeats::Unit) unit, (Repeats::From) from });
        }
    }), true);
}

void EditView::cutSelection()
{
    if (copySelection())
        removeSelection (T ("Cortar"));
}

void EditView::paste()
{
    auto e = ctx.edit();

    if (e == nullptr)
        return;

    auto& transport = e->getTransport();
    const double at = hasTimeSelection() ? range.start : transport.getPosition().inSeconds();
    Clipboard::Pasted made;
    e->getUndoManager().beginNewTransaction (T ("Pegar"));
    const auto r = Clipboard::paste (*e, getSelectedTrack(), at, made);

    if (r.failed())
        showNotice (r.getErrorMessage());

    if (made.audio.isEmpty() && made.video.isEmpty())
        return;

    // Queda elegido lo pegado, y el cursor detras: pegar otra vez lo pone a continuacion
    clearTimeSelection();
    ctx.selection().deselectAll();
    video->deselect();
    for (auto c : made.audio) ctx.selection().addToSelection (c);
    for (auto& v : made.video) video->select (v, true);
    if (! made.video.isEmpty()) Video::showTrack (*e, true);

    if (! transport.isPlaying())
    {
        transport.setPosition (te::TimePosition::fromSeconds (made.end));
        revealCursor();
    }

    lanes->repaint();
}

void EditView::removePlugins()
{
    const auto set = getSelectedTracks();

    if (ctx.edit() == nullptr || set.isEmpty())
        return;

    for (auto* t : set) TrackHelpers::keepSettings (*t);
    ctx.edit()->getUndoManager().beginNewTransaction (T ("Quitar todos los plugins"));
    const int n = TrackHelpers::removeInserts (set);
    showNotice (n == 0 ? T ("No hay plugins en los inserts") : n == 1 ? T ("Quitado 1 plugin. Deshacer lo devuelve")
                                                                   : T ("Quitados ") + juce::String (n) + T (" plugins. Deshacer los devuelve"));
}

void EditView::deleteSelection()
{
    // Los textos elegidos dejan de estarlo en cuanto se elige otra cosa: si los hay, es lo que se quiere quitar
    if (texts->hasSelection() && allInSelection().isEmpty() && videoInSelection().isEmpty())
        return texts->removeSelected();

    if (ctx.edit() != nullptr && ! lanes->deleteAutomationRange())
        removeSelection (T ("Eliminar"));
}

void EditView::removeSelection (const juce::String& step)
{
    auto e = ctx.edit();

    if (e == nullptr)
        return;

    if (allInSelection().isEmpty() && videoInSelection().isEmpty())
        return;

    e->getUndoManager().beginNewTransaction (step);
    const auto clips = clipsToEdit();           // de un tramo, separa y elige lo que hay dentro, tambien el video
    video->removeSelected();
    ctx.selection().deselectAll();

    for (auto c : clips)
        c->removeFromParent();
}

void EditView::deleteSelectedTrack()
{
    auto e = ctx.edit();
    juce::Array<te::AudioTrack::Ptr> all;
    for (auto t : getSelectedTracks()) all.add (t);

    if (e == nullptr || all.isEmpty())
        return;

    juce::StringArray withClips;
    int clips = 0;

    for (auto& t : all)
        if (const int n = t->getClips().size(); n > 0)
        {
            withClips.add (T ("«") + t->getName() + T ("»"));
            clips += n;
        }

    if (clips == 0)
        return removeTracks (all);

    const auto what = clips == 1 ? juce::String ("1 clip") : juce::String (clips) + " clips";
    const auto who = withClips.size() == 1 ? T ("La pista ") + withClips[0] + T (" tiene ")
                   : withClips.size() <= 4 ? T ("Las pistas ") + withClips.joinIntoString (", ") + T (" tienen ")
                                           : juce::String (withClips.size()) + T (" de las pistas elegidas tienen ");

    txs::danger (all.size() > 1 ? T ("Eliminar pistas") : T ("Eliminar pista"), who + what + T (". Los archivos de audio se conservan, y se puede deshacer."), "Eliminar", this,
                 [o = juce::Component::SafePointer<EditView> (this), e, all]
                 {
                     if (o != nullptr && o->ctx.edit() == e) o->removeTracks (all);
                 });
}

void EditView::removeTracks (const juce::Array<te::AudioTrack::Ptr>& all)
{
    auto e = ctx.edit();

    if (e == nullptr)
        return;

    for (auto& t : all) TrackHelpers::keepSettings (*t);        // para que deshacer devuelva los plugins como estan
    e->getUndoManager().beginNewTransaction (all.size() > 1 ? "Eliminar pistas" : "Eliminar pista");
    ctx.selection().deselectAll();

    for (auto& t : all)
    {
        Folders::prepareForDeletion (*t);   // lo que hay dentro de la carpeta sube un nivel
        Routing::prepareForDeletion (*t);   // envios a esta FX y salidas a este grupo
        e->deleteTrack (t.get());
    }

    selectedTrackID = {};
    selectedTracks.clear();
}


void EditView::fadeToCursor (bool fadeIn)
{
    auto e = ctx.edit();

    if (e == nullptr)
        return;

    const auto t = e->getTransport().getPosition();
    e->getUndoManager().beginNewTransaction ("Fundido");

    for (auto c : getSelectedClips())
    {
        auto pos = c->getPosition();

        if (! pos.time.contains (t))
            continue;

        if (fadeIn)
            c->setFadeIn (t - pos.getStart());
        else
            c->setFadeOut (pos.getEnd() - t);
    }
}

void EditView::zoom (double factor)
{
    // Centro del zoom: los clips seleccionados o, si no hay, el cursor (TC actual)
    double anchor = viewStart + (lanes->getWidth() / pixelsPerSecond) * 0.5;

    if (auto e = ctx.edit())
    {
        auto clips = getSelectedClips();

        if (! clips.isEmpty())
        {
            double s = clips.getFirst()->getPosition().getStart().inSeconds(), en = s;

            for (auto c : clips)
            {
                s  = juce::jmin (s,  c->getPosition().getStart().inSeconds());
                en = juce::jmax (en, c->getPosition().getEnd().inSeconds());
            }

            anchor = (s + en) * 0.5;
        }
        else
        {
            anchor = e->getTransport().getPosition().inSeconds();
        }
    }

    pixelsPerSecond = juce::jlimit (2.0, 2000.0, pixelsPerSecond * factor);
    viewStart = juce::jmax (0.0, anchor - (lanes->getWidth() / pixelsPerSecond) * 0.5);
    updateScrollBars();
    resized();
    repaint();
}

void EditView::zoomToFit()
{
    if (auto e = ctx.edit())
    {
        const double len = juce::jmax (10.0, e->getLength().inSeconds(), Video::end (*e));
        pixelsPerSecond = juce::jlimit (2.0, 2000.0, lanes->getWidth() / (len * 1.05));
        viewStart = 0.0;
        resized();
        repaint();
    }
}

//==============================================================================
static bool isAudioFile (const juce::String& f)
{
    return juce::File (f).hasFileExtension ("wav;aif;aiff;flac;ogg;mp3;bwf");
}

bool EditView::isInterestedInFileDrag (const juce::StringArray& files)
{
    if (ctx.edit() == nullptr)
        return false;

    for (auto& f : files)
        if (isAudioFile (f) || VideoFile::isVideo (f) || f.endsWithIgnoreCase (".aaf"))
            return true;

    return false;
}

void EditView::filesDropped (const juce::StringArray& files, int x, int y)
{
    for (auto& f : files)
        if (f.endsWithIgnoreCase (".aaf"))
        {
            if (onAafDropped)
                onAafDropped (f);

            return;
        }

    const bool onVideoLane = video->isVisible() && video->getBounds().contains (x, y);

    // De uno en uno: cada video se importa con sus opciones
    for (auto& f : files)
        if (VideoFile::isVideo (f))
        {
            if (onVideoDropped)
                onVideoDropped (f, onVideoLane ? std::optional<double> (juce::jmax (0.0, xToTime ((float) (x - lanes->getX())))) : std::nullopt);

            break;
        }

    auto p = lanes->getLocalPoint (this, juce::Point<int> (x, y));
    const int idx = lanes->trackIndexAt (p.y);
    auto* target = juce::isPositiveAndBelow (idx, tracks.size()) ? tracks[idx] : nullptr;
    const double time = juce::jmax (0.0, xToTime ((float) p.x));

    // Varios: se pregunta, salvo dos mono sobre una estereo (el L y el R) o si no hay pistas donde repartirlos
    juce::StringArray audio;
    for (auto& f : files) if (isAudioFile (f)) audio.add (f);
    auto mono = [this] (const juce::String& f) { return te::AudioFile (ctx.edit()->engine, juce::File (f)).getNumChannels() == 1; };
    const bool pair = audio.size() == 2 && target != nullptr && Routing::isSourceTrack (*target) && TrackHelpers::isStereo (*target) && mono (audio[0]) && mono (audio[1]);
    const auto all = te::getAudioTracks (*ctx.edit());

    if (audio.size() > 1 && ! pair && std::any_of (all.begin(), all.end(), [] (auto t) { return Routing::kind (*t) == Routing::Kind::audio && ! Reference::is (*t); }))
        return askWhere (audio, target, time, true);

    importFiles (files, target, time, Import::dropped);
}

bool EditView::isInterestedInDragSource (const SourceDetails& d)    { return ctx.edit() != nullptr && (PluginCatalog::isDrag (d.description) || MediaPiece::isDrag (d.description)); }

juce::String EditView::placeMedia (const MediaPiece& p, te::AudioTrack* target, std::optional<double> time)
{
    auto e = ctx.edit();
    if (e == nullptr)                   return T ("Abre antes una sesión.");
    if (! p.file.existsAsFile())        return T ("El archivo ya no está en su sitio.");

    auto dir = e->editFileRetriever().getParentDirectory().getChildFile ("Audio");
    dir.createDirectory();
    auto dest = p.file.isAChildOf (dir) ? p.file : dir.getChildFile (p.file.getFileName());

    if (dest != p.file)
    {
        if (dest.existsAsFile() && ! dest.hasIdenticalContentTo (p.file))
            dest = dir.getNonexistentChildFile (p.file.getFileNameWithoutExtension(), p.file.getFileExtension(), false);

        if (! dest.existsAsFile() && ! p.file.copyFileTo (dest))
            return T ("No se puede copiar el archivo a la sesión.");
    }

    te::AudioFile af (e->engine, dest);
    if (! af.isValid())                 return T ("No se puede leer ese archivo.");

    const auto before = FormatCheck::clipsNow (*e);

    e->getUndoManager().beginNewTransaction ("Poner audio");
    const auto name = p.file.getFileNameWithoutExtension();
    auto* track = target != nullptr && Routing::isSourceTrack (*target) && ! TrackHelpers::isInstrumentTrack (*target) ? target
                                                                                                                       : TrackHelpers::addAudioTrack (*e, af.getNumChannels() > 1, name);
    if (track == nullptr)               return T ("No se puede crear la pista.");

    const auto start = te::TimePosition::fromSeconds (time.value_or (e->getTransport().getPosition().inSeconds()));
    const double out = juce::jmin (p.out, af.getLength());
    auto clip = track->insertWaveClip (name, dest, { { start, start + te::TimeDuration::fromSeconds (juce::jmax (0.001, out - p.in)) }, te::TimeDuration::fromSeconds (p.in) }, false);
    if (clip == nullptr)                return T ("No se puede poner en esa pista.");

    clip->setAutoCrossfade (true);

    if (ClipFormat::needsMono (*clip, *track))
        if (auto r = ClipFormat::fitTo (*clip, *track); r.failed())
        {
            clip->removeFromParent();
            return r.getErrorMessage();
        }

    clip->setFadeIn (te::TimeDuration::fromSeconds (p.fadeIn));
    clip->setFadeOut (te::TimeDuration::fromSeconds (p.fadeOut));
    ctx.selection().selectOnly (clip.get());
    FormatCheck::afterImport (ctx, before);
    return {};
}

void EditView::itemDragMove (const SourceDetails& d)
{
    const auto at = lanes->getLocalPoint (this, d.localPosition);
    const int row = lanes->trackIndexAt (at.y);
    Drop now { row, true, false };

    if (const auto p = MediaPiece::from (d.description); p && ctx.edit() != nullptr)
    {
        now.start = juce::jmax (0.0, snap (*ctx.edit(), juce::jmax (0.0, xToTime ((float) at.x))));
        now.length = p->length();
    }

    if (now.row != drop.row || ! drop.into || now.start != drop.start)
    {
        drop = now;
        repaint();
    }
}

void EditView::itemDragExit (const SourceDetails&)      { drop = {}; repaint(); }

void EditView::itemDropped (const SourceDetails& d)
{
    const auto at = lanes->getLocalPoint (this, d.localPosition);
    const int row = lanes->trackIndexAt (at.y);
    drop = {};
    repaint();

    if (const auto p = MediaPiece::from (d.description))
    {
        const double t = ctx.edit() != nullptr ? juce::jmax (0.0, snap (*ctx.edit(), juce::jmax (0.0, xToTime ((float) at.x)))) : 0.0;
        if (const auto problem = placeMedia (*p, juce::isPositiveAndBelow (row, tracks.size()) ? tracks[row] : nullptr, t); problem.isNotEmpty())
            txs::notice (juce::MessageBoxIconType::InfoIcon, p->file.getFileName(), problem);
        return;
    }

    if (const auto p = PluginCatalog::dropped (ctx.studio.getEngine(), d.description))
        if (const auto problem = PluginCatalog::put (ctx, *p, juce::isPositiveAndBelow (row, tracks.size()) ? tracks[row] : nullptr); problem.isNotEmpty())
            txs::notice (juce::MessageBoxIconType::InfoIcon, p->name, problem);
}

//==============================================================================
//  Ver y ocultar pistas
//==============================================================================
void EditView::showTrackList()                  { if (ctx.edit() != nullptr) TrackList::show (*this, ctx, markerHeader->tracksButton()); }

void EditView::visibilityChanged()
{
    // Lo que no se ve no puede estar elegido: borrar o mover no debe tocarlo
    for (auto c : ctx.selection().getItemsOfType<te::Clip>())
        if (auto t = dynamic_cast<te::AudioTrack*> (c->getTrack()); t != nullptr && ! Folders::isVisible (*t))
            ctx.selection().deselect (c);

    rangeTracks.removeIf ([this] (te::EditItemID id) { auto t = ctx.edit() != nullptr ? dynamic_cast<te::AudioTrack*> (te::findTrackForID (*ctx.edit(), id)) : nullptr;
                                                       return t == nullptr || ! Folders::isVisible (*t); });
    if (rangeTracks.isEmpty())
        clearTimeSelection();

    rebuildIfNeeded();
    ctx.commands.commandStatusChanged();
    lanes->repaint();
}

void EditView::setTrackHidden (te::AudioTrack& t, bool hidden)
{
    Folders::setHidden (t, hidden);
    visibilityChanged();
}

void EditView::hideSelectedTracks()
{
    const auto set = getSelectedTracks();

    if (set.isEmpty())
        return;

    for (auto t : set)
        Folders::setHidden (*t, true);

    visibilityChanged();
    showNotice (T ("Ocultas, pero siguen sonando"));
}

void EditView::showOnlySelectedTracks()
{
    const auto set = getSelectedTracks();
    auto e = ctx.edit();

    if (e == nullptr || set.isEmpty())
        return;

    for (auto t : te::getAudioTracks (*e))
        Folders::setHidden (*t, ! set.contains (t) && std::none_of (set.begin(), set.end(), [t] (auto s) { return Folders::isInside (*t, *s); }));

    for (auto t : set)                          // y las carpetas en las que estan
        Folders::setHidden (*t, false);

    visibilityChanged();
}

void EditView::showAllTracks()
{
    if (auto e = ctx.edit())
        for (auto t : te::getAudioTracks (*e))
            Folders::setHidden (*t, false);

    visibilityChanged();
}

void EditView::revealTrack (te::AudioTrack& t, bool add)
{
    if (Folders::isHidden (t, Folders::View::edit)) Folders::setHidden (t, false);

    int d = 0;
    for (auto p = Folders::parentOf (t); p != nullptr && d < 16; p = Folders::parentOf (*p), ++d)
        Folders::setCollapsed (*p, false);

    visibilityChanged();

    if (add) toggleTrackSelection (t);
    else     selectTrack (&t);
    scrollToTrack (t);
}

void EditView::scrollToTrack (te::AudioTrack& t)
{
    if (const int row = tracks.indexOf (&t); row >= 0)
    {
        if (rowTop (row) < scrollY)                                         scrollY = rowTop (row);
        else if (rowTop (row + 1) > scrollY + lanes->getHeight())           scrollY = juce::jmax (0, rowTop (row + 1) - lanes->getHeight());

        resized();
    }
}

void EditView::importAudio (bool toNewTracks)
{
    auto e = ctx.edit();

    if (e == nullptr)
        return;

    auto chooser = std::make_shared<juce::FileChooser> (T ("Importar audio"),
                        juce::File::getSpecialLocation (juce::File::userMusicDirectory),
                        "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3");

    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles
                            | juce::FileBrowserComponent::canSelectMultipleItems,
                          [safe = juce::Component::SafePointer<EditView> (this), toNewTracks, chooser] (const juce::FileChooser& fc)
                          {
                              juce::StringArray paths;

                              for (auto& f : fc.getResults())
                                  paths.add (f.getFullPathName());

                              if (safe != nullptr)
                                  safe->importFrom (paths, toNewTracks);
                          });
}

void EditView::importFrom (const juce::StringArray& paths, bool toNewTracks)
{
    auto e = ctx.edit();

    if (e == nullptr || paths.isEmpty())
        return;

    const double at = e->getTransport().getPosition().inSeconds();
    auto* target = toNewTracks ? nullptr : getSelectedTrack();
    const bool canHold = target != nullptr && Routing::isSourceTrack (*target);     // las FX y los grupos no tienen clips

    if (toNewTracks || (paths.size() == 1 && ! canHold))
        return importFiles (paths, nullptr, at, Import::newTracks);

    if (paths.size() == 1)
        return importFiles (paths, target, at, Import::onTrack);

    askWhere (paths, canHold ? target : nullptr, at, false);
}

static void notImported (const juce::StringArray& files)
{
    txs::notice (juce::MessageBoxIconType::WarningIcon, T ("Importar audio"), T ("No se han podido importar:\n") + files.joinIntoString ("\n"));
}

void EditView::askWhere (const juce::StringArray& paths, te::AudioTrack* onto, double time, bool dropped)
{
    te::AudioTrack::Ptr target (onto != nullptr && Routing::isSourceTrack (*onto) ? onto : nullptr);
    auto* w = new juce::AlertWindow (T ("Importar audio"), juce::String (paths.size()) + T (" archivos. ¿Dónde los pongo?"), juce::MessageBoxIconType::QuestionIcon, this);

    // Los botones, uno debajo de otro: con nombres de pista largos no caben en fila
    struct Choices : juce::Component
    {
        juce::OwnedArray<juce::TextButton> buttons;
        void resized() override { for (int i = 0; i < buttons.size(); ++i) buttons[i]->setBounds (0, i * 36, getWidth(), 30); }
    };
    auto choices = std::make_shared<Choices>();
    auto add = [&choices, w] (const juce::String& text, int result)
    {
        auto* b = choices->buttons.add (new juce::TextButton (text));
        b->onClick = [w, result] { w->exitModalState (result); };
        choices->addAndMakeVisible (b);
    };
    add (T ("Cada uno en su pista, por el nombre…"), 3);
    if (target != nullptr)
        add (dropped ? T ("El primero en «") + target->getName() + T ("» y los demás en pistas nuevas") : T ("En «") + target->getName() + T ("», uno detrás de otro"), 1);
    add (T ("Cada uno en una pista nueva"), 2);
    choices->setSize (420, choices->buttons.size() * 36);
    w->addCustomComponent (choices.get());
    w->addButton (T ("Cancelar"), 0, juce::KeyPress (juce::KeyPress::escapeKey));
    w->setLookAndFeel (&ctx.lnf);

    w->enterModalState (true, juce::ModalCallbackFunction::create ([o = juce::Component::SafePointer<EditView> (this), e = ctx.edit(), target, paths, time, dropped, choices] (int r)
    {
        if (r == 0 || o == nullptr || o->ctx.edit() != e) return;
        if (r == 3) return o->importByName (paths, time);
        o->importFiles (paths, r == 1 ? target.get() : nullptr, time, r == 2 ? Import::newTracks : dropped ? Import::dropped : Import::onTrack);
    }), true);
}

void EditView::importByName (const juce::StringArray& paths, double time)
{
    auto e = ctx.edit();
    std::vector<TrackMatch::Source> sources;
    juce::StringArray lost;

    for (auto& p : paths)
        if (! isAudioFile (p)) continue;
        else if (te::AudioFile f (e->engine, juce::File (p)); f.isValid()) sources.push_back ({ juce::File (p), f.getNumChannels(), f.getLength() });
        else lost.add (juce::File (p).getFileName());

    if (! lost.isEmpty()) notImported (lost);
    if (sources.empty()) return;

    TrackMatchPanel::show (ctx, TrackMatch::propose (*e, sources), time, [o = juce::Component::SafePointer<EditView> (this), e, time] (std::vector<TrackMatch::Row> rows)
    {
        if (o == nullptr || o->ctx.edit() != e) return;
        juce::StringArray lost;

        {
            juce::MouseCursor::showWaitCursor();
            const juce::ScopeGuard cursor { [] { juce::MouseCursor::hideWaitCursor(); } };
            for (auto& r : rows)
                if (! r.skip)
                    for (auto& f : r.files)
                    {
                        const auto in = o->takeIn ({ f.file.getFullPathName() }, lost);
                        if (in.isEmpty()) { r.skip = true; break; }
                        f.file = in[0];
                    }

            e->getUndoManager().beginNewTransaction (T ("Importar por el nombre"));
        }

        const auto before = FormatCheck::clipsNow (*e);
        lost.addArray (TrackMatch::apply (*e, rows, time));
        o->rebuildIfNeeded();
        if (! lost.isEmpty()) notImported (lost);
        FormatCheck::afterImport (o->ctx, before);
    });
}

/** Copia en la carpeta de la sesion (como «Copy» al importar en Pro Tools). */
juce::Array<juce::File> EditView::takeIn (const juce::StringArray& files, juce::StringArray& lost)
{
    auto e = ctx.edit();
    auto audioDir = e->editFileRetriever().getParentDirectory().getChildFile ("Audio");
    audioDir.createDirectory();
    juce::Array<juce::File> ready;

    for (auto& path : files)
    {
        juce::File src (path);

        if (! isAudioFile (path))
            continue;

        if (! src.existsAsFile()) { lost.add (src.getFileName()); continue; }

        auto dest = audioDir.getChildFile (src.getFileName());

        if (! src.isAChildOf (audioDir))
        {
            // El mismo nombre y tamano no basta: dos exportaciones de la misma duracion miden igual
            if (dest.existsAsFile() && ! dest.hasIdenticalContentTo (src))
                dest = audioDir.getNonexistentChildFile (src.getFileNameWithoutExtension(), src.getFileExtension(), false);

            if (! dest.existsAsFile() && ! src.copyFileTo (dest)) { dest.deleteFile(); lost.add (src.getFileName()); continue; }
        }
        else
        {
            dest = src;
        }

        if (te::AudioFile (e->engine, dest).isValid())  ready.add (dest);
        else                                            lost.add (src.getFileName());
    }

    return ready;
}

void EditView::importFiles (const juce::StringArray& files, te::AudioTrack* target, double time, Import how)
{
    auto e = ctx.edit();

    if (e == nullptr)
        return;

    e->getUndoManager().beginNewTransaction ("Importar audio");
    const auto before = FormatCheck::clipsNow (*e);
    const juce::ScopeGuard check { [&] { FormatCheck::afterImport (ctx, before); } };

    bool first = true;
    juce::MouseCursor::showWaitCursor();
    const juce::ScopeGuard cursor { [] { juce::MouseCursor::hideWaitCursor(); } };
    juce::StringArray lost;
    const auto ready = takeIn (files, lost);
    if (! lost.isEmpty()) notImported (lost);

    auto channelsOf = [e] (const juce::File& f) { return te::AudioFile (e->engine, f).getNumChannels(); };
    auto failed = [] (const juce::Result& r) { txs::notice (juce::MessageBoxIconType::WarningIcon, T ("Importar audio"), r.getErrorMessage()); };

    // Dos archivos mono soltados en una pista estereo: uno en L y otro en R
    if (how == Import::dropped && ready.size() == 2 && target != nullptr && Routing::isSourceTrack (*target) && TrackHelpers::isStereo (*target)
         && channelsOf (ready[0]) == 1 && channelsOf (ready[1]) == 1)
    {
        if (auto r = ClipFormat::joinFiles (ready[0], ready[1], *target, time); r.failed())
            failed (r);
        else
            showNotice (T ("Unidos en un clip estéreo: L y R"));

        return;
    }

    for (auto& dest : ready)
    {
        te::AudioFile af (e->engine, dest);
        const auto name = dest.getFileNameWithoutExtension();
        const bool stereo = af.getNumChannels() > 1;
        te::AudioTrack* track = how == Import::onTrack || (how == Import::dropped && first) ? target : nullptr;

        // En una pista dada, aunque sea de otro formato. En una nueva, del suyo
        if (track == nullptr || ! Routing::isSourceTrack (*track))
            track = TrackHelpers::addAudioTrack (*e, stereo, name);

        if (track == nullptr)
            continue;

        const auto start = te::TimePosition::fromSeconds (time);
        auto clip = track->insertWaveClip (name, dest,
                                           { { start, start + te::TimeDuration::fromSeconds (af.getLength()) }, {} }, false);

        if (clip != nullptr)
        {
            clip->setAutoCrossfade (true);

            if (ClipFormat::needsMono (*clip, *track))
            {
                if (auto r = ClipFormat::fitTo (*clip, *track); r.failed())
                {
                    clip->removeFromParent();
                    failed (r);
                }
                else
                {
                    showNotice (T ("Convertido a mono. Clic derecho > Canal en mono: L+R, solo L o solo R"));
                }
            }
        }

        first = false;

        if (how == Import::onTrack)
            time += af.getLength();
    }
}

//==============================================================================
//  Rejilla y timecode
//==============================================================================
std::vector<EditView::GridLine> EditView::gridLines (te::Edit& e, double tStart, double tEnd, float minMajorPx) const
{
    std::vector<GridLine> lines;
    const double pps = pixelsPerSecond;

    switch (SessionTc::display (e))
    {
        case SessionTc::Display::bars:
        {
            auto& ts = e.tempoSequence;
            const int firstBar = juce::jmax (0, ts.toBarsAndBeats (te::TimePosition::fromSeconds (tStart)).bars);
            const double barLen = ts.toTime (te::tempo::BarsAndBeats { firstBar + 1 }).inSeconds()
                                - ts.toTime (te::tempo::BarsAndBeats { firstBar }).inSeconds();
            const float barPx = (float) (barLen * pps);
            const int step = barPx < 18.0f ? 8 : barPx < 36.0f ? 4 : barPx < 70.0f ? 2 : 1;

            for (int bar = firstBar; bar < firstBar + 4000; ++bar)
            {
                const double t = ts.toTime (te::tempo::BarsAndBeats { bar }).inSeconds();
                if (t > tEnd) break;
                const bool major = bar % step == 0;
                lines.push_back ({ t, major, major ? juce::String (bar + SessionTc::firstBar (e)) : juce::String() });
            }
            break;
        }

        case SessionTc::Display::timecode:
        {
            // Pasos en cuadros: 1, 2, 5, 10 cuadros; 1, 2, 5, 10, 30 s; 1, 2, 5, 10, 30 min; 1 h
            const auto& r = SessionTc::rate (e);
            const std::int64_t n = r.nominal;
            const std::int64_t steps[] = { 1, 2, 5, 10, n, 2 * n, 5 * n, 10 * n, 30 * n, 60 * n, 120 * n,
                                           300 * n, 600 * n, 1800 * n, 3600 * n };
            const double framePx = tc::frameToSeconds (1, r) * pps;
            std::int64_t major = steps[std::size (steps) - 1], minor = major;

            for (size_t i = 0; i < std::size (steps); ++i)
                if ((double) steps[i] * framePx >= minMajorPx)
                {
                    major = steps[i];
                    minor = major;
                    for (size_t j = i; j-- > 0;)
                        if (major % steps[j] == 0 && (double) steps[j] * framePx >= 8.0) { minor = steps[j]; break; }
                    break;
                }

            const auto first = SessionTc::frameAt (e, tStart);
            for (auto f = first - (first % minor); lines.size() < 4000; f += minor)
            {
                const double t = SessionTc::timelineOf (e, f);
                if (t > tEnd) break;
                if (t < 0.0) continue;
                const bool isMajor = f % major == 0;
                lines.push_back ({ t, isMajor, isMajor ? juce::String (tc::toString (f, r)) : juce::String() });
            }
            break;
        }

        case SessionTc::Display::minSec:
        {
            const double steps[] = { 0.01, 0.05, 0.1, 0.5, 1, 2, 5, 10, 30, 60, 120, 300, 600, 1800, 3600 };
            double major = 3600, minor = 3600;

            for (size_t i = 0; i < std::size (steps); ++i)
                if (steps[i] * pps >= minMajorPx)
                {
                    major = steps[i];
                    minor = i > 0 && steps[i - 1] * pps >= 8.0 ? steps[i - 1] : major;
                    break;
                }

            const auto ratio = juce::roundToInt (major / minor);
            for (auto k = (std::int64_t) std::floor (tStart / minor); lines.size() < 4000; ++k)
            {
                const double t = (double) k * minor;
                if (t > tEnd) break;
                const bool isMajor = ratio <= 1 || k % ratio == 0;
                juce::String label;
                if (isMajor)
                    label = major >= 1.0 ? juce::String::formatted ("%d:%02d", (int) (t / 60.0), (int) std::fmod (t + 1.0e-6, 60.0))
                                         : Fmt::minSec (t);
                lines.push_back ({ t, isMajor, label });
            }
            break;
        }
    }

    return lines;
}

double EditView::snap (te::Edit& e, double t, const juce::ModifierKeys& mods) const
{
    return mods.isCommandDown() ? t : Grid::snap (e, t);
}

//==============================================================================
//  Filas de pista, carpetas y tomas
//==============================================================================
static const juce::Identifier txShowTakes ("txShowTakes");

bool EditView::areTakesShown (const te::AudioTrack& t)      { return (bool) t.state.getProperty (txShowTakes, false); }
void EditView::showTakes (te::AudioTrack& t, bool on)       { t.state.setProperty (txShowTakes, on, nullptr); }

int EditView::rowAt (int y) const
{
    for (int i = 0; i + 1 < rowTops.size(); ++i)
        if (y >= rowTops[i] && y < rowTops[i + 1])
            return i;

    return -1;
}

EditView::Drop EditView::dropAt (int y, te::AudioTrack& dragged) const
{
    if (tracks.isEmpty())
        return {};

    const int row = y < 0 ? 0 : y >= contentHeight() ? tracks.size() - 1 : rowAt (y);
    auto t = tracks[row];
    const double f = (y - rowTop (row)) / (double) juce::jmax (1, rowHeight (row));
    const bool folder = Folders::isFolder (*t) && t != &dragged && ! Folders::isInside (*t, dragged);

    // Sobre una carpeta: la franja central mete la pista dentro
    if (folder && f > 0.25 && f < 0.75)
        return { row, true, false };

    return { row, false, f >= 0.5 };
}

void EditView::dropTrack (te::AudioTrack& dragged, Drop d)
{
    if (! juce::isPositiveAndBelow (d.row, tracks.size()))
        return;

    te::AudioTrack::Ptr target (tracks[d.row]);
    juce::Array<te::AudioTrack::Ptr> set;
    for (auto t : tracksFor (dragged)) set.add (t);
    set = TrackHeader::topLevel (set);

    for (auto& t : set)
        if (Folders::isInside (*target, *t))
            return;         // dentro de una carpeta que tambien se lleva: no hay nada que mover

    dragged.edit.getUndoManager().beginNewTransaction (set.size() > 1 ? T ("Mover pistas") : T ("Mover pista"));
    bool ok = true;

    if (set.size() == 1)
    {
        ok = dropOne (dragged, d);
    }
    else if (d.into && ! set.contains (target))
    {
        for (auto& t : set) ok = Folders::moveInto (*t, target.get()) && ok;
    }
    else
    {
        // El sitio se busca con una pista que no se mueva; la primera va ahi y las demas, detras, en su orden
        auto fixed = [&] (int i) { return std::none_of (set.begin(), set.end(), [&] (auto& t) { return t.get() == tracks[i] || Folders::isInside (*tracks[i], *t); }); };
        const bool openFolder = d.below && ! set.contains (target) && Folders::isFolder (*target) && ! Folders::isCollapsed (*target) && ! Folders::contents (*target).isEmpty();
        const bool outside = d.below && d.row == tracks.size() - 1 && Folders::parentOf (dragged) == nullptr;
        auto parent = openFolder ? target.get() : outside ? nullptr : Folders::parentOf (*target);
        int row = d.below ? d.row : d.row - 1;
        while (row >= 0 && ! fixed (row)) --row;
        te::AudioTrack* after = row >= 0 ? tracks[row] : nullptr;

        for (auto& t : set)
        {
            ok = Folders::move (*t, after, parent) && ok;
            after = t.get();
        }
    }

    if (! ok)
        showNotice (T ("No se puede: haría un bucle de carpetas"));

    rebuildIfNeeded();
}

bool EditView::dropOne (te::AudioTrack& dragged, Drop d)
{
    te::AudioTrack::Ptr target (tracks[d.row]);

    if (d.into)
        return Folders::moveInto (dragged, target.get());

    if (target.get() == &dragged)
        return true;

    if (! d.below)
        return Folders::move (dragged, d.row > 0 ? tracks[d.row - 1] : nullptr, Folders::parentOf (*target));

    if (Folders::isFolder (*target) && ! Folders::isCollapsed (*target) && ! Folders::contents (*target).isEmpty())
        return Folders::move (dragged, target.get(), target.get());         // justo debajo de una carpeta abierta: su primera pista

    return Folders::move (dragged, target.get(), d.row == tracks.size() - 1 && Folders::parentOf (dragged) == nullptr
                                                     ? nullptr : Folders::parentOf (*target));
}

//==============================================================================
//  Mover clips y linea de ganancia
//==============================================================================
void EditView::repairClicks (ClipRepair::Kind kind)
{
    const auto clips = clipsInSelection();

    if (clips.isEmpty())
        return showNotice (T ("Selecciona uno o varios clips"));

    if (auto p = VoiceLevelPanel::active())
        p->finish (false);

    const auto r = selectionBounds();
    ClipRepairPanel::show (ctx, kind, clips, r.start, r.end, [view = juce::Component::SafePointer<EditView> (this)] { if (view != nullptr) view->lanes->repaint(); });
}

void EditView::offlineProcess()
{
    juce::Array<te::AudioClipBase*> clips;

    if (hasTimeSelection() && ! clipsInSelection().isEmpty())
        ctx.edit()->getUndoManager().beginNewTransaction (T ("Separar para procesar"));

    for (auto c : clipsToEdit())
        if (auto a = dynamic_cast<te::AudioClipBase*> (c)) clips.add (a);

    OfflinePanel::show (ctx, clips);        // sin nada elegido, espera a que se elija
}

void EditView::unrepair()
{
    if (auto p = ClipRepairPanel::active())
        p->finish (false);

    juce::Array<te::AudioClipBase*> repaired;

    for (auto c : clipsInSelection())
        if (ClipRepair::originalOf (*c) != juce::File())
            repaired.add (c);

    if (repaired.isEmpty())
        return showNotice (T ("Lo seleccionado no tiene reparaciones"));

    ctx.edit()->getUndoManager().beginNewTransaction (T ("Volver al audio sin reparar"));

    for (auto c : repaired)
        if (auto r = ClipRepair::revert (*c); r.failed())
            showNotice (r.getErrorMessage());

    lanes->repaint();
}

void EditView::levelVoice()
{
    const auto clips = clipsInSelection();

    if (clips.isEmpty())
        return showNotice (T ("Selecciona uno o varios clips de voz"));

    if (auto p = ClipRepairPanel::active())
        p->finish (false);

    // La linea a la vista: es donde se ve lo que hace, y donde se retoca despues
    if (! gainTool.on)
        toggleGainLine();

    const auto r = selectionBounds();
    VoiceLevelPanel::show (ctx, clips, r.start, r.end, [view = juce::Component::SafePointer<EditView> (this)] { if (view != nullptr) view->lanes->repaint(); });
}

void EditView::setMonoChannel (ClipFormat::Mono m)
{
    auto e = ctx.edit();

    if (e == nullptr)
        return;

    e->getUndoManager().beginNewTransaction (T ("Canal en mono"));
    juce::MouseCursor::showWaitCursor();
    const auto r = ClipFormat::setMono (ClipOps::movable (ctx.selection()), m);
    juce::MouseCursor::hideWaitCursor();

    if (r.failed())
        txs::notice (juce::MessageBoxIconType::WarningIcon, T ("Canal en mono"), r.getErrorMessage());

    lanes->repaint();
}

void EditView::showNotice (const juce::String& text)
{
    notice = text;
    noticeUntil = juce::Time::getMillisecondCounter() + 1800;
    repaint();
}

void EditView::moveClipsTo (Place p)
{
    auto e = ctx.edit();

    if (e == nullptr)
        return;

    const double cursor = e->getTransport().getPosition().inSeconds();

    if (p == Place::end)
    {
        double t = ClipOps::sessionEnd (*e, ClipOps::movable (ctx.selection()));
        const auto moving = video->selected();

        // Solo video: detras del ultimo clip de video, que es lo que se espera al poner versiones seguidas
        if (! moving.isEmpty() && getSelectedClips().isEmpty())
        {
            t = 0.0;
            for (auto& c : Video::clips (*e)) if (! moving.contains (c)) t = juce::jmax (t, c.end());
        }

        return moveClipsTo (t);
    }

    const auto b = selectionBounds();
    moveClipsTo (p == Place::cursor ? cursor : p == Place::endAtCursor ? cursor - (b.end - b.start) : 0.0);
}

void EditView::moveBlockTo (te::Edit& e, const ClipOps::Clips& clips, double time)
{
    juce::ignoreUnused (e);
    const bool withVideo = video->hasSelection();
    const double first = clips.isEmpty() ? video->selectionStart() : withVideo ? juce::jmin (ClipOps::startOf (clips), video->selectionStart()) : ClipOps::startOf (clips);
    const double delta = juce::jmax (0.0, time) - first;
    video->beginCarry();
    ClipOps::moveTo (clips, ClipOps::startOf (clips) + delta);
    video->carryBy (delta);
}

void EditView::moveClipsTo (double time)
{
    auto e = ctx.edit();

    if (e == nullptr)
        return;

    if (allInSelection().isEmpty() && videoInSelection().isEmpty())
        return showNotice (T ("Selecciona antes un tramo o uno o varios clips"));

    // Con un tramo, lo que se alinea es el tramo, aunque empiece o acabe en vacio
    const bool isRange = hasTimeSelection();
    const double rangeStart = range.start;
    e->getUndoManager().beginNewTransaction (T ("Mover clips"));
    const auto clips = clipsToEdit();
    Automation::ClipMove carried (clips);
    moveBlockTo (*e, clips, time + (isRange ? selectionBounds().start - rangeStart : 0.0));
    carried.apply();

    // Que se vea donde han ido
    const double start = selectionBounds().start, visible = lanes->getWidth() / pixelsPerSecond;

    if (start < viewStart || start > viewStart + visible * 0.95)
    {
        viewStart = juce::jmax (0.0, start - visible * 0.1);
        updateScrollBars();
    }

    lanes->repaint();
}

void EditView::nudgeClips (int steps)
{
    auto e = ctx.edit();

    if (e == nullptr)
        return;

    if (allInSelection().isEmpty() && ! video->hasSelection())
        return showNotice (T ("Selecciona antes un tramo o uno o varios clips"));

    e->getUndoManager().beginNewTransaction (T ("Desplazar clips"));
    const auto clips = clipsToEdit();
    Automation::ClipMove carried (clips);
    const double from = clips.isEmpty() ? video->selectionStart() : ClipOps::startOf (clips);
    const double first = video->hasSelection() ? juce::jmin (from, video->selectionStart()) : from;
    moveBlockTo (*e, clips, first + Grid::step (*e, from, Grid::nudgeUnit (*e), steps) - from);
    carried.apply();
    lanes->repaint();
}

void EditView::toggleGainLine()
{
    gainTool.on = ! gainTool.on;
    toolbar.refresh();
    lanes->repaint();
}

void EditView::spotSelection()
{
    auto e = ctx.edit();
    if (e == nullptr) return;

    auto clips = getSelectedClips();
    if (clips.isEmpty() && ! video->hasSelection())
    {
        txs::notice (juce::MessageBoxIconType::InfoIcon, T ("Colocar en TC"),
            T ("Selecciona primero un clip (clic sobre él)."));
        return;
    }

    // Referencia: el primer clip (inicio) o el que acaba más tarde (final). Varios clips se mueven juntos.
    clearTimeSelection();
    const auto bounds = selectionBounds();
    const double first = bounds.start, last = bounds.end;
    const int count = clips.size() + video->selected().size();

    auto* w = new juce::AlertWindow (T ("Colocar en TC"),
                                     count == 1 ? T ("Escribe el TC donde quieres el clip (") + T (SessionTc::rate (*e).name) + ")."
                                                       : T ("Escribe el TC. Los ") + juce::String (count)
                                                         + T (" clips seleccionados se mueven juntos."),
                                     juce::MessageBoxIconType::NoIcon);
    w->addTextEditor ("tc", SessionTc::format (*e, first), "TC");
    w->addComboBox ("ref", { T ("Inicio del clip en ese TC"), T ("Final del clip en ese TC") }, T ("Qué se coloca"));
    w->addButton (T ("Colocar"), 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton (T ("Cancelar"), 0, juce::KeyPress (juce::KeyPress::escapeKey));
    w->setLookAndFeel (&ctx.lnf);

    if (auto ed = w->getTextEditor ("tc"))
    {
        ed->setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 18.0f, juce::Font::plain));
        ed->setJustification (juce::Justification::centred);
        ed->selectAll();
    }

    juce::Array<te::AudioClipBase::Ptr> keep;
    for (auto c : clips) keep.add (c);

    w->enterModalState (true, juce::ModalCallbackFunction::create ([this, w, keep, first, last, withVideo = video->hasSelection()] (int result)
    {
        auto ed = ctx.edit();
        if (result != 1 || ed == nullptr) return;

        const bool atEnd = w->getComboBoxComponent ("ref")->getSelectedItemIndex() == 1;
        juce::String error;
        auto t = SessionTc::parse (*ed, w->getTextEditorContents ("tc"), error);

        if (! t)
        {
            txs::notice (juce::MessageBoxIconType::WarningIcon, T ("Colocar en TC"), error);
            return;
        }

        const double delta = *t - (atEnd ? last : first);

        if (first + delta < -1.0e-9)
            {
                txs::notice (juce::MessageBoxIconType::WarningIcon, T ("Colocar en TC"),
                    T ("El clip empezaría antes del inicio de la sesión (") + SessionTc::startText (*ed) + T ("). No se ha movido."));
                return;
            }

        ed->getUndoManager().beginNewTransaction (T ("Colocar en TC"));
        ClipOps::Clips moving;
        for (auto& c : keep) moving.add (c.get());
        Automation::ClipMove carried (moving);      // tambien su automatizacion

        for (auto& c : keep)
            c->setStart (c->getPosition().getStart() + te::TimeDuration::fromSeconds (delta), false, true);

        if (withVideo)
        {
            video->beginCarry();
            video->carryBy (delta);
        }

        carried.apply();

        lanes->repaint();
    }), true);
}

void EditView::spotSelectionToOrigin()
{
    auto e = ctx.edit();
    if (e == nullptr) return;

    juce::StringArray problems;
    bool began = false;
    Automation::ClipMove carried (ClipOps::movable (ctx.selection()));

    for (auto c : getSelectedClips())
    {
        const auto origin = SessionTc::fileOriginSeconds (c->getOriginalFile());

        if (! origin)
        {
            problems.add (c->getName() + T (": el archivo no tiene TC de origen."));
            continue;
        }

        // El inicio del clip corresponde al punto del archivo en el que empieza (si está recortado)
        const auto& r = SessionTc::rate (*e);
        const auto frame = tc::nearestFrame (*origin + c->getPosition().getOffset().inSeconds(), r);
        const double t = SessionTc::timelineOf (*e, frame);

        if (t < -1.0e-9)
        {
            problems.add (c->getName() + T (": su TC (") + juce::String (tc::toString (frame, r))
                          + T (") es anterior al inicio de la sesión (") + SessionTc::startText (*e) + ").");
            continue;
        }

        if (! began)
        {
            e->getUndoManager().beginNewTransaction (T ("Colocar en TC de origen"));
            began = true;
        }

        c->setStart (te::TimePosition::fromSeconds (t), false, true);
    }

    carried.apply();
    lanes->repaint();

    if (! problems.isEmpty())
        txs::notice (juce::MessageBoxIconType::WarningIcon, T ("Colocar en TC de origen"),
                                                problems.joinIntoString ("\n"));
}

//==============================================================================
//  Ciclo a la seleccion y marcadores
//==============================================================================
void EditView::loopToSelection()
{
    auto e = ctx.edit();
    if (e == nullptr) return;

    if (getSelectedClips().isEmpty() && ! hasTimeSelection() && ! video->hasSelection())
    {
        txs::notice (juce::MessageBoxIconType::InfoIcon, T ("Ciclo a la selección"),
            T ("Selecciona un tramo o uno o varios clips (Mayús o Ctrl + clic para añadir más)."));
        return;
    }

    const auto b = selectionBounds();
    const auto start = te::TimePosition::fromSeconds (b.start), end = te::TimePosition::fromSeconds (b.end);

    // Exactamente los bordes de los clips (sin redondear a cuadros ni a la rejilla)
    auto& tr = e->getTransport();
    tr.setLoopRange ({ start, end });
    Recorder::setLoop (*e, true);
    tr.setPosition (start);
    ruler->repaint();
    lanes->repaint();
}

void EditView::addMarkerAtCursor()
{
    auto e = ctx.edit();
    if (e == nullptr) return;

    e->getUndoManager().beginNewTransaction (T ("Nuevo marcador"));
    Markers::add (*e, e->getTransport().getPosition().inSeconds());
    ruler->repaint();
    lanes->repaint();
}

void EditView::addCycleMarker()
{
    auto e = ctx.edit();
    if (e == nullptr) return;

    auto b = selectionBounds();

    if (b.end <= b.start + 1.0e-6)
    {
        const auto loop = e->getTransport().getLoopRange();
        b = { loop.getStart().inSeconds(), loop.getEnd().inSeconds() };
    }

    if (b.end <= b.start + 1.0e-6)
        return showNotice (T ("Selecciona antes un tramo o clips, o marca la zona de ciclo"));

    // Con un solo clip seleccionado, el marcador toma su nombre
    const auto clips = getSelectedClips();
    e->getUndoManager().beginNewTransaction (T ("Nuevo marcador de ciclo"));

    if (auto m = Markers::addCycle (*e, b.start, b.end, ! hasTimeSelection() && clips.size() == 1 ? clips.getFirst()->getName() : juce::String()))
        showNotice (T ("Marcador de ciclo: ") + m->getName());

    ruler->repaint();
    lanes->repaint();
}

void EditView::editMarker (te::MarkerClip& mk)
{
    txs::editMarker (ctx, mk, [safe = juce::Component::SafePointer<EditView> (this)]
    {
        if (safe != nullptr)
        {
            safe->ruler->repaint();
            safe->lanes->repaint();
        }
    });
}

void EditView::showMarkerMenu (te::MarkerClip& mk)
{
    using P = Markers::Ptr;
    const bool cycle = Markers::isCycle (mk);
    juce::PopupMenu menu;
    const auto how = SessionTc::display (mk.edit);
    menu.addSectionHeader (mk.getName() + "   " + SessionTc::formatAs (mk.edit, Markers::timeOf (mk), how)
                             + (cycle ? " - " + SessionTc::formatAs (mk.edit, Markers::endOf (mk), how) : juce::String()));
    menu.addItem (T ("Editar… (nombre, TC y anotación)"), [this, m = P (&mk)] { editMarker (*m); });
    menu.addItem (T ("Ir al marcador"), [m = P (&mk)] { m->edit.getTransport().setPosition (m->getPosition().getStart()); });
    menu.addSubMenu ("Color", TrackColours::markerMenu ({ &mk }, [this] { ruler->repaint(); lanes->repaint(); }, ruler.get()));

    if (cycle)
    {
        menu.addItem (T ("Reproducirlo en ciclo"), [this, m = P (&mk)]
        {
            Markers::goTo (*m);
            Recorder::setLoop (m->edit, true);
            ruler->repaint();
        });
        menu.addItem (T ("Seleccionar ese tramo"), [this, m = P (&mk)]
        {
            setTimeSelection (Markers::timeOf (*m), Markers::endOf (*m));
            lanes->repaint();
        });
        menu.addItem (T ("Exportar…"), [this, m = P (&mk)] { Dialogs::showExportCycle (ctx, *m); });
        menu.addSeparator();
        menu.addItem (T ("Copiar la pieza completa"), [this, m = P (&mk)] { copyPiece (m.get()); });
        menu.addItem (T ("Duplicar la pieza más adelante"), [this, m = P (&mk)] { duplicatePiece (m.get()); });
        menu.addItem (T ("Pegar la pieza en el cursor"), copiedPiece.isValid() && copiedFrom == ctx.studio.getSessionFile(), false, [this] { pastePiece(); });
    }

    menu.addSeparator();
    menu.addItem (T ("Eliminar marcador"), [this, m = P (&mk)]
    {
        m->edit.getUndoManager().beginNewTransaction (T ("Eliminar marcador"));
        Markers::remove (*m);
        ruler->repaint();
        lanes->repaint();
    });
    menu.showMenuAsync ({});
}

//==============================================================================
//  Normalizar
//==============================================================================
void EditView::normaliseSelection()
{
    auto e = ctx.edit();

    if (e == nullptr)
        return;

    juce::Array<te::AudioClipBase::Ptr> clips;

    for (auto c : getSelectedClips())
        clips.add (c);

    if (clips.isEmpty())
    {
        txs::notice (juce::MessageBoxIconType::InfoIcon, T ("Normalizar"),
                                                T ("Selecciona uno o varios clips."));
        return;
    }

    auto& props = ctx.studio.getEngine().getPropertyStorage().getPropertiesFile();
    const auto last = Normalize::load (props);

    auto* w = new juce::AlertWindow (T ("Normalizar"),
                                     T ("Ajusta la ganancia de cada clip seleccionado para que su medida llegue al objetivo. "
                                        "El archivo de audio no cambia."),
                                     juce::MessageBoxIconType::NoIcon);
    const juce::StringArray modes { Normalize::nameOf (Normalize::Mode::peak) + " (dBFS)",
                                    "RMS (dBFS)",
                                    Normalize::nameOf (Normalize::Mode::lufs) };
    w->addComboBox ("mode", modes, T ("Tipo"));
    juce::StringArray usual { T ("Elegir uno habitual…") };
    for (auto& l : Templates::loudness()) usual.add (Templates::loudnessText (l));
    w->addComboBox ("usual", usual, T ("Objetivos de sonoridad"));
    HelpCatalog::tag (*w->getComboBoxComponent ("usual"), "export.loudness");
    w->addTextEditor ("target", juce::String (last.target, 1), T ("Objetivo"));
    w->addComboBox ("mono", { T ("Como el archivo, igual que Nuendo (BS.1770)"), T ("Como suenan en la mezcla (+3 dB)") }, T ("LUFS de los clips mono"));
    w->getComboBoxComponent ("mono")->setSelectedItemIndex (Normalize::monoAsInMix ? 1 : 0, juce::dontSendNotification);
    w->getComboBoxComponent ("mono")->setEnabled (last.mode == Normalize::Mode::lufs);
    HelpCatalog::tag (*w->getComboBoxComponent ("mono"), "edit.monoLoudness");
    auto* box = w->getComboBoxComponent ("mode");
    box->setSelectedItemIndex ((int) last.mode, juce::dontSendNotification);
    box->onChange = [w, box]
    {
        // Al cambiar de tipo se propone su objetivo habitual
        const auto m = (Normalize::Mode) box->getSelectedItemIndex();
        w->getTextEditor ("target")->setText (juce::String (Normalize::defaultTarget (m), 1));
        w->getComboBoxComponent ("mono")->setEnabled (m == Normalize::Mode::lufs);
    };
    w->getComboBoxComponent ("usual")->onChange = [w, box]
    {
        if (const int i = w->getComboBoxComponent ("usual")->getSelectedItemIndex(); i > 0)
        {
            box->setSelectedItemIndex ((int) Normalize::Mode::lufs, juce::dontSendNotification);
            w->getComboBoxComponent ("mono")->setEnabled (true);
            w->getTextEditor ("target")->setText (juce::String (Templates::loudness()[(size_t) i - 1].lufs, 1));
        }
    };
    w->addButton (T ("Normalizar"), 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton (T ("Cancelar"), 0, juce::KeyPress (juce::KeyPress::escapeKey));

    w->enterModalState (true, juce::ModalCallbackFunction::create ([this, w, clips, &props] (int result)
    {
        if (result != 1)
            return;

        Normalize::Settings s;
        s.mode = (Normalize::Mode) w->getComboBoxComponent ("mode")->getSelectedItemIndex();
        const auto text = w->getTextEditor ("target")->getText().trim().replaceCharacter (',', '.');
        s.target = text.getFloatValue();

        if (text.isEmpty() || ! text.containsAnyOf ("0123456789") || s.target > 0.0f || s.target < -60.0f)
        {
            txs::notice (juce::MessageBoxIconType::WarningIcon, T ("Normalizar"),
                                                    T ("El objetivo debe estar entre -60 y 0."));
            return;
        }

        Normalize::save (props, s);
        Normalize::saveMono (props, w->getComboBoxComponent ("mono")->getSelectedItemIndex() == 1);
        auto ed = ctx.edit();

        if (ed == nullptr)
            return;

        ed->getUndoManager().beginNewTransaction ("Normalizar");
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        int silent = 0, overs = 0;

        for (auto c : clips)
        {
            std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (c->getAudioFile().getFile()));

            if (reader == nullptr)
                continue;

            auto pos = c->getPosition();
            const auto start = (juce::int64) (pos.getOffset().inSeconds() * c->getSpeedRatio() * reader->sampleRate);
            const auto num = (juce::int64) (pos.getLength().inSeconds() * c->getSpeedRatio() * reader->sampleRate);
            auto m = Normalize::measure (*reader, start, num);
            auto gain = m ? Normalize::gainFor (*m, s) : std::nullopt;

            if (! gain)
            {
                ++silent;
                continue;
            }

            c->setGainDB (*gain);

            if (m->peakDb + *gain > 0.0f)
                ++overs;
        }

        juce::String note;

        if (overs > 0)
            note << juce::String (overs) << (overs == 1 ? T (" clip supera") : T (" clips superan"))
                 << T (" 0 dBFS de pico con esa ganancia: puede saturar. Baja el objetivo o usa un limitador.\n");

        if (silent > 0)
            note << juce::String (silent) << (silent == 1 ? T (" clip no se ha cambiado") : T (" clips no se han cambiado"))
                 << (s.mode == Normalize::Mode::lufs ? T (": silencio o demasiado corto para medir la sonoridad (menos de 0,4 s).")
                                                     : T (": silencio."));

        if (note.isNotEmpty())
            txs::notice (juce::MessageBoxIconType::WarningIcon, T ("Normalizar"), note.trim());
    }), true);
}

//==============================================================================
//  Desplazamiento de la vista
//==============================================================================
void EditView::setScrollMode (ScrollMode m)
{
    scrollMode = m;
    notice = m == ScrollMode::continuous ? T ("Desplazamiento: cursor estacionario")
           : m == ScrollMode::none ? T ("Desplazamiento: ninguno") : T ("Desplazamiento: pasar página");
    noticeUntil = juce::Time::getMillisecondCounter() + 1600;
    repaint();
    ctx.studio.getEngine().getPropertyStorage().getPropertiesFile()
        .setValue ("txScrollMode", m == ScrollMode::continuous ? "continuous" : m == ScrollMode::none ? "none" : "page");
}

void EditView::cycleScrollMode()
{
    setScrollMode (scrollMode == ScrollMode::page ? ScrollMode::continuous
                 : scrollMode == ScrollMode::continuous ? ScrollMode::none : ScrollMode::page);
}

void EditView::revealCursor()
{
    auto e = ctx.edit();

    if (e == nullptr || lanes->getWidth() <= 0)
        return;

    const double pos = e->getTransport().getPosition().inSeconds();
    const double visible = lanes->getWidth() / pixelsPerSecond;

    if (pos >= viewStart && pos <= viewStart + visible * 0.98)
        return;

    // Pasar pagina deja el cursor cerca del borde izquierdo; los demas modos, en el centro
    viewStart = juce::jmax (0.0, pos - visible * (scrollMode == ScrollMode::page ? 0.1 : 0.5));
    updateScrollBars();
    resized();
}

void EditView::paintOverChildren (juce::Graphics& g)
{
    // Donde caera el audio que se arrastra desde el navegador (sin pista debajo: en una nueva)
    if (drop.start >= 0.0)
    {
        const bool there = juce::isPositiveAndBelow (drop.row, tracks.size());
        const int top = lanes->getY() + (there ? rowTop (drop.row) : contentHeight()) - scrollY, h = there ? rowHeight (drop.row) : 60;
        const auto r = juce::Rectangle<float>::leftTopRightBottom ((float) lanes->getX() + timeToX (drop.start), (float) top + 2.0f, (float) lanes->getX() + timeToX (drop.start + drop.length), (float) (top + h - 2));
        const juce::Graphics::ScopedSaveState s (g);
        g.reduceClipRegion (lanes->getBounds());
        g.setColour (txui::accent.withAlpha (0.3f));
        g.fillRect (r);
        g.setColour (txui::accent);
        g.drawRect (r, 1.5f);
    }
    // Donde caera la pista que se arrastra
    else if (juce::isPositiveAndBelow (drop.row, tracks.size()))
    {
        const auto area = headerHolder.getBounds();
        const int top = area.getY() + rowTop (drop.row) - scrollY, h = rowHeight (drop.row);
        g.setColour (txui::accent);

        if (drop.into)
            g.drawRect (area.getX(), top, area.getWidth(), h, 3);
        else if (const int y = drop.below ? top + h : top; y >= area.getY() - 2 && y <= area.getBottom())
            g.fillRect (area.getX(), y - 2, lanes->getRight() - area.getX(), 3);
    }

    if (notice.isEmpty() || juce::Time::getMillisecondCounter() > noticeUntil)
        return;

    auto r = lanes->getBounds().removeFromTop (60).withSizeKeepingCentre (340, 34).translated (0, 16);
    g.setColour (juce::Colour (0xe0181b20));
    g.fillRoundedRectangle (r.toFloat(), 6.0f);
    g.setColour (txui::accent);
    g.drawRoundedRectangle (r.toFloat(), 6.0f, 1.0f);
    g.setColour (txui::text);
    g.setFont (juce::FontOptions (14.0f, juce::Font::bold));
    g.drawText (notice, r, juce::Justification::centred);
}

} // namespace txs
