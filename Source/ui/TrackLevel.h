#pragma once

#include "LevelMeter.h"
#include "engine/PanLaw.h"

namespace txs
{

/** Lleva el nivel de una pista a un medidor: el mismo en Mezcla y en la cabecera de Edicion (0.67). Una pista de audio mono, sin
    contar el panorama. El medidor tiene que vivir tanto como esto. */
class TrackLevel
{
public:
    TrackLevel (te::AudioTrack& t, LevelMeter& meter) : track (&t), volume (t.getVolumePlugin())
    {
        meter.numChannels = [this] { return TrackHelpers::isStereo (*track) ? 2 : 1; };

        auto* lm = t.getLevelMeterPlugin();
        if (lm == nullptr) return;
        plugin = lm;

        client.txsTap = [this, mono = PanLaw::metersMono (t) && volume != nullptr] (const juce::AudioBuffer<float>& b, int start, int num)
        {
            const double rate = track->edit.engine.getDeviceManager().getSampleRate();

            if (mono)
            {
                const auto tap = PanLaw::beforePan (*volume);
                if (tap.channel < b.getNumChannels())
                    detector.process (b.getReadPointer (tap.channel, start), nullptr, num, rate, tap.gain);
                return;
            }

            if (b.getNumChannels() > 0)
                detector.process (b.getReadPointer (0, start), b.getNumChannels() > 1 ? b.getReadPointer (1, start) : nullptr, num, rate);
        };
        lm->measurer.addClient (client);

        meter.source = [this] (int ch)
        {
            if (volume == nullptr || ! PanLaw::metersMono (*track))
                return client.getAndClearAudioLevel (ch).dB;

            const auto tap = PanLaw::beforePan (*volume);
            const float sides[] { client.getAndClearAudioLevel (0).dB, client.getAndClearAudioLevel (1).dB };
            return sides[tap.channel] <= -99.0f ? -100.0f : sides[tap.channel] + juce::Decibels::gainToDecibels (tap.gain);
        };
        meter.reading = [this] (int ch) { return detector.get (ch); };
    }

    ~TrackLevel()
    {
        if (auto lm = dynamic_cast<te::LevelMeterPlugin*> (plugin.get()))
            lm->measurer.removeClient (client);
    }

    MeterDetector detector;

private:
    te::AudioTrack::Ptr track;
    te::VolumeAndPanPlugin::Ptr volume;
    te::Plugin::Ptr plugin;
    te::LevelMeasurer::Client client;

    JUCE_DECLARE_NON_COPYABLE (TrackLevel)
};

} // namespace txs
