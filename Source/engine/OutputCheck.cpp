#include "OutputCheck.h"
#include "Monitor.h"
#include "Routing.h"
#include "TrackHelpers.h"

namespace txs
{
namespace
{
juce::String T (const char* s)      { return juce::String::fromUTF8 (s); }
float db (double g)                 { return (float) juce::Decibels::gainToDecibels (g, -200.0); }
juce::String shown (float v)        { return v <= -140.0f ? T ("silencio") : juce::String (v, 1) + " dB"; }
juce::SpinLock runningLock;

/** Muestras que va la salida por detras de la mezcla, mirando donde mas suena. */
int findDelay (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b, int num, int most)
{
    constexpr int window = 4096;
    if (num < window + most) return 0;
    int at = 0;
    float loud = -1.0f;
    for (int i = 0; i + window + most <= num; i += window)
        if (const float m = a.getRMSLevel (0, i, window) + a.getRMSLevel (1, i, window); m > loud) { loud = m; at = i; }
    if (loud <= 0.0f) return 0;

    int best = 0;
    double least = std::numeric_limits<double>::max();
    for (int d = 0; d < most; ++d)
    {
        double s = 0.0;
        for (int c = 0; c < 2 && s < least; ++c)
        {
            auto *x = a.getReadPointer (c, at), *y = b.getReadPointer (c, at + d);
            for (int i = 0; i < window; ++i) { const double e = x[i] - y[i]; s += e * e; }
        }
        if (s < least) { least = s; best = d; }
    }
    return best;
}

float difference (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b, int num, int delay)
{
    float worst = 0.0f;
    for (int c = 0; c < 2; ++c)
        for (int i = 0; i + delay < num; ++i) worst = juce::jmax (worst, std::abs (a.getSample (c, i) - b.getSample (c, i + delay)));
    return worst;
}
} // namespace

/** Va al final de todo lo que saca la sesion, antes de entregarlo a la tarjeta. */
struct OutputCheck::Tap final : juce::AudioProcessor
{
    const juce::String getName() const override                         { return "TxSound"; }
    void prepareToPlay (double, int) override                           {}
    void releaseResources() override                                    {}
    double getTailLengthSeconds() const override                        { return 0.0; }
    bool acceptsMidi() const override                                   { return false; }
    bool producesMidi() const override                                  { return false; }
    juce::AudioProcessorEditor* createEditor() override                 { return nullptr; }
    bool hasEditor() const override                                     { return false; }
    int getNumPrograms() override                                       { return 1; }
    int getCurrentProgram() override                                    { return 0; }
    void setCurrentProgram (int) override                               {}
    const juce::String getProgramName (int) override                    { return {}; }
    void changeProgramName (int, const juce::String&) override          {}
    void getStateInformation (juce::MemoryBlock&) override              {}
    void setStateInformation (const void*, int) override                {}

    void processBlock (juce::AudioBuffer<float>& out, juce::MidiBuffer&) override
    {
        const juce::SpinLock::ScopedTryLockType l (runningLock);
        if (! l.isLocked()) return;
        auto* o = running.load();
        if (o == nullptr) return;
        const juce::SpinLock::ScopedTryLockType own (o->lock);
        const int n = out.getNumSamples(), had = std::exchange (o->blockUsed, 0), at = o->captured;
        if (! own.isLocked() || at >= o->wanted) return;

        for (int c = 0; c < juce::jmin (out.getNumChannels(), (int) o->peaks.size()); ++c)
            if (auto* p = out.getReadPointer (c))
            {
                float top = o->peaks[(size_t) c];
                double sum = 0.0;
                bool bad = false;
                for (int i = 0; i < n; ++i) { bad = bad || ! std::isfinite (p[i]); top = juce::jmax (top, std::abs (p[i])); sum += (double) p[i] * p[i]; }
                if (bad) o->broken[(size_t) c] = 1;
                else { o->peaks[(size_t) c] = top; o->powers[(size_t) c] += sum; }
            }

        if (extraForTests != 0.0f && out.getNumChannels() > 0) juce::FloatVectorOperations::add (out.getWritePointer (0), extraForTests, n);
        const int num = juce::jmin (n, o->wanted - at);
        auto keep = [&] (juce::AudioBuffer<float>& to, int c, int from)
        {
            if (to.getNumSamples() == 0) return;
            if (juce::isPositiveAndBelow (from, out.getNumChannels()) && out.getReadPointer (from) != nullptr) to.copyFrom (c, at, out.getReadPointer (from), num);
            else to.clear (c, at, num);
        };
        keep (o->main, 0, o->mainLeft);
        keep (o->main, 1, o->mainRight);
        keep (o->room, 0, o->roomLeft);
        keep (o->room, 1, o->roomRight);
        for (int c = 0; c < 2; ++c)
        {
            o->master.clear (c, at, num);
            if (had > 0) o->master.copyFrom (c, at, o->block, c, 0, juce::jmin (num, had));
        }
        o->captured = at + num;
    }
};

void OutputCheck::install()
{
    static te::LevelMeasurer clean;         // sin clientes no hace nada
    te::txsMasterClean = &clean;
}

OutputCheck::OutputCheck (te::Edit& e, double seconds) : edit (e), engine (e.engine)
{
    auto& dm = e.engine.getDeviceManager();
    rate = dm.getSampleRate() > 0.0 ? dm.getSampleRate() : 48000.0;
    wanted = (int) (seconds * rate);
    int num = 2;
    if (auto* d = dm.deviceManager.getCurrentAudioDevice()) num = juce::jmax (num, d->getOutputChannelNames().size());
    if (auto* w = dm.getDefaultWaveOutDevice(); w != nullptr && ! w->getChannels().empty())
    {
        mainLeft = w->getChannels().front().indexInDevice;
        mainRight = w->getChannels().back().indexInDevice;
    }
    if (auto* w = Monitor::getOutput (e.engine); w != nullptr && ! w->getChannels().empty())
    {
        roomLeft = w->getChannels().front().indexInDevice;
        roomRight = w->getChannels().back().indexInDevice;
    }
    if (roomLeft == mainLeft) roomLeft = roomRight = -1;

    master.setSize (2, wanted);
    main.setSize (2, wanted);
    if (roomLeft >= 0) room.setSize (2, wanted);
    block.setSize (2, 8192);
    for (auto* b : { &master, &main, &room, &block }) b->clear();
    peaks.assign ((size_t) num, 0.0f);
    powers.assign ((size_t) num, 0.0);
    broken.assign ((size_t) num, 0);

    // La mezcla, limpia: detras del master y antes de repartirla entre las salidas
    client.txsTap = [this] (const juce::AudioBuffer<float>& b, int start, int n)
    {
        const juce::SpinLock::ScopedTryLockType l (lock);
        if (! l.isLocked() || b.getNumChannels() == 0) return;
        n = juce::jmin (n, block.getNumSamples() - blockUsed);
        if (n <= 0) return;
        for (int c = 0; c < 2; ++c) block.copyFrom (c, blockUsed, b, juce::jmin (c, b.getNumChannels() - 1), start, n);
        blockUsed += n;
    };
    if (te::txsMasterClean != nullptr) te::txsMasterClean->addClient (client);
    { const juce::SpinLock::ScopedLockType l (runningLock); running = this; }
    dm.setGlobalOutputAudioProcessor (std::make_unique<Tap>());
}

void OutputCheck::detach()
{
    {
        const juce::SpinLock::ScopedLockType l (runningLock);
        if (running != this) return;
        running = nullptr;
    }
    engine.getDeviceManager().setGlobalOutputAudioProcessor (nullptr);
    if (te::txsMasterClean != nullptr) te::txsMasterClean->removeClient (client);
}

OutputCheck::~OutputCheck()     { detach(); }

void OutputCheck::heard (Source s, const float* const* out, int numOut, int num) noexcept
{
    if (running.load (std::memory_order_relaxed) == nullptr) return;
    const juce::SpinLock::ScopedTryLockType l (runningLock);
    if (! l.isLocked()) return;
    if (auto* o = running.load())
        for (int c = 0; c < numOut; ++c)
            if (out[c] != nullptr)
            {
                const auto r = juce::FloatVectorOperations::findMinAndMax (out[c], num);
                o->extras[s] = juce::jmax (o->extras[s].load(), -r.getStart(), r.getEnd());
            }
}

OutputCheck::Report OutputCheck::finish()
{
    detach();
    Report r;
    auto& dm = edit.engine.getDeviceManager();
    auto* device = dm.deviceManager.getCurrentAudioDevice();
    const auto names = device != nullptr ? device->getOutputChannelNames() : juce::StringArray();
    const int num = captured;
    const bool separate = roomLeft >= 0;
    auto pairName = [&] (int l, int rr) { return juce::String (l + 1) + (rr != l ? "-" + juce::String (rr + 1) : juce::String()); };

    for (size_t c = 0; c < peaks.size(); ++c)
        r.channels.push_back ({ names[(int) c].isNotEmpty() ? names[(int) c] : T ("Salida ") + juce::String ((int) c + 1), db (peaks[c]), db (num > 0 ? std::sqrt (powers[c] / num) : 0.0), broken[c] != 0 });
    for (int s = 0; s < numSources; ++s) r.extraDb[s] = db (extras[s]);
    if (num > 0) r.masterDb = db (master.getMagnitude (0, num));

    const auto controls = Monitor::get();
    auto* m = Monitor::of (edit);
    bool inserts = false;
    if (m != nullptr) for (auto* p : TrackHelpers::getInserts (m->getPlugins())) inserts = inserts || p->isEnabled();
    const bool plain = ! inserts && ! controls.mono && ! controls.mute && ! controls.dim && controls.levelDb == 0.0f;
    const bool click = edit.clickTrackEnabled;
    constexpr float same = -90.0f;

    if (num < (int) rate / 2)
        r.verdict.add (T ("No ha llegado sonido bastante: la tarjeta no está en marcha."));
    else if (r.masterDb <= -120.0f)
        r.verdict.add (T ("La mezcla estaba en silencio: ponla a sonar mientras se comprueba."));
    else
    {
        if (separate || (plain && ! click))
        {
            r.compared = true;
            r.delay = findDelay (master, main, num, 8192);
            r.differenceDb = db (difference (master, main, num, r.delay));
            r.verdict.add (r.differenceDb < same ? T ("Por el Master (") + pairName (mainLeft, mainRight) + T (") sale la mezcla exacta.")
                                                 : T ("Por el Master (") + pairName (mainLeft, mainRight) + T (") NO sale solo la mezcla: hay una diferencia de ") + shown (r.differenceDb) + ".");
        }
        else
            r.verdict.add (T ("La mezcla y la escucha salen por el mismo par, con la corrección o el nivel de la escucha: no se pueden comparar."));

        bool own = false;           // «Solo escucha» y las referencias suenan por la escucha y no por el Master
        for (auto* t : te::getAudioTracks (edit))
            if (const auto o = Routing::currentOutput (*t).type; o == Routing::Output::Type::listen || o == Routing::Output::Type::reference) own = true;

        if (separate && plain && ! click && ! own)
        {
            r.roomCompared = true;
            r.roomDifferenceDb = db (difference (master, room, num, findDelay (master, room, num, 8192)));
            r.verdict.add (r.roomDifferenceDb < same ? T ("Por la escucha (") + pairName (roomLeft, roomRight) + T (") sale lo mismo.")
                                                     : T ("Por la escucha (") + pairName (roomLeft, roomRight) + T (") sale algo distinto de la mezcla: ") + shown (r.roomDifferenceDb) + ".");
        }
    }

    juce::StringArray others, bad;
    for (int c = 0; c < (int) r.channels.size(); ++c)
    {
        if (r.channels[(size_t) c].broken) bad.add (juce::String (c + 1));
        if (c != mainLeft && c != mainRight && c != roomLeft && c != roomRight && r.channels[(size_t) c].peakDb > -120.0f) others.add (juce::String (c + 1));
    }
    if (! bad.isEmpty()) r.verdict.add (T ("Hay muestras inválidas en la salida ") + bad.joinIntoString (", ") + T (": un plugin está fallando."));
    if (! others.isEmpty()) r.verdict.add (T ("También sale sonido por: ") + others.joinIntoString (", ") + T (". Son pistas con esa salida puesta."));
    if (r.extraDb[preview] > -120.0f) r.verdict.add (T ("Además sonaba la escucha previa de Medios (") + shown (r.extraDb[preview]) + ").");
    if (r.extraDb[connect] > -120.0f) r.verdict.add (T ("Además sonaba Connect (") + shown (r.extraDb[connect]) + ").");

    if (device != nullptr)
    {
        const auto active = device->getActiveOutputChannels();
        const int last = juce::jmax (mainLeft, mainRight, roomLeft, roomRight);
        juce::StringArray off;
        for (int c = 0; c < last; ++c) if (! active[c]) off.add (juce::String (c + 1));
        if (! off.isEmpty()) r.verdict.add (T ("En la tarjeta están desactivadas las salidas ") + off.joinIntoString (", ") + T (". Actívalas todas: si no, el sonido puede salir por otro par."));
    }
    if (r.compared && r.differenceDb < same && bad.isEmpty()) r.verdict.add (T ("Si aun así se oye algo raro, viene de después de Studio: el mezclador o el controlador de la tarjeta, otro programa o los altavoces."));

    juce::String t;
    t << T ("TxSound Studio: comprobar salidas\n") << juce::Time::getCurrentTime().formatted ("%d/%m/%Y %H:%M:%S") << "\n";
    if (device != nullptr) t << T ("Tarjeta: ") << device->getTypeName() << " / " << device->getName() << ", " << juce::roundToInt (rate) << " Hz, " << device->getCurrentBufferSizeSamples() << T (" muestras\n");
    t << T ("Master: ") << pairName (mainLeft, mainRight) << T (". Escucha: ") << (separate ? pairName (roomLeft, roomRight) : T ("la del Master")) << (inserts ? T (", con plugins") : juce::String())
      << ", " << juce::String (controls.levelDb, 1) << " dB" << (controls.dim ? ", Dim" : "") << (controls.mono ? ", mono" : "") << (controls.mute ? ", mute" : "") << (click ? T (". Claqueta puesta") : juce::String()) << "\n"
      << T ("Segundos: ") << juce::String (num / rate, 1) << T (". Pico de la mezcla: ") << shown (r.masterDb);
    if (r.compared) t << T (". Diferencia: ") << shown (r.differenceDb) << T (" (retraso ") << r.delay << T (" muestras)");
    t << "\n\n" << r.verdict.joinIntoString ("\n") << T ("\n\nSalida: pico / RMS\n");
    for (int c = 0; c < (int) r.channels.size(); ++c)
        t << (c + 1) << "  " << r.channels[(size_t) c].name << ": " << shown (r.channels[(size_t) c].peakDb) << " / " << shown (r.channels[(size_t) c].rmsDb) << "\n";
    r.text = t;
    return r;
}

juce::File OutputCheck::folder()
{
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("TxSound Studio").getChildFile ("Registros");
}

juce::File OutputCheck::save (const Report& r)
{
    folder().createDirectory();
    auto f = folder().getNonexistentChildFile ("salidas-" + juce::Time::getCurrentTime().formatted ("%y%m%d-%H%M%S"), ".txt");
    return f.replaceWithText (r.text) ? f : juce::File();
}
} // namespace txs
