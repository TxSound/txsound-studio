#include "IntakePanel.h"
#include "AafImportPanel.h"
#include "VideoImport.h"
#include "engine/SessionTimecode.h"
#include "engine/Templates.h"
#include "engine/UserTemplates.h"
#include "engine/Video.h"

namespace txs
{

namespace
{
const char* const templateKey = "txIntakeTemplate";
const char* const profileKey = "txIntakeProfile";
const char* const folderKey = "txIntakeFolder";

void tell (const juce::String& text)
{
    juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, T ("Proyecto desde carpeta o zip"), text);
}

/** Lo largo: sacar el zip, leer el AAF y mirar el video. Al acabar lo pone en la sesion. Se borra solo. */
struct Bringer : public juce::ThreadWithProgressWindow
{
    Bringer (AppContext& c, const Intake::Contents& x, const juce::String& p, IntakeUi::Hooks h)
        : ThreadWithProgressWindow (T ("Preparando el material"), true, true, 10000, T ("Cancelar")),
          ctx (c), contents (x), profile (p), hooks (std::move (h)), session (c.studio.getSessionFile())
    {
        setStatusMessage (contents.zip ? T ("Sacando el material del zip…") : T ("Leyendo el material…"));
    }

    void run() override
    {
        root = contents.source;

        if (contents.zip)
        {
            root = session.getParentDirectory().getNonexistentChildFile ("Material", {}, false);
            result = Intake::unpack (contents, root, [this] (double p) { setProgress (p * 0.9); return ! threadShouldExit(); });
            if (result.failed()) return;
        }

        setProgress (-1.0);

        if (! contents.aafs.isEmpty())
        {
            setStatusMessage (T ("Leyendo el AAF y buscando su audio…"));
            aafResult = Aaf::read (root.getChildFile (contents.aafs[0]), root, *doc);
        }

        if (! contents.videos.isEmpty() && ! threadShouldExit())
        {
            // Sin mas audio que el suyo, el del video tambien
            const bool alone = contents.aafs.isEmpty() && contents.audios.isEmpty();
            setStatusMessage (T ("Mirando el vídeo…"));
            videoResult = VideoImport::prepare (root.getChildFile (contents.videos[0]), session.getParentDirectory(), false, alone, video,
                                                [this] (double, const juce::String&) { return ! threadShouldExit(); });
        }
    }

    void threadComplete (bool cancelled) override
    {
        const std::unique_ptr<Bringer> self (this);
        auto* e = ctx.edit();

        if (cancelled || e == nullptr || ctx.studio.getSessionFile() != session) return;
        if (result.failed()) return tell (result.getErrorMessage());

        juce::StringArray done, notes;
        juce::Array<juce::File> audios;
        for (auto& a : contents.audios) audios.add (root.getChildFile (a));

        const bool hasVideo = videoResult.wasOk() && video.info.frames > 0;
        if (! contents.videos.isEmpty() && ! hasVideo)
            notes.add (T ("No se puede abrir el vídeo ") + contents.videos[0] + (videoResult.failed() ? ": " + videoResult.getErrorMessage() : juce::String (".")));
        if (contents.videos.size() > 1) notes.add (T ("Hay más de un vídeo: se ha puesto ") + contents.videos[0] + ".");
        if (contents.aafs.size() > 1)   notes.add (T ("Hay más de un AAF: se ha importado ") + contents.aafs[0] + ".");
        for (auto& d : contents.documents) notes.add (T ("Documento: ") + root.getChildFile (d).getFullPathName());

        const bool withAaf = ! contents.aafs.isEmpty() && aafResult.wasOk() && doc->numClips() > 0;
        if (! contents.aafs.isEmpty() && ! withAaf)
            notes.add (contents.aafs[0] + ": " + (aafResult.failed() ? aafResult.getErrorMessage() : T ("no tiene clips de audio.")));

        // Sin AAF, el TC lo pone el video, y antes que los audios: los que llevan TC van a su sitio
        auto putVideo = [ctxp = &ctx, v = video] (bool ownStart)
        {
            auto* ed = ctxp->edit();
            const auto origin = Video::originStart (*ed, v.info);
            const bool start = ownStart && v.info.startTc.isNotEmpty();
            VideoImport::apply (*ed, v, start ? 0.0 : origin && *origin >= 0.0 && *origin < 3600.0 ? *origin : 0.0, start ? v.info.startTc : juce::String());
            Video::showTrack (*ed, true);
        };

        AafImportPanel::Options o;
        o.profile = profile;

        if (withAaf)
        {
            o.where.sessionAtStart = true;
            o.where.startTc = doc->startTc;
            o.where.video = ! hasVideo;                 // mejor el que viene en la carpeta que la ruta del otro equipo
            if (const auto rest = Intake::unused (*doc, audios); ! rest.isEmpty())
                notes.add (T ("El AAF no usa estos audios, y no se han puesto: ") + names (rest));
        }
        else
        {
            if (hasVideo) { putVideo (true); done.add (T ("Vídeo: ") + contents.videos[0]); }
            *doc = {};
            Intake::fromLoose (*e, audios, *doc);
        }

        auto finish = [ctxp = &ctx, h = hooks, s = session, done, notes, putVideo, withAaf, hasVideo, videoName = contents.videos[0]] (const juce::String& summary) mutable
        {
            if (ctxp->edit() == nullptr || ctxp->studio.getSessionFile() != s) return;
            if (withAaf && hasVideo) { putVideo (false); done.add (T ("Vídeo: ") + videoName); }
            if (summary.isNotEmpty()) done.insert (0, summary);
            ctxp->studio.saveSession();
            if (hasVideo && h.onVideo) h.onVideo();
            if (h.onDone) h.onDone (done.joinIntoString ("\n") + (notes.isEmpty() ? juce::String() : "\n\n" + notes.joinIntoString ("\n")));
        };

        if (doc->numClips() == 0) return finish ({});
        AafImport::start (ctx, doc, o, {}, finish);
    }

    static juce::String names (const juce::Array<juce::File>& files)
    {
        juce::StringArray s;
        for (auto& f : files) s.add (f.getFileName());
        const int more = s.size() - 5;
        if (more > 0) s.removeRange (5, more);
        return s.joinIntoString (", ") + (more > 0 ? T (" y ") + juce::String (more) + T (" más") : juce::String()) + ".";
    }

    AppContext& ctx;
    const Intake::Contents contents;
    const juce::String profile;
    const IntakeUi::Hooks hooks;
    const juce::File session;
    juce::File root;
    std::shared_ptr<Aaf::Document> doc = std::make_shared<Aaf::Document>();
    VideoImport::Prepared video;
    juce::Result result { juce::Result::ok() }, aafResult { juce::Result::ok() }, videoResult { juce::Result::ok() };
};
} // namespace

//==============================================================================
IntakePanel::IntakePanel (AppContext& c, const Intake::Contents& x) : ctx (c), contents (x)
{
    auto style = [this] (juce::Label& l, const juce::String& text, juce::Colour colour, float size, bool bold = false)
    {
        l.setText (text, juce::dontSendNotification);
        l.setFont (juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain));
        l.setColour (juce::Label::textColourId, colour);
        l.setJustificationType (juce::Justification::topLeft);
        l.setBorderSize ({ 1, 0, 1, 0 });
        addAndMakeVisible (l);
    };
    style (title, contents.source.getFileName(), txui::text, 15.0f, true);
    style (found, T ("Trae ") + contents.describe() + ".", txui::dim, 13.5f);
    style (nameLabel, T ("Nombre"), txui::text, 14.0f);
    style (templateLabel, T ("Plantilla"), txui::text, 14.0f);
    style (sortLabel, T ("Reparto"), txui::text, 14.0f);
    style (note, T ("Crea la sesión con la plantilla y pone cada clip en su pista. Con un AAF, la sesión toma su timecode y sus fps. "
                    "La carpeta o el zip de origen no se tocan."), txui::dim, 13.0f);

    auto& props = ctx.studio.getEngine().getPropertyStorage().getPropertiesFile();
    name.setText (contents.name, false);
    name.setSelectAllWhenFocused (true);
    addAndMakeVisible (name);

    for (auto& t : UserTemplates::sessions()) { ids.add (t.id()); templates.addItem (t.label(), ids.size()); }
    if (! ids.isEmpty()) templates.addSeparator();
    for (auto& t : Templates::getAll())       { ids.add (t.id);   templates.addItem (t.name, ids.size()); }
    const int last = ids.indexOf (props.getValue (templateKey, "spot"));
    templates.setSelectedId (juce::jmax (0, last) + 1, juce::dontSendNotification);
    addAndMakeVisible (templates);

    const auto profiles = WorkProfile::names();
    for (int i = 0; i < profiles.size(); ++i) sorting.addItem (T ("Perfil ") + profiles[i], i + 1);
    sorting.setSelectedId (juce::jmax (0, profiles.indexOf (props.getValue (profileKey), true)) + 1, juce::dontSendNotification);
    addAndMakeVisible (sorting);

    create.onClick = [this]
    {
        const auto o = getOptions();
        auto& p = ctx.studio.getEngine().getPropertyStorage().getPropertiesFile();
        p.setValue (templateKey, o.templateId);
        p.setValue (profileKey, o.profile);
        const auto f = onCreate;
        if (auto* w = findParentComponentOfClass<juce::DialogWindow>()) w->exitModalState (1);
        if (f) f (o);
    };
    cancel.onClick = [this] { if (auto* w = findParentComponentOfClass<juce::DialogWindow>()) w->exitModalState (0); };
    name.onTextChange = [this] { create.setEnabled (name.getText().trim().isNotEmpty()); };
    addAndMakeVisible (create);
    addAndMakeVisible (cancel);

    HelpCatalog::tag (*this, "intake");
    HelpCatalog::tag (templates, "start.template");
    HelpCatalog::tag (sorting, "aaf.sort");
    setSize (560, 330);
}

IntakePanel::Options IntakePanel::getOptions() const
{
    return { name.getText().trim(), ids[templates.getSelectedId() - 1], WorkProfile::names()[sorting.getSelectedId() - 1] };
}

void IntakePanel::resized()
{
    auto r = getLocalBounds().reduced (18, 14);
    title.setBounds (r.removeFromTop (24));
    found.setBounds (r.removeFromTop (24));
    r.removeFromTop (8);

    for (auto [l, c] : { std::pair<juce::Component*, juce::Component*> (&nameLabel, &name), { &templateLabel, &templates }, { &sortLabel, &sorting } })
    {
        auto row = r.removeFromTop (30);
        l->setBounds (row.removeFromLeft (92).withTrimmedTop (5));
        c->setBounds (row);
        r.removeFromTop (8);
    }

    auto buttons = r.removeFromBottom (32);
    create.setBounds (buttons.removeFromRight (120));
    buttons.removeFromRight (8);
    cancel.setBounds (buttons.removeFromRight (100));
    r.removeFromTop (4);
    note.setBounds (r);
}

//==============================================================================
void IntakeUi::bring (AppContext& ctx, const Intake::Contents& c, const juce::String& profile, Hooks h)
{
    if (ctx.edit() != nullptr) (new Bringer (ctx, c, profile, std::move (h)))->launchThread();
}

void IntakeUi::show (AppContext& ctx, const juce::File& f, Hooks h)
{
    Intake::Contents c;
    if (auto r = Intake::look (f, c); r.failed()) return tell (r.getErrorMessage());

    auto* panel = new IntakePanel (ctx, c);
    panel->onCreate = [&ctx, c, h] (IntakePanel::Options o)
    {
        const auto r = h.createSession (o);
        if (r.failed()) return tell (r.getErrorMessage());
        bring (ctx, c, o.profile, h);
    };

    juce::DialogWindow::LaunchOptions o;
    o.content.setOwned (panel);
    o.dialogTitle = T ("Proyecto desde carpeta o zip");
    o.dialogBackgroundColour = juce::Colour (0xff1c2026);
    o.escapeKeyTriggersCloseButton = true;
    o.useNativeTitleBar = true;
    o.resizable = false;
    if (auto* w = o.launchAsync()) w->setLookAndFeel (&ctx.lnf);
}

void IntakeUi::choose (AppContext& ctx, juce::Component& nextTo, Hooks h)
{
    auto open = [&ctx, h] (bool folder)
    {
        auto& props = ctx.studio.getEngine().getPropertyStorage().getPropertiesFile();
        juce::File from (props.getValue (folderKey));
        if (! from.isDirectory()) from = juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("Downloads");
        auto chooser = std::make_shared<juce::FileChooser> (folder ? T ("La carpeta del trabajo") : T ("El zip del trabajo"), from, folder ? juce::String() : juce::String ("*.zip"));
        chooser->launchAsync (juce::FileBrowserComponent::openMode | (folder ? juce::FileBrowserComponent::canSelectDirectories : juce::FileBrowserComponent::canSelectFiles),
                              [&ctx, chooser, h] (const juce::FileChooser& fc)
        {
            const auto f = fc.getResult();
            if (f == juce::File()) return;
            ctx.studio.getEngine().getPropertyStorage().getPropertiesFile().setValue (folderKey, f.getParentDirectory().getFullPathName());
            show (ctx, f, h);
        });
    };

    juce::PopupMenu m;
    m.addItem (T ("Una carpeta…"), [open] { open (true); });
    m.addItem (T ("Un zip…"), [open] { open (false); });
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (nextTo));
}

} // namespace txs
