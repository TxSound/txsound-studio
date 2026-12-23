#include "Video.h"
#include "SessionTimecode.h"
#include "ui/Text.h"

namespace txs::Video
{
static const juce::Identifier oldFileId ("txVideoFile"), oldStartId ("txVideoStart"), shownId ("txVideoTrack");
static const juce::Identifier trackTag ("TXVIDEO"), clipTag ("CLIP"), idId ("id"), nameId ("name"), fileId ("file"), startId ("start"), offsetId ("offset"),
                              lengthId ("length"), mediaId ("media"), numId ("fpsNum"), denId ("fpsDen"), tcId ("tc"), offId ("off"),
                              widthId ("width"), heightId ("height"), codecId ("codec"), intraId ("intra"), channelsId ("channels");

std::int64_t frameAt (double seconds, const Info& i)
{
    // La misma tolerancia que el timecode: un instante exacto no cae en el cuadro anterior por el redondeo
    return (std::int64_t) std::floor (seconds * (double) i.fpsNum / (double) i.fpsDen + 1.0e-6);
}

//==============================================================================
static juce::File folderOf (const te::Edit& e)
{
    return e.editFileRetriever ? e.editFileRetriever().getParentDirectory() : juce::File();
}

static juce::File resolve (const te::Edit& e, const juce::String& path)
{
    if (path.isEmpty())
        return {};

    if (juce::File::isAbsolutePath (path))
        return juce::File (path);

    const auto folder = folderOf (e);
    return folder != juce::File() ? folder.getChildFile (path) : juce::File();
}

static juce::String pathFor (const te::Edit& e, const juce::File& f)
{
    const auto folder = folderOf (e);
    return folder != juce::File() && f.isAChildOf (folder) ? f.getRelativePathFrom (folder) : f.getFullPathName();
}

//==============================================================================
juce::String Clip::id() const           { return state[idId].toString(); }
juce::String Clip::name() const         { return state[nameId].toString(); }
double Clip::start() const              { return (double) state.getProperty (startId, 0.0); }
double Clip::offset() const             { return (double) state.getProperty (offsetId, 0.0); }
double Clip::length() const             { return (double) state.getProperty (lengthId, 0.0); }
double Clip::media() const              { return (double) state.getProperty (mediaId, 0.0); }
juce::String Clip::startTc() const      { return state[tcId].toString(); }
bool Clip::isOn() const                 { return ! (bool) state.getProperty (offId, false); }

Info Clip::info() const
{
    Info i;
    i.width = state.getProperty (widthId, 0);
    i.height = state.getProperty (heightId, 0);
    i.fpsNum = juce::jmax ((juce::int64) 1, (juce::int64) state.getProperty (numId, 25));
    i.fpsDen = juce::jmax ((juce::int64) 1, (juce::int64) state.getProperty (denId, 1));
    i.frames = (std::int64_t) std::llround (media() * i.fps());
    i.codec = state[codecId].toString();
    i.intra = state.getProperty (intraId, false);
    i.audioChannels = state.getProperty (channelsId, 0);
    i.startTc = startTc();
    return i;
}

std::int64_t Clip::frameAt (double t) const
{
    // Como mucho, el ultimo: la duracion del clip se redondea a cuadros de la sesion
    const auto i = info();
    const auto f = Video::frameAt (t - start() + offset(), i);
    return covers (t) ? juce::jlimit ((std::int64_t) 0, juce::jmax ((std::int64_t) 0, i.frames - 1), f) : f;
}

//==============================================================================
juce::File fileOf (const te::Edit& e, const Clip& c)    { return resolve (e, c.state[fileId].toString()); }

static void describe (Clip c, const Info& i, juce::UndoManager* um)
{
    auto& s = c.state;
    s.setProperty (widthId, i.width, um);
    s.setProperty (heightId, i.height, um);
    s.setProperty (numId, (juce::int64) i.fpsNum, um);
    s.setProperty (denId, (juce::int64) i.fpsDen, um);
    s.setProperty (mediaId, i.seconds(), um);
    s.setProperty (codecId, i.codec, um);
    s.setProperty (intraId, i.intra, um);
    s.setProperty (channelsId, i.audioChannels, um);
    s.setProperty (tcId, i.startTc, um);
}

void setFile (te::Edit& e, Clip c, const juce::File& f, const Info& i)
{
    c.state.setProperty (fileId, pathFor (e, f), &e.getUndoManager());
    describe (c, i, &e.getUndoManager());
}

juce::Array<Clip> clips (const te::Edit& e)
{
    juce::Array<Clip> r;

    for (auto c : e.state.getChildWithName (trackTag))
        r.add (Clip (c));

    return r;
}

juce::Array<Clip> clipsAt (const te::Edit& e, double t)
{
    juce::Array<Clip> r;

    for (auto& c : clips (e))
        if (c.covers (t))
            r.insert (0, c);

    return r;
}

Clip clipAt (const te::Edit& e, double t)
{
    for (auto& c : clipsAt (e, t))
        if (c.isOn())
            return c;

    return {};
}

Clip find (const te::Edit& e, const juce::String& id)
{
    for (auto& c : clips (e))
        if (c.id() == id)
            return c;

    return {};
}

double end (const te::Edit& e)
{
    double t = 0.0;
    for (auto& c : clips (e)) t = juce::jmax (t, c.end());
    return t;
}

double toFrame (const te::Edit& e, double t)
{
    const auto& r = SessionTc::rate (e);
    return tc::frameToSeconds (tc::nearestFrame (t, r), r);         // el principio de la sesion es siempre un cuadro
}

Clip add (te::Edit& e, const juce::File& f, const Info& i, double start)
{
    auto um = &e.getUndoManager();
    juce::ValueTree s (clipTag);
    s.setProperty (idId, juce::Uuid().toString(), nullptr);
    s.setProperty (nameId, f.getFileNameWithoutExtension(), nullptr);
    s.setProperty (fileId, pathFor (e, f), nullptr);
    s.setProperty (startId, start, nullptr);
    s.setProperty (lengthId, i.seconds(), nullptr);
    describe (Clip (s), i, nullptr);
    e.state.getOrCreateChildWithName (trackTag, um).appendChild (s, um);
    return Clip (s);
}

void remove (te::Edit& e, Clip c)                       { c.state.getParent().removeChild (c.state, &e.getUndoManager()); }
void setStart (te::Edit& e, Clip c, double t)           { c.state.setProperty (startId, t, &e.getUndoManager()); }
void setOn (te::Edit& e, Clip c, bool on)               { c.state.setProperty (offId, ! on, &e.getUndoManager()); }
void setName (te::Edit& e, Clip c, const juce::String& n) { if (n.trim().isNotEmpty()) c.state.setProperty (nameId, n.trim(), &e.getUndoManager()); }

static double oneFrame (const te::Edit& e)              { return tc::frameToSeconds (1, SessionTc::rate (e)); }

void trimStart (te::Edit& e, Clip c, double t)
{
    // Ni antes del principio del archivo ni mas alla de un cuadro antes del final
    const double end = c.end(), from = juce::jlimit (c.start() - c.offset(), juce::jmax (c.start() - c.offset(), end - oneFrame (e)), t);
    auto um = &e.getUndoManager();
    c.state.setProperty (offsetId, juce::jmax (0.0, c.offset() + from - c.start()), um);
    c.state.setProperty (lengthId, end - from, um);
    c.state.setProperty (startId, from, um);
}

void trimEnd (te::Edit& e, Clip c, double t)
{
    const double most = c.start() + c.media() - c.offset();
    c.state.setProperty (lengthId, juce::jlimit (juce::jmin (c.start() + oneFrame (e), most), most, t) - c.start(), &e.getUndoManager());
}

Clip split (te::Edit& e, Clip c, double t)
{
    if (t <= c.start() + 1.0e-6 || t >= c.end() - 1.0e-6)
        return {};

    auto um = &e.getUndoManager();
    auto right = c.state.createCopy();
    right.setProperty (idId, juce::Uuid().toString(), nullptr);
    right.setProperty (startId, t, nullptr);
    right.setProperty (offsetId, c.offset() + t - c.start(), nullptr);
    right.setProperty (lengthId, c.end() - t, nullptr);
    c.state.setProperty (lengthId, t - c.start(), um);
    auto parent = c.state.getParent();
    parent.addChild (right, parent.indexOf (c.state) + 1, um);
    return Clip (right);
}

Clip insertCopy (te::Edit& e, const juce::ValueTree& clip, double start)
{
    auto um = &e.getUndoManager();
    auto s = clip.createCopy();
    s.setProperty (idId, juce::Uuid().toString(), nullptr);
    s.setProperty (fileId, pathFor (e, juce::File (clip[fileId].toString())), nullptr);
    s.setProperty (startId, start, nullptr);
    e.state.getOrCreateChildWithName (trackTag, um).appendChild (s, um);
    return Clip (s);
}

void cropCopy (juce::ValueTree& clip, double fromStart, double length)
{
    clip.setProperty (offsetId, (double) clip[offsetId] + fromStart, nullptr);
    clip.setProperty (lengthId, length, nullptr);
}

void bringToFront (te::Edit& e, Clip c)
{
    if (auto p = c.state.getParent(); p.indexOf (c.state) < p.getNumChildren() - 1)
        p.moveChild (p.indexOf (c.state), p.getNumChildren() - 1, &e.getUndoManager());
}

void upgrade (te::Edit& e, const std::function<std::optional<Info> (const juce::File&)>& probe)
{
    const auto f = resolve (e, e.state[oldFileId].toString());
    const double start = e.state.getProperty (oldStartId, 0.0);
    e.state.removeProperty (oldFileId, nullptr);
    e.state.removeProperty (oldStartId, nullptr);

    if (f == juce::File())
        return;

    const auto i = probe ? probe (f) : std::nullopt;
    Info unknown;                       // no esta: un minuto, para que se vea que falta
    unknown.frames = 60 * 25;

    auto c = add (e, f, i.value_or (unknown), start);
    e.getUndoManager().clearUndoHistory();
    juce::ignoreUnused (c);
}

bool isTrackShown (const te::Edit& e)   { return e.state.hasProperty (shownId) ? (bool) e.state[shownId] : e.state.getChildWithName (trackTag).getNumChildren() > 0; }
void showTrack (te::Edit& e, bool on)   { e.state.setProperty (shownId, on, nullptr); }

std::optional<double> originStart (const te::Edit& e, const Info& i)
{
    if (i.startTc.isEmpty())
        return std::nullopt;

    const auto f = tc::parse (i.startTc.toStdString(), SessionTc::rate (e));
    return f ? std::optional<double> (SessionTc::timelineOf (e, *f)) : std::nullopt;
}

double audibleTime (te::Edit& e)
{
    auto& transport = e.getTransport();

    if (transport.isPlaying())
        if (auto context = transport.getCurrentPlaybackContext())
        {
            const double sent = context->getAudibleTimelineTime().inSeconds();
            const double heard = sent - e.engine.getDeviceManager().getOutputLatencySeconds();
            const auto loop = transport.getLoopRange();

            // Recien dada la vuelta al ciclo, lo que aun suena es el final de la vuelta anterior
            if (transport.looping && sent >= loop.getStart().inSeconds() && heard < loop.getStart().inSeconds()
                 && context->getUnloopedPosition().inSeconds() > loop.getEnd().inSeconds())
                return heard + loop.getLength().inSeconds();

            return heard;
        }

    return transport.getPosition().inSeconds();
}

//==============================================================================
Player::Player() : Thread ("TxSound video") {}
Player::~Player()                       { stopThread (5000); }

void Player::open (std::unique_ptr<Source> s)
{
    stopThread (5000);

    {
        const juce::ScopedLock sl (lock);
        cache.clear();
        wanted = -1;
        rolling = false;
        opener = nullptr;
        problem = {};
        source = std::move (s);
        current = source != nullptr ? source->info() : Info();
    }

    if (source != nullptr)
        startThread();
}

void Player::openLater (Opener o)
{
    open (std::unique_ptr<Source>());
    opener = std::move (o);
    startThread();
}

bool Player::isOpen() const             { const juce::ScopedLock sl (lock); return source != nullptr; }
Info Player::info() const               { const juce::ScopedLock sl (lock); return current; }
juce::String Player::error() const      { const juce::ScopedLock sl (lock); return problem; }

void Player::rest()
{
    const juce::ScopedLock sl (lock);
    wanted = -1;
    cache.clear();
}

Player::Frame Player::get (std::int64_t index, bool playing)
{
    Frame out;
    bool changed = false;

    {
        const juce::ScopedLock sl (lock);

        if (index < 0 || (source != nullptr ? index >= current.frames : opener == nullptr))
            return out;

        changed = index != wanted || playing != rolling;
        wanted = index;
        rolling = playing;

        // El pedido o el anterior mas cercano: nunca uno que aun no toca
        if (auto it = cache.upper_bound (index); it != cache.begin())
        {
            --it;
            out = { it->first, it->second };
        }
    }

    if (changed)
        notify();

    return out;
}

std::int64_t Player::nextToDecode() const
{
    if (wanted < 0 || source == nullptr)
        return -1;

    const auto last = juce::jmin (current.frames - 1, wanted + (rolling ? ahead : 1));

    for (auto i = wanted; i <= last; ++i)
        if (cache.find (i) == cache.end())
            return i;

    return -1;
}

void Player::run()
{
    if (opener != nullptr)
    {
        juce::String error;
        auto s = opener (error);
        const juce::ScopedLock sl (lock);
        opener = nullptr;
        problem = s == nullptr ? error : juce::String();
        current = s != nullptr ? s->info() : Info();
        source = std::move (s);
    }

    if (source == nullptr)
        return;

    while (! threadShouldExit())
    {
        std::int64_t index;

        {
            const juce::ScopedLock sl (lock);
            index = nextToDecode();
        }

        if (index < 0)
        {
            wait (100);
            continue;
        }

        auto image = source->frame (index);             // sin el cerrojo: puede tardar

        const juce::ScopedLock sl (lock);

        if (wanted < 0)
            continue;                                   // rest() mientras tanto

        cache[index] = image;                           // tambien si es nula: no reintentar sin fin un cuadro dañado

        for (auto it = cache.begin(); it != cache.end();)
            it = it->first < wanted - behind || it->first > wanted + ahead ? cache.erase (it) : std::next (it);
    }
}

//==============================================================================
Player& Deck::playerFor (const te::Edit& e, const Clip& c)
{
    const auto file = fileOf (e, c);
    const auto id = c.id();

    for (auto& p : players)
        if (p.id == id && p.file == file)
        {
            p.used = ++clock;
            return *p.player;
        }

    // El que haga mas que no se usa deja sitio
    std::erase_if (players, [&id] (auto& p) { return p.id == id; });

    if ((int) players.size() >= maxOpen)
        players.erase (std::min_element (players.begin(), players.end(), [] (auto& a, auto& b) { return a.used < b.used; }));

    players.push_back ({ id, file, std::make_unique<Player>(), ++clock });
    players.back().player->openLater ([open = opener, file] (juce::String& error) -> std::unique_ptr<Source>
    {
        if (! file.existsAsFile())
        {
            error = tx::T ("No se encuentra el vídeo:\n") + file.getFullPathName();
            return {};
        }

        auto s = open (file, error);
        if (s == nullptr) error = tx::T ("No se puede abrir el vídeo:\n") + file.getFileName() + "\n" + error;
        return s;
    });
    return *players.back().player;
}

Deck::Picture Deck::at (te::Edit& e, double t, bool playing)
{
    Picture r;
    r.clip = clipAt (e, t);
    juce::StringArray busy;

    if (r.clip.isValid())
    {
        busy.add (r.clip.id());
        r.index = r.clip.frameAt (t);

        auto& p = playerFor (e, r.clip);
        r.frame = p.get (r.index, playing);
        r.message = p.error();
    }

    // El siguiente corte (o la vuelta del ciclo), preparado antes de llegar
    if (playing)
    {
        const auto loop = e.getTransport().getLoopRange();
        double next = std::numeric_limits<double>::max();

        for (auto& c : clips (e))
            for (double edge : { c.start(), c.end() })
                if (edge > t + 1.0e-6)
                    next = juce::jmin (next, edge);

        if (e.getTransport().looping && loop.getEnd().inSeconds() > t && next > loop.getEnd().inSeconds() - 1.0e-6)
            next = loop.getStart().inSeconds();
        else if (next > t + 2.0)
            next = -1.0;

        if (auto c = clipAt (e, next); next >= 0.0 && c.isValid() && ! (c == r.clip))
        {
            busy.add (c.id());
            playerFor (e, c).get (c.frameAt (next), false);
        }
    }

    for (auto& p : players)
        if (! busy.contains (p.id))
            p.player->rest();

    return r;
}

void Deck::close()          { players.clear(); }
} // namespace txs::Video
