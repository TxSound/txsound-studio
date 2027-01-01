#include "engine/Listen.h"
#include "engine/Reference.h"
#include "ReferenceSelector.h"
#include "MixerView.h"
#include "PanText.h"
#include "engine/ListenOnly.h"
#include "Notice.h"
#include "PluginCatalog.h"
#include "InstrumentPanel.h"
#include "InputMonitorButton.h"
#include "PluginHosting.h"
#include "engine/PluginTypes.h"
#include "engine/Basics.h"
#include "LevelMeter.h"
#include "MeterStyle.h"
#include "TrackActions.h"
#include "engine/TrackTools.h"
#include "engine/TrackHelpers.h"
#include "engine/MeterTapPlugin.h"
#include "TrackLevel.h"
#include "CommentBox.h"
#include "GroupsUi.h"
#include "engine/Monitor.h"
#include "engine/TrackGain.h"
#include "MonitorControls.h"
#include "engine/PluginShelf.h"
#include "engine/Templates.h"
#include "engine/Routing.h"
#include "engine/Stems.h"
#include "engine/Folders.h"
#include "AutoLanes.h"
#include "KeyMenu.h"
#include "SoloButton.h"
#include "TrackColours.h"

namespace txs
{

namespace
{
    constexpr int defaultStripWidth = 100, minStripWidth = 84, maxStripWidth = 240, masterWidth = 168, monitorWidth = 148;
    constexpr int minFader = 160;       // alto que se guarda para el fader en ventanas bajas
    const juce::Identifier txStripWidth ("txMixerWidth");

    //==========================================================================
    /** Aspecto de fader de mesa: escala en dB a la izquierda, ranura y tapa con raya central. */
    struct FaderLookAndFeel : public juce::LookAndFeel_V4
    {
        static constexpr int capH = 46, capW = 24, scaleW = 22;

        juce::Slider::SliderLayout getSliderLayout (juce::Slider& s) override
        {
            juce::Slider::SliderLayout l;
            l.sliderBounds = s.getLocalBounds().reduced (0, capH / 2 + 1);
            return l;
        }

        int getSliderThumbRadius (juce::Slider&) override  { return capH / 2; }

        void drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float sliderPos,
                               float, float, juce::Slider::SliderStyle, juce::Slider& s) override
        {
            const float top = (float) y, bottom = (float) (y + h);
            const float cx = (float) x + (float) scaleW + ((float) w - (float) scaleW) * 0.5f;

            // Escala
            g.setFont (juce::FontOptions (9.5f));

            float lastY = -100.0f;

            for (double db : { 12.0, 6.0, 0.0, -6.0, -12.0, -24.0, -48.0, -60.0 })
            {
                if (db > s.getMaximum() + 0.01)
                    continue;                   // el de escucha acaba en +6

                const float ty = bottom - (bottom - top) * (float) s.valueToProportionOfLength (db);
                const bool zero = db == 0.0;
                const float zeroY = bottom - (bottom - top) * (float) s.valueToProportionOfLength (0.0);

                if (! zero && (ty - lastY < 10.0f || std::abs (ty - zeroY) < 10.0f))
                    continue;                   // fader muy corto: antes que pisarse, se saltan (el cero, nunca)

                lastY = ty;
                g.setColour (zero ? txui::accent : txui::dim.withAlpha (0.8f));
                g.drawText (db <= -59.9 ? T ("-∞") : juce::String ((int) db),
                            juce::Rectangle<float> ((float) x, ty - 6.0f, (float) scaleW - 6.0f, 12.0f),
                            juce::Justification::centredRight, false);
                g.drawHorizontalLine ((int) ty, (float) x + (float) scaleW - 4.0f, cx - (float) capW * 0.5f);

                if (w > 90)
                    g.drawHorizontalLine ((int) ty, cx + (float) capW * 0.5f, (float) x + (float) w);
            }

            // Ranura
            g.setColour (juce::Colour (0xff050607));
            g.fillRoundedRectangle (cx - 2.5f, top, 5.0f, bottom - top, 2.0f);
            g.setColour (juce::Colours::white.withAlpha (0.10f));
            g.drawRoundedRectangle (cx - 2.5f, top, 5.0f, bottom - top, 2.0f, 1.0f);

            // Tapa
            auto cap = juce::Rectangle<float> ((float) capW, (float) capH).withCentre ({ cx, sliderPos });
            juce::ColourGradient grad (juce::Colour (0xff5b6470), cap.getTopLeft(),
                                       juce::Colour (0xff2c3138), cap.getBottomLeft(), false);
            g.setGradientFill (grad);
            g.fillRoundedRectangle (cap, 3.0f);
            g.setColour (juce::Colours::black.withAlpha (0.7f));
            g.drawRoundedRectangle (cap, 3.0f, 1.0f);

            g.setColour (juce::Colours::black.withAlpha (0.45f));

            for (float dy = 6.0f; dy < (float) capH * 0.5f - 4.0f; dy += 4.0f)
            {
                g.drawHorizontalLine ((int) (sliderPos - dy), cap.getX() + 3.0f, cap.getRight() - 3.0f);
                g.drawHorizontalLine ((int) (sliderPos + dy), cap.getX() + 3.0f, cap.getRight() - 3.0f);
            }

            g.setColour (s.isMouseOverOrDragging() ? txui::accent : juce::Colours::white);
            g.fillRect (cap.getX() + 2.0f, sliderPos - 1.0f, cap.getWidth() - 4.0f, 2.0f);
        }
    };

    FaderLookAndFeel& faderLnF()  { static FaderLookAndFeel l; return l; }

    /** Fader en dB (-inf .. +12) con la escala habitual de mesa. */
    struct DbFader : public juce::Slider
    {
        DbFader() : juce::Slider (juce::Slider::LinearVertical, juce::Slider::NoTextBox)
        {
            setLookAndFeel (&faderLnF());
            setRange (-60.0, 12.0, 0.1);
            setSkewFactorFromMidPoint (-12.0);
            setDoubleClickReturnValue (true, 0.0);
            setWantsKeyboardFocus (false);
        }

        /** En una pista enlazada, Alt la mueve a ella sola; en las demas, Alt + clic la pone a 0 dB, como siempre. */
        std::function<bool()> altIsAlone;

        void mouseDown (const juce::MouseEvent& m) override
        {
            const bool alone = altIsAlone && altIsAlone();
            setDoubleClickReturnValue (true, 0.0, alone ? juce::ModifierKeys() : juce::ModifierKeys (juce::ModifierKeys::altModifier));
            setVelocityModeParameters (1.0, 1, 0.0, true, alone ? juce::ModifierKeys::commandModifier : juce::ModifierKeys::ctrlAltCommandModifiers);
            juce::Slider::mouseDown (m);
        }

        ~DbFader() override  { setLookAndFeel (nullptr); }

        juce::String getTextFromValue (double v) override  { return v <= -59.9 ? T ("-∞") : Fmt::db ((float) v); }
    };

    //==========================================================================
    /** Panorama: una barra de todo el ancho del canal, con el valor dentro. Se arrastra a los lados; con Ctrl, mas fino. */
    struct PanBar : public juce::Slider
    {
        PanBar() : juce::Slider (juce::Slider::LinearHorizontal, juce::Slider::NoTextBox)
        {
            setRange (-1.0, 1.0, 0.01);
            setDoubleClickReturnValue (true, 0.0);          // solo por su Alt + clic: el doble clic es para escribir
            setSliderSnapsToMousePosition (false);
            setWantsKeyboardFocus (false);
        }

        void resized() override
        {
            juce::Slider::resized();
            setMouseDragSensitivity (juce::jmax (1, getWidth() - 2));       // la barra sigue al raton, pixel a pixel
        }

        static juce::String text (double v)     { return PanText::write (v); }

        void mouseDoubleClick (const juce::MouseEvent&) override    { if (isEnabled()) type(); }

        /** Escribir la cifra en la misma barra. Intro o salir la ponen; Esc la deja como estaba. */
        void type()
        {
            editor = std::make_unique<juce::TextEditor>();
            editor->setName ("panorama");
            editor->setJustification (juce::Justification::centred);
            editor->setText (text (getValue()), false);
            editor->setSelectAllWhenFocused (true);
            editor->setBounds (getLocalBounds());
            editor->onReturnKey = editor->onFocusLost = [this] { finish (true); };
            editor->onEscapeKey = [this] { finish (false); };
            addAndMakeVisible (*editor);
            editor->grabKeyboardFocus();
            editor->selectAll();
        }

        void finish (bool keep)
        {
            const auto old = std::shared_ptr<juce::TextEditor> (std::move (editor));
            if (old == nullptr) return;
            old->onReturnKey = old->onFocusLost = old->onEscapeKey = nullptr;
            if (const auto v = PanText::read (old->getText()); keep && v)
            {
                if (onDragStart) onDragStart();
                setValue (*v, juce::sendNotificationSync);
                if (onDragEnd) onDragEnd();
            }
            old->setVisible (false);
            juce::MessageManager::callAsync ([old] {});         // se esta dentro de su aviso: se borra despues
            repaint();
        }

        std::unique_ptr<juce::TextEditor> editor;

        void paint (juce::Graphics& g) override
        {
            const auto r = getLocalBounds().toFloat().reduced (1.0f);
            const float centre = r.getCentreX(), at = r.getX() + r.getWidth() * (float) (getValue() + 1.0) * 0.5f;
            const bool lit = isMouseOverOrDragging();
            g.setColour (juce::Colour (0xff07090b));
            g.fillRoundedRectangle (r, 4.0f);

            juce::Path shape;
            shape.addRoundedRectangle (r, 4.0f);
            juce::Graphics::ScopedSaveState save (g);
            g.reduceClipRegion (shape);
            g.setColour (txui::accent.withAlpha (lit ? 0.60f : 0.45f));
            g.fillRect (juce::Rectangle<float>::leftTopRightBottom (juce::jmin (centre, at), r.getY(), juce::jmax (centre, at), r.getBottom()));
            g.setColour (juce::Colours::white.withAlpha (0.25f));
            g.fillRect (centre - 0.5f, r.getY(), 1.0f, r.getHeight());
            g.setColour (lit ? juce::Colours::white : txui::accent.brighter (0.4f));
            g.fillRect (juce::jlimit (r.getX(), r.getRight() - 3.0f, at - 1.5f), r.getY(), 3.0f, r.getHeight());
            g.setColour (txui::border.brighter (lit ? 0.4f : 0.1f));
            g.drawRoundedRectangle (r, 4.0f, 1.0f);

            // La cifra, en la mitad que queda libre; en el centro, encima
            const double v = getValue();
            auto t = std::abs (v) < 0.005 ? r : v < 0 ? r.withLeft (centre) : r.withRight (centre);
            g.setFont (juce::FontOptions (12.5f, juce::Font::bold));
            if (std::abs (v) < 0.005) { g.setColour (juce::Colour (0xff07090b)); g.fillRect (t.withSizeKeepingCentre (18.0f, t.getHeight() - 4.0f)); }
            g.setColour (txui::text);
            g.drawText (text (v), t, juce::Justification::centred, false);
        }

        void mouseEnter (const juce::MouseEvent& e) override    { juce::Slider::mouseEnter (e); repaint(); }
        void mouseExit (const juce::MouseEvent& e) override     { juce::Slider::mouseExit (e); repaint(); }
    };

    /** Avisa a la automatizacion de que se toca un parametro y de que se suelta. */
    template <typename GetParam>
    void addTouch (juce::Slider& s, GetParam get)
    {
        auto held = std::make_shared<te::AutomatableParameter::Ptr>();      // si se cambia de sesion a medias, se suelta el mismo
        s.onDragStart = [held, get] { if ((*held = get()) != nullptr) (*held)->parameterChangeGestureBegin(); };
        s.onDragEnd = [held] { if (auto p = std::exchange (*held, nullptr)) p->parameterChangeGestureEnd(); };
    }

    float faderToDb (double v)     { return v <= -59.9 ? -100.0f : (float) v; }
    double dbToFader (float db)    { return db <= -59.9f ? -60.0 : (double) db; }

    //==========================================================================
    /** Una ranura de insert (A..E). */
    static const juce::String insertDrag ("txInsert:");

    struct InsertSlot : public juce::TextButton,
                        public juce::DragAndDropTarget
    {
        InsertSlot (AppContext& c, int i, bool master) : ctx (c), index (i), isMaster (master)
        {
            setWantsKeyboardFocus (false);
            HelpCatalog::tag (*this, "mix.insert");
        }

        void update (te::PluginList& l, te::Plugin* p)
        {
            list = &l;
            plugin = p;
            const juce::String letter = juce::String::charToString ((juce::juce_wchar) ('A' + index));

            if (p == nullptr)
            {
                setButtonText (letter + "  +");
                setColour (juce::TextButton::textColourOffId, txui::dim.withAlpha (0.6f));
            }
            else
            {
                auto key = Sidechain::source (*p);
                setButtonText (letter + "  " + p->getName() + (key != nullptr ? T (" ◂") : juce::String()));
                setTooltip (key != nullptr ? T ("Llave: ") + key->getName() : juce::String());
                setColour (juce::TextButton::textColourOffId, p->isEnabled() ? txui::text : txui::dim.withAlpha (0.5f));

                if (isMaster && ! isMonitor && ListenOnly::is (*p))
                {
                    setButtonText (letter + T ("  ESCUCHA · ") + p->getName());
                    setTooltip (T ("Solo escucha: suena aquí, pero no va en lo que exportas ni en las entregas. Clic derecho para quitarlo."));
                    setColour (juce::TextButton::textColourOffId, p->isEnabled() ? txui::warm : txui::warm.withAlpha (0.5f));
                }

                // Sin cargar: apartado en Ajustes > Plugins, o no esta en este equipo. Sus ajustes siguen en la sesion
                if (auto x = dynamic_cast<te::ExternalPlugin*> (p); x != nullptr && x->isMissing())
                {
                    const bool off = PluginShelf::isDisabled (x->engine, x->desc);
                    setButtonText (letter + T ("  ⊘ ") + p->getName());
                    setTooltip (off ? T ("Desactivado en Ajustes > Plugins: no suena. Sus ajustes se conservan.") : T ("No está en este equipo o no se ha podido cargar: no suena. Sus ajustes se conservan."));
                    setColour (juce::TextButton::textColourOffId, txui::hot.withAlpha (0.8f));
                }
            }
        }

        void clicked (const juce::ModifierKeys& mods) override
        {
            if (list == nullptr || std::exchange (dragged, false))
                return;

            if (plugin == nullptr)
            {
                MixerView::showPluginMenu (ctx, *this, *list, index, isMaster, onScan, nullptr, {}, onOpen);
                return;
            }

            if (mods.isPopupMenu())
            {
                juce::PopupMenu m;
                te::Plugin::Ptr p (plugin.get());
                m.addSectionHeader (p->getName());
                m.addItem (T ("Abrir ventana"), [p] { p->showWindowExplicitly(); });
                m.addItem (p->isEnabled() ? T ("Bypass (desactivar)") : T ("Activar"), [p] { p->setEnabled (! p->isEnabled()); });
                if (isMaster && ! isMonitor)
                    m.addItem (T ("Solo escucha (no se exporta)"), true, ListenOnly::is (*p), [p]
                    {
                        p->edit.getUndoManager().beginNewTransaction (T ("Solo escucha"));
                        ListenOnly::set (*p, ! ListenOnly::is (*p));
                    });
                if (Sidechain::canReceive (*p))
                {
                    auto key = Sidechain::source (*p);
                    m.addSubMenu (T ("Llave (sidechain): ") + (key != nullptr ? key->getName() : juce::String ("ninguna")), keyMenu (*p));
                }

                m.addItem (T ("Cambiar plugin…"), [this, p]
                {
                    if (list != nullptr) MixerView::showPluginMenu (ctx, *this, *list, index, isMaster, onScan, nullptr, p, onOpen);
                });
                m.addSeparator();
                m.addItem (T ("Quitar"), [p]
                {
                    TrackHelpers::keepSettings (*p);
                    p->edit.getUndoManager().beginNewTransaction (T ("Quitar plugin"));
                    TrackHelpers::removeInsert (*p);
                });
                m.showMenuAsync ({});
                return;
            }

            if (! (onOpen && onOpen (*plugin)))
                plugin->showWindowExplicitly();
        }

        // Arrastrarlo a otra ranura o a otra pista lo mueve; con Alt, lo copia. La escucha del Control Room va aparte
        void mouseDrag (const juce::MouseEvent& e) override
        {
            juce::TextButton::mouseDrag (e);
            if (plugin == nullptr || isMonitor || e.mods.isPopupMenu() || e.getDistanceFromDragStart() < 6) return;
            if (auto* c = juce::DragAndDropContainer::findParentDragContainerFor (this); c != nullptr && ! c->isDragAndDropActive())
            {
                dragged = true;
                c->startDragging (insertDrag + plugin->itemID.toString(), this);
            }
        }

        bool isInterestedInDragSource (const SourceDetails& d) override     { return ! isMonitor && (d.description.toString().startsWith (insertDrag) || PluginCatalog::isDrag (d.description)); }
        void itemDragEnter (const SourceDetails&) override                  { over = true; repaint(); }
        void itemDragExit (const SourceDetails&) override                   { over = false; repaint(); }

        void itemDropped (const SourceDetails& d) override
        {
            over = false;
            repaint();
            auto* e = ctx.edit();
            if (e == nullptr || list == nullptr) return;
            juce::String problem, title;

            if (const auto entry = PluginCatalog::dropped (ctx.studio.getEngine(), d.description))
            {
                title = entry->name;
                problem = PluginCatalog::put (ctx, *entry, dynamic_cast<te::AudioTrack*> (list->getOwnerTrack()), isMaster, index);
            }
            else if (auto p = e->getPluginCache().getPluginFor (te::EditItemID::fromString (d.description.toString().substring (insertDrag.length()))); p != nullptr && p->getOwnerList() != nullptr)
            {
                const bool copy = juce::ModifierKeys::currentModifiers.isAltDown();
                if (p == plugin && ! copy) return;
                title = p->getName();
                e->getUndoManager().beginNewTransaction (T (copy ? "Copiar plugin" : "Mover plugin"));
                problem = TrackTools::moveInsert (*p, *list, index, isMaster, copy).problem;
            }
            if (problem.isNotEmpty()) txs::notice (juce::MessageBoxIconType::InfoIcon, title, problem);
        }

        void paintOverChildren (juce::Graphics& g) override
        {
            if (isMaster && ! isMonitor && plugin != nullptr && ListenOnly::is (*plugin)) { g.setColour (txui::warm); g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (1.0f), 3.0f, 1.5f); }
            if (over) { g.setColour (txui::accent); g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (1.0f), 3.0f, 2.0f); }
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            dragged = false;
            if (e.mods.isPopupMenu())
                clicked (e.mods);
            else
                juce::TextButton::mouseDown (e);
        }

        AppContext& ctx;
        int index;
        bool isMaster, isMonitor = false, dragged = false, over = false;
        te::PluginList* list = nullptr;
        te::Plugin::Ptr plugin;
        std::function<bool (te::Plugin&)> onOpen;
        std::function<void()> onScan;
    };

    //==========================================================================
    /** Un envio a una pista FX: destino (boton) y nivel (barra en dB). */
    /** Aviso de conexion rechazada: formaria un bucle de realimentacion. */
    void warnLoop (te::AudioTrack& from, te::AudioTrack& to)
    {
        const auto msg = &from == &to
            ? T ("Una pista no puede enviarse a sí misma.")
            : T ("«") + to.getName() + T ("» ya recibe la señal de «") + from.getName()
              + T ("» (directamente o a través de otros buses). Conectarlas formaría un bucle de realimentación, así que no se ha cambiado nada.");
        txs::notice (juce::MessageBoxIconType::WarningIcon, T ("Conexión no permitida"), msg);
    }

    struct SendRow : public juce::Component
    {
        SendRow (te::AudioTrack& t, int i) : track (&t), index (i)
        {
            addAndMakeVisible (dest);
            dest.setWantsKeyboardFocus (false);
            dest.onClick = [this] { showMenu(); };
            HelpCatalog::tag (dest, "mix.send");

            addAndMakeVisible (level);
            level.setSliderStyle (juce::Slider::LinearBar);
            level.setRange (-60.0, 12.0, 0.1);
            level.setSkewFactorFromMidPoint (-12.0);
            level.setDoubleClickReturnValue (true, 0.0);
            level.setWantsKeyboardFocus (false);
            level.setTextValueSuffix ("");
            level.textFromValueFunction = [] (double v) { return v <= -59.9 ? T ("-∞") : juce::String (v, 1); };
            level.setColour (juce::Slider::trackColourId, juce::Colour (0xff9b6fd6).withAlpha (0.55f));
            level.onValueChange = [this] { if (send != nullptr) send->setGainDb (faderToDb (level.getValue())); };
            addTouch (level, [this] { return send != nullptr ? send->gain : nullptr; });
            HelpCatalog::tag (level, "mix.send");
        }

        void updateLevel()      // deprisa: sigue a la automatizacion
        {
            if (send != nullptr && ! level.isMouseButtonDown())
                level.setValue (dbToFader (send->getGainDb()), juce::dontSendNotification);
        }

        void update()
        {
            auto sends = Routing::getSends (*track);
            send = juce::isPositiveAndBelow (index, sends.size()) ? sends[index] : nullptr;
            setEnabled (index <= sends.size());

            if (send == nullptr)
            {
                dest.setButtonText (T ("Envío ") + juce::String (index + 1) + "  +");
                dest.setColour (juce::TextButton::textColourOffId, txui::dim.withAlpha (0.6f));
                level.setVisible (false);
                return;
            }

            auto fx = Routing::sendDestination (*send);
            juce::String text = fx != nullptr ? fx->getName() : T ("(sin FX)");

            if (Routing::isPreFader (*send))
                text << " ·pre";

            dest.setButtonText (text);
            dest.setColour (juce::TextButton::textColourOffId, send->isMute() ? txui::dim.withAlpha (0.5f) : txui::text);
            level.setVisible (true);
            updateLevel();
        }

        void resized() override
        {
            auto r = getLocalBounds();
            level.setBounds (r.removeFromRight (r.getWidth() * 2 / 5));
            dest.setBounds (r.withTrimmedRight (1));
        }

    private:
        void showMenu()
        {
            auto& edit = track->edit;
            te::AudioTrack::Ptr t (track);
            juce::PopupMenu fxMenu;

            for (auto fx : Routing::getFxTracks (edit))
            {
                te::AudioTrack::Ptr fxPtr (fx);
                te::Plugin::Ptr current (send.get());
                const bool ticked = send != nullptr && Routing::sendDestination (*send) == fx;
                const bool loop = ! ticked && Routing::createsLoop (*t, *fx);

                fxMenu.addItem (fx->getName() + (loop ? T ("   (bucle)") : juce::String()), true, ticked, [t, fxPtr, current, loop]
                {
                    if (loop)
                        return warnLoop (*t, *fxPtr);

                    t->edit.getUndoManager().beginNewTransaction ("Envio");
                    bool ok = true;

                    if (auto s = dynamic_cast<te::AuxSendPlugin*> (current.get()))
                        ok = Routing::setSendDestination (*s, *fxPtr);
                    else
                        ok = Routing::addSend (*t, *fxPtr) != nullptr;

                    if (! ok)
                        warnLoop (*t, *fxPtr);
                });
            }

            if (fxMenu.getNumItems() > 0)
                fxMenu.addSeparator();

            fxMenu.addItem (T ("Nueva pista FX y enviar a ella"), [t, current = te::Plugin::Ptr (send.get())]
            {
                t->edit.getUndoManager().beginNewTransaction ("Nueva pista FX");

                if (auto fx = Routing::addFxTrack (t->edit))
                {
                    if (auto s = dynamic_cast<te::AuxSendPlugin*> (current.get()))
                        Routing::setSendDestination (*s, *fx);
                    else
                        Routing::addSend (*t, *fx);
                }
            });

            if (send == nullptr)
            {
                fxMenu.showMenuAsync ({});
                return;
            }

            te::Plugin::Ptr p (send.get());
            juce::PopupMenu m;
            m.addSectionHeader (T ("Envío ") + juce::String (index + 1));
            m.addSubMenu (T ("Enviar a"), fxMenu);
            const bool pre = Routing::isPreFader (*send);
            m.addItem (T ("Pre-fader (no sigue al fader de la pista)"), true, pre, [p, pre]
            {
                if (auto s = dynamic_cast<te::AuxSendPlugin*> (p.get()))
                {
                    s->edit.getUndoManager().beginNewTransaction ("Envio pre/post");
                    Routing::setPreFader (*s, ! pre);
                }
            });
            m.addItem (T ("Silenciar el envío"), true, send->isMute(), [p]
            {
                if (auto s = dynamic_cast<te::AuxSendPlugin*> (p.get()))
                    s->setMute (! s->isMute());
            });
            m.addSeparator();
            m.addItem (T ("Quitar"), [p]
            {
                p->edit.getUndoManager().beginNewTransaction ("Quitar envio");
                p->removeFromParent();
            });
            m.showMenuAsync ({});
        }

        te::AudioTrack::Ptr track;
        int index;
        juce::ReferenceCountedObjectPtr<te::AuxSendPlugin> send;   // (AuxSendPlugin::Ptr apunta a Plugin)
        juce::TextButton dest;
        juce::Slider level;
    };

    //==========================================================================
    /** Selector de salida: master, grupos o una salida de la interfaz. */
    struct OutputBox : public juce::ComboBox
    {
        explicit OutputBox (te::AudioTrack& t) : track (&t)
        {
            setWantsKeyboardFocus (false);
            HelpCatalog::tag (*this, "mix.output");
            onChange = [this] { chosen(); };
        }

        void update()
        {
            if (isPopupActive())
                return;

            options = Routing::outputsFor (*track);
            const auto current = Routing::currentOutput (*track);
            const bool silent = current.type == Routing::Output::Type::none;
            setColour (juce::ComboBox::textColourId, silent ? txui::hot : txui::text);
            juce::String sig;

            for (auto& o : options)
                sig << (int) o.type << o.id << o.label << (o.loop ? "L" : "") << "|";

            if (sig != signature)
            {
                signature = sig;
                clear (juce::dontSendNotification);

                for (int i = 0; i < options.size(); ++i)
                {
                    if (i == 1 && options[i].type == Routing::Output::Type::group)
                        addSectionHeading (T ("Grupos"));

                    if (options[i].type == Routing::Output::Type::device
                         && (i == 0 || options[i - 1].type != Routing::Output::Type::device))
                        addSectionHeading (T ("Salidas de la interfaz"));

                    if (options[i].type == Routing::Output::Type::listen)
                        addSectionHeading (T ("En los monitores, sin pasar por el master"));

                    if (options[i].type == Routing::Output::Type::none)
                        addSectionHeading (T ("No suena"));

                    if (options[i].type == Routing::Output::Type::keyOnly)
                        addSectionHeading (T ("Llave"));

                    if (options[i].type == Routing::Output::Type::reference && options[i - 1].type != Routing::Output::Type::reference)
                        addSectionHeading (T ("Referencia (solo escucha)"));

                    addItem (T ("→ ") + options[i].label + (options[i].loop ? T ("   (bucle)") : juce::String()), i + 1);
                }
            }

            if (current.type == Routing::Output::Type::listen)
                setTooltip (T ("Se oye en los monitores y no pasa por el master ni se exporta. Clic derecho: que la oigan también por Connect."));
            else setTooltip ({});

            for (int i = 0; i < options.size(); ++i)
                if (options[i].type == current.type && options[i].id == current.id)
                {
                    setSelectedId (i + 1, juce::dontSendNotification);
                    return;
                }

            // Destino que ya no se ofrece (p. ej. un grupo que formaria bucle): se muestra igualmente
            setText (T ("→ ") + current.label, juce::dontSendNotification);
        }

        void mouseDown (const juce::MouseEvent& ev) override
        {
            if (! ev.mods.isPopupMenu() || ! Listen::is (*track)) return juce::ComboBox::mouseDown (ev);
            juce::PopupMenu m;
            m.addItem (T ("Enviar también por Connect"), true, Listen::isSharedByConnect (*track), [t = track]
            {
                t->edit.getUndoManager().beginNewTransaction (T ("Solo escucha: por Connect"));
                Listen::setSharedByConnect (*t, ! Listen::isSharedByConnect (*t));
            });
            m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this));
        }

    private:
        void chosen()
        {
            const int i = getSelectedId() - 1;

            if (! juce::isPositiveAndBelow (i, options.size()))
                return;

            track->edit.getUndoManager().beginNewTransaction ("Salida de pista");

            if (! Routing::setOutput (*track, options[i]))
            {
                auto g = dynamic_cast<te::AudioTrack*> (te::findTrackForID (track->edit, te::EditItemID::fromString (options[i].id)));

                if (options[i].type == Routing::Output::Type::group && g != nullptr)
                    warnLoop (*track, *g);
                else
                    txs::notice (juce::MessageBoxIconType::WarningIcon, T ("Salida"),
                                                            T ("No se ha podido usar esa salida."));
            }

            signature = {};
            update();
        }

        te::AudioTrack::Ptr track;
        juce::Array<Routing::Output> options;
        juce::String signature;
    };
}

//==============================================================================
//  Selector de plugins
//==============================================================================
void MixerView::showPluginMenu (AppContext& ctx, juce::Component& target, te::PluginList& list, int slot, bool isMaster,
                                std::function<void()> onScanRequested,
                                te::AudioTrack* instrumentTrack, te::Plugin::Ptr replace, std::function<bool (te::Plugin&)> show)
{
    auto e = ctx.edit();

    if (e == nullptr)
        return;

    te::Track::Ptr instrTrack (instrumentTrack);

    // La lista de plugins es de la pista: mientras se elige, no puede desaparecer
    te::Track::Ptr owner (list.getOwnerTrack());

    auto insert = [&ctx, session = e, owner, replace, listPtr = &list, slot, isMaster, instrTrack, show] (te::Plugin::Ptr p)
    {
        if (p == nullptr || ctx.edit() != session)
            return;

        if (replace != nullptr) TrackHelpers::keepSettings (*replace);

        if (auto ed = ctx.edit())
            ed->getUndoManager().beginNewTransaction (instrTrack != nullptr ? "Elegir instrumento" : "Insertar plugin");

        if (replace != nullptr)
            TrackHelpers::removeInsert (*replace);

        if (instrTrack != nullptr)
            TrackHelpers::setInstrument (*dynamic_cast<te::AudioTrack*> (instrTrack.get()), p);
        else
            TrackHelpers::insertPluginAt (*listPtr, p, slot, isMaster);

        if (! (show && show (*p)))
            p->showWindowExplicitly();
    };

    std::vector<PluginPicker::Item> items;

    bool nothing = true;

    for (auto& p : PluginCatalog::all (e->engine))
    {
        nothing = nothing && ! p.vst;

        if (instrumentTrack != nullptr ? ! p.vst : p.instrument)
            continue;

        items.push_back ({ p.name, p.maker, p.type, instrumentTrack != nullptr && p.instrument ? PluginPicker::Kind::instrument : p.kind,
                           [p, insert, &ctx] { PluginCatalog::create (ctx, p, insert); }, p.tip });
    }

    PluginPicker::show (ctx, target, instrumentTrack != nullptr ? T ("Elegir instrumento")
                                                                : T ("Insert ") + juce::String::charToString ((juce::juce_wchar) ('A' + slot)),
                        std::move (items), std::move (onScanRequested), nothing);
}

//==============================================================================
//  Tira de canal
//==============================================================================
/** «Ajustar al objetivo» y la ganancia de entrada: solo se ven en los canales que los usan. */
static void setUp (juce::TextButton& b, std::function<void()> f)
{
    b.setButtonText (T ("Ajustar al objetivo"));
    b.setWantsKeyboardFocus (false);
    b.onClick = std::move (f);
    HelpCatalog::tag (b, "mix.fit");
}

static void setUp (juce::Label& l)
{
    l.setJustificationType (juce::Justification::centred);
    l.setFont (juce::FontOptions (11.0f, juce::Font::bold));
    l.setColour (juce::Label::textColourId, txui::accent);
    HelpCatalog::tag (l, "mix.inputGain");
}

/** true: algo aparece o desaparece, y hay que recolocar. */
static bool updateFit (juce::TextButton& b, juce::Label& g, const MeterStyle::Look& l, float gain)
{
    const bool aim = l.own && l.target, any = std::abs (gain) >= 0.05f;
    const bool changed = aim != b.isVisible() || any != g.isVisible();
    b.setVisible (aim);
    g.setVisible (any);
    g.setText ("G " + Fmt::db (gain), juce::dontSendNotification);
    return changed;
}

class MixerView::ChannelStrip : public juce::Component,
                                public juce::TooltipClient,
                                public juce::DragAndDropTarget,
                                private juce::Timer
{
public:
    // Un plugin que llega del navegador
    bool isInterestedInDragSource (const SourceDetails& d) override     { return PluginCatalog::isDrag (d.description); }
    void itemDragEnter (const SourceDetails&) override                  { dropping = true; repaint(); }
    void itemDragExit (const SourceDetails&) override                   { dropping = false; repaint(); }
    void itemDropped (const SourceDetails& d) override
    {
        dropping = false;
        repaint();
        if (const auto p = PluginCatalog::dropped (ctx.studio.getEngine(), d.description))
            if (const auto problem = PluginCatalog::put (ctx, *p, track.get()); problem.isNotEmpty())
                txs::notice (juce::MessageBoxIconType::InfoIcon, p->name, problem);
    }
    void paintOverChildren (juce::Graphics& g) override
    {
        if (dropping) { g.setColour (txui::accent); g.drawRect (getLocalBounds(), 3); }
        else if (chosen) { g.setColour (juce::Colours::white.withAlpha (0.8f)); g.drawRoundedRectangle (getLocalBounds().reduced (2).toFloat(), 6.0f, 1.5f); }
    }
    bool dropping = false;

    ChannelStrip (AppContext& c, te::AudioTrack& t, std::function<void()> scan) : ctx (c), track (&t)
    {
        getProperties().set ("txTrack", t.itemID.toString());       // para que el Asistente la encuentre

        for (int i = 0; i < TrackHelpers::maxInserts; ++i)
        {
            auto s = slots.add (new InsertSlot (ctx, i, false));
            s->onScan = scan;
            addAndMakeVisible (s);
        }

        isInstrument = TrackHelpers::isInstrumentTrack (*track);
        kind = Routing::kind (*track);

        addAndMakeVisible (output);

        for (int i = 0; i < Routing::maxSends; ++i)   // tambien FX y grupos (p. ej. un grupo a la reverb)
            addAndMakeVisible (sends.add (new SendRow (*track, i)));

        addChildComponent (routeInfo);
        routeInfo.setJustificationType (juce::Justification::centred);
        routeInfo.setFont (juce::FontOptions (11.0f));
        routeInfo.setColour (juce::Label::textColourId, txui::dim);

        addAndMakeVisible (input);
        HelpCatalog::tag (input, "mix.input");
        input.onChange = [this] { inputChanged(); };
        populateInputs();

        if (kind == Routing::Kind::fx || kind == Routing::Kind::group)
        {
            input.setVisible (false);
            routeInfo.setVisible (true);
            HelpCatalog::tag (routeInfo, kind == Routing::Kind::fx ? "track.fx" : "track.group");
        }

        if (Stems::isMe (*track))
        {
            // El M+E: si la voz lo baja, y a que
            routeInfo.setVisible (false);
            addAndMakeVisible (dipButton);
            HelpCatalog::tag (dipButton, "mix.me");
            dipButton.setWantsKeyboardFocus (false);
            dipButton.onClick = [this] { dipClicked(); };
        }

        if (isInstrument)
        {
            input.setVisible (false);
            addAndMakeVisible (instrumentButton);
            HelpCatalog::tag (instrumentButton, "mix.instrument");
            instrumentButton.setWantsKeyboardFocus (false);
            instrumentButton.onClick = [this] { instrumentClicked(); };
            scanCallback = scan;
            midi = std::make_unique<MidiButton> (ctx, *track, scan);
            addAndMakeVisible (*midi);
        }

        HelpCatalog::tag (pan, "mix.pan");
        addAndMakeVisible (pan);

        HelpCatalog::tag (fader, "mix.fader");
        addAndMakeVisible (fader);
        addAndMakeVisible (dbLabel);
        dbLabel.setJustificationType (juce::Justification::centred);
        dbLabel.setFont (juce::FontOptions (11.0f));

        HelpCatalog::tag (meter, "mix.meter");
        meter.onMenu = [this] { MeterStyle::showMenu (ctx, channel(), meter); };
        meter.onUnit = [this] { MeterStyle::showUnits (ctx, channel(), meter); };
        meter.look = [this] { return MeterStyle::look (channel()); };
        addAndMakeVisible (meter);
        setUp (fitButton, [this] { MeterStyle::fit (ctx, MeterStyle::channelsFor (ctx, channel())); });
        addChildComponent (fitButton);
        setUp (gainLabel);
        addChildComponent (gainLabel);

        for (juce::TextButton* b : { &arm, static_cast<juce::TextButton*> (&solo), &mute })
        {
            b->setWantsKeyboardFocus (false);
            addAndMakeVisible (b);
        }

        arm.setColour (juce::TextButton::buttonOnColourId, txui::hot);

        mute.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xff4f8be0));
        HelpCatalog::tag (arm, "track.arm");

        HelpCatalog::tag (mute, "track.mute");
        // Con las de su grupo enlazado; con Alt, solo esta
        arm.onClick  = [this] { TrackGroups::pressArm (*track); };
        mute.onClick = [this] { TrackGroups::pressMute (*track); };
        solo.peers = [this] { return TrackGroups::linked (*track, TrackGroups::solo); };
        fader.altIsAlone = [this] { return TrackGroups::linked (*track, TrackGroups::volume).size() > 1; };
        addChildComponent (groups);
        groups.update();
        addChildComponent (comment);
        editButton.setWantsKeyboardFocus (false);
        editButton.onClick = [this] { if (onEdit) onEdit (*track); };
        HelpCatalog::tag (editButton, "mix.editChannel");
        addChildComponent (editButton);
        addAndMakeVisible (autoMode);
        arm.setVisible (kind == Routing::Kind::audio || kind == Routing::Kind::instrument);   // FX y grupos no graban

        if (kind == Routing::Kind::audio)
        {
            monitor = std::make_unique<InputMonitorButton> (*track);
            addAndMakeVisible (*monitor);
        }


        if (Reference::is (*track))         // ni entrada, ni envios, ni solo: solo llega a la escucha
        {
            for (juce::Component* b : std::initializer_list<juce::Component*> { &input, &arm, &solo, &mute, monitor.get() })
                if (b != nullptr) b->setVisible (false);
            for (auto s : sends) s->setVisible (false);
            routeInfo.setText (T ("solo escucha"), juce::dontSendNotification);
            routeInfo.setVisible (true);
            HelpCatalog::tag (routeInfo, "track.reference");
        }

        addAndMakeVisible (name);
        name.setJustificationType (juce::Justification::centred);
        name.setFont (juce::FontOptions (12.0f, juce::Font::bold));
        name.setInterceptsMouseClicks (false, false);   // clic: elegir la pista; clic derecho: menu de la tira (color)

        if (auto vp = track->getVolumePlugin())
        {
            volume = vp;
            fader.onValueChange = [this] { if (volume) volume->setVolumeDb (faderToDb (fader.getValue())); };
            pan.onValueChange   = [this] { if (volume) volume->setPan ((float) pan.getValue()); };
            addTouch (fader, [this] { return volume != nullptr ? volume->volParam : nullptr; });
            addTouch (pan, [this] { return volume != nullptr ? volume->panParam : nullptr; });
        }

        startTimerHz (24);
        timerCallback();
    }

    ~ChannelStrip() override = default;

    /** El nombre entero, que en un canal estrecho no cabe. */
    juce::String getTooltip() override      { return name.getBounds().contains (getMouseXYRelative()) ? track->getName() : juce::String(); }

    void setCommentShown (bool b)           { if (commentWanted != b) { commentWanted = b; resized(); } }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().reduced (2).toFloat();
        txui::drawPanel (g, r.toNearestInt(), 6.0f);
        const auto colour = TrackColours::of (*track);
        g.setGradientFill (juce::ColourGradient (colour.withAlpha (0.16f), 0.0f, r.getY(),
                                                 colour.withAlpha (0.0f), 0.0f, r.getY() + r.getHeight() * 0.5f, false));
        g.fillRoundedRectangle (r, 6.0f);
        g.setColour (colour);
        g.fillRoundedRectangle (r.removeFromTop (7.0f), 3.0f);
    }

    void mouseDown (const juce::MouseEvent& m) override
    {
        if (! m.mods.isPopupMenu())
        {
            if (ctx.pickTrack != nullptr)
                ctx.pickTrack (*track, m.mods);
            return;
        }

        juce::PopupMenu menu;
        TrackColours::addToMenu (menu, *track, &name);
        menu.addItem (T ("Quitar todos los plugins"), ! TrackHelpers::getInserts (track->pluginList).isEmpty(), false, [t = track]
        {
            TrackHelpers::keepSettings (*t);
            t->edit.getUndoManager().beginNewTransaction (T ("Quitar todos los plugins"));
            TrackHelpers::removeInserts ({ t.get() });
        });

        menu.addSeparator();
        auto set = ctx.selectedTracks != nullptr ? ctx.selectedTracks() : TrackActions::Tracks();
        if (! set.contains (track.get())) set = { track.get() };
        TrackActions::addToMenu (menu, ctx, set);
        GroupsUi::addToMenu (menu, ctx, *track, set);
        menu.addCommandItem (&ctx.commands, Cmd::toggleComments);
        menu.addItem (T ("Ocultar solo en Mezcla"), [t = track] { Folders::setHidden (*t, Folders::View::mix, true); });

        if (Folders::isFolder (*track))
            menu.addItem (Folders::isCollapsed (*track) ? T ("Desplegar carpeta (doble clic)") : T ("Plegar carpeta (doble clic)"),
                          [t = track] { Folders::setCollapsed (*t, ! Folders::isCollapsed (*t)); });

        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&name));
    }

    void mouseDoubleClick (const juce::MouseEvent& m) override
    {
        if (! m.mods.isPopupMenu() && Folders::isFolder (*track))
            Folders::setCollapsed (*track, ! Folders::isCollapsed (*track));
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (6, 6);
        comment.setVisible (commentWanted && getHeight() >= commentFrom);      // en una pantalla baja, el sitio es para el fader
        if (comment.isVisible()) { comment.setBounds (r.removeFromBottom (commentHeight)); r.removeFromBottom (2); }
        name.setBounds (r.removeFromBottom (22));
        r.removeFromBottom (2);

        auto buttons = r.removeFromBottom (24);
        const int bw = buttons.getWidth() / (monitor != nullptr ? 4 : 3);
        arm.setBounds (buttons.removeFromLeft (bw).reduced (1));
        if (monitor != nullptr) monitor->setBounds (buttons.removeFromLeft (bw).reduced (1));
        solo.setBounds (buttons.removeFromLeft (bw).reduced (1));
        mute.setBounds (buttons.reduced (1));
        auto modes = r.removeFromBottom (20);
        if (editButton.isVisible()) editButton.setBounds (modes.removeFromRight (22).reduced (1));
        if (groups.isVisible()) groups.setBounds (modes.removeFromRight (GroupsUi::Chip::width));
        autoMode.setBounds (modes.reduced (1));
        r.removeFromBottom (4);

        input.setBounds (r.getX(), r.getY(), r.getWidth(), 22);
        routeInfo.setBounds (r.getX(), r.getY(), r.getWidth(), 22);
        dipButton.setBounds (r.getX(), r.getY(), r.getWidth(), 22);
        auto first = r.removeFromTop (22);
        if (midi != nullptr) midi->setBounds (first.removeFromRight (26).withTrimmedLeft (2));
        instrumentButton.setBounds (first);
        r.removeFromTop (2);
        output.setBounds (r.removeFromTop (22));
        r.removeFromTop (4);

        // Si la ventana es muy baja, antes que el fader se van los ultimos envios y luego los ultimos inserts
        const int rest = r.getHeight() - 3 - 2 - 40 - 16 - minFader + 10;
        const int shownSends = juce::jlimit (0, Routing::maxSends, (rest - slots.size() * 19) / 19);
        const int shownSlots = juce::jlimit (2, juce::jmax (2, slots.size()), (rest - shownSends * 19) / 19);

        for (int i = 0; i < slots.size(); ++i)
            slots[i]->setBounds (i < shownSlots ? r.removeFromTop (19).reduced (0, 1) : juce::Rectangle<int>());

        // Envios (las FX y los grupos dejan el hueco: los faders quedan alineados)
        r.removeFromTop (3);
        auto sendArea = r.removeFromTop (shownSends * 19);

        for (int i = 0; i < sends.size(); ++i)
            sends[i]->setBounds (i < shownSends ? sendArea.removeFromTop (19).reduced (0, 1) : juce::Rectangle<int>());

        r.removeFromTop (2);
        pan.setBounds (r.removeFromTop (30).reduced (0, 2));

        auto line = r.removeFromTop (16);
        if (gainLabel.isVisible()) gainLabel.setBounds (line.removeFromLeft (line.getWidth() / 2));
        dbLabel.setBounds (line);
        if (fitButton.isVisible()) fitButton.setBounds (r.removeFromBottom (20).withTrimmedTop (3));
        auto faderArea = r.reduced (0, 0);
        meter.setBounds (faderArea.removeFromRight (MeterStyle::channelWidth()));
        fader.setBounds (faderArea);
    }

    te::AudioTrack* getTrack() const { return track.get(); }
    MeterStyle::Channel channel() const                          { return { &track->edit, track.get() }; }

    void setOnEdit (std::function<void (te::AudioTrack&)> f)      { onEdit = std::move (f); editButton.setVisible (onEdit != nullptr); resized(); }
    void setOnInsert (std::function<bool (te::Plugin&)> f)        { for (auto s : slots) s->onOpen = f; }

private:
    void populateInputs()
    {
        input.clear (juce::dontSendNotification);
        inputs = TrackHelpers::getInputsFor (track->edit.engine, TrackHelpers::isStereo (*track));
        input.addItem (T ("Sin entrada"), 1);

        for (int i = 0; i < inputs.size(); ++i)
            input.addItem (inputs[i]->getName(), i + 2);

        if (inputs.isEmpty() && TrackHelpers::isStereo (*track))
            input.addItem (T ("(Activa pares estéreo en Ajustes > Audio)"), 999);

        const int idx = inputs.indexOf (TrackHelpers::getAssignedInput (*track));
        input.setSelectedId (idx >= 0 ? idx + 2 : 1, juce::dontSendNotification);
    }

    void instrumentClicked()
    {
        auto* instr = TrackHelpers::getInstrument (*track);

        if (instr == nullptr)
        {
            MixerView::showPluginMenu (ctx, instrumentButton, track->pluginList, 0, false, scanCallback, track.get());
            return;
        }

        te::Plugin::Ptr p (instr);
        juce::PopupMenu m;
        m.addSectionHeader (p->getName());
        m.addItem (T ("Abrir ventana"), [p] { p->showWindowExplicitly(); });
        m.addItem (p->isEnabled() ? T ("Bypass (desactivar)") : T ("Activar"), [p] { p->setEnabled (! p->isEnabled()); });
        m.addItem (T ("Cambiar instrumento…"), [this]
        {
            MixerView::showPluginMenu (ctx, instrumentButton, track->pluginList, 0, false, scanCallback, track.get());
        });
        m.addSeparator();
        m.addItem (T ("Quitar"), [p] { p->removeFromParent(); });
        m.showMenuAsync ({});
    }

    void inputChanged()
    {
        const int id = input.getSelectedId();

        if (id == 999)
            return;

        TrackHelpers::assignInput (*track, id >= 2 ? inputs[id - 2] : nullptr);
    }

    void timerCallback() override
    {
        // Faders y panoramicos siguen a la automatizacion; lo demas, a un tercio del ritmo
        if (volume != nullptr)
        {
            if (! fader.isMouseButtonDown())
                fader.setValue (dbToFader (volume->getVolumeDb()), juce::dontSendNotification);

            if (! pan.isMouseButtonDown())
                pan.setValue (volume->getPan(), juce::dontSendNotification);

            dbLabel.setText (fader.getTextFromValue (fader.getValue()), juce::dontSendNotification);
        }

        for (auto s : sends)
            s->updateLevel();

        if (fastTick++ % 3 != 0)
            return;

        auto l = MeterStyle::look (channel());
        level.detector.setOwnKind (l.own ? std::optional (l.unit->kind) : std::nullopt);
        if (Reference::is (*track)) l.target.reset();       // se iguala con la mezcla, no con un objetivo
        if (updateFit (fitButton, gainLabel, l, TrackGain::get (track->pluginList))) resized();

        if (const bool on = ctx.selectedTracks != nullptr && ctx.selectedTracks().contains (track.get()); on != chosen)
        {
            chosen = on;        // se ve cuales estan elegidas, como en Edicion
            repaint();
        }

        name.setText ((Folders::isFolder (*track) ? (Folders::isCollapsed (*track) ? T ("▸ ") : T ("▾ ")) : juce::String())
                       + track->getName(), juce::dontSendNotification);

        if (auto c = TrackColours::of (*track); c != lastColour)
        {
            lastColour = c;
            name.setColour (juce::Label::backgroundColourId, c);
            name.setColour (juce::Label::textColourId, TrackColours::textOn (c));
            repaint();
        }

        autoMode.update();
        if (groups.update()) resized();
        if (comment.isVisible()) comment.update();

        if (const bool m = ! track->isMuted (false) && Automation::isAutoMuted (*track); m != autoMuted)
        {
            autoMuted = m;      // callada por la automatizacion: la M a media luz
            if (m)  mute.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff35537c));
            else    mute.removeColour (juce::TextButton::buttonColourId);
        }

        if (isInstrument)
        {
            auto* instr = TrackHelpers::getInstrument (*track);
            instrumentButton.setButtonText (instr != nullptr ? T ("♪  ") + instr->getName() : T ("♪  Instrumento  +"));
            instrumentButton.setColour (juce::TextButton::textColourOffId, instr != nullptr ? txui::text : txui::dim.withAlpha (0.6f));
        }

        const auto inserts = TrackHelpers::insertSlots (track->pluginList);
        const bool full = std::find (inserts.begin(), inserts.end(), nullptr) == inserts.end();

        for (int i = 0; i < slots.size(); ++i)
        {
            auto* p = inserts[(size_t) i];
            slots[i]->update (track->pluginList, p);
            slots[i]->setEnabled (p != nullptr || ! full);
        }

        arm.setToggleState (TrackHelpers::isArmed (*track), juce::dontSendNotification);
        if (monitor != nullptr) monitor->update();
        solo.update();
        mute.setToggleState (track->isMuted (false), juce::dontSendNotification);

        if (++inputTick % 16 == 0 && ! input.isPopupActive())
            populateInputs();

        for (auto s : sends)
            s->update();

        if (inputTick % 4 == 0)
        {
            output.update();

            if (dipButton.isVisible())
            {
                const auto d = Stems::dipOf (*track);
                dipButton.setButtonText (Stems::nameOf (d));
                dipButton.setColour (juce::TextButton::textColourOffId, d == Stems::Dip::none ? txui::text : juce::Colour (0xffd6a13f));
            }

            if (kind == Routing::Kind::fx)
            {
                int n = 0;

                for (auto t : te::getAudioTracks (track->edit))
                    for (auto s : Routing::getSends (*t))
                        if (Routing::sendDestination (*s) == track.get())
                            ++n;

                routeInfo.setText (T ("◄ ") + juce::String (n) + (n == 1 ? T (" envío") : T (" envíos")), juce::dontSendNotification);
            }
            else if (kind == Routing::Kind::group)
            {
                int n = 0;

                for (auto t : te::getAudioTracks (track->edit))
                    if (t != track.get() && t->getOutput().outputsToDestTrack (*track))
                        ++n;

                routeInfo.setText (T ("◄ ") + juce::String (n) + (n == 1 ? T (" pista") : T (" pistas")), juce::dontSendNotification);
            }
        }
    }

    void dipClicked()
    {
        juce::PopupMenu m;
        auto add = [&] (Stems::Dip d, const juce::String& text)
        {
            m.addItem (text, true, Stems::dipOf (*track) == d, [t = track, d]
            {
                t->edit.getUndoManager().beginNewTransaction (T ("Ducking del M+E"));
                if (const auto r = Stems::setDip (*t, d); r.failed()) txs::notice (juce::MessageBoxIconType::InfoIcon, T ("Ducking del M+E"), r.getErrorMessage());
            });
        };
        add (Stems::Dip::none, T ("Sin ducking: la voz no lo baja"));
        add (Stems::Dip::music, T ("Con ducking solo en la música"));
        add (Stems::Dip::everything, T ("Con ducking en todo: música, efectos y ambientes"));
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&dipButton));
    }

    AppContext& ctx;
    te::AudioTrack::Ptr track;
    te::VolumeAndPanPlugin::Ptr volume;
    juce::Array<te::WaveInputDevice*> inputs;
    int inputTick = 0, fastTick = 0;
    bool autoMuted = false, chosen = false;
    juce::TextButton fitButton;
    juce::Label gainLabel;
    AutoModeButton autoMode { [this] { return track != nullptr ? &track->edit : nullptr; }, track.get() };

    juce::ComboBox input;
    juce::OwnedArray<InsertSlot> slots;
    Routing::Kind kind = Routing::Kind::audio;
    OutputBox output { *track };
    juce::OwnedArray<SendRow> sends;
    juce::Label routeInfo;
    juce::TextButton dipButton;
    bool isInstrument = false;
    juce::TextButton instrumentButton;
    std::unique_ptr<MidiButton> midi;
    std::function<void()> scanCallback;
    std::function<void (te::AudioTrack&)> onEdit;
    PanBar pan;
    juce::Label dbLabel, name;
    juce::TextButton editButton { "e" };
    DbFader fader;
    LevelMeter meter;
    TrackLevel level { *track, meter };
    GroupsUi::Chip groups { ctx, *track };
    CommentBox comment { *track };
    bool commentWanted = false;
    static constexpr int commentHeight = 40, commentFrom = 520;
    juce::TextButton arm { "R" }, mute { "M" };
    std::unique_ptr<InputMonitorButton> monitor;        // solo en las de audio
    SoloButton solo { *track };
    juce::Colour lastColour;
};

//==============================================================================
//  Master
//==============================================================================
/** Par de salidas de la interfaz: el del master o el del Control Room (que puede ser el mismo). */
class HardwareOutputBox : public juce::ComboBox
{
public:
    HardwareOutputBox (AppContext& c, bool isRoom) : ctx (c), room (isRoom)
    {
        setWantsKeyboardFocus (false);
        HelpCatalog::tag (*this, room ? "monitor.output" : "mix.masterOutput");
        onChange = [this]
        {
            auto& engine = ctx.studio.getEngine();
            auto outs = Routing::getHardwareOutputs (engine);
            const int i = getSelectedId() - 1;

            if (room && getSelectedId() == sameId)
                Monitor::setOutput (engine, nullptr);
            else if (juce::isPositiveAndBelow (i, outs.size()))
            {
                if (room) Monitor::setOutput (engine, outs[i]);
                else      Routing::setMasterOutput (engine, *outs[i]);
            }

            signature = {};
        };
    }

    void update()
    {
        if (isPopupActive())
            return;

        auto& engine = ctx.studio.getEngine();
        auto outs = Routing::getHardwareOutputs (engine);
        auto master = Routing::masterOutput (engine);
        auto current = room ? Monitor::getOutput (engine) : master;
        const bool missing = room && Monitor::isOutputMissing (engine);
        juce::String sig (missing ? "!" : "-");

        for (auto d : outs)
            sig << d->getDeviceID() << (d == current ? "*" : "") << (d == master ? "m" : "") << "|";

        if (sig == signature)
            return;

        signature = sig;
        clear (juce::dontSendNotification);

        if (room)
            addItem (T ("→ La del Master") + (missing ? T (" (falta la elegida)") : juce::String()), sameId);

        for (int i = 0; i < outs.size(); ++i)
            if (! room || outs[i] != master)
                addItem (T ("→ ") + Routing::outputName (*outs[i]), i + 1);

        setSelectedId (room && current == nullptr ? (int) sameId : outs.indexOf (current) + 1, juce::dontSendNotification);

        if (outs.isEmpty())
            setText (T ("(sin salidas de audio)"), juce::dontSendNotification);
    }

private:
    static constexpr int sameId = 10000;
    AppContext& ctx;
    const bool room;
    juce::String signature;
};

class MixerView::MasterStrip : public juce::Component,
                               public juce::DragAndDropTarget,
                               private juce::Timer
{
public:
    bool isInterestedInDragSource (const SourceDetails& d) override     { return PluginCatalog::isDrag (d.description); }
    void itemDragEnter (const SourceDetails&) override                  { dropping = true; repaint(); }
    void itemDragExit (const SourceDetails&) override                   { dropping = false; repaint(); }
    void itemDropped (const SourceDetails& d) override
    {
        dropping = false;
        repaint();
        if (const auto p = PluginCatalog::dropped (ctx.studio.getEngine(), d.description))
            if (const auto problem = PluginCatalog::put (ctx, *p, nullptr, true); problem.isNotEmpty())
                txs::notice (juce::MessageBoxIconType::InfoIcon, p->name, problem);
    }
    void paintOverChildren (juce::Graphics& g) override                 { if (dropping) { g.setColour (txui::accent); g.drawRect (getLocalBounds(), 3); } }
    bool dropping = false;

    MasterStrip (AppContext& c, std::function<void()> scan) : ctx (c)
    {
        HelpCatalog::tag (*this, "mix.master");

        for (int i = 0; i < TrackHelpers::maxInserts; ++i)
        {
            auto s = slots.add (new InsertSlot (ctx, i, true));
            s->onScan = scan;
            addAndMakeVisible (s);
        }

        HelpCatalog::tag (fader, "mix.fader");
        addAndMakeVisible (fader);
        fader.onValueChange = [this]
        {
            if (auto e = ctx.edit())
                if (auto mv = e->getMasterVolumePlugin())
                    mv->setVolumeDb (faderToDb (fader.getValue()));
        };
        addTouch (fader, [this]
        {
            auto e = ctx.edit();
            return e != nullptr && e->getMasterVolumePlugin() != nullptr ? e->getMasterVolumePlugin()->volParam : nullptr;
        });
        addAndMakeVisible (autoMode);

        HelpCatalog::tag (meter, "mix.meter");
        meter.onMenu = [this] { MeterStyle::showMenu (ctx, { ctx.edit(), nullptr }, meter); };
        meter.onUnit = [this] { MeterStyle::showUnits (ctx, { ctx.edit(), nullptr }, meter); };
        meter.look = [this] { return MeterStyle::look ({ ctx.edit(), nullptr }); };
        addAndMakeVisible (meter);
        setUp (fitButton, [this] { MeterStyle::fit (ctx, { { ctx.edit(), nullptr } }); });
        addChildComponent (fitButton);
        setUp (gainLabel);
        addChildComponent (gainLabel);
        meter.source = [this] (int ch)
        {
            if (auto e = ctx.edit())
                if (auto tap = MeterTapPlugin::findOnMaster (*e))
                    return tap->getAndResetPeak (ch);

            return -100.0f;
        };
        meter.reading = [this] (int ch)
        {
            auto e = ctx.edit();
            auto tap = e != nullptr ? MeterTapPlugin::findOnMaster (*e) : nullptr;
            return tap != nullptr ? tap->getReading (ch) : -100.0f;
        };

        for (auto* l : std::initializer_list<juce::Label*> { &title, &dbLabel, &lufsM, &lufsS, &lufsI, &corrLabel, &normLabel })
        {
            addAndMakeVisible (l);
            l->setJustificationType (juce::Justification::centredLeft);
        }

        addAndMakeVisible (outBox);

        title.setText ("MASTER", juce::dontSendNotification);
        title.setJustificationType (juce::Justification::centred);
        title.setFont (juce::FontOptions (13.0f, juce::Font::bold));
        dbLabel.setJustificationType (juce::Justification::centred);

        for (auto* l : { &lufsM, &lufsS, &lufsI })
        {
            HelpCatalog::tag (*l, "mix.lufs");
            l->setFont (juce::FontOptions (13.0f, juce::Font::bold));
        }

        lufsI.setTooltip (T ("Clic para reiniciar la medida integrada"));
        lufsI.addMouseListener (this, false);
        HelpCatalog::tag (corrLabel, "mix.correlation");
        corrLabel.setFont (juce::FontOptions (11.0f));
        normLabel.setFont (juce::FontOptions (10.0f));
        normLabel.setColour (juce::Label::textColourId, txui::dim);
        normLabel.setMouseCursor (juce::MouseCursor::PointingHandCursor);
        normLabel.onClick = [this] { showTargets(); };
        HelpCatalog::tag (normLabel, "mix.target");

        startTimerHz (20);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.eventComponent == &lufsI)
            if (auto ed = ctx.edit())
                if (auto tap = MeterTapPlugin::findOnMaster (*ed))
                    tap->resetIntegrated();
    }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().reduced (2);
        txui::drawPanel (g, r, 6.0f);
        g.setColour (txui::accent);
        g.fillRoundedRectangle (r.toFloat().removeFromTop (4.0f), 2.0f);

        txui::drawWell (g, lufsArea.toFloat());

        // Correlacion
        if (corrBar.isEmpty()) return;
        auto bar = corrBar.toFloat();
        txui::drawWell (g, bar, 3.0f);
        const float cx = bar.getCentreX() + bar.getWidth() * 0.5f * correlation;
        g.setColour (correlation < 0.0f ? txui::hot : txui::ok);
        g.fillRect (juce::Rectangle<float> (juce::jmin (cx, bar.getCentreX()), bar.getY() + 2.0f,
                                            std::abs (cx - bar.getCentreX()) + 1.0f, bar.getHeight() - 4.0f));
        g.setColour (txui::dim);
        g.drawVerticalLine ((int) bar.getCentreX(), bar.getY(), bar.getBottom());
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (8, 8);
        title.setBounds (r.removeFromBottom (22));
        r.removeFromBottom (4);
        autoMode.setBounds (r.removeFromBottom (20).reduced (2, 0));
        r.removeFromBottom (4);
        outBox.setBounds (r.removeFromBottom (22));
        r.removeFromBottom (4);

        const int shown = juce::jlimit (2, juce::jmax (2, slots.size()), (r.getHeight() - 148 - minFader) / 21);
        for (int i = 0; i < slots.size(); ++i)
            slots[i]->setBounds (i < shown ? r.removeFromTop (21).reduced (0, 1) : juce::Rectangle<int>());

        r.removeFromTop (8);
        const bool low = r.getHeight() < 170 + minFader;       // ventana muy baja: sin objetivo ni correlacion, para dejar sitio al fader
        normLabel.setVisible (! low);
        corrLabel.setVisible (! low);
        lufsArea = r.removeFromTop (low ? 65 : 84);
        auto la = lufsArea.reduced (8, 4);
        lufsM.setBounds (la.removeFromTop (19));
        lufsS.setBounds (la.removeFromTop (19));
        lufsI.setBounds (la.removeFromTop (19));
        normLabel.setBounds (la);
        r.removeFromTop (6);
        corrBar = {};
        if (! low)
        {
            corrLabel.setBounds (r.removeFromTop (14));
            corrBar = r.removeFromTop (12);
            r.removeFromTop (6);
        }
        auto line = r.removeFromTop (18);
        if (gainLabel.isVisible()) gainLabel.setBounds (line.removeFromLeft (line.getWidth() / 2));
        dbLabel.setBounds (line);

        if (fitButton.isVisible()) fitButton.setBounds (r.removeFromBottom (22).withTrimmedTop (3));
        auto faderArea = r.reduced (0, 2);
        meter.setBounds (faderArea.removeFromRight (juce::jmax (46, MeterStyle::channelWidth())));
        fader.setBounds (faderArea);
    }

private:
    void timerCallback() override
    {
        auto e = ctx.edit();

        if (e == nullptr)
            return;

        if (auto mv = e->getMasterVolumePlugin())
            if (! fader.isMouseButtonDown())
                fader.setValue (dbToFader (mv->getVolumeDb()), juce::dontSendNotification);

        dbLabel.setText (fader.getTextFromValue (fader.getValue()) + " dB", juce::dontSendNotification);

        if (fastTick++ % 2 != 0)
            return;

        autoMode.update();
        outBox.update();

        const auto inserts = TrackHelpers::insertSlots (e->getMasterPluginList());
        const bool full = std::find (inserts.begin(), inserts.end(), nullptr) == inserts.end();

        for (int i = 0; i < slots.size(); ++i)
        {
            auto* p = inserts[(size_t) i];
            slots[i]->update (e->getMasterPluginList(), p);
            slots[i]->setEnabled (p != nullptr || ! full);
        }

        const auto l = MeterStyle::look ({ e, nullptr });
        if (updateFit (fitButton, gainLabel, l, TrackGain::get (e->getMasterPluginList()))) resized();

        if (auto tap = MeterTapPlugin::findOnMaster (*e))
        {
            tap->setMeterKind (l.own ? std::optional (l.unit->kind) : std::nullopt);
            auto fmt = [] (float v) { return v <= -69.0f ? T ("—") : juce::String (v, 1); };
            lufsM.setText ("M   " + fmt (tap->getMomentary()) + " LUFS", juce::dontSendNotification);
            lufsS.setText ("S   " + fmt (tap->getShortTerm()) + " LUFS", juce::dontSendNotification);
            lufsI.setText ("I   " + fmt (tap->getIntegrated()) + " LUFS", juce::dontSendNotification);
            correlation = tap->getCorrelation();
            corrLabel.setText (T ("Correlación  ") + juce::String (correlation, 2), juce::dontSendNotification);

            const float target = (float) e->state.getProperty ("txLoudnessTarget", -16.0f);
            MeterStyle::setLoudnessTarget (target);
            const bool aimed = Templates::hasLoudnessTarget (*e);
            normLabel.setText (aimed ? T ("Objetivo: ") + juce::String (target, 0) + T (" LUFS ▾") : T ("Sin objetivo ▾"), juce::dontSendNotification);

            const float integ = tap->getIntegrated();
            lufsI.setColour (juce::Label::textColourId,
                             integ <= -69.0f ? txui::dim : ! aimed ? txui::text : std::abs (integ - target) <= 1.0f ? txui::ok : txui::warm);
        }

        repaint (corrBar.expanded (2));
    }

    AppContext& ctx;
    juce::OwnedArray<InsertSlot> slots;
    DbFader fader;
    LevelMeter meter;
    juce::TextButton fitButton;
    juce::Label gainLabel;
    /** El objetivo de la sesion: el que colorea los medidores y el que propone exportar. Se elige aqui con un clic. */
    struct Target : juce::Label
    {
        std::function<void()> onClick;
        void mouseUp (const juce::MouseEvent& e) override       { if (e.mouseWasClicked() && onClick) onClick(); }
    };

    void showTargets()
    {
        auto e = ctx.edit();
        if (e == nullptr) return;
        juce::PopupMenu m;
        m.addSectionHeader (T ("Objetivo de sonoridad"));
        for (auto& l : Templates::loudness())
            m.addItem (Templates::loudnessText (l), true, Templates::hasLoudnessTarget (*e) && std::abs (Templates::getLoudnessTarget (*e) - l.lufs) < 0.05f, [this, session = e, l]
            {
                if (ctx.edit() == session) Templates::setLoudnessTarget (*session, l.lufs, Templates::getTruePeakCeiling (*session), Templates::loudnessText (l));
            });
        m.addSeparator();
        m.addItem (T ("Sin objetivo (solo el pico real)"), true, ! Templates::hasLoudnessTarget (*e), [this, session = e]
        {
            if (ctx.edit() == session) Templates::setNoLoudnessTarget (*session, Templates::getTruePeakCeiling (*session));
        });
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&normLabel).withDeletionCheck (*this));
    }

    juce::Label title, dbLabel, lufsM, lufsS, lufsI, corrLabel;
    Target normLabel;
    HardwareOutputBox outBox { ctx, false };
    AutoModeButton autoMode { [this] { return ctx.edit(); }, nullptr };
    int fastTick = 0;
    juce::Rectangle<int> lufsArea, corrBar;
    float correlation = 1.0f;
};

//==============================================================================
//  Escucha
//==============================================================================
/** Lo que se oye por los monitores, despues del master: inserts propios, nivel y botones. No entra en lo que se exporta. */
class MixerView::MonitorStrip : public juce::Component,
                                private juce::Timer
{
public:
    MonitorStrip (AppContext& c, std::function<void()> scan) : ctx (c)
    {
        HelpCatalog::tag (*this, "monitor.strip");

        for (int i = 0; i < TrackHelpers::maxInserts; ++i)
        {
            auto s = slots.add (new InsertSlot (ctx, i, true));
            s->onScan = scan;
            s->isMonitor = true;
            HelpCatalog::tag (*s, "monitor.insert");
            addAndMakeVisible (s);
        }

        addAndMakeVisible (fader);
        fader.setRange (Monitor::minDb, Monitor::maxDb, 0.1);
        fader.setSkewFactorFromMidPoint (-15.0);
        HelpCatalog::tag (fader, "monitor.level");
        fader.onValueChange = [this]
        {
            auto s = Monitor::get();
            s.levelDb = (float) fader.getValue();
            Monitor::set (ctx.studio.getEngine(), s);
        };

        addAndMakeVisible (meter);
        HelpCatalog::tag (meter, "monitor.meter");
        meter.onMenu = [this] { MeterStyle::showMenu (ctx); };
        meter.onUnit = [this] { MeterStyle::showUnits (ctx, {}, meter); };
        meter.source = [] (int ch) { return Monitor::getAndResetPeak (ch); };
        meter.reading = [] (int ch) { return Monitor::getReading (ch); };

        addAndMakeVisible (buttons);
        addAndMakeVisible (outBox);
        addAndMakeVisible (references);

        for (auto* l : { &title, &dbLabel, &latency })
        {
            addAndMakeVisible (l);
            l->setJustificationType (juce::Justification::centred);
        }

        title.setText (T ("CONTROL ROOM"), juce::dontSendNotification);
        title.setFont (juce::FontOptions (13.0f, juce::Font::bold));
        latency.setFont (juce::FontOptions (11.0f));
        latency.setColour (juce::Label::textColourId, txui::dim);
        HelpCatalog::tag (latency, "monitor.latency");
        startTimerHz (10);
        timerCallback();
    }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().reduced (2);
        txui::drawPanel (g, r, 6.0f);
        g.setColour (txui::warm);
        g.fillRoundedRectangle (r.toFloat().removeFromTop (4.0f), 2.0f);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (8, 8);
        title.setBounds (r.removeFromBottom (22));
        r.removeFromBottom (4);
        buttons.setBounds (r.removeFromBottom (22));
        r.removeFromBottom (4);
        references.setBounds (r.removeFromBottom (ReferenceSelector::height));
        r.removeFromBottom (4);
        outBox.setBounds (r.removeFromBottom (22));
        r.removeFromBottom (4);

        const int shown = juce::jlimit (2, juce::jmax (2, slots.size()), (r.getHeight() - 48 - minFader) / 21);
        for (int i = 0; i < slots.size(); ++i)
            slots[i]->setBounds (i < shown ? r.removeFromTop (21).reduced (0, 1) : juce::Rectangle<int>());

        r.removeFromTop (4);
        latency.setBounds (r.removeFromTop (18));
        r.removeFromTop (4);
        dbLabel.setBounds (r.removeFromTop (18));
        auto faderArea = r.reduced (0, 2);
        meter.setBounds (faderArea.removeFromRight (juce::jmax (42, MeterStyle::channelWidth())));
        fader.setBounds (faderArea);
    }

private:
    void timerCallback() override
    {
        auto e = ctx.edit();
        auto m = e != nullptr ? Monitor::of (*e) : nullptr;

        if (m == nullptr)
            return;

        if (! fader.isMouseButtonDown())
            fader.setValue (Monitor::get().levelDb, juce::dontSendNotification);

        dbLabel.setText (fader.getTextFromValue (fader.getValue()) + " dB", juce::dontSendNotification);
        const auto inserts = TrackHelpers::insertSlots (m->getPlugins());
        const bool full = std::find (inserts.begin(), inserts.end(), nullptr) == inserts.end();

        for (int i = 0; i < slots.size(); ++i)
        {
            auto* p = inserts[(size_t) i];
            slots[i]->update (m->getPlugins(), p);
            slots[i]->setEnabled (p != nullptr || ! full);
        }

        const double ms = m->getLatency() * 1000.0;
        latency.setText (ms < 0.05 ? T ("sin retraso") : T ("retraso ") + juce::String (ms, 1).replaceCharacter ('.', ',') + " ms", juce::dontSendNotification);
        latency.setColour (juce::Label::textColourId, ms > 12.0 ? txui::warm : txui::dim);

        outBox.update();
    }

    AppContext& ctx;
    juce::OwnedArray<InsertSlot> slots;
    DbFader fader;
    LevelMeter meter;
    MonitorButtons buttons { ctx };
    HardwareOutputBox outBox { ctx, true };
    ReferenceSelector references { ctx };
    juce::Label title, dbLabel, latency;
};

//==============================================================================
//  MixerView
//==============================================================================
/** Borde derecho de un canal: arrastrarlo cambia el ancho de todos. Doble clic: el de siempre. */
class MixerView::WidthGrip : public juce::Component
{
public:
    WidthGrip (MixerView& o, int i) : owner (o), index (i)
    {
        setMouseCursor (juce::MouseCursor::LeftRightResizeCursor);
        HelpCatalog::tag (*this, "mix.width");
    }

    void paint (juce::Graphics& g) override
    {
        if (isMouseOverOrDragging())
        {
            g.setColour (txui::accent.withAlpha (0.7f));
            g.fillRect (getWidth() / 2 - 1, 0, 2, getHeight());
        }
    }

    void mouseEnter (const juce::MouseEvent&) override          { repaint(); }
    void mouseExit (const juce::MouseEvent&) override           { repaint(); }
    void mouseDoubleClick (const juce::MouseEvent&) override    { owner.setStripWidth (defaultStripWidth); }

    void mouseDrag (const juce::MouseEvent& m) override
    {
        // El borde sigue al raton, aunque los canales de su izquierda tambien cambien
        if (m.mouseWasDraggedSinceMouseDown())
            owner.setStripWidth (juce::roundToInt ((float) m.getEventRelativeTo (&owner.stripHolder).x / (float) (index + 1)) - (MeterStyle::channelWidth() - 34));
    }

private:
    MixerView& owner;
    int index;
};

std::unique_ptr<juce::Component> MixerView::createStrip (AppContext& c, te::AudioTrack& t, std::function<void()> scan, std::function<bool (te::Plugin&)> onInsert)
{
    auto s = std::make_unique<ChannelStrip> (c, t, std::move (scan));
    s->setOnInsert (std::move (onInsert));
    return s;
}

int MixerView::stripWidth() const
{
    auto e = ctx.edit();
    return e == nullptr ? defaultStripWidth : juce::jlimit (minStripWidth, maxStripWidth, (int) e->state.getProperty (txStripWidth, defaultStripWidth));
}

void MixerView::setStripWidth (int w)
{
    if (auto e = ctx.edit())
        e->state.setProperty (txStripWidth, juce::jlimit (minStripWidth, maxStripWidth, w), nullptr);

    resized();
}

MixerView::MixerView (AppContext& c) : ctx (c)
{
    addAndMakeVisible (viewport);
    viewport.setViewedComponent (&stripHolder, false);
    viewport.setScrollBarsShown (false, true);
    MeterStyle::changes().addChangeListener (this);
    startTimerHz (4);
}

MixerView::~MixerView()
{
    MeterStyle::changes().removeChangeListener (this);
    strips.clear();
    master.reset();
    monitor.reset();
}

void MixerView::editChanged()
{
    grips.clear();
    strips.clear();
    master.reset();
    monitor.reset();
    signature = "-";
    rebuildIfNeeded();
}

void MixerView::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff101215));
}

void MixerView::resized()
{
    auto r = getLocalBounds().reduced (4);

    if (monitor != nullptr)
        monitor->setBounds (r.removeFromRight (monitorWidth + juce::jmax (0, MeterStyle::channelWidth() - 54)));

    if (master != nullptr)
        master->setBounds (r.removeFromRight (masterWidth));

    viewport.setBounds (r);
    const int h = r.getHeight() - (viewport.isHorizontalScrollBarShown() ? viewport.getScrollBarThickness() : 0);
    // Con medidores anchos el canal crece lo justo para que el fader no se estreche
    const int w = stripWidth() + MeterStyle::channelWidth() - 34;
    stripHolder.setSize (juce::jmax (r.getWidth(), strips.size() * w + 4), juce::jmax (100, h));

    for (int i = 0; i < strips.size(); ++i)
    {
        strips[i]->setBounds (i * w, 0, w, stripHolder.getHeight());
        grips[i]->setBounds ((i + 1) * w - 3, 0, 6, stripHolder.getHeight());
    }
}

void MixerView::changeListenerCallback (juce::ChangeBroadcaster*)
{
    resized();
    for (auto s : strips) s->resized();
    if (master != nullptr) master->resized();
    if (monitor != nullptr) monitor->resized();
}

static const char* commentsKey = "txMixComments";

bool MixerView::areCommentsShown (AppContext& c)
{
    return c.studio.getEngine().getPropertyStorage().getPropertiesFile().getBoolValue (commentsKey, true);
}

void MixerView::showComments (bool on)
{
    ctx.studio.getEngine().getPropertyStorage().getPropertiesFile().setValue (commentsKey, on);
    for (auto s : strips) s->setCommentShown (on);
}

void MixerView::timerCallback()
{
    rebuildIfNeeded();
    followSelection();
}

void MixerView::followSelection()
{
    if (ctx.selectedTracks == nullptr || ctx.edit() == nullptr) return;

    juce::Array<te::EditItemID> now;
    for (auto* t : ctx.selectedTracks()) now.add (t->itemID);
    if (now == lastChosen) return;

    // La que se acaba de elegir; si ya se ve entera, no se mueve nada
    for (int i = 0; i < strips.size(); ++i)
        if (auto* t = strips[i]->getTrack(); t != nullptr && now.contains (t->itemID) && ! lastChosen.contains (t->itemID))
        {
            const auto b = strips[i]->getBounds();
            const auto view = viewport.getViewArea();
            if (b.getX() < view.getX())                 viewport.setViewPosition (b.getX(), 0);
            else if (b.getRight() > view.getRight())    viewport.setViewPosition (b.getRight() - view.getWidth(), 0);
            break;
        }
    lastChosen = now;
}

void MixerView::rebuildIfNeeded()
{
    auto e = ctx.edit();
    juce::String sig;

    if (e != nullptr)
        for (auto t : Folders::visibleTracks (*e, Folders::View::mix))      // las carpetas plegadas ocultan su contenido
            sig << t->itemID.toString() << (Reference::is (*t) ? "r" : Listen::is (*t) ? "e" : "") << (TrackHelpers::isStereo (*t) ? "2" : "1") << ";";

    if (sig == signature)
        return;

    signature = sig;
    grips.clear();
    strips.clear();

    auto scan = [this] { if (onScanPluginsRequested) onScanPluginsRequested(); };

    if (e != nullptr)
    {
        for (auto t : Folders::visibleTracks (*e, Folders::View::mix))
        {
            stripHolder.addAndMakeVisible (strips.add (new ChannelStrip (ctx, *t, scan)));
            strips.getLast()->setCommentShown (areCommentsShown (ctx));
            strips.getLast()->setOnEdit ([this] (te::AudioTrack& tr) { if (onEditChannel) onEditChannel (tr); });
        }

        for (int i = 0; i < strips.size(); ++i)
            stripHolder.addAndMakeVisible (grips.add (new WidthGrip (*this, i)));       // encima de los canales

        if (master == nullptr)
        {
            master = std::make_unique<MasterStrip> (ctx, scan);
            addAndMakeVisible (*master);
            monitor = std::make_unique<MonitorStrip> (ctx, scan);
            addAndMakeVisible (*monitor);
        }
    }
    else
    {
        master.reset();
        monitor.reset();
    }

    resized();
}

} // namespace txs
