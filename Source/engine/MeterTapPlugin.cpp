#include "MeterTapPlugin.h"

namespace txs
{

const char* MeterTapPlugin::xmlTypeName = "txmetertap";

MeterTapPlugin::MeterTapPlugin (te::PluginCreationInfo info) : te::Plugin (info) {}

MeterTapPlugin::~MeterTapPlugin()
{
    notifyListenersOfDeletion();
}

juce::ValueTree MeterTapPlugin::create()
{
    juce::ValueTree v (te::IDs::PLUGIN);
    v.setProperty (te::IDs::type, xmlTypeName, nullptr);
    return v;
}

MeterTapPlugin* MeterTapPlugin::findOnMaster (te::Edit& edit)
{
    for (auto p : edit.getMasterPluginList().getPlugins())
        if (auto tap = dynamic_cast<MeterTapPlugin*> (p))
            return tap;

    return nullptr;
}

void MeterTapPlugin::ensureOnMaster (te::Edit& edit)
{
    auto& list = edit.getMasterPluginList();
    auto existing = findOnMaster (edit);

    if (existing != nullptr && list.indexOf (existing) == list.size() - 1)
        return;

    if (existing != nullptr)
        existing->removeFromParent();

    if (auto p = edit.getPluginCache().createNewPlugin (create()))
        list.insertPlugin (p, list.size(), nullptr);
}

void MeterTapPlugin::initialise (const te::PluginInitialisationInfo& info)
{
    sampleRate = info.sampleRate;
    loudness.prepare (info.sampleRate, 2);
    scratchL.assign ((size_t) juce::jmax (info.blockSizeSamples, 4096), 0.0f);
    scratchR.assign (scratchL.size(), 0.0f);
    mono.assign (scratchL.size(), 0.0f);
    corrLR = corrLL = corrRR = 0.0;
}

void MeterTapPlugin::deinitialise() {}

float MeterTapPlugin::getAndResetPeak (int channel)
{
    auto v = peak[juce::jlimit (0, 1, channel)].exchange (0.0f);
    return juce::Decibels::gainToDecibels (v, -100.0f);
}

void MeterTapPlugin::applyToBuffer (const te::PluginRenderContext& fc)
{
    if (fc.destBuffer == nullptr || fc.bufferNumSamples <= 0)
        return;

    auto& buffer = *fc.destBuffer;
    const int numChans = buffer.getNumChannels();
    const int n = juce::jmin (fc.bufferNumSamples, (int) scratchL.size());

    if (numChans == 0 || n <= 0)
        return;

    // El fader del master va despues: se compensa su ganancia para medir lo que sale
    float masterGain = 1.0f;

    if (auto mv = edit.getMasterVolumePlugin())
        masterGain = juce::Decibels::decibelsToGain (mv->getVolumeDb());

    const float* inL = buffer.getReadPointer (0, fc.bufferStartSample);
    const float* inR = buffer.getReadPointer (juce::jmin (1, numChans - 1), fc.bufferStartSample);

    float pk[2] { 0.0f, 0.0f };
    double lr = 0.0, ll = 0.0, rr = 0.0;

    for (int i = 0; i < n; ++i)
    {
        const float l = inL[i] * masterGain;
        const float r = inR[i] * masterGain;
        scratchL[(size_t) i] = l;
        scratchR[(size_t) i] = r;
        mono[(size_t) i] = 0.5f * (l + r);
        pk[0] = juce::jmax (pk[0], std::abs (l));
        pk[1] = juce::jmax (pk[1], std::abs (r));
        lr += (double) l * r;
        ll += (double) l * l;
        rr += (double) r * r;
    }

    for (int c = 0; c < 2; ++c)
    {
        auto prev = peak[c].load();

        while (pk[c] > prev && ! peak[c].compare_exchange_weak (prev, pk[c])) {}
    }

    // Correlacion con integracion de unos 300 ms
    const double coeff = std::exp (-(double) n / (0.3 * sampleRate.load()));
    corrLR = corrLR * coeff + lr;
    corrLL = corrLL * coeff + ll;
    corrRR = corrRR * coeff + rr;
    const double denom = std::sqrt (corrLL * corrRR);
    correlation = denom > 1.0e-9 ? (float) juce::jlimit (-1.0, 1.0, corrLR / denom) : 1.0f;

    const float* chans[2] { scratchL.data(), scratchR.data() };
    detector.process (chans[0], chans[1], n, sampleRate.load());
    loudness.process (chans, 2, n);
    spectrumFifo.push (mono.data(), n);
}

} // namespace txs
