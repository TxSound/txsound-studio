#include "Spectrum.h"

namespace txs
{

void SpectrumTrace::tick (const BasicPlugin::Scope& scope)
{
    const int now = scope.position.load();
    still = now == last ? still + 1 : 0;        // con bloques largos no siempre llega algo entre dos miradas
    last = now;

    if (still > 8)
    {
        for (auto& l : level) l = juce::jmax (-100.0f, l - 3.0f);
        return;
    }

    scope.read (block.data(), fftSize);
    window.multiplyWithWindowingTable (block.data(), (size_t) fftSize);
    std::fill (block.begin() + fftSize, block.end(), 0.0f);
    fft.performFrequencyOnlyForwardTransform (block.data());

    for (size_t i = 0; i < level.size(); ++i)
    {
        const float db = basics::toDb (block[i] * 4.0f / (float) fftSize);
        level[i] = db > level[i] ? level[i] + (db - level[i]) * 0.6f : juce::jmax (db, level[i] - 1.6f);
    }
}

float SpectrumTrace::at (double from, double to, double rate) const
{
    const int a = juce::jlimit (1, fftSize / 2 - 1, (int) (from * fftSize / rate)), b = juce::jlimit (a, fftSize / 2 - 1, (int) (to * fftSize / rate));
    float db = -100.0f;
    for (int i = a; i <= b; ++i) db = juce::jmax (db, level[(size_t) i]);
    return db <= -99.0f ? -100.0f : db + 4.5f * (float) std::log2 (from / 1000.0);
}

juce::Path SpectrumTrace::path (juce::Rectangle<float> r, double rate) const
{
    juce::Path p;
    p.startNewSubPath (r.getX(), r.getBottom());
    for (float x = r.getX(); x <= r.getRight(); x += 2.0f)
        p.lineTo (x, yOf (at (spectrumF (x, r), spectrumF (x + 2.0f, r), rate), r));
    p.lineTo (r.getRight(), r.getBottom());
    p.closeSubPath();
    return p;
}

//==============================================================================
float ClashFinder::score (float a, float b)
{
    const float loud = juce::jlimit (0.0f, 1.0f, (juce::jmin (a, b) + 66.0f) / 30.0f);
    const float alike = juce::jlimit (0.0f, 1.0f, 1.0f - (std::abs (a - b) - 6.0f) / 12.0f);
    return loud * alike;
}

void ClashFinder::tick (const SpectrumTrace& a, const SpectrumTrace& b, double rate)
{
    for (int i = 0; i < zones; ++i)
    {
        const float now = score (a.at (edge (i), edge (i + 1), rate), b.at (edge (i), edge (i + 1), rate));
        auto& v = amount[(size_t) i];
        v += (now - v) * (now > v ? 0.12f : 0.04f);
    }
}

float ClashFinder::worst() const
{
    int best = -1;
    float most = 0.25f;

    for (int i = 1; i < zones - 1; ++i)
    {
        const double centre = std::sqrt (edge (i) * edge (i + 1));
        const float v = 0.25f * amount[(size_t) i - 1] + 0.5f * amount[(size_t) i] + 0.25f * amount[(size_t) i + 1];
        if (centre > 100.0 && centre < 10000.0 && v > most) { most = v; best = i; }
    }

    return best < 0 ? 0.0f : (float) std::sqrt (edge (best) * edge (best + 1));
}

void ClashFinder::draw (juce::Graphics& g, juce::Rectangle<float> r, const SpectrumTrace& a, const SpectrumTrace& b, double rate) const
{
    for (int i = 0; i < zones; ++i)
        if (const float v = amount[(size_t) i]; v > 0.05f)
        {
            const float x = spectrumX (edge (i), r), to = juce::jmin (r.getRight(), spectrumX (edge (i + 1), r));
            const float y = SpectrumTrace::yOf (juce::jmin (a.at (edge (i), edge (i + 1), rate), b.at (edge (i), edge (i + 1), rate)), r);
            g.setColour (juce::Colour (0xffff4a3d).withAlpha (0.42f * v));
            g.fillRect (juce::Rectangle<float>::leftTopRightBottom (x, y, to, r.getBottom()));
        }
}

//==============================================================================
void TrackListener::listen (te::AudioTrack* t)
{
    if (auto lm = dynamic_cast<te::LevelMeterPlugin*> (meter.get()))
        lm->measurer.removeClient (client);

    meter = nullptr;
    id = {};

    if (t == nullptr)
        return;

    if (auto lm = t->getLevelMeterPlugin())
    {
        client.txsTap = [this] (const juce::AudioBuffer<float>& b, int start, int num)
        {
            if (const int channels = juce::jmin (2, b.getNumChannels()); channels > 0)
                scope.push (b, start, num, channels);
        };
        meter = lm;
        id = t->itemID;
        lm->measurer.addClient (client);
    }
}

te::AudioTrack* TrackListener::track()
{
    if (! id.isValid())
        return nullptr;

    auto t = te::findAudioTrackForID (edit, id);
    if (t == nullptr) listen (nullptr);
    return t;
}

} // namespace txs
