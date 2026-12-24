#include "MediaPreview.h"
#include "Monitor.h"

namespace txs
{

MediaPreview::MediaPreview (te::Engine& e) : engine (e), devices (e.getDeviceManager().deviceManager)
{
    formats.registerBasicFormats();
    disk.startThread();
    devices.addAudioCallback (this);
}

MediaPreview::~MediaPreview()
{
    devices.removeAudioCallback (this);
    reader.reset();
    disk.stopThread (5000);
}

void MediaPreview::setPiece (const MediaPiece& p)
{
    if (p.file == piece.file && reader != nullptr)
    {
        const juce::SpinLock::ScopedLockType l (lock);
        piece = p;
        return;
    }

    std::unique_ptr<juce::BufferingAudioReader> fresh;

    if (auto r = formats.createReaderFor (p.file))
        fresh = std::make_unique<juce::BufferingAudioReader> (r, disk, juce::jmax (48000, (int) r->sampleRate));

    if (fresh != nullptr) fresh->setReadTimeout (0);
    playing = false;

    {
        const juce::SpinLock::ScopedLockType l (lock);
        std::swap (reader, fresh);
        piece = p;
        position = p.in;
    }
    // «fresh», el de antes, se borra aqui: fuera del cerrojo
}

void MediaPreview::play (double from)
{
    findOutputs();
    position = from >= 0.0 ? from : piece.in;
    playing = reader != nullptr;
}

void MediaPreview::stop()                               { playing = false; }

float MediaPreview::fadeAt (const MediaPiece& p, double t)
{
    double g = t < p.in || t >= p.out ? 0.0 : 1.0;
    if (p.fadeIn > 0.0 && t < p.in + p.fadeIn)          g *= (t - p.in) / p.fadeIn;
    if (p.fadeOut > 0.0 && t > p.out - p.fadeOut)       g *= (p.out - t) / p.fadeOut;
    return (float) juce::jlimit (0.0, 1.0, g);
}

/** Por donde salen los monitores. */
void MediaPreview::findOutputs()
{
    auto out = Monitor::getOutput (engine);
    if (out == nullptr) out = engine.getDeviceManager().getDefaultWaveOutDevice();

    if (out != nullptr && ! out->getChannels().empty())
    {
        outLeft = out->getChannels().front().indexInDevice;
        outRight = out->getChannels().back().indexInDevice;
    }
}

void MediaPreview::audioDeviceAboutToStart (juce::AudioIODevice* d)     { if (d != nullptr) audioRate = d->getCurrentSampleRate(); }

void MediaPreview::audioDeviceIOCallbackWithContext (const float* const*, int, float* const* out, int numOut, int n, const juce::AudioIODeviceCallbackContext&)
{
    for (int c = 0; c < numOut; ++c)                    // se suma a lo que saca la sesion
        if (out[c] != nullptr) juce::FloatVectorOperations::clear (out[c], n);

    render (out, numOut, n);
}

void MediaPreview::render (float* const* out, int numOut, int n)
{
    const juce::SpinLock::ScopedTryLockType l (lock);

    if (! l.isLocked() || reader == nullptr || (! playing && gain == 0.0f) || audioRate <= 0.0)
    {
        gain = 0.0f;
        return;
    }

    const double step = reader->sampleRate / audioRate;
    const int left = outLeft, right = outRight;
    const float slope = (float) (1.0 / (0.005 * audioRate));       // 5 ms al empezar y al parar
    int done = 0;

    while (done < n)
    {
        const double at = position * reader->sampleRate;
        const auto first = (juce::int64) std::floor (at);
        const int num = juce::jmin (n - done, juce::jmax (1, (int) ((block.getNumSamples() - 4) / juce::jmax (1.0, step))));
        const int need = juce::jmin (block.getNumSamples(), (int) std::ceil (num * step) + 3);
        block.clear();
        reader->read (&block, 0, need, first, true, true);
        if (reader->numChannels == 1) block.copyFrom (1, 0, block, 0, 0, need);

        double p = at - (double) first;
        const float wantedLevel = level * Monitor::getGain();

        for (int i = 0; i < num; ++i, p += step)
        {
            const double t = ((double) first + p) / reader->sampleRate;
            const bool on = playing && t < piece.out;
            gain = on ? juce::jmin (1.0f, gain + slope) : juce::jmax (0.0f, gain - slope);

            if (gain > 0.0f)
            {
                const int k = (int) p;
                const float f = (float) (p - k), g = gain * wantedLevel * fadeAt (piece, t);
                const float a = block.getSample (0, k) + f * (block.getSample (0, k + 1) - block.getSample (0, k));
                const float b = block.getSample (1, k) + f * (block.getSample (1, k + 1) - block.getSample (1, k));
                if (juce::isPositiveAndBelow (left, numOut) && out[left] != nullptr) out[left][done + i] += a * g;
                if (juce::isPositiveAndBelow (right, numOut) && out[right] != nullptr) out[right][done + i] += b * g;
            }
        }

        done += num;
        position = position + num / audioRate;

        if (playing && position >= piece.out)
        {
            if (loop)   position = piece.in;
            else        { playing = false; gain = 0.0f; }
        }

        if (! playing && gain == 0.0f)
            break;
    }
}

} // namespace txs
