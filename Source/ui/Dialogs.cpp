#include "Dialogs.h"
#include "MainKey.h"
#include "WindowPlace.h"
#include "FormatCheck.h"
#include "Notice.h"
#include "OfflinePanel.h"
#include "engine/OfflineChain.h"
#include "engine/PreRecord.h"
#include "engine/VideoFile.h"
#include "AggregatePanel.h"
#include "OutputCheckPanel.h"
#include "engine/NewTracks.h"
#include "BinaryData.h"
#include "PluginManagerPanel.h"
#include "engine/Templates.h"
#include "engine/UserTemplates.h"
#include "engine/TrackHelpers.h"
#include "ExportDialog.h"
#include "DeliveryPanel.h"
#include "engine/SessionName.h"
#include "MarkerWindow.h"
#include "UiScale.h"
#include "MeterStyle.h"
#include "ShortcutEditor.h"
#include "ui/Logo.h"
#include "engine/VideoFile.h"

#include "engine/Controllers.h"
#include "engine/StudioMackie.h"
#include "engine/FaderCalibrator.h"

namespace txs
{

//==============================================================================
//  Pantalla de inicio
//==============================================================================
StartScreen::StartScreen (AppContext& c) : ctx (c)
{
    logo = tx::logoImage (tx::LogoColor::blanco, 160);   // logo comun de la suite (txsound-common)

    newTitle.setText (T ("Nueva sesión"), juce::dontSendNotification);
    recentTitle.setText (T ("Sesiones recientes"), juce::dontSendNotification);

    for (auto* l : { &newTitle, &recentTitle })
    {
        l->setFont (juce::FontOptions (20.0f, juce::Font::bold));
        l->setColour (juce::Label::textColourId, txui::accent);
        addAndMakeVisible (l);
    }

    nameLabel.setText ("Nombre", juce::dontSendNotification);
    templateLabel.setText ("Plantilla", juce::dontSendNotification);

    locationLabel.setText (T ("Guardar en"), juce::dontSendNotification);

    for (auto* l : { &nameLabel, &templateLabel, &locationLabel })
    {
        l->setColour (juce::Label::textColourId, txui::dim);
        addAndMakeVisible (l);
    }

    nameEditor.setText (T ("Sesión ") + juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H%M"));
    nameEditor.setFont (juce::FontOptions (15.0f));
    addAndMakeVisible (nameEditor);
    dateFirst.setToggleState (ctx.studio.getEngine().getPropertyStorage().getPropertiesFile().getBoolValue (SessionName::dateFirstKey), juce::dontSendNotification);
    dateFirst.onClick = [this] { ctx.studio.getEngine().getPropertyStorage().getPropertiesFile().setValue (SessionName::dateFirstKey, dateFirst.getToggleState()); };
    HelpCatalog::tag (dateFirst, "start.date");
    addAndMakeVisible (dateFirst);

    locationPath.setText (StudioEngine::getSessionsFolder().getFullPathName(), juce::dontSendNotification);
    locationPath.setColour (juce::Label::textColourId, txui::text);
    locationPath.setFont (juce::FontOptions (13.0f));
    locationPath.setMinimumHorizontalScale (0.7f);
    addAndMakeVisible (locationPath);

    locationButton.onClick = [this]
    {
        locationChooser = std::make_shared<juce::FileChooser> (T ("Carpeta donde se guardan las sesiones"),
                                                               StudioEngine::getSessionsFolder());
        locationChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                                      [this] (const juce::FileChooser& fc)
                                      {
                                          if (fc.getResult().isDirectory())
                                          {
                                              ctx.studio.setSessionsFolder (fc.getResult());
                                              locationPath.setText (StudioEngine::getSessionsFolder().getFullPathName(),
                                                                    juce::dontSendNotification);
                                          }
                                      });
    };
    addAndMakeVisible (locationButton);

    fillTemplates();
    templateBox.setSelectedId (2, juce::dontSendNotification);   // Voz
    templateBox.onChange = [this] { updateTemplateInfo(); };
    addAndMakeVisible (templateBox);

    // Timecode de la sesion: fps e inicio (se pueden cambiar despues en Archivo > Timecode de la sesion)
    rateLabel.setText (T ("Frecuencia (fps)"), juce::dontSendNotification);
    startLabel.setText (T ("Inicio"), juce::dontSendNotification);
    for (auto* l : { &rateLabel, &startLabel })
    {
        l->setColour (juce::Label::textColourId, txui::dim);
        addAndMakeVisible (l);
    }

    {
        int rid = 1;
        for (auto& r : tc::rates())
        {
            rateBox.addItem (T (r.name), rid);
            if (&r == &tc::defaultRate()) rateBox.setSelectedId (rid, juce::dontSendNotification);
            ++rid;
        }
    }
    addAndMakeVisible (rateBox);

    // Audio de la sesion (0.65)
    soundLabel.setText (T ("Muestreo"), juce::dontSendNotification);
    bitsLabel.setText (T ("Grabar a"), juce::dontSendNotification);
    panLabel.setText (T ("Ley de panorama"), juce::dontSendNotification);
    for (auto* x : { &soundLabel, &bitsLabel, &panLabel })
    {
        x->setColour (juce::Label::textColourId, txui::dim);
        addAndMakeVisible (x);
    }
    for (int r : { 44100, 48000, 88200, 96000 }) soundRate.addItem (SessionFormat::rateText (r), r);
    soundRate.setSelectedId (48000, juce::dontSendNotification);
    soundBits.addItem (T ("24 bits"), 24);
    soundBits.addItem (T ("32 bits flotante"), 32);
    soundBits.setSelectedId (24, juce::dontSendNotification);
    for (auto& c : PanLaw::choices()) panLaw.addItem (T (c.name), panLaw.getNumItems() + 1);
    panLaw.setSelectedId (PanLaw::indexOf (PanLaw::forNewSessions) + 1, juce::dontSendNotification);
    panHelp.setFont (juce::FontOptions (12.0f));
    panHelp.setColour (juce::Label::textColourId, txui::dim);
    panHelp.setMinimumHorizontalScale (0.75f);
    panHelp.setBorderSize ({ 0, 2, 0, 2 });
    panLaw.onChange = [this]
    {
        const auto& c = PanLaw::choices()[(size_t) juce::jlimit (0, (int) PanLaw::choices().size() - 1, panLaw.getSelectedId() - 1)];
        panHelp.setText (T ("Panorama, ") + T (c.name) + ": " + T (c.help), juce::dontSendNotification);
    };
    panLaw.onChange();
    addAndMakeVisible (panHelp);
    for (auto* b : { &soundRate, &soundBits, &panLaw }) addAndMakeVisible (b);
    HelpCatalog::tag (soundRate, "session.sound");
    HelpCatalog::tag (soundBits, "session.sound");
    HelpCatalog::tag (panLaw, "session.pan");
    HelpCatalog::tag (materialButton, "session.material");
    materialButton.onClick = [this] { readMaterial(); };
    addAndMakeVisible (materialButton);
    folderButton.onClick = [this] { if (onFolder) onFolder ({}); };
    HelpCatalog::tag (folderButton, "intake");
    addAndMakeVisible (folderButton);
    guideButton.onClick = [this] { if (onGuide) onGuide(); };
    HelpCatalog::tag (guideButton, "guide.panel");
    addAndMakeVisible (guideButton);
    addChildComponent (connectButton);
    HelpCatalog::tag (*this, "start.new");
    HelpCatalog::tag (templateBox, "start.template");
    HelpCatalog::tag (templateInfo, "start.template");
    HelpCatalog::tag (locationButton, "start.folder");
    HelpCatalog::tag (locationPath, "start.folder");
    HelpCatalog::tag (recentList, "start.recent");
    HelpCatalog::tag (openButton, "start.recent");
    HelpCatalog::tag (openRecentButton, "start.recent");
    HelpCatalog::tag (rateBox, "session.rate");

    startEditor.setText ("00:00:00:00");
    startEditor.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 15.0f, juce::Font::plain));
    startEditor.setJustification (juce::Justification::centred);
    addAndMakeVisible (startEditor);
    startUnit.addItem ("Timecode", 1);
    startUnit.addItem (T ("Compases"), 2);
    startUnit.setSelectedId (1, juce::dontSendNotification);
    startUnit.onChange = [this] { startEditor.setText (startUnit.getSelectedId() == 2 ? "1" : "00:00:00:00", false); };
    HelpCatalog::tag (startUnit, "session.start");
    addAndMakeVisible (startUnit);
    HelpCatalog::tag (startEditor, "session.start");

    templateInfo.setJustificationType (juce::Justification::topLeft);
    templateInfo.setColour (juce::Label::textColourId, txui::text);
    templateInfo.setFont (juce::FontOptions (14.0f));
    addAndMakeVisible (templateInfo);
    updateTemplateInfo();

    MainKey::accept (createButton);
    createButton.onClick = [this]
    {
        auto idx = templateBox.getSelectedId() - 1;

        const auto ridx = rateBox.getSelectedId() - 1;
        const auto& rate = juce::isPositiveAndBelow (ridx, (int) tc::rates().size()) ? tc::rates()[(size_t) ridx] : tc::defaultRate();

        if (onCreate && juce::isPositiveAndBelow (idx, templateIds.size()))
            onCreate (getSessionName(), templateIds[idx], rate.id, startUnit.getSelectedId() == 2 ? juce::String ("00:00:00:00") : startEditor.getText(), getSound());
    };
    addAndMakeVisible (createButton);

    openButton.onClick = [this]
    {
        auto chooser = std::make_shared<juce::FileChooser> (T ("Abrir sesión"), StudioEngine::getSessionsFolder(),
                                                            juce::String ("*") + StudioEngine::sessionExtension);
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [this, chooser] (const juce::FileChooser& fc)
                              {
                                  if (fc.getResult().existsAsFile() && onOpen)
                                      onOpen (fc.getResult());
                              });
    };
    addAndMakeVisible (openButton);

    openRecentButton.onClick = [this]
    {
        auto row = recentList.getSelectedRow();

        if (juce::isPositiveAndBelow (row, recent.size()) && onOpen)
            onOpen (juce::File (recent[row]));
    };
    addAndMakeVisible (openRecentButton);

    recentList.setModel (this);
    recentList.setRowHeight (38);
    recentList.setColour (juce::ListBox::backgroundColourId, juce::Colour (0xff15181c));
    addAndMakeVisible (recentList);

    refresh();
}

StudioEngine::Sound StartScreen::getSound() const
{
    const auto i = (size_t) juce::jlimit (0, (int) PanLaw::choices().size() - 1, panLaw.getSelectedId() - 1);
    return { { (double) soundRate.getSelectedId(), soundBits.getSelectedId() }, PanLaw::choices()[i].law, startUnit.getSelectedId() == 2 ? juce::jlimit (1, 9999, startEditor.getText().getIntValue()) : 0 };
}

juce::String StartScreen::getSessionName() const
{
    return dateFirst.getToggleState() ? SessionName::withDate (nameEditor.getText(), juce::Time::getCurrentTime()) : nameEditor.getText();
}

void StartScreen::readMaterial()
{
    locationChooser = std::make_shared<juce::FileChooser> (T ("El material: audios, vídeos o una carpeta"), juce::File::getSpecialLocation (juce::File::userHomeDirectory));
    locationChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::canSelectDirectories | juce::FileBrowserComponent::canSelectMultipleItems,
                                  [this] (const juce::FileChooser& fc) { if (! fc.getResults().isEmpty()) propose (fc.getResults()); });
}

struct StartScreen::Material
{
    std::optional<SessionFormat::Proposal> audio;
    const tc::Rate* fps = nullptr;              // solo si todos los videos van igual
    bool mixed = false;
};

StartScreen::~StartScreen()
{
    stopReading = true;
    reader.removeAllJobs (true, 20000);
}

void StartScreen::propose (const juce::Array<juce::File>& chosen)
{
    // Una carpeta grande o en red tarda: se lee en otro hilo y la ventana sigue viva
    if (proposing) return;
    proposing = true;
    materialButton.setEnabled (false);
    materialButton.setButtonText (T ("Leyendo…"));

    auto& e = ctx.studio.getEngine();
    const auto known = e.getAudioFileFormatManager().readFormatManager.getWildcardForAllFormats().removeCharacters ("*");
    reader.addJob ([this, &e, chosen, known, safe = juce::Component::SafePointer<StartScreen> (this)]
    {
        constexpr int most = 300, mostSeen = 20000;         // de sobra para saberlo
        int seen = 0;
        juce::Array<juce::File> audio, video;
        auto take = [&] (const juce::File& f)
        {
            if (VideoFile::isVideo (f)) { if (video.size() < 20) video.add (f); }
            else if (audio.size() < most && f.hasFileExtension (known)) audio.add (f);
        };
        for (auto& f : chosen)
        {
            if (! f.isDirectory()) { take (f); continue; }
            for (auto& x : juce::RangedDirectoryIterator (f, true)) { take (x.getFile()); if (audio.size() >= most || ++seen >= mostSeen || stopReading) break; }
        }

        Material m;
        m.audio = SessionFormat::propose (e, audio, [this] { return stopReading.load(); });
        for (auto& f : video)
        {
            if (stopReading) return;
            juce::String error;
            const auto s = VideoFile::open (f, error, 64, 64);
            if (s == nullptr) continue;
            const tc::Rate* r = nullptr;
            for (auto& x : tc::rates()) if (r == nullptr && ! x.drop && x.num * s->info().fpsDen == s->info().fpsNum * x.den) r = &x;
            if (s->info().startTc.containsChar (';')) for (auto& x : tc::rates()) if (r != nullptr && x.drop && x.num == r->num && x.den == r->den) { r = &x; break; }
            m.mixed = m.mixed || (r != nullptr && m.fps != nullptr && r != m.fps);
            if (r != nullptr) m.fps = r;
        }
        if (stopReading) return;
        juce::MessageManager::callAsync ([safe, m] { if (safe != nullptr) safe->showProposal (m); });
    });
}

void StartScreen::showProposal (const Material& m)
{
    proposing = false;
    materialButton.setEnabled (true);
    materialButton.setButtonText (T ("Según el material…"));

    juce::StringArray say;
    if (const auto& p = m.audio)
    {
        const int rate = juce::roundToInt (p->format.rate);
        if (soundRate.indexOfItemId (rate) >= 0) soundRate.setSelectedId (rate, juce::dontSendNotification);
        soundBits.setSelectedId (p->format.bits, juce::dontSendNotification);
        say.add (T ("Audio: ") + SessionFormat::describe (p->format) + (p->different > 0 ? T (". Van a otra frecuencia ") + juce::String (p->different) + T (" de ") + juce::String (p->read) : juce::String()) + ".");
    }

    if (m.mixed) say.add (T ("Vídeo: hay varios fps; elígelos tú."));
    else if (auto* fps = m.fps)
    {
        rateBox.setSelectedId ((int) (fps - tc::rates().data()) + 1, juce::dontSendNotification);
        say.add (T ("Vídeo: ") + T (fps->name) + ".");
    }
    updateTemplateInfo();
    templateInfo.setText ((say.isEmpty() ? T ("Ahí no hay audio ni vídeo que se pueda leer.") : T ("Propuesto según el material. ") + say.joinIntoString (" ")) + "\n\n" + templateInfo.getText(), juce::dontSendNotification);
}

void StartScreen::chooseTemplate (const juce::String& templateId)
{
    if (const int i = templateIds.indexOf (templateId); i >= 0)
        templateBox.setSelectedId (i + 1, juce::sendNotificationSync);
}

void StartScreen::fillTemplates()
{
    const auto was = templateIds[templateBox.getSelectedId() - 1];
    templateIds.clear();
    templateBox.clear (juce::dontSendNotification);

    for (auto& t : Templates::getAll())
    {
        templateIds.add (t.id);
        templateBox.addItem (t.name, templateIds.size());
    }

    const auto own = UserTemplates::sessions();
    if (! own.empty()) templateBox.addSeparator();

    for (auto& t : own)
    {
        templateIds.add (t.id());
        templateBox.addItem (t.label(), templateIds.size());
    }

    templateBox.setSelectedId (juce::jmax (0, templateIds.indexOf (was)) + 1, juce::dontSendNotification);
}

bool StartScreen::isInterestedInFileDrag (const juce::StringArray& files)
{
    const juce::File f (files[0]);
    return files.size() == 1 && (f.hasFileExtension ("zip") || f.isDirectory());
}

void StartScreen::filesDropped (const juce::StringArray& files, int, int)
{
    if (onFolder && isInterestedInFileDrag (files)) onFolder (juce::File (files[0]));
}

void StartScreen::updateTemplateInfo()
{
    auto idx = templateBox.getSelectedId() - 1;

    if (const auto own = UserTemplates::findSession (templateIds[idx]))
    {
        const auto info = UserTemplates::infoOf (*own);
        templateInfo.setText (T ("Plantilla propia, del perfil ") + own->profile + ".\n\n" + T ("Pistas: ") + info.tracks, juce::dontSendNotification);

        for (size_t i = 0; i < tc::rates().size(); ++i)
            if (info.rateId == tc::rates()[i].id) rateBox.setSelectedId ((int) i + 1, juce::dontSendNotification);
        if (info.startTc.isNotEmpty()) { startUnit.setSelectedId (1, juce::dontSendNotification); startEditor.setText (info.startTc, false); }
        return;
    }

    if (! juce::isPositiveAndBelow (idx, (int) Templates::getAll().size()))
        return;

    auto& t = Templates::getAll()[(size_t) idx];
    juce::String s = t.description + "\n\n" + Templates::describe (t);

    s << T ("Exportación: ") << T (t.loudnessNorm.toRawUTF8());
    templateInfo.setText (s, juce::dontSendNotification);
}

void StartScreen::refresh()
{
    connectButton.setVisible (connectButton.refresh());
    fillTemplates();                            // puede haber guardado una
    updateTemplateInfo();
    recent = ctx.studio.getRecentSessions();
    recentList.updateContent();
    recentList.repaint();
    openRecentButton.setEnabled (! recent.isEmpty());

    if (! recent.isEmpty())
        recentList.selectRow (0);
}

int StartScreen::getNumRows()     { return recent.size(); }

void StartScreen::paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected)
{
    if (! juce::isPositiveAndBelow (row, recent.size()))
        return;

    juce::File f (recent[row]);

    if (selected)
    {
        g.setColour (txui::accent.withAlpha (0.2f));
        g.fillRect (0, 0, w, h);
    }

    g.setColour (txui::text);
    g.setFont (juce::FontOptions (14.0f, juce::Font::bold));
    g.drawText (f.getFileNameWithoutExtension(), 10, 2, w - 20, 18, juce::Justification::centredLeft);
    g.setColour (txui::dim);
    g.setFont (juce::FontOptions (11.0f));
    g.drawText ((f.existsAsFile() ? f.getLastModificationTime().formatted ("%d/%m/%Y %H:%M") : juce::String ("No encontrada"))
                    + "   " + f.getParentDirectory().getFullPathName(),
                10, 19, w - 20, 16, juce::Justification::centredLeft);
}

void StartScreen::listBoxItemDoubleClicked (int row, const juce::MouseEvent&)
{
    if (juce::isPositiveAndBelow (row, recent.size()) && onOpen)
        onOpen (juce::File (recent[row]));
}

void StartScreen::paint (juce::Graphics& g)
{
    g.setGradientFill (juce::ColourGradient (txui::bgTop, 0, 0, txui::bgBottom, 0, (float) getHeight(), false));
    g.fillAll();

    auto r = getLocalBounds().reduced (40, 30);
    const int headH = headHeight();
    auto head = r.removeFromTop (headH);

    if (logo.isValid())
        g.drawImageWithin (logo, head.getX(), head.getY(), headH - 10, headH - 10, juce::RectanglePlacement::centred);

    g.setColour (txui::text);
    g.setFont (juce::FontOptions (headH < 90 ? 25.0f : 32.0f, juce::Font::bold));
    g.drawText (TXSTUDIO_PRODUCT_NAME, head.withTrimmedLeft (headH + 10).removeFromTop (headH * 5 / 9), juce::Justification::bottomLeft);
    g.setColour (txui::dim);
    g.setFont (juce::FontOptions (14.0f));
    g.drawText (T ("Tu primer estudio. Los mismos conceptos que Pro Tools y Nuendo.   v") + TXSTUDIO_VERSION,
                head.withTrimmedLeft (headH + 10).withTrimmedTop (headH * 5 / 9 + 2), juce::Justification::topLeft);

    for (auto panel : { leftPanel(), rightPanel() })
        txui::drawPanel (g, panel, 10.0f);
}

juce::Rectangle<int> StartScreen::leftPanel() const
{
    auto r = getLocalBounds().reduced (40, 30);
    r.removeFromTop (headHeight() + (headHeight() < 90 ? 10 : 20));
    return r.removeFromLeft (r.getWidth() / 2 - 10);
}

juce::Rectangle<int> StartScreen::rightPanel() const
{
    auto r = getLocalBounds().reduced (40, 30);
    r.removeFromTop (headHeight() + (headHeight() < 90 ? 10 : 20));
    return r.removeFromRight (r.getWidth() / 2 - 10);
}

void StartScreen::resized()
{
    guideButton.setBounds (getLocalBounds().reduced (40, 30).removeFromTop (headHeight()).removeFromRight (190).withSizeKeepingCentre (190, 36));
    connectButton.setBounds (guideButton.getBounds().translated (-(ConnectButton::width + 12), 0).withWidth (ConnectButton::width));
    const bool compact = leftPanel().getHeight() < 520;     // ventana pequena o proyector: que quepa la descripcion de la plantilla
    auto l = leftPanel().reduced (24, compact ? 12 : 20);
    const int labelH = compact ? 17 : 20;
    const int gap = compact ? 6 : 12;
    {
        auto row = l.removeFromTop (30);
        materialButton.setBounds (row.removeFromRight (170));
        newTitle.setBounds (row);
    }
    l.removeFromTop (compact ? 4 : 10);
    {
        auto labels = l.removeFromTop (labelH), fields = l.removeFromTop (30);

        if (compact)
        {
            const int w = (labels.getWidth() - 12) / 2;
            { auto n = labels.removeFromLeft (w); dateFirst.setBounds (n.removeFromRight (juce::jmin (180, n.getWidth() * 70 / 100))); nameLabel.setBounds (n); }
            nameEditor.setBounds (fields.removeFromLeft (w));
            labels.removeFromLeft (12);
            fields.removeFromLeft (12);
        }
        else
        {
            dateFirst.setBounds (labels.removeFromRight (190));
            nameLabel.setBounds (labels);
            nameEditor.setBounds (fields);
            l.removeFromTop (gap);
            labels = l.removeFromTop (labelH);
            fields = l.removeFromTop (30);
        }

        templateLabel.setBounds (labels);
        templateBox.setBounds (fields);
    }
    l.removeFromTop (gap);
    {
        auto labels = l.removeFromTop (labelH), fields = l.removeFromTop (30);
        const int w = (labels.getWidth() - 12) / 2;
        rateLabel.setBounds (labels.removeFromLeft (w));
        rateBox.setBounds (fields.removeFromLeft (w));
        labels.removeFromLeft (12);
        fields.removeFromLeft (12);
        startLabel.setBounds (labels);
        startUnit.setBounds (fields.removeFromLeft (fields.getWidth() * 45 / 100));
        startEditor.setBounds (fields.withTrimmedLeft (6));
    }
    l.removeFromTop (gap);
    {
        auto labels = l.removeFromTop (labelH), fields = l.removeFromTop (30);
        const int w = (labels.getWidth() - 24) / 3;
        for (auto [name, box] : { std::pair<juce::Label*, juce::ComboBox*> { &soundLabel, &soundRate }, { &bitsLabel, &soundBits }, { &panLabel, &panLaw } })
        {
            name->setBounds (labels.removeFromLeft (w));
            box->setBounds (fields.removeFromLeft (w));
            labels.removeFromLeft (12);
            fields.removeFromLeft (12);
        }
    }
    panHelp.setBounds (l.removeFromTop (compact ? 16 : 20));
    l.removeFromTop (compact ? 3 : gap - 4);

    if (! compact)
        locationLabel.setBounds (l.removeFromTop (labelH));

    {
        auto row = l.removeFromTop (30);

        if (compact)
            locationLabel.setBounds (row.removeFromLeft (88));

        locationButton.setBounds (row.removeFromRight (100));
        row.removeFromRight (8);
        locationPath.setBounds (row);
    }
    l.removeFromTop (gap);
    {
        auto row = l.removeFromBottom (compact ? 34 : 40);
        createButton.setBounds (row.removeFromRight (juce::jmin (180, row.getWidth() / 2 - 5)));
        row.removeFromRight (10);
        folderButton.setBounds (row.removeFromLeft (juce::jmin (190, row.getWidth())));
    }
    templateInfo.setFont (juce::FontOptions (compact ? 13.0f : 14.0f));
    templateInfo.setBounds (l);

    auto r = rightPanel().reduced (24, 20);
    recentTitle.setBounds (r.removeFromTop (30));
    r.removeFromTop (10);
    auto buttons = r.removeFromBottom (40);
    openRecentButton.setBounds (buttons.removeFromRight (120));
    buttons.removeFromRight (10);
    openButton.setBounds (buttons.removeFromRight (180));
    r.removeFromBottom (10);
    recentList.setBounds (r);
}

//==============================================================================
//  Ajustes
//==============================================================================
namespace
{
    const char* profileKey = "txShortcutProfile";

    /** Entradas mono / pares estereo (equivale al "I/O Setup" de Pro Tools o "Conexiones de audio" de Nuendo). */
    class InputLayoutPanel : public juce::Component,
                             private juce::ChangeListener
    {
    public:
        explicit InputLayoutPanel (AppContext& c) : ctx (c)
        {
            title.setText (T ("Entradas: mono o pares estéreo"), juce::dontSendNotification);
            title.setFont (juce::FontOptions (14.0f, juce::Font::bold));
            title.setColour (juce::Label::textColourId, txui::accent);
            addAndMakeVisible (title);
            help.setText (T ("Las pistas mono graban de una entrada mono y las estéreo de un par estéreo. "
                             "En Pro Tools: Setup > I/O. En Nuendo: Estudio > Conexiones de audio."),
                          juce::dontSendNotification);
            help.setColour (juce::Label::textColourId, txui::dim);
            help.setFont (juce::FontOptions (12.0f));
            addAndMakeVisible (help);
            ctx.studio.getEngine().getDeviceManager().deviceManager.addChangeListener (this);
            rebuild();
        }

        ~InputLayoutPanel() override
        {
            ctx.studio.getEngine().getDeviceManager().deviceManager.removeChangeListener (this);
        }

        void resized() override
        {
            auto r = getLocalBounds();
            title.setBounds (r.removeFromTop (22));
            help.setBounds (r.removeFromTop (34));

            for (int i = 0; i < toggles.size(); ++i)
                toggles[i]->setBounds (r.getX() + (i % 4) * 150, r.getY() + (i / 4) * 26, 145, 24);
        }

    private:
        void changeListenerCallback (juce::ChangeBroadcaster*) override { rebuild(); }

        void rebuild()
        {
            toggles.clear();
            auto& dm = ctx.studio.getEngine().getDeviceManager();

            if (auto device = dm.deviceManager.getCurrentAudioDevice())
            {
                const int numIns = device->getInputChannelNames().size();

                for (int ch = 0; ch + 1 < numIns; ch += 2)
                {
                    auto t = toggles.add (new juce::ToggleButton (T ("Entradas ") + juce::String (ch + 1) + "-" + juce::String (ch + 2)
                                                                  + T (" estéreo")));
                    t->setToggleState (dm.isDeviceInChannelStereo (ch), juce::dontSendNotification);
                    t->onClick = [this, ch, t]
                    {
                        ctx.studio.getEngine().getDeviceManager().setDeviceInChannelStereo (ch, t->getToggleState());

                        if (auto e = ctx.edit())
                            TrackHelpers::restoreInputs (*e);
                    };
                    addAndMakeVisible (t);
                }
            }

            resized();
        }

        AppContext& ctx;
        juce::Label title, help;
        juce::OwnedArray<juce::ToggleButton> toggles;
    };

    class AudioTab : public juce::Component
    {
    public:
        explicit AudioTab (AppContext& c)
            : selector (c.studio.getEngine().getDeviceManager().deviceManager, 0, 64, 0, 64, false, false, true, false),
              inputs (c)
        {
            // Todo va en una hoja que se desplaza: la lista de JUCE crece con las salidas de la tarjeta y se ponia encima de lo de abajo
            addAndMakeVisible (view);
            view.setViewedComponent (&sheet, false);
            view.setScrollBarsShown (true, false);
            sheet.addAndMakeVisible (selector);
            sheet.addAndMakeVisible (inputs);
            sheet.addAndMakeVisible (bufferTip);
            sheet.onChild = [this] { layOut(); };
            aggregate.setButtonText (T ("Tarjetas agregadas…"));
            aggregate.setTooltip (T ("Usar varias tarjetas a la vez como si fueran una."));
            aggregate.onClick = [this, &c] { AggregatePanel::show (c, this); };
            sheet.addAndMakeVisible (aggregate);
            HelpCatalog::tag (aggregate, "settings.aggregate");
            outputs.setButtonText (T ("Comprobar salidas…"));
            outputs.setTooltip (T ("Mide lo que sale por cada salida de la tarjeta y lo compara con la mezcla."));
            outputs.onClick = [this, &c] { OutputCheckPanel::show (c, this); };
            sheet.addAndMakeVisible (outputs);
            HelpCatalog::tag (outputs, "settings.outputCheck");
            HelpCatalog::tag (selector, "settings.buffer");
            retroLabel.setText (T ("Grabación retrospectiva: guardar los últimos"), juce::dontSendNotification);
            for (int m = 1; m <= Recorder::maxRetrospectiveMinutes; ++m) retro.addItem (juce::String (m) + (m == 1 ? " minuto" : " minutos"), m);
            retro.setSelectedId (Recorder::retrospectiveMinutes (c.studio.getEngine()), juce::dontSendNotification);
            retro.onChange = [this, &c] { Recorder::setRetrospectiveMinutes (c.studio.getEngine(), retro.getSelectedId()); showMemory (c); };
            beforeLabel.setText (T ("Al grabar, guardar también lo de antes:"), juce::dontSendNotification);
            for (int s = 1; s <= PreRecord::maxSeconds; ++s) before.addItem (juce::String (s) + (s == 1 ? " segundo" : " segundos"), s);
            before.setSelectedId (PreRecord::seconds (c.studio.getEngine()), juce::dontSendNotification);
            before.onChange = [this, &c] { PreRecord::setSeconds (c.studio.getEngine(), before.getSelectedId()); };
            beforeInfo.setText (T ("Aparece al tirar del borde izquierdo del clip grabado."), juce::dontSendNotification);
            beforeInfo.setColour (juce::Label::textColourId, txui::dim);
            beforeInfo.setFont (juce::FontOptions (12.0f));
            HelpCatalog::tag (before, "settings.before");
            for (juce::Component* k : { (juce::Component*) &beforeLabel, (juce::Component*) &before, (juce::Component*) &beforeInfo }) sheet.addAndMakeVisible (k);
            formatLabel.setText (T ("Al importar audio con otro formato:"), juce::dontSendNotification);
            format.addItem (T ("Preguntar"), 1);
            format.addItem (T ("Convertir siempre una copia"), 2);
            format.addItem (T ("Dejarlo como está"), 3);
            format.setSelectedId ((int) FormatCheck::policy (c.studio.getEngine()) + 1, juce::dontSendNotification);
            format.onChange = [this, &c] { FormatCheck::setPolicy (c.studio.getEngine(), (FormatCheck::Policy) (format.getSelectedId() - 1)); };
            HelpCatalog::tag (format, "settings.importFormat");
            for (juce::Component* k : { (juce::Component*) &formatLabel, (juce::Component*) &format }) sheet.addAndMakeVisible (k);
            retroInfo.setColour (juce::Label::textColourId, txui::dim);
            retroInfo.setFont (juce::FontOptions (12.0f));
            HelpCatalog::tag (retro, "edit.recover");
            for (juce::Component* k : { (juce::Component*) &retroLabel, (juce::Component*) &retro, (juce::Component*) &retroInfo }) sheet.addAndMakeVisible (k);
            showMemory (c);
            bufferTip.setText (T ("Grabando: búfer bajo (64-128 muestras). Mezclando con muchos plugins: búfer alto (512-1024)."),
                               juce::dontSendNotification);
            bufferTip.setColour (juce::Label::textColourId, txui::dim);
            bufferTip.setFont (juce::FontOptions (12.0f));
        }

        void resized() override
        {
            view.setBounds (getLocalBounds());
            layOut();
        }

        /** De arriba abajo, cada cosa detras de la anterior: nada puede quedar encima de nada. */
        void layOut()
        {
            if (placing || view.getWidth() <= 0) return;
            const juce::ScopedValueSetter<bool> once (placing, true);
            const int w = juce::jmax (420, view.getWidth() - view.getScrollBarThickness()) - 20;
            const bool wide = w >= 620;
            int y = 10;
            selector.setBounds (10, y, w, juce::jmax (120, selector.getHeight()));      // al tomar el ancho, JUCE se pone su alto
            selector.resized();
            y += selector.getHeight() + 10;

            auto line = [&] (juce::Component& l, juce::Component* c, int cw, juce::Component* info)
            {
                l.setBounds (10, y, c != nullptr ? 290 : w, 26);
                if (c != nullptr) c->setBounds (300, y, juce::jmin (cw, w - 290), 26);
                if (info != nullptr && ! wide) y += 26;
                if (info != nullptr) info->setBounds (wide ? 310 + cw : 10, y, wide ? w - 300 - cw : w, 26);
                y += 30;
            };
            line (formatLabel, &format, 230, nullptr);
            line (beforeLabel, &before, 110, &beforeInfo);
            line (retroLabel, &retro, 110, &retroInfo);
            bufferTip.setBounds (10, y, w, 36);
            bufferTip.setMinimumHorizontalScale (1.0f);
            y += 38;
            aggregate.setBounds (10, y, 170, 26);
            outputs.setBounds (188, y, 170, 26);
            y += 34;
            inputs.setBounds (10, y, w, 140);
            y += 150;
            sheet.setSize (w + 20, y);
        }

        void showMemory (AppContext& c)
        {
            retroInfo.setText (T ("Ocupa unos ") + juce::String (Recorder::retrospectiveMegabytes (c.studio.getEngine(), retro.getSelectedId()))
                                + T (" MB de memoria con tus entradas activas"), juce::dontSendNotification);
        }

        struct Sheet : juce::Component
        {
            void childBoundsChanged (juce::Component*) override     { if (onChild) onChild(); }
            std::function<void()> onChild;
        };

        juce::Viewport view;
        Sheet sheet;
        bool placing = false;
        juce::AudioDeviceSelectorComponent selector;
        InputLayoutPanel inputs;
        juce::Label bufferTip, retroLabel, retroInfo, beforeLabel, beforeInfo, formatLabel;
        juce::ComboBox retro, before, format;
        juce::TextButton aggregate, outputs;
    };

    /** Asistente de calibracion de la escala de fader (Mackie): el fader 1 de la controladora arriba del todo y
        en cada marca de su escala; las que no tenga se saltan (la logica, en FaderCalibrator). */
    class FaderCalibration : public juce::Component,
                             private juce::Timer
    {
    public:
        FaderCalibration (te::Engine& e, std::function<void()> done) : engine (e), onDone (std::move (done))
        {
            for (auto* l : { &step, &instruction, &reading, &warning })
            {
                l->setColour (juce::Label::textColourId, l == &warning ? juce::Colour (0xffe0a040) : txui::text);
                l->setJustificationType (juce::Justification::topLeft);
                addAndMakeVisible (l);
            }

            instruction.setFont (juce::FontOptions (16.0f, juce::Font::bold));
            reading.setColour (juce::Label::textColourId, txui::dim);

            back.setButtonText (T ("Atrás"));
            skip.setButtonText (T ("Saltar"));
            skip.setTooltip (T ("La controladora no tiene esta marca o el fader no llega a ella."));
            cancel.setButtonText (T ("Cancelar"));
            back.onClick = [this] { calibrator.back(); warning.setText ({}, juce::dontSendNotification); update(); };
            skip.onClick = [this] { handle (calibrator.skip()); };
            MainKey::accept (next);
            next.onClick = [this] { handle (calibrator.capture (StudioMackie::getLastRawFader1())); };
            cancel.onClick = [this] { close(); };

            for (auto* b : { &back, &skip, &next, &cancel })
                addAndMakeVisible (b);

            StudioMackie::setCalibrating (true);
            update();
            startTimerHz (10);
            setSize (560, 250);
        }

        ~FaderCalibration() override
        {
            StudioMackie::setCalibrating (false);
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (16);
            step.setBounds (r.removeFromTop (20));
            instruction.setBounds (r.removeFromTop (66));
            reading.setBounds (r.removeFromTop (22));
            warning.setBounds (r.removeFromTop (40));
            auto row = r.removeFromBottom (30);
            cancel.setBounds (row.removeFromLeft (110));
            next.setBounds (row.removeFromRight (120));
            row.removeFromRight (8);
            skip.setBounds (row.removeFromRight (100));
            row.removeFromRight (8);
            back.setBounds (row.removeFromRight (100));
        }

    private:
        static juce::String markText (float db)
        {
            if (db <= StudioMackie::bottomDb)
                return T ("abajo del todo (-∞)");

            return (db > 0 ? "+" : "") + juce::String ((int) db) + " dB";
        }

        void update()
        {
            const bool last = calibrator.isLastStep();
            const auto button = last ? T ("Guardar") : T ("Siguiente");
            step.setText (T ("Paso ") + juce::String (calibrator.stepIndex() + 1) + T (" de ") + juce::String (calibrator.numSteps()),
                          juce::dontSendNotification);
            instruction.setText (calibrator.isTopStep()
                                   ? T ("Sube el fader 1 de la controladora arriba del todo y pulsa «Siguiente».")
                                   : T ("Pon el fader 1 en ") + markText (calibrator.currentMark()) + T (" de su escala y pulsa «") + button
                                       + T ("». Si no tiene esa marca o no llega a ella, pulsa «Saltar»."),
                                 juce::dontSendNotification);
            next.setButtonText (button);
            back.setEnabled (calibrator.stepIndex() > 0);
            skip.setEnabled (! calibrator.isTopStep());
            timerCallback();
        }

        void timerCallback() override
        {
            const float q = StudioMackie::getLastRawFader1();
            reading.setText (q < 0 ? T ("Posición del fader 1: (muévelo; Studio debe estar en primer plano)")
                                   : T ("Posición del fader 1: ") + juce::String (juce::roundToInt (q * 16383.0f))
                                       + " (" + juce::String (q * 100.0f, 1) + " %)",
                             juce::dontSendNotification);
        }

        void handle (FaderCalibrator::Result r)
        {
            using R = FaderCalibrator::Result;
            auto warn = [this] (const juce::String& s) { warning.setText (s, juce::dontSendNotification); };

            switch (r)
            {
                case R::noPosition:
                    warn (T ("Aún no ha llegado ninguna posición del fader 1. Muévelo con Studio en primer plano."));
                    return;

                case R::notLower:
                    warn (T ("Esta posición no está más abajo que la anterior. Baja el fader a ") + markText (calibrator.currentMark())
                            + T (" y vuelve a pulsar, o salta esta marca."));
                    return;

                case R::tooFew:
                    warn (T ("Hacen falta al menos dos marcas (por ejemplo, 0 y -10 dB). Pulsa «Atrás» y captura alguna más."));
                    return;

                case R::finished:
                {
                    auto curve = calibrator.curve();

                    if (curve.empty())
                    {
                        warn (T ("Las posiciones no forman una escala válida. Pulsa «Atrás» y repite las marcas."));
                        return;
                    }

                    Controllers::setFaderCurve (engine, curve);
                    close();
                    return;
                }

                case R::ok:
                    break;
            }

            warn ({});
            update();
        }

        void close()
        {
            stopTimer();
            StudioMackie::setCalibrating (false);

            if (onDone)
                onDone();

            if (auto* dw = findParentComponentOfClass<juce::DialogWindow>())
                dw->exitModalState (0);
        }

        te::Engine& engine;
        std::function<void()> onDone;
        FaderCalibrator calibrator;
        juce::Label step, instruction, reading, warning;
        juce::TextButton back, skip, next, cancel;
    };

    /** Controladoras DAW: protocolo (Mackie Control o HUI) y puertos MIDI. Se aplica al cambiar y se recuerda. */
    class ControllersTab : public juce::Component,
                           private juce::Timer
    {
    public:
        explicit ControllersTab (AppContext& c) : ctx (c)
        {
            title.setText (T ("Controladora DAW"), juce::dontSendNotification);
            title.setFont (juce::FontOptions (14.0f, juce::Font::bold));
            title.setColour (juce::Label::textColourId, txui::accent);
            addAndMakeVisible (title);

            for (auto* l : { &protocolLabel, &inLabel, &outLabel, &extInLabel, &extOutLabel })
            {
                l->setColour (juce::Label::textColourId, txui::text);
                addAndMakeVisible (l);
            }

            protocolLabel.setText (T ("Protocolo"), juce::dontSendNotification);
            inLabel.setText (T ("Entrada MIDI (canales 1-8)"), juce::dontSendNotification);
            outLabel.setText (T ("Salida MIDI (canales 1-8)"), juce::dontSendNotification);
            extInLabel.setText (T ("Extensor XT: entrada (9-16)"), juce::dontSendNotification);
            extOutLabel.setText (T ("Extensor XT: salida (9-16)"), juce::dontSendNotification);

            protocol.addItem (T ("Ninguna"), 1);
            protocol.addItem ("Mackie Control (MCU)", 2);
            protocol.addItem ("HUI", 3);

            for (auto* b : { &protocol, &in, &out, &extIn, &extOut })
            {
                b->onChange = [this] { if (! loading) applyChoice(); };
                addAndMakeVisible (b);
            }

            rescan.setButtonText (T ("Buscar puertos de nuevo"));
            rescan.onClick = [this]
            {
                ctx.studio.getEngine().getDeviceManager().rescanMidiDeviceList();
                load();
            };
            addAndMakeVisible (rescan);

            reconnectButton.setButtonText (T ("Reconectar"));
            reconnectButton.setTooltip (T ("Vuelve a presentar Studio a la controladora y le envía todo el estado (pantallas, faders, luces)."));
            reconnectButton.onClick = [this] { Controllers::reconnect (ctx.studio.getEngine()); };
            addAndMakeVisible (reconnectButton);

            zeroLabel.setText (T ("Escala del fader (Mackie)"), juce::dontSendNotification);
            zeroLabel.setColour (juce::Label::textColourId, txui::text);
            addAndMakeVisible (zeroLabel);
            zeroValue.setColour (juce::Label::textColourId, txui::dim);
            addAndMakeVisible (zeroValue);
            calibrate.setButtonText (T ("Calibrar escala..."));
            calibrate.setTooltip (T ("Asistente: el fader 1 de la controladora arriba del todo y en cada marca de su escala. Las que no tenga se saltan."));
            calibrate.onClick = [this]
            {
                juce::DialogWindow::LaunchOptions o;
                o.dialogTitle = T ("Calibrar la escala del fader");
                o.content.setOwned (new FaderCalibration (ctx.studio.getEngine(), [this] { timerCallback(); }));
                o.dialogBackgroundColour = juce::Colour (0xff1a1d21);
                o.escapeKeyTriggersCloseButton = true;
                o.useNativeTitleBar = true;
                o.resizable = false;
                o.launchAsync();
            };
            addAndMakeVisible (calibrate);
            resetZero.setButtonText (T ("De fábrica"));
            resetZero.onClick = [this] { Controllers::setFaderCurve (ctx.studio.getEngine(), {}); timerCallback(); };
            addAndMakeVisible (resetZero);

            logToggle.setButtonText (T ("Registrar el MIDI de la controladora (diagnóstico)"));
            logToggle.setColour (juce::ToggleButton::textColourId, txui::text);
            logToggle.setToggleState (Controllers::isMidiLogEnabled (ctx.studio.getEngine()), juce::dontSendNotification);
            logToggle.setEnabled (Controllers::midiLogAvailable());
            logToggle.onClick = [this] { Controllers::setMidiLogEnabled (ctx.studio.getEngine(), logToggle.getToggleState()); };
            addAndMakeVisible (logToggle);

            openLog.setButtonText (T ("Abrir registro"));
            openLog.onClick = [] { auto f = Controllers::midiLogFile(); if (f.existsAsFile()) f.startAsProcess(); else f.getParentDirectory().startAsProcess(); };
            addAndMakeVisible (openLog);

            helpButton.setButtonText (T ("Ayuda..."));
            helpButton.onClick = [this]
            {
                auto* w = new juce::AlertWindow (T ("Conectar una controladora"), controllerHelp(), juce::MessageBoxIconType::NoIcon);
                w->addButton (T ("Cerrar"), 0, juce::KeyPress (juce::KeyPress::returnKey), juce::KeyPress (juce::KeyPress::escapeKey));
                w->setLookAndFeel (&ctx.lnf);
                w->enterModalState (true, nullptr, true);
            };
            addAndMakeVisible (helpButton);

            for (auto* l : { &status, &help })
            {
                l->setColour (juce::Label::textColourId, txui::dim);
                l->setFont (juce::FontOptions (12.0f));
                l->setJustificationType (juce::Justification::topLeft);
                addAndMakeVisible (l);
            }

            help.setText (T ("Faders, panorámicos (V-Pots), solo, mute, rec y select de cada canal, bancos de 8 canales "
                             "y transporte (play, stop, grabar, rebobinar, avanzar, ciclo). La escala de fábrica es la de una "
                             "Mackie Control estándar; si la de tu controladora no coincide, calíbrala."),
                          juce::dontSendNotification);

            load();
            startTimerHz (2);
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (14);
            title.setBounds (r.removeFromTop (24));
            r.removeFromTop (6);

            auto row = [&r] (juce::Label& l, juce::Component& c)
            {
                auto line = r.removeFromTop (28);
                l.setBounds (line.removeFromLeft (220));
                c.setBounds (line.removeFromLeft (360).reduced (0, 2));
                r.removeFromTop (4);
            };

            row (protocolLabel, protocol);
            row (inLabel, in);
            row (outLabel, out);
            row (extInLabel, extIn);
            row (extOutLabel, extOut);
            {
                auto line = r.removeFromTop (28);
                rescan.setBounds (line.removeFromLeft (220).reduced (0, 2));
                line.removeFromLeft (8);
                reconnectButton.setBounds (line.removeFromLeft (140).reduced (0, 2));
            }
            r.removeFromTop (4);
            {
                auto line = r.removeFromTop (28);
                zeroLabel.setBounds (line.removeFromLeft (220));
                zeroValue.setBounds (line.removeFromLeft (130));
                calibrate.setBounds (line.removeFromLeft (180).reduced (0, 2));
                line.removeFromLeft (8);
                resetZero.setBounds (line.removeFromLeft (110).reduced (0, 2));
            }
            r.removeFromTop (4);
            {
                auto line = r.removeFromTop (28);
                logToggle.setBounds (line.removeFromLeft (360));
                line.removeFromLeft (8);
                openLog.setBounds (line.removeFromLeft (140).reduced (0, 2));
                line.removeFromLeft (8);
                helpButton.setBounds (line.removeFromLeft (110).reduced (0, 2));
            }
            r.removeFromTop (8);
            status.setBounds (r.removeFromTop (22));
            r.removeFromTop (8);
            help.setBounds (r.removeFromTop (120));
        }

    private:
        static juce::String controllerHelp()
        {
            return T ("Superficie con Mackie Control o HUI: ponla en ese modo, conéctala y elige aquí el mismo protocolo y sus puertos "
                      "MIDI. Si tiene más de 8 faders, el segundo grupo de puertos va en «Extensor XT».\n\n"
                      "Escala del fader (Mackie): el asistente pide primero el fader arriba del todo y después cada marca de su "
                      "escala. Las marcas que no tenga, o a las que el fader no llegue, se saltan: Studio toma como tope el máximo "
                      "real del fader.\n\n"
                      "Superficies Avid / Euphonix con EuControl: Studio no usa EUCON. EuControl puede emular Mackie Control "
                      "(menú del icono, «MIDI Setup...»), pero cambiar esa configuración puede interferir con EUCON y dejar a "
                      "Pro Tools, Nuendo u otros programas sin reconocer la superficie. No lo recomendamos en un equipo que "
                      "trabaje con EUCON; si lo pruebas, apunta antes la configuración para poder deshacerla.");
        }

        void fill (juce::ComboBox& box, const juce::StringArray& names, const juce::String& current, bool optional)
        {
            box.clear (juce::dontSendNotification);
            box.addItem (optional ? T ("(sin extensor)") : T ("(ninguno)"), 1);

            for (int i = 0; i < names.size(); ++i)
                box.addItem (names[i], i + 2);

            if (current.isNotEmpty() && ! names.contains (current))
                box.addItem (current + T (" (no conectado)"), names.size() + 2);

            const int idx = names.indexOf (current);
            box.setSelectedId (current.isEmpty() ? 1 : idx >= 0 ? idx + 2 : names.size() + 2, juce::dontSendNotification);
        }

        static juce::String chosen (const juce::ComboBox& box)
        {
            if (box.getSelectedId() <= 1)
                return {};

            return box.getText().upToLastOccurrenceOf (T (" (no conectado)"), false, false);
        }

        void load()
        {
            loading = true;
            auto& engine = ctx.studio.getEngine();
            auto s = Controllers::load (engine);
            protocol.setSelectedId (s.protocol == Controllers::Protocol::mcu ? 2 : s.protocol == Controllers::Protocol::hui ? 3 : 1,
                                    juce::dontSendNotification);
            const auto ins = Controllers::midiInputs (engine), outs = Controllers::midiOutputs (engine);
            fill (in, ins, s.input, false);
            fill (out, outs, s.output, false);
            fill (extIn, ins, s.extInput, true);
            fill (extOut, outs, s.extOutput, true);
            loading = false;
            updateVisibility();
            timerCallback();
        }

        void updateVisibility()
        {
            const bool any = protocol.getSelectedId() > 1, mcu = protocol.getSelectedId() == 2;

            for (auto* c : std::initializer_list<juce::Component*> { &in, &out, &inLabel, &outLabel })
                c->setEnabled (any);

            for (auto* c : std::initializer_list<juce::Component*> { &extIn, &extOut, &extInLabel, &extOutLabel, &zeroLabel, &zeroValue, &calibrate, &resetZero })
                c->setVisible (mcu);
        }

        void applyChoice()
        {
            Controllers::Settings s;
            const int p = protocol.getSelectedId();
            s.protocol = p == 2 ? Controllers::Protocol::mcu : p == 3 ? Controllers::Protocol::hui : Controllers::Protocol::none;
            s.input = chosen (in);
            s.output = chosen (out);
            s.extInput = chosen (extIn);
            s.extOutput = chosen (extOut);
            Controllers::apply (ctx.studio.getEngine(), s);
            updateVisibility();
            timerCallback();
        }

        void timerCallback() override
        {
            auto& engine = ctx.studio.getEngine();
            auto s = Controllers::load (engine);
            juce::String text;

            if (s.protocol == Controllers::Protocol::none)
                text = T ("Sin controladora.");
            else if (s.input.isEmpty())
                text = T ("Elige la entrada MIDI de la controladora.");
            else if (! Controllers::midiInputs (engine).contains (s.input))
                text = T ("El puerto «") + s.input + T ("» no está conectado. Enciende la controladora y pulsa «Buscar puertos de nuevo».");
            else if (s.output.isEmpty())
                text = T ("Activa: ") + Controllers::protocolName (s.protocol) + T (". Sin salida MIDI los faders motorizados y las luces no se mueven.");
            else
                text = T ("Activa: ") + Controllers::protocolName (s.protocol) + T (" por «") + s.input + T ("».");

            status.setText (text, juce::dontSendNotification);
            zeroValue.setText (Controllers::hasFaderCurve() ? T ("Calibrada") : T ("De fábrica"), juce::dontSendNotification);
        }

        AppContext& ctx;
        bool loading = false;
        juce::Label title, protocolLabel, inLabel, outLabel, extInLabel, extOutLabel, status, help;
        juce::ComboBox protocol, in, out, extIn, extOut;
        juce::TextButton rescan, reconnectButton, openLog, calibrate, resetZero, helpButton;
        juce::Label zeroLabel, zeroValue;
        juce::ToggleButton logToggle;
    };

    class SettingsComponent : public juce::Component
    {
    public:
        SettingsComponent (AppContext& c, Dialogs::SettingsTab tab, std::function<void()> shortcutsChanged)
        {
            auto bg = juce::Colour (0xff1b1e23);

            tabs.addTab ("Audio", bg, new AudioTab (c), true);
            tabs.addTab ("Plugins", bg, new PluginManagerPanel (c), true);
            tabs.addTab ("Atajos", bg, new ShortcutEditor (c, std::move (shortcutsChanged)), true);
            tabs.addTab ("Controladoras", bg, new ControllersTab (c), true);
            tabs.addTab ("Medidores", bg, new MeterSettings (c), true);
            tabs.addTab ("Interfaz", bg, new InterfaceSettings (c), true);
            const char* const help[] = { "settings.buffer", "settings.plugins", "settings.shortcuts", "settings.controllers", "settings.meters", "settings.look" };

            for (int i = 0; i < tabs.getNumTabs(); ++i)
                HelpCatalog::tag (*tabs.getTabContentComponent (i), help[i]);

            tabs.setCurrentTabIndex ((int) tab);
            addAndMakeVisible (tabs);
            setSize (760, 640);
        }

        void resized() override { tabs.setBounds (getLocalBounds()); }

        juce::TabbedComponent tabs { juce::TabbedButtonBar::TabsAtTop };
    };

    //==========================================================================
    //  Exportar
    //==========================================================================
    struct ToolWindow : juce::DocumentWindow, private juce::DeletedAtShutdown
    {
        ToolWindow (const juce::String& title, juce::Component* content, juce::LookAndFeel& lnf)
            : DocumentWindow (title, juce::Colour (0xff1b1e23), closeButton)
        {
            setUsingNativeTitleBar (true);
            setContentOwned (UiScale::fitted (std::unique_ptr<juce::Component> (content), UiScale::screenFor (nullptr)).release(), true);
            setResizable (true, false);
            setLookAndFeel (&lnf);
            centreWithSize (getWidth(), getHeight());
            setVisible (true);
            WindowPlace::keep (*this, title);
        }
        ~ToolWindow() override { setLookAndFeel (nullptr); }
        void closeButtonPressed() override { setVisible (false); if (onClosed) onClosed(); }
        std::function<void()> onClosed;
    };

    /** Una fila por tipo de pista: cuantas y con que nombre. */
    class NewTracksComponent : public juce::Component
    {
    public:
        NewTracksComponent (AppContext& c, std::function<void (te::AudioTrack*)> f) : ctx (c), onCreated (std::move (f))
        {
            for (auto [l, text] : { std::pair (&typeTitle, "Tipo"), { &countTitle, "Pistas" }, { &nameTitle, "Nombre (opcional)" } })
            {
                l->setText (text, juce::dontSendNotification);
                l->setColour (juce::Label::textColourId, txui::dim);
                addAndMakeVisible (l);
            }

            for (int i = 0; i < NewTracks::numTypes; ++i)
            {
                auto& r = *rows.emplace_back (std::make_unique<Row>());
                r.type.setText (NewTracks::typeName ((NewTracks::Type) i), juce::dontSendNotification);
                r.count.setSliderStyle (juce::Slider::IncDecButtons);
                r.count.setTextBoxStyle (juce::Slider::TextBoxLeft, false, 44, 24);
                r.count.setRange (0.0, 64.0, 1.0);
                r.count.onValueChange = [this] { update(); };
                addAndMakeVisible (r.type);
                addAndMakeVisible (r.count);
                addAndMakeVisible (r.name);
            }

            MainKey::accept (ok);
            ok.onClick = [this] { create(); };
            cancel.onClick = [this] { close(); };
            addAndMakeVisible (ok);
            addAndMakeVisible (cancel);
            setSize (520, 44 + 34 * NewTracks::numTypes + 52);
            update();
        }

        void paint (juce::Graphics& g) override     { g.fillAll (juce::Colour (0xff1b1e23)); }

        void resized() override
        {
            auto r = getLocalBounds().reduced (14, 10);
            auto place = [] (juce::Rectangle<int> line, juce::Component& a, juce::Component& b, juce::Component& c)
            {
                a.setBounds (line.removeFromLeft (120));
                b.setBounds (line.removeFromLeft (110).reduced (0, 3));
                line.removeFromLeft (12);
                c.setBounds (line.reduced (0, 3));
            };
            place (r.removeFromTop (28), typeTitle, countTitle, nameTitle);
            for (auto& row : rows) place (r.removeFromTop (34), row->type, row->count, row->name);
            auto buttons = r.removeFromBottom (32);
            cancel.setBounds (buttons.removeFromRight (110).reduced (2));
            ok.setBounds (buttons.removeFromRight (150).reduced (2));
        }

        bool keyPressed (const juce::KeyPress& k) override
        {
            if (k != juce::KeyPress::returnKey || ! ok.isEnabled()) return false;
            create();
            return true;
        }

    private:
        struct Row { juce::Label type; juce::Slider count; juce::TextEditor name; };

        int total() const
        {
            int n = 0;
            for (auto& r : rows) n += (int) r->count.getValue();
            return n;
        }

        void update()
        {
            const int n = total();
            ok.setButtonText (n == 0 ? juce::String ("Crear") : n == 1 ? juce::String ("Crear 1 pista") : "Crear " + juce::String (n) + " pistas");
            ok.setEnabled (n > 0);
        }

        void create()
        {
            auto e = ctx.edit();

            if (e == nullptr)
                return close();

            std::vector<NewTracks::Request> list;
            for (int i = 0; i < NewTracks::numTypes; ++i)
                list.push_back ({ (NewTracks::Type) i, (int) rows[(size_t) i]->count.getValue(), rows[(size_t) i]->name.getText() });

            e->getUndoManager().beginNewTransaction ("Nuevas pistas");
            const int wanted = total();
            const auto made = NewTracks::create (*e, list);
            if (const auto chosen = ctx.selectedTracks != nullptr ? ctx.selectedTracks() : juce::Array<te::AudioTrack*>(); ! chosen.isEmpty()) NewTracks::placeBelow (made, chosen.getLast());

            if (onCreated && ! made.isEmpty())
                onCreated (made.getFirst());

            if (made.size() < wanted)
                txs::notice (juce::MessageBoxIconType::InfoIcon, "Nuevas pistas",
                    T ("Se han creado ") + juce::String (made.size()) + " de " + juce::String (wanted) + T (": se ha llegado al máximo de pistas de efectos."));

            close();
        }

        void close()
        {
            if (auto w = findParentComponentOfClass<juce::DialogWindow>())
                w->exitModalState (0);
        }

        AppContext& ctx;
        std::function<void (te::AudioTrack*)> onCreated;
        juce::Label typeTitle, countTitle, nameTitle;
        std::vector<std::unique_ptr<Row>> rows;
        juce::TextButton ok, cancel { "Cancelar" };
    };

    void launch (juce::Component* content, const juce::String& title, juce::LookAndFeel& lnf)
    {
        juce::DialogWindow::LaunchOptions o;
        o.dialogTitle = title;
        o.content.setOwned (UiScale::fitted (std::unique_ptr<juce::Component> (content), UiScale::screenFor (juce::TopLevelWindow::getActiveTopLevelWindow())).release());
        o.dialogBackgroundColour = juce::Colour (0xff1b1e23);
        o.escapeKeyTriggersCloseButton = true;
        o.useNativeTitleBar = true;
        o.resizable = true;

        if (auto w = o.launchAsync())
        {
            w->setLookAndFeel (&lnf);
            WindowPlace::keep (*w, title);
        }
    }
}

namespace Dialogs
{
    juce::String getShortcutProfile (te::Engine& e)
    {
        const auto id = e.getPropertyStorage().getPropertiesFile().getValue (profileKey, "protools");
        return Shortcuts::getProfileIds().contains (id) ? id : juce::String ("protools");      // un propio puede haberse borrado
    }

    void setShortcutProfile (te::Engine& e, const juce::String& id)
    {
        e.getPropertyStorage().getPropertiesFile().setValue (profileKey, id);
    }

    void showSettings (AppContext& ctx, SettingsTab tab, std::function<void()> onProfileChanged)
    {
        launch (new SettingsComponent (ctx, tab, std::move (onProfileChanged)), T ("Ajustes"), ctx.lnf);
    }

    /** Espera a que acabe el procesado offline (F7) de los clips: si no, saldria el audio de antes. */
    struct ProcessingWait : private juce::Timer
    {
        ProcessingWait (AppContext& c, std::function<void()> f)
            : ctx (c), then (std::move (f)), window (new juce::AlertWindow (T ("Procesando clips"), T ("Antes de exportar, Studio termina de recalcular el procesado offline."), juce::MessageBoxIconType::NoIcon))
        {
            window->addProgressBarComponent (amount);
            window->addButton (T ("Cancelar"), 0, juce::KeyPress (juce::KeyPress::escapeKey));
            window->enterModalState (true, juce::ModalCallbackFunction::create ([this] (int result)
            {
                auto next = result == 1 ? then : std::function<void()>();
                delete this;
                if (next) next();
            }), true);
            startTimer (100);
        }

        void timerCallback() override
        {
            auto s = ctx.edit() != nullptr ? OfflineChain::Service::active() : nullptr;
            if (s == nullptr)                   { stopTimer(); window->exitModalState (0); return; }
            amount = s->progress();
            if (s->numPending() == 0)           { stopTimer(); window->exitModalState (1); }
        }

        AppContext& ctx;
        std::function<void()> then;
        double amount = 0.0;
        juce::Component::SafePointer<juce::AlertWindow> window;
    };

    static void whenProcessed (AppContext& ctx, std::function<void()> f)
    {
        if (auto p = OfflinePanel::active())
            p->finish();

        if (auto s = OfflineChain::Service::active())
        {
            s->check();

            if (s->numPending() > 0)
            {
                new ProcessingWait (ctx, std::move (f));        // se borra sola al cerrarse
                return;
            }
        }

        f();
    }

    void showExport (AppContext& ctx, double start, double end, bool isRange)
    {
        if (ctx.edit() == nullptr)
            return;

        ctx.edit()->getTransport().stop (false, false);
        whenProcessed (ctx, [&ctx, start, end, isRange] { if (ctx.edit() != nullptr) launch (new ExportComponent (ctx, { start, end, isRange, {} }), "Exportar", ctx.lnf); });
    }

    void showDelivery (AppContext& ctx)
    {
        if (ctx.edit() == nullptr) return;
        ctx.edit()->getTransport().stop (false, false);
        whenProcessed (ctx, [&ctx] { if (ctx.edit() != nullptr) launch (new DeliveryPanel (ctx), "Entrega completa", ctx.lnf); });
    }

    void showExportCycle (AppContext& ctx, te::MarkerClip& m)
    {
        m.edit.getTransport().stop (false, false);
        whenProcessed (ctx, [&ctx, id = m.itemID] { if (ctx.edit() != nullptr) launch (new ExportComponent (ctx, { 0.0, 0.0, false, id }), "Exportar", ctx.lnf); });
    }

    void showShortcuts (AppContext& ctx, const juce::String& profileId)
    {
        auto ed = new juce::TextEditor();
        ed->setMultiLine (true);
        ed->setReadOnly (true);
        ed->setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 13.0f, juce::Font::plain));
        ed->setText (Shortcuts::describeProfile (ctx.commands, profileId));
        ed->setSize (560, 520);
        launch (ed, T ("Atajos de teclado"), ctx.lnf);
    }

    void showNewTracks (AppContext& ctx, std::function<void (te::AudioTrack*)> onCreated)
    {
        if (ctx.edit() != nullptr)
            launch (new NewTracksComponent (ctx, std::move (onCreated)), "Nuevas pistas", ctx.lnf);
    }

    std::function<void()> onMarkersClosed;
    static juce::Component::SafePointer<ToolWindow>& markersWindow()    { static juce::Component::SafePointer<ToolWindow> w; return w; }     // una sola; se borra al salir (DeletedAtShutdown)
    bool isShowingMarkers()                                             { return markersWindow() != nullptr && markersWindow()->isVisible(); }

    void showMarkers (AppContext& ctx)
    {
        auto& window = markersWindow();

        if (window == nullptr)
        {
            window = new ToolWindow (T ("Marcadores"), new MarkerList (ctx), ctx.lnf);
            window->onClosed = [] { if (onMarkersClosed) onMarkersClosed(); };
        }

        window->setVisible (true);
        window->toFront (true);
    }

    void showSessionTimecode (AppContext& ctx)
    {
        auto e = ctx.edit();
        if (e == nullptr) return;

        auto* w = new juce::AlertWindow (T ("Timecode de la sesión"),
            T ("La línea de tiempo empieza en el TC de inicio. Actual: ") + T (SessionTc::rate (*e).name)
            + T (", inicio ") + SessionTc::startText (*e) + ".",
            juce::MessageBoxIconType::NoIcon);

        juce::StringArray names;
        int current = 0;
        for (size_t i = 0; i < tc::rates().size(); ++i)
        {
            names.add (T (tc::rates()[i].name));
            if (&tc::rates()[i] == &SessionTc::rate (*e)) current = (int) i;
        }

        w->addComboBox ("fps", names, T ("Frecuencia (fps)"));
        w->getComboBoxComponent ("fps")->setSelectedItemIndex (current, juce::dontSendNotification);
        w->addTextEditor ("start", SessionTc::startText (*e), T ("Inicio (TC)"));
        w->addComboBox ("keep", { T ("Mantener cada clip en su TC"), T ("Mantener los clips en su sitio (cambia su TC)") },
                        T ("Si cambia el inicio"));
        w->addButton (T ("Aplicar"), 1, juce::KeyPress (juce::KeyPress::returnKey));
        w->addButton (T ("Cancelar"), 0, juce::KeyPress (juce::KeyPress::escapeKey));
        w->setLookAndFeel (&ctx.lnf);

        w->enterModalState (true, juce::ModalCallbackFunction::create ([&ctx, w] (int result)
        {
            auto ed = ctx.edit();
            if (result != 1 || ed == nullptr) return;

            const auto idx = w->getComboBoxComponent ("fps")->getSelectedItemIndex();
            const auto& rate = juce::isPositiveAndBelow (idx, (int) tc::rates().size()) ? tc::rates()[(size_t) idx] : tc::defaultRate();
            const auto text = w->getTextEditorContents ("start").trim();
            const auto start = tc::parse (text.toStdString(), rate);

            if (! start)
            {
                txs::notice (juce::MessageBoxIconType::WarningIcon, T ("Timecode de la sesión"),
                    T ("«") + text + T ("» no es un timecode válido a ") + T (rate.name) + T (". No se ha cambiado nada."));
                return;
            }

            const bool keep = w->getComboBoxComponent ("keep")->getSelectedItemIndex() == 0;
            ed->getUndoManager().beginNewTransaction (T ("Timecode de la sesión"));
            const auto r = SessionTc::change (*ed, rate, *start, keep);

            if (r.failed())
                txs::notice (juce::MessageBoxIconType::WarningIcon, T ("Timecode de la sesión"),
                                                        r.getErrorMessage());
        }), true);
    }

    void showAbout (AppContext& ctx)
    {
        juce::String s;
        s << TXSTUDIO_PRODUCT_NAME << "  " << TXSTUDIO_VERSION << "\n"
          << T ("DAW gratuito de TxSound.\n\n")
          << T ("Motor: Tracktion Engine (GPLv3) sobre JUCE.\n")
          << T ("Software libre bajo GPLv3: su código fuente está disponible.\n")
          << T ("Los plugins TxSound se distribuyen por separado.\n\n")
          << "VST es una marca de Steinberg Media Technologies GmbH.";

        if (const auto ff = VideoFile::libraryInfo(); ff.isNotEmpty())
            s << T ("\n\nVídeo: este programa usa bibliotecas del proyecto FFmpeg con licencia LGPLv3 (LICENCIA-FFMPEG.txt).\n") << ff;
        s << T ("\n\nAAF: usa LibAAF, de Adrien Gesta-Fline, con licencia GPLv2 o posterior (LICENCIA-LIBAAF.txt).");
        juce::ignoreUnused (ctx);
        txs::notice (juce::MessageBoxIconType::InfoIcon, T ("Acerca de"), s);
    }
}

} // namespace txs
