#include "VideoImport.h"
#include "MainKey.h"
#include "UiScale.h"
#include "WindowPlace.h"
#include "Notice.h"
#include "engine/VideoFile.h"
#include "engine/SessionTimecode.h"
#include "engine/TrackHelpers.h"
#include "engine/ClipOps.h"
#include "engine/Routing.h"

namespace txs
{

namespace
{
    juce::String fpsText (const Video::Info& i)
    {
        return juce::String (i.fps(), i.fpsDen == 1 ? 0 : 3).replaceCharacter ('.', ',') + " fps";
    }

    void warn (const juce::String& text)
    {
        txs::notice (juce::MessageBoxIconType::WarningIcon, T ("Importar vídeo"), text);
    }

    /** DNxHR SQ gasta lo mismo en todos los cuadros: 606 208 bytes a 1920 x 1080. */
    double convertedMegabytes (const Video::Info& i)
    {
        return 606208.0 * i.width * i.height / (1920.0 * 1080.0) * (double) i.frames / 1048576.0;
    }

    /** Barra de progreso con Cancelar; al acabar, en el hilo de la interfaz. */
    struct Job : public juce::ThreadWithProgressWindow
    {
        Job (AppContext& c, const juce::File& v, VideoImportPanel::Options o, std::function<void()> done, bool onlyConvert = false)
            : ThreadWithProgressWindow (onlyConvert ? T ("Convertir vídeo") : T ("Importar vídeo"), true, true, 10000, T ("Cancelar")),
              ctx (c), video (v), options (o), onDone (std::move (done)), replacing (onlyConvert),
              session (c.studio.getSessionFile())
        {
        }

        void run() override
        {
            result = VideoImport::prepare (video, session.getParentDirectory(), options.convert, options.audio, prepared,
                                           [this] (double p, const juce::String& what)
                                           {
                                               setProgress (p);
                                               setStatusMessage (what);
                                               return ! threadShouldExit();
                                           }, options.fpsNum, options.fpsDen);
        }

        void threadComplete (bool cancelled) override
        {
            const std::unique_ptr<Job> self (this);
            auto* e = ctx.edit();

            if (cancelled || e == nullptr || ctx.studio.getSessionFile() != session)
            {
                if (result.wasOk())                             // acabo justo al cancelar: no se deja nada suelto
                {
                    if (prepared.video != video) prepared.video.deleteFile();
                    for (auto& f : prepared.audio) f.deleteFile();
                }
                return;
            }

            if (result.failed())
                return warn (result.getErrorMessage());

            if (replacing)
            {
                e->getUndoManager().beginNewTransaction (T ("Convertir vídeo"));
                for (auto& k : Video::clips (*e))
                    if (Video::fileOf (*e, k) == video)
                        Video::setFile (*e, k, prepared.video, prepared.info);
            }
            else
                VideoImport::apply (*e, prepared, options.start, options.sessionAtOrigin ? sessionStart : juce::String());

            if (onDone) onDone();
        }

        AppContext& ctx;
        const juce::File video;
        const VideoImportPanel::Options options;
        std::function<void()> onDone;
        const bool replacing;
        const juce::File session;
        juce::String sessionStart;
        VideoImport::Prepared prepared;
        juce::Result result { juce::Result::ok() };
    };
}

//==============================================================================
juce::String VideoImportPanel::describe (const Video::Info& i)
{
    const int seconds = (int) i.seconds();
    juce::String t;
    t << i.width << " x " << i.height << T (" · ") << fpsText (i) << T (" · ") << i.codec.upToFirstOccurrenceOf (" / ", false, false)
      << T (" · ") << seconds / 60 << ":" << juce::String (seconds % 60).paddedLeft ('0', 2)
      << T (" · ") << (i.audioChannels == 0 ? T ("sin audio") : i.audioChannels == 1 ? T ("audio mono") : juce::String (i.audioChannels) + T (" canales de audio"))
      << T (" · ") << (i.startTc.isEmpty() ? T ("sin timecode") : "TC " + i.startTc);
    return t;
}

VideoImportPanel::VideoImportPanel (AppContext& c, const juce::File& f, const Video::Info& i, std::optional<double> d) : ctx (c), info (i), dropped (d)
{
    auto style = [this] (juce::Label& l, juce::Colour colour, float size, bool bold = false)
    {
        l.setFont (juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain));
        l.setColour (juce::Label::textColourId, colour);
        l.setJustificationType (juce::Justification::topLeft);
        l.setBorderSize ({ 1, 0, 1, 0 });
        addAndMakeVisible (l);
    };
    style (name, txui::text, 15.0f, true);
    style (details, txui::dim, 13.0f);
    style (convertHelp, txui::dim, 12.0f);
    style (positionLabel, txui::text, 14.0f);
    style (warning, juce::Colour (0xffe0a040), 13.0f);
    name.setText (f.getFileName(), juce::dontSendNotification);
    details.setText (describe (info), juce::dontSendNotification);

    const double mb = convertedMegabytes (info);
    convert.setButtonText (T ("Convertir a un formato cómodo para editar"));
    convert.setToggleState (! info.intra, juce::dontSendNotification);
    convertHelp.setText (info.intra ? T ("Este ya lo es: no hace falta.")
                                    : T ("DNxHR, con todos los cuadros completos: moverse por el vídeo es inmediato. Ocupará unos ")
                                        + (mb >= 1024 ? juce::String (mb / 1024.0, 1).replaceCharacter ('.', ',') + " GB" : juce::String (juce::roundToInt (mb)) + " MB")
                                        + T (" en la carpeta de la sesión. El original no se toca. Si no lo conviertes, se usa donde está."),
                         juce::dontSendNotification);
    audio.setButtonText (T ("Traer también su audio, en sincronía"));
    audio.setToggleState (info.audioChannels > 0, juce::dontSendNotification);
    audio.setEnabled (info.audioChannels > 0);
    positionLabel.setText (T ("Colocar"), juce::dontSendNotification);

    if (auto* e = ctx.edit())
    {
        origin = Video::originStart (*e, info);

        const auto& r = SessionTc::rate (*e);

        if (const double session = (double) r.num / (double) r.den; std::abs (session - info.fps()) > 0.001)
        {
            warning.setText (T ("El vídeo va a ") + fpsText (info) + T (" y la sesión a ") + juce::String::fromUTF8 (r.name)
                               + T (": irán a la vez, pero sus timecodes no coincidirán."), juce::dontSendNotification);

            rate.setButtonText (T ("Convertir una copia a los cuadros por segundo de la sesión"));
            rate.onClick = [this] { if (rate.getToggleState()) convert.setToggleState (true, juce::dontSendNotification); };
            convert.onClick = [this] { if (! convert.getToggleState()) rate.setToggleState (false, juce::dontSendNotification); };
            addAndMakeVisible (rate);
        }
    }

    if (origin) position.addItem (T ("En su TC de origen (") + info.startTc + ")", 1);
    position.addItem (T ("Al principio de la sesión"), 2);
    if (origin && *origin != 0.0) position.addItem (T ("Al principio, y que la sesión empiece en ") + info.startTc, 4);
    position.addItem (T ("En el cursor"), 3);

    // En su TC, si queda a mano. Si cae a horas del principio (10:00:00:00 en una sesion que empieza en cero) no se veria
    bool empty = true, taken = false;
    double last = 0.0;

    if (auto* e = ctx.edit())
    {
        for (auto t : te::getAudioTracks (*e)) empty = empty && t->getClips().isEmpty();
        last = Video::end (*e);
        for (auto& v : Video::clips (*e)) taken = taken || (origin && v.start() < *origin + info.seconds() - 0.001 && v.end() > *origin + 0.001);

        if (last > 0.0) position.addItem (T ("Detrás del último vídeo (") + SessionTc::format (*e, Video::toFrame (*e, last)) + ")", 5);
        if (dropped)    position.addItem (T ("Donde lo has soltado (") + SessionTc::format (*e, *dropped) + ")", 6);
    }

    // Otra version de la pieza suele traer el mismo TC que la que ya esta: detras, para verlas todas
    position.setSelectedId (dropped ? 6 : last > 0.0 && (! origin || taken || *origin < 0.0 || *origin > 3600.0) ? 5
                              : ! origin ? 2 : *origin >= 0 && *origin <= 3600.0 ? 1 : empty ? 4 : 2, juce::dontSendNotification);

    import.setButtonText (T ("Importar"));
    MainKey::accept (import);
    import.onClick = [this]
    {
        const auto o = getOptions();
        auto done = onImport;
        if (auto* w = findParentComponentOfClass<juce::DialogWindow>()) w->exitModalState (1);
        if (done) done (o);
    };
    cancel.setButtonText (T ("Cancelar"));
    cancel.onClick = [this] { if (auto* w = findParentComponentOfClass<juce::DialogWindow>()) w->exitModalState (0); };

    for (auto* x : std::initializer_list<juce::Component*> { &convert, &audio, &position, &import, &cancel })
        addAndMakeVisible (x);

    HelpCatalog::tag (*this, "video.import");
    setSize (600, 356);
}

VideoImportPanel::Options VideoImportPanel::getOptions() const
{
    Options o;
    o.convert = convert.getToggleState();
    o.audio = audio.getToggleState();

    if (auto* e = ctx.edit(); e != nullptr && o.convert && rate.getToggleState())
    {
        o.fpsNum = (int) SessionTc::rate (*e).num;
        o.fpsDen = (int) SessionTc::rate (*e).den;
    }

    o.sessionAtOrigin = position.getSelectedId() == 4;

    if (auto* e = ctx.edit())
        switch (position.getSelectedId())
        {
            case 1:  o.start = origin.value_or (0.0); break;
            case 3:  o.start = e->getTransport().getPosition().inSeconds(); break;
            case 5:  o.start = Video::end (*e); break;
            case 6:  o.start = dropped.value_or (0.0); break;
            default: break;
        }

    if (auto* e = ctx.edit(); e != nullptr && position.getSelectedId() != 1)
        o.start = Video::toFrame (*e, o.start);

    return o;
}

void VideoImportPanel::resized()
{
    auto r = getLocalBounds().reduced (16);
    name.setBounds (r.removeFromTop (22));
    details.setBounds (r.removeFromTop (22));
    r.removeFromTop (10);
    convert.setBounds (r.removeFromTop (26));
    convertHelp.setBounds (r.removeFromTop (50).withTrimmedLeft (28));
    r.removeFromTop (4);
    audio.setBounds (r.removeFromTop (26));
    r.removeFromTop (10);
    auto row = r.removeFromTop (28);
    positionLabel.setBounds (row.removeFromLeft (76).withTrimmedTop (5));
    position.setBounds (row.removeFromLeft (330));
    auto buttons = r.removeFromBottom (30);
    import.setBounds (buttons.removeFromRight (120));
    buttons.removeFromRight (8);
    cancel.setBounds (buttons.removeFromRight (110));
    r.removeFromBottom (6);
    rate.setBounds (r.removeFromBottom (26));
    warning.setBounds (r.removeFromBottom (38));
}

//==============================================================================
juce::Result VideoImport::prepare (const juce::File& video, const juce::File& folder, bool convert, bool audio, Prepared& out,
                                   const std::function<bool (double, const juce::String&)>& progress, int fpsNum, int fpsDen)
{
    out.video = video;
    juce::String error;
    if (const auto source = VideoFile::open (video, error)) out.info = source->info();
    const double audioShare = convert && audio ? 0.15 : 1.0;

    if (audio)
    {
        auto r = VideoFile::extractAudio (video, folder.getChildFile ("Audio"), out.audio,
                                          [&] (double p) { return progress (p * audioShare, T ("Sacando el audio…")); });
        if (r.failed()) return r;
    }

    if (convert)
    {
        auto to = folder.getChildFile (T ("Vídeo"));
        auto r = to.createDirectory();

        if (r.wasOk())
        {
            const auto dest = to.getNonexistentChildFile (video.getFileNameWithoutExtension(), ".mov");
            const double before = audio ? audioShare : 0.0;
            r = VideoFile::convertToIntra (video, dest, [&] (double p) { return progress (before + p * (1.0 - before), T ("Convirtiendo la imagen…")); }, fpsNum, fpsDen);
            out.video = dest;
            if (const auto source = r.wasOk() ? VideoFile::open (dest, error) : nullptr) out.info = source->info();
        }

        if (r.failed())
        {
            for (auto& f : out.audio) f.deleteFile();
            out.audio.clear();
            return r;
        }
    }

    return juce::Result::ok();
}

void VideoImport::apply (te::Edit& e, const Prepared& p, double start, const juce::String& newSessionStart)
{
    e.getUndoManager().beginNewTransaction (T ("Importar vídeo"));

    if (const auto f = tc::parse (newSessionStart.toStdString(), SessionTc::rate (e)); newSessionStart.isNotEmpty() && f)
        SessionTc::change (e, SessionTc::rate (e), *f, false);

    auto info = p.info;

    if (info.frames == 0)
    {
        juce::String error;
        if (const auto source = VideoFile::open (p.video, error)) info = source->info();
    }

    Video::add (e, p.video, info, start);
    static const juce::Identifier txVideoAudio ("txVideoAudio"), txVideoSound ("txVideoSound");

    for (auto& f : p.audio)
    {
        te::AudioFile af (e.engine, f);
        const bool stereo = af.getNumChannels() > 1;
        te::AudioTrack* track = nullptr;

        for (auto t : te::getAudioTracks (e))
            if (track == nullptr && (bool) t->state.getProperty (txVideoAudio, false) && (int) t->state.getProperty (txVideoSound, 0) == (int) p.sound && TrackHelpers::isStereo (*t) == stereo
                 && ClipOps::within ({ t }, start, start + af.getLength()).isEmpty())
                track = t;

        if (track == nullptr)
        {
            // La primera se queda con el nombre del archivo; las versiones siguientes van en la misma
            track = TrackHelpers::addAudioTrack (e, stereo, p.sound == Sound::normal ? f.getFileNameWithoutExtension() : T ("Audio del vídeo"));
            if (track != nullptr)
            {
                track->state.setProperty (txVideoAudio, true, &e.getUndoManager());
                if (p.sound != Sound::normal) track->state.setProperty (txVideoSound, (int) p.sound, &e.getUndoManager());
                if (p.sound == Sound::muted)  track->setMute (true);
                if (p.sound == Sound::listen) Routing::setOutput (*track, { Routing::Output::Type::listen, {}, {} });
            }

        }

        const double end = start + af.getLength();

        if (track == nullptr || end <= 0) continue;

        // Un video que empieza antes que la sesion: su audio, desde donde la sesion empieza
        const double from = juce::jmax (0.0, start);
        if (auto clip = track->insertWaveClip (f.getFileNameWithoutExtension(), f,
                                               { { te::TimePosition::fromSeconds (from), te::TimePosition::fromSeconds (end) }, te::TimeDuration::fromSeconds (from - start) }, false))
            clip->setAutoCrossfade (true);
    }
}

void VideoImport::show (AppContext& ctx, const juce::File& f, std::function<void()> done, std::optional<double> dropped)
{
    if (ctx.edit() == nullptr) return;

    juce::String error;
    const auto source = VideoFile::open (f, error);
    if (source == nullptr) return warn (T ("No se puede abrir ") + f.getFileName() + ": " + error);

    auto* panel = new VideoImportPanel (ctx, f, source->info(), dropped);
    panel->onImport = [&ctx, f, done, tc = source->info().startTc] (VideoImportPanel::Options o)
    {
        auto* job = new Job (ctx, f, o, done);       // se borra solo al terminar
        job->sessionStart = tc;
        job->launchThread();
    };

    juce::DialogWindow::LaunchOptions o;
    o.content.setOwned (UiScale::fitted (std::unique_ptr<juce::Component> (panel), UiScale::screenFor (juce::TopLevelWindow::getActiveTopLevelWindow())).release());
    o.dialogTitle = T ("Importar vídeo");
    o.dialogBackgroundColour = juce::Colour (0xff1c2026);
    o.escapeKeyTriggersCloseButton = true;
    o.useNativeTitleBar = true;
    o.resizable = false;
    if (auto* w = o.launchAsync()) { w->setLookAndFeel (&ctx.lnf); WindowPlace::keep (*w, "VideoImport"); }
}

void VideoImport::choose (AppContext& ctx, std::function<void()> done)
{
    if (ctx.edit() == nullptr) return;
    auto chooser = std::make_shared<juce::FileChooser> (T ("Importar vídeo"), juce::File::getSpecialLocation (juce::File::userMoviesDirectory), VideoFile::wildcard());
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [&ctx, chooser, done] (const juce::FileChooser& fc) { if (fc.getResult().existsAsFile()) show (ctx, fc.getResult(), done); });
}

void VideoImport::convert (AppContext& ctx, const Video::Clip& clip, std::function<void()> done)
{
    if (auto* e = ctx.edit(); e != nullptr && Video::fileOf (*e, clip).existsAsFile())
        (new Job (ctx, Video::fileOf (*e, clip), { true, false }, std::move (done), true))->launchThread();
}

} // namespace txs
