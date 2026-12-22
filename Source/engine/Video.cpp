#include "Video.h"
#include "SessionTimecode.h"

namespace txs::Video
{
static const juce::Identifier fileId ("txVideoFile"), startId ("txVideoStart");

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

juce::File file (const te::Edit& e)
{
    const auto path = e.state.getProperty (fileId).toString();

    if (path.isEmpty())
        return {};

    if (juce::File::isAbsolutePath (path))
        return juce::File (path);

    const auto folder = folderOf (e);
    return folder != juce::File() ? folder.getChildFile (path) : juce::File();
}

double start (const te::Edit& e)        { return (double) e.state.getProperty (startId, 0.0); }

void set (te::Edit& e, const juce::File& f, double s)
{
    const auto folder = folderOf (e);
    const bool inside = folder != juce::File() && f.isAChildOf (folder);
    auto um = &e.getUndoManager();
    e.state.setProperty (fileId, inside ? f.getRelativePathFrom (folder) : f.getFullPathName(), um);
    e.state.setProperty (startId, s, um);
}

void setStart (te::Edit& e, double s)   { e.state.setProperty (startId, s, &e.getUndoManager()); }

void remove (te::Edit& e)
{
    e.state.removeProperty (fileId, &e.getUndoManager());
    e.state.removeProperty (startId, &e.getUndoManager());
}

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
        source = std::move (s);
        current = source != nullptr ? source->info() : Info();
    }

    if (source != nullptr)
        startThread();
}

bool Player::isOpen() const             { const juce::ScopedLock sl (lock); return source != nullptr; }
Info Player::info() const               { const juce::ScopedLock sl (lock); return current; }

Player::Frame Player::get (std::int64_t index, bool playing)
{
    Frame out;
    bool changed = false;

    {
        const juce::ScopedLock sl (lock);

        if (source == nullptr || index < 0 || index >= current.frames)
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
    if (wanted < 0)
        return -1;

    const auto last = juce::jmin (current.frames - 1, wanted + (rolling ? ahead : 1));

    for (auto i = wanted; i <= last; ++i)
        if (cache.find (i) == cache.end())
            return i;

    return -1;
}

void Player::run()
{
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
        cache[index] = image;                           // tambien si es nula: no reintentar sin fin un cuadro dañado

        for (auto it = cache.begin(); it != cache.end();)
            it = it->first < wanted - behind || it->first > wanted + ahead ? cache.erase (it) : std::next (it);
    }
}
} // namespace txs::Video
