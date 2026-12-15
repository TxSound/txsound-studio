#include "MixerView.h"
#include "LevelMeter.h"
#include "engine/TrackHelpers.h"
#include "engine/MeterTapPlugin.h"

namespace txs
{

namespace
{
    constexpr int stripWidth = 100, masterWidth = 168;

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

            for (double db : { 12.0, 6.0, 0.0, -6.0, -12.0, -24.0, -48.0, -60.0 })
            {
                const float ty = bottom - (bottom - top) * (float) s.valueToProportionOfLength (db);
                const bool zero = db == 0.0;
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

        ~DbFader() override  { setLookAndFeel (nullptr); }

        juce::String getTextFromValue (double v) override  { return v <= -59.9 ? T ("-∞") : Fmt::db ((float) v); }
    };

    float faderToDb (double v)     { return v <= -59.9 ? -100.0f : (float) v; }
    double dbToFader (float db)    { return db <= -59.9f ? -60.0 : (double) db; }

    //==========================================================================
    /** Una ranura de insert (A..E). */
    struct InsertSlot : public juce::TextButton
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
                setButtonText (letter + "  " + p->getName());
                setColour (juce::TextButton::textColourOffId, p->isEnabled() ? txui::text : txui::dim.withAlpha (0.5f));
            }
        }

        void clicked (const juce::ModifierKeys& mods) override
        {
            if (list == nullptr)
                return;

            if (plugin == nullptr)
            {
                MixerView::showPluginMenu (ctx, *list, index, isMaster, onScan);
                return;
            }

            if (mods.isPopupMenu())
            {
                juce::PopupMenu m;
                te::Plugin::Ptr p (plugin.get());
                m.addSectionHeader (p->getName());
                m.addItem (T ("Abrir ventana"), [p] { p->showWindowExplicitly(); });
                m.addItem (p->isEnabled() ? T ("Bypass (desactivar)") : T ("Activar"), [p] { p->setEnabled (! p->isEnabled()); });
                m.addItem (T ("Cambiar plugin…"), [this, p]
                {
                    auto l = list;
                    auto slot = index;
                    p->removeFromParent();
                    MixerView::showPluginMenu (ctx, *l, slot, isMaster, onScan);
                });
                m.addSeparator();
                m.addItem (T ("Quitar"), [p] { p->removeFromParent(); });
                m.showMenuAsync ({});
                return;
            }

            plugin->showWindowExplicitly();
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            if (e.mods.isPopupMenu())
                clicked (e.mods);
            else
                juce::TextButton::mouseDown (e);
        }

        AppContext& ctx;
        int index;
        bool isMaster;
        te::PluginList* list = nullptr;
        te::Plugin::Ptr plugin;
        std::function<void()> onScan;
    };
}

//==============================================================================
//  Selector de plugins
//==============================================================================
void MixerView::showPluginMenu (AppContext& ctx, te::PluginList& list, int slot, bool isMaster,
                                std::function<void()> onScanRequested,
                                te::AudioTrack* instrumentTrack)
{
    auto e = ctx.edit();

    if (e == nullptr)
        return;

    auto& pm = e->engine.getPluginManager();
    auto types = pm.knownPluginList.getTypes();
    std::sort (types.begin(), types.end(), [] (const auto& a, const auto& b)
    {
        return a.manufacturerName.compareIgnoreCase (b.manufacturerName) < 0
            || (a.manufacturerName.equalsIgnoreCase (b.manufacturerName) && a.name.compareIgnoreCase (b.name) < 0);
    });

    te::Track::Ptr instrTrack (instrumentTrack);

    auto insert = [&ctx, listPtr = &list, slot, isMaster, instrTrack] (te::Plugin::Ptr p)
    {
        if (p == nullptr)
            return;

        if (auto ed = ctx.edit())
            ed->getUndoManager().beginNewTransaction (instrTrack != nullptr ? "Elegir instrumento" : "Insertar plugin");

        if (instrTrack != nullptr)
            TrackHelpers::setInstrument (*dynamic_cast<te::AudioTrack*> (instrTrack.get()), p);
        else
            TrackHelpers::insertPluginAt (*listPtr, p, slot, isMaster);

        p->showWindowExplicitly();
    };

    juce::PopupMenu menu;
    juce::PopupMenu txsound, internal;
    std::map<juce::String, juce::PopupMenu> byMaker;

    juce::PopupMenu instruments;
    std::map<juce::String, juce::PopupMenu> instrByMaker;

    for (auto& d : types)
    {
        if (d.isInstrument && instrumentTrack == nullptr)
            continue;

        auto item = [d, insert, &ctx]
        {
            if (auto ed = ctx.edit())
                insert (ed->getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, d));
        };

        if (d.manufacturerName.containsIgnoreCase ("TxSound") || d.name.startsWithIgnoreCase ("TxSound"))
            txsound.addItem (d.name, item);
        else if (d.isInstrument)
            instrByMaker[d.manufacturerName.isEmpty() ? T ("(Sin fabricante)") : d.manufacturerName].addItem (d.name, item);
        else
            byMaker[d.manufacturerName.isEmpty() ? T ("(Sin fabricante)") : d.manufacturerName].addItem (d.name, item);
    }

    auto addInternal = [&] (const juce::String& name, const char* xmlType)
    {
        internal.addItem (name, [insert, &ctx, xmlType, name]
        {
            juce::PluginDescription d;
            d.name = name;
            d.pluginFormatName = te::PluginManager::builtInPluginFormatName;
            d.fileOrIdentifier = xmlType;

            if (auto ed = ctx.edit())
                insert (ed->getPluginCache().createNewPlugin (xmlType, d));
        });
    };

    addInternal (T ("Ecualizador (4 bandas)"), te::EqualiserPlugin::xmlTypeName);
    addInternal (T ("Compresor"), te::CompressorPlugin::xmlTypeName);
    addInternal (T ("Reverb"), te::ReverbPlugin::xmlTypeName);
    addInternal (T ("Delay"), te::DelayPlugin::xmlTypeName);
    addInternal (T ("Chorus"), te::ChorusPlugin::xmlTypeName);
    addInternal (T ("Phaser"), te::PhaserPlugin::xmlTypeName);

    menu.addSectionHeader (instrumentTrack != nullptr ? T ("Instrumento")
                                                      : T ("Insert ") + juce::String::charToString ((juce::juce_wchar) ('A' + slot)));

    if (txsound.getNumItems() > 0)
        menu.addSubMenu ("TxSound", txsound);

    if (! instrByMaker.empty())
    {
        juce::PopupMenu inst;

        for (auto& [maker, sub] : instrByMaker)
            inst.addSubMenu (maker, sub);

        menu.addSubMenu (T ("Instrumentos VST3"), inst);
    }

    if (! byMaker.empty())
    {
        juce::PopupMenu vst3;

        for (auto& [maker, sub] : byMaker)
            vst3.addSubMenu (maker, sub);

        menu.addSubMenu (instrumentTrack != nullptr ? T ("Otros plugins VST3") : "VST3", vst3);
    }

    if (instrumentTrack == nullptr)
        menu.addSubMenu (T ("Básicos (incluidos)"), internal);

    menu.addSeparator();

    if (types.isEmpty())
        menu.addItem (T ("Aún no hay plugins VST3: buscar plugins…"), [onScanRequested] { if (onScanRequested) onScanRequested(); });
    else
        menu.addItem (T ("Buscar plugins nuevos…"), [onScanRequested] { if (onScanRequested) onScanRequested(); });

    menu.showMenuAsync ({});
}

//==============================================================================
//  Tira de canal
//==============================================================================
class MixerView::ChannelStrip : public juce::Component,
                                private juce::Timer
{
public:
    ChannelStrip (AppContext& c, te::AudioTrack& t, std::function<void()> scan) : ctx (c), track (&t)
    {
        for (int i = 0; i < TrackHelpers::maxInserts; ++i)
        {
            auto s = slots.add (new InsertSlot (ctx, i, false));
            s->onScan = scan;
            addAndMakeVisible (s);
        }

        isInstrument = TrackHelpers::isInstrumentTrack (*track);
        addAndMakeVisible (input);
        HelpCatalog::tag (input, "mix.input");
        input.onChange = [this] { inputChanged(); };
        populateInputs();

        if (isInstrument)
        {
            input.setVisible (false);
            addAndMakeVisible (instrumentButton);
            HelpCatalog::tag (instrumentButton, "mix.instrument");
            instrumentButton.setWantsKeyboardFocus (false);
            instrumentButton.onClick = [this] { instrumentClicked(); };
            scanCallback = scan;
        }

        pan.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        pan.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        pan.setRange (-1.0, 1.0, 0.01);
        pan.setDoubleClickReturnValue (true, 0.0);
        pan.setWantsKeyboardFocus (false);
        HelpCatalog::tag (pan, "mix.pan");
        addAndMakeVisible (pan);
        addAndMakeVisible (panLabel);
        panLabel.setJustificationType (juce::Justification::centred);
        panLabel.setFont (juce::FontOptions (10.0f));
        panLabel.setColour (juce::Label::textColourId, txui::dim);

        HelpCatalog::tag (fader, "mix.fader");
        addAndMakeVisible (fader);
        addAndMakeVisible (dbLabel);
        dbLabel.setJustificationType (juce::Justification::centred);
        dbLabel.setFont (juce::FontOptions (11.0f));

        HelpCatalog::tag (meter, "mix.meter");
        addAndMakeVisible (meter);

        for (auto* b : { &arm, &solo, &mute })
        {
            b->setWantsKeyboardFocus (false);
            addAndMakeVisible (b);
        }

        arm.setColour (juce::TextButton::buttonOnColourId, txui::hot);
        solo.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xffe8c547));
        mute.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xff4f8be0));
        HelpCatalog::tag (arm, "track.arm");
        HelpCatalog::tag (solo, "track.solo");
        HelpCatalog::tag (mute, "track.mute");
        arm.onClick  = [this] { TrackHelpers::setArmed (*track, ! TrackHelpers::isArmed (*track)); };
        solo.onClick = [this] { track->setSolo (! track->isSolo (false)); };
        mute.onClick = [this] { track->setMute (! track->isMuted (false)); };

        addAndMakeVisible (name);
        name.setJustificationType (juce::Justification::centred);
        name.setFont (juce::FontOptions (12.0f, juce::Font::bold));

        if (auto vp = track->getVolumePlugin())
        {
            volume = vp;
            fader.onValueChange = [this] { if (volume) volume->setVolumeDb (faderToDb (fader.getValue())); };
            pan.onValueChange   = [this] { if (volume) volume->setPan ((float) pan.getValue()); };
        }

        if (auto lm = track->getLevelMeterPlugin())
        {
            levelPlugin = lm;
            lm->measurer.addClient (levelClient);
            meter.source = [this] (int ch) { return levelClient.getAndClearAudioLevel (ch).dB; };
        }

        meter.numChannels = [this] { return TrackHelpers::isStereo (*track) ? 2 : 1; };
        startTimerHz (8);
        timerCallback();
    }

    ~ChannelStrip() override
    {
        if (auto lm = dynamic_cast<te::LevelMeterPlugin*> (levelPlugin.get()))
            lm->measurer.removeClient (levelClient);
    }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().reduced (2).toFloat();
        txui::drawPanel (g, r.toNearestInt(), 6.0f);
        g.setColour (track->getColour());
        g.fillRoundedRectangle (r.removeFromTop (4.0f), 2.0f);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (6, 6);
        name.setBounds (r.removeFromBottom (22));
        r.removeFromBottom (2);

        auto buttons = r.removeFromBottom (24);
        const int bw = buttons.getWidth() / 3;
        arm.setBounds (buttons.removeFromLeft (bw).reduced (1));
        solo.setBounds (buttons.removeFromLeft (bw).reduced (1));
        mute.setBounds (buttons.reduced (1));
        r.removeFromBottom (4);

        input.setBounds (r.getX(), r.getY(), r.getWidth(), 22);
        instrumentButton.setBounds (r.removeFromTop (22));
        r.removeFromTop (4);

        for (auto s : slots)
            s->setBounds (r.removeFromTop (19).reduced (0, 1));

        r.removeFromTop (2);
        auto panArea = r.removeFromTop (40);
        panLabel.setBounds (panArea.removeFromBottom (12));
        pan.setBounds (panArea.withSizeKeepingCentre (36, 28));

        dbLabel.setBounds (r.removeFromTop (16));
        auto faderArea = r.reduced (0, 0);
        meter.setBounds (faderArea.removeFromRight (34));
        fader.setBounds (faderArea);
    }

    te::AudioTrack* getTrack() const { return track.get(); }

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
            MixerView::showPluginMenu (ctx, track->pluginList, 0, false, scanCallback, track.get());
            return;
        }

        te::Plugin::Ptr p (instr);
        juce::PopupMenu m;
        m.addSectionHeader (p->getName());
        m.addItem (T ("Abrir ventana"), [p] { p->showWindowExplicitly(); });
        m.addItem (p->isEnabled() ? T ("Bypass (desactivar)") : T ("Activar"), [p] { p->setEnabled (! p->isEnabled()); });
        m.addItem (T ("Cambiar instrumento…"), [this]
        {
            MixerView::showPluginMenu (ctx, track->pluginList, 0, false, scanCallback, track.get());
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
        name.setText (track->getName(), juce::dontSendNotification);

        if (volume != nullptr)
        {
            if (! fader.isMouseButtonDown())
                fader.setValue (dbToFader (volume->getVolumeDb()), juce::dontSendNotification);

            if (! pan.isMouseButtonDown())
                pan.setValue (volume->getPan(), juce::dontSendNotification);

            dbLabel.setText (fader.getTextFromValue (fader.getValue()), juce::dontSendNotification);
            const auto pv = pan.getValue();
            panLabel.setText (std::abs (pv) < 0.005 ? "C" : (pv < 0 ? "L" : "R") + juce::String (juce::roundToInt (std::abs (pv) * 100)),
                              juce::dontSendNotification);
        }

        if (isInstrument)
        {
            auto* instr = TrackHelpers::getInstrument (*track);
            instrumentButton.setButtonText (instr != nullptr ? T ("♪  ") + instr->getName() : T ("♪  Instrumento  +"));
            instrumentButton.setColour (juce::TextButton::textColourOffId, instr != nullptr ? txui::text : txui::dim.withAlpha (0.6f));
            arm.setEnabled (false);
        }

        auto inserts = TrackHelpers::getInserts (track->pluginList);

        for (int i = 0; i < slots.size(); ++i)
        {
            slots[i]->update (track->pluginList, i < inserts.size() ? inserts[i] : nullptr);
            slots[i]->setEnabled (i <= inserts.size());
        }

        arm.setToggleState (TrackHelpers::isArmed (*track), juce::dontSendNotification);
        solo.setToggleState (track->isSolo (false), juce::dontSendNotification);
        mute.setToggleState (track->isMuted (false), juce::dontSendNotification);

        if (++inputTick % 16 == 0 && ! input.isPopupActive())
            populateInputs();
    }

    AppContext& ctx;
    te::AudioTrack::Ptr track;
    te::VolumeAndPanPlugin::Ptr volume;
    te::Plugin::Ptr levelPlugin;
    te::LevelMeasurer::Client levelClient;
    juce::Array<te::WaveInputDevice*> inputs;
    int inputTick = 0;

    juce::ComboBox input;
    juce::OwnedArray<InsertSlot> slots;
    bool isInstrument = false;
    juce::TextButton instrumentButton;
    std::function<void()> scanCallback;
    juce::Slider pan;
    juce::Label panLabel, dbLabel, name;
    DbFader fader;
    LevelMeter meter;
    juce::TextButton arm { "R" }, solo { "S" }, mute { "M" };
};

//==============================================================================
//  Master
//==============================================================================
class MixerView::MasterStrip : public juce::Component,
                               private juce::Timer
{
public:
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

        HelpCatalog::tag (meter, "mix.meter");
        addAndMakeVisible (meter);
        meter.source = [this] (int ch)
        {
            if (auto e = ctx.edit())
                if (auto tap = MeterTapPlugin::findOnMaster (*e))
                    return tap->getAndResetPeak (ch);

            return -100.0f;
        };

        for (auto* l : { &title, &dbLabel, &lufsM, &lufsS, &lufsI, &corrLabel, &normLabel })
        {
            addAndMakeVisible (l);
            l->setJustificationType (juce::Justification::centredLeft);
        }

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

        startTimerHz (10);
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

        for (auto s : slots)
            s->setBounds (r.removeFromTop (21).reduced (0, 1));

        r.removeFromTop (8);
        lufsArea = r.removeFromTop (84);
        auto la = lufsArea.reduced (8, 4);
        lufsM.setBounds (la.removeFromTop (19));
        lufsS.setBounds (la.removeFromTop (19));
        lufsI.setBounds (la.removeFromTop (19));
        normLabel.setBounds (la);
        r.removeFromTop (6);
        corrLabel.setBounds (r.removeFromTop (14));
        corrBar = r.removeFromTop (12);
        r.removeFromTop (6);
        dbLabel.setBounds (r.removeFromTop (18));

        auto faderArea = r.reduced (0, 2);
        meter.setBounds (faderArea.removeFromRight (46));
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

        auto inserts = TrackHelpers::getInserts (e->getMasterPluginList());

        for (int i = 0; i < slots.size(); ++i)
        {
            slots[i]->update (e->getMasterPluginList(), i < inserts.size() ? inserts[i] : nullptr);
            slots[i]->setEnabled (i <= inserts.size());
        }

        if (auto tap = MeterTapPlugin::findOnMaster (*e))
        {
            auto fmt = [] (float v) { return v <= -69.0f ? T ("—") : juce::String (v, 1); };
            lufsM.setText ("M   " + fmt (tap->getMomentary()) + " LUFS", juce::dontSendNotification);
            lufsS.setText ("S   " + fmt (tap->getShortTerm()) + " LUFS", juce::dontSendNotification);
            lufsI.setText ("I   " + fmt (tap->getIntegrated()) + " LUFS", juce::dontSendNotification);
            correlation = tap->getCorrelation();
            corrLabel.setText (T ("Correlación  ") + juce::String (correlation, 2), juce::dontSendNotification);

            const float target = (float) e->state.getProperty ("txLoudnessTarget", -16.0f);
            normLabel.setText (T ("Objetivo: ") + juce::String (target, 0) + " LUFS", juce::dontSendNotification);

            const float integ = tap->getIntegrated();
            lufsI.setColour (juce::Label::textColourId,
                             integ <= -69.0f ? txui::dim : std::abs (integ - target) <= 1.0f ? txui::ok : txui::warm);
        }

        repaint (corrBar.expanded (2));
    }

    AppContext& ctx;
    juce::OwnedArray<InsertSlot> slots;
    DbFader fader;
    LevelMeter meter;
    juce::Label title, dbLabel, lufsM, lufsS, lufsI, corrLabel, normLabel;
    juce::Rectangle<int> lufsArea, corrBar;
    float correlation = 1.0f;
};

//==============================================================================
//  MixerView
//==============================================================================
MixerView::MixerView (AppContext& c) : ctx (c)
{
    addAndMakeVisible (viewport);
    viewport.setViewedComponent (&stripHolder, false);
    viewport.setScrollBarsShown (false, true);
    startTimerHz (4);
}

MixerView::~MixerView()
{
    strips.clear();
    master.reset();
}

void MixerView::editChanged()
{
    strips.clear();
    master.reset();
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

    if (master != nullptr)
        master->setBounds (r.removeFromRight (masterWidth));

    viewport.setBounds (r);
    const int h = r.getHeight() - (viewport.isHorizontalScrollBarShown() ? viewport.getScrollBarThickness() : 0);
    stripHolder.setSize (juce::jmax (r.getWidth(), strips.size() * stripWidth), juce::jmax (100, h));

    for (int i = 0; i < strips.size(); ++i)
        strips[i]->setBounds (i * stripWidth, 0, stripWidth, stripHolder.getHeight());
}

void MixerView::timerCallback()
{
    rebuildIfNeeded();
}

void MixerView::rebuildIfNeeded()
{
    auto e = ctx.edit();
    juce::String sig;

    if (e != nullptr)
        for (auto t : te::getAudioTracks (*e))
            sig << t->itemID.toString() << ";";

    if (sig == signature)
        return;

    signature = sig;
    strips.clear();

    auto scan = [this] { if (onScanPluginsRequested) onScanPluginsRequested(); };

    if (e != nullptr)
    {
        for (auto t : te::getAudioTracks (*e))
            stripHolder.addAndMakeVisible (strips.add (new ChannelStrip (ctx, *t, scan)));

        if (master == nullptr)
        {
            master = std::make_unique<MasterStrip> (ctx, scan);
            addAndMakeVisible (*master);
        }
    }
    else
    {
        master.reset();
    }

    resized();
}

} // namespace txs
