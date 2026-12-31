#include "MediaPreview.h"
#include "OutputCheck.h"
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
        {
            const juce::SpinLock::ScopedLockType l (lock);
            piece = p;
        }

        if (playing) fillHead();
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
        headStart = -1;
    }

    direct.reset (formats.createReaderFor (p.file));
    // «fresh», el de antes, se borra aqui: fuera del cerrojo
}

/** Medio segundo desde el principio del trozo. */
void MediaPreview::fillHead()
{
    if (direct == nullptr) return;

    const auto from = (juce::int64) std::floor (piece.in * direct->sampleRate);
    if (from == headStart) return;

    juce::AudioBuffer<float> fresh (2, juce::jmax (2 * block.getNumSamples(), (int) (direct->sampleRate * 0.5)));
    fresh.clear();
    direct->read (&fresh, 0, fresh.getNumSamples(), from, true, true);
    if (direct->numChannels == 1) fresh.copyFrom (1, 0, fresh, 0, 0, fresh.getNumSamples());

    const juce::SpinLock::ScopedLockType l (lock);
    std::swap (head, fresh);
    headStart = from;
}

/** A «block». false: el disco todavia no ha respondido. */
bool MediaPreview::fetch (juce::int64 first, int num)
{
    block.clear();

    if (const auto at = first - headStart; headStart >= 0 && at >= 0 && at + num <= head.getNumSamples())
    {
        // Mientras, el lector va preparando lo que sigue
        reader->read (&block, 0, 1, headStart + head.getNumSamples() - block.getNumSamples(), true, true);
        for (int c = 0; c < 2; ++c) block.copyFrom (c, 0, head, c, (int) at, num);
        return true;
    }

    const bool ok = reader->read (&block, 0, num, first, true, true);
    if (reader->numChannels == 1) block.copyFrom (1, 0, block, 0, 0, num);
    return ok || block.getMagnitude (0, num) > 0.0f;
}

void MediaPreview::play (double from)
{
    findOutputs();
    fillHead();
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
    OutputCheck::heard (OutputCheck::preview, out, numOut, n);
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
        int num = juce::jmin (n - done, juce::jmax (1, (int) ((block.getNumSamples() - 4) / juce::jmax (1.0, step))));
        if (playing && position < piece.out)            // hasta el final justo: asi el bucle no deja hueco
            num = juce::jlimit (1, num, (int) std::ceil ((piece.out - position) * audioRate));
        const int need = juce::jmin (block.getNumSamples(), (int) std::ceil (num * step) + 3);

        if (fetch (first, need))
            held = 0;
        else if (held < (int) (0.5 * audioRate))        // se espera, en vez de saltarse un trozo; si no llega nunca, se sigue
        {
            held += n - done;
            if (! playing) gain = 0.0f;
            return;
        }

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
