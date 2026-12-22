#include "ClockLink.h"

namespace txs
{

//==============================================================================
void CardClock::prepare (double rate)
{
    nominal = rate;
    perSample = 1.0 / rate;
    position = 0;
    elapsed = 0;
    started = false;
    ++epoch;
    publish();
}

void CardClock::tick (double now, int n)
{
    // Entre una llamada y la siguiente pasa lo que duran las muestras que trae
    const double expected = n / nominal;
    const double predicted = time + n * perSample;
    const double error = now - predicted;

    // Primera llamada, o la tarjeta se ha parado o va muy atrasada: se empieza otra vez
    if (! started || std::abs (error) > juce::jmax (0.060, 5.0 * expected))
    {
        if (started) ++epoch;
        started = true;
        elapsed = 0;
        time = now;
        perSample = 1.0 / nominal;
    }
    else
    {
        // Lazo rapido al arrancar y muy lento despues: asi el temblor no llega al audio
        const double bandwidth = juce::jmax (0.008, 1.5 / (1.0 + elapsed * 3.0));
        const double w = juce::MathConstants<double>::twoPi * bandwidth * expected;
        time = predicted + std::sqrt (2.0) * w * error;
        perSample = juce::jlimit (0.995 / nominal, 1.005 / nominal, perSample + w * w * error / n);
        elapsed += expected;
    }

    position += n;
    publish();
}

void CardClock::publish()
{
    seq.fetch_add (1, std::memory_order_acq_rel);
    aTime.store (time, std::memory_order_release);
    aPosition.store (position, std::memory_order_release);
    aRate.store (1.0 / perSample, std::memory_order_release);
    aSeconds.store (started ? elapsed : -1.0, std::memory_order_release);
    aEpoch.store (epoch, std::memory_order_release);
    seq.fetch_add (1, std::memory_order_release);
}

CardClock::Reading CardClock::read() const
{
    Reading r;

    for (;;)
    {
        const auto before = seq.load (std::memory_order_acquire);
        r.time = aTime.load (std::memory_order_acquire);
        r.position = aPosition.load (std::memory_order_acquire);
        r.rate = aRate.load (std::memory_order_acquire);
        r.seconds = aSeconds.load (std::memory_order_acquire);
        r.epoch = aEpoch.load (std::memory_order_acquire);

        if ((before & 1) == 0 && seq.load (std::memory_order_acquire) == before)
            return r;
    }
}

//==============================================================================
const std::vector<float>& ClockLink::table()
{
    static const auto t = []
    {
        std::vector<float> v ((size_t) ((phases + 1) * taps));
        const double cutoff = 0.92, beta = 9.0;
        auto bessel = [] (double x) { double s = 1, k = 1; for (int i = 1; i < 40; ++i) { k *= (x / 2 / i) * (x / 2 / i); s += k; } return s; };

        for (int p = 0; p <= phases; ++p)
        {
            double sum = 0;

            for (int i = 0; i < taps; ++i)
            {
                const double x = (i - (taps / 2 - 1)) - p / (double) phases;
                const double a = juce::MathConstants<double>::pi * x * cutoff;
                const double u = x / (taps / 2);
                const double h = (std::abs (x) < 1e-9 ? 1.0 : std::sin (a) / a) * (std::abs (u) < 1.0 ? bessel (beta * std::sqrt (1.0 - u * u)) : 0.0);
                v[(size_t) (p * taps + i)] = (float) h;
                sum += h;
            }

            for (int i = 0; i < taps; ++i)
                v[(size_t) (p * taps + i)] = (float) (v[(size_t) (p * taps + i)] / sum);
        }

        return v;
    }();

    return t;
}

double ClockLink::minimumDelay (double rate, int writerBlock, int readerBlock)
{
    return writerBlock + readerBlock + taps / 2 + 2 + rate * 0.002;        // 2 ms de margen para llamadas tardias
}

void ClockLink::prepare (int numChannels, double rate, int writerBlock, int readerBlock, double d)
{
    table();
    sampleRate = rate;
    readerBlockSize = readerBlock;
    delay = juce::jmax (d, minimumDelay (rate, writerBlock, readerBlock));
    const int size = juce::nextPowerOfTwo ((int) delay + 4 * (writerBlock + readerBlock) + (int) (rate * 0.1));
    mask = size - 1;
    ring.assign ((size_t) numChannels, std::vector<float> ((size_t) size, 0.0f));
    written = 0;
    dropouts = 0;
    running = false;
    gain = 0;
    gainStep = (float) (1.0 / (rate * 0.01));
    shownRatio = 1.0;
    locked = false;
}

void ClockLink::write (const float* const* data, int numChannels, int n)
{
    const auto w = written.load (std::memory_order_relaxed);

    for (size_t c = 0; c < ring.size(); ++c)
        for (int i = 0; i < n; ++i)
            ring[c][(size_t) ((w + i) & mask)] = (int) c < numChannels && data[c] != nullptr ? data[c][i] : 0.0f;

    written.store (w + n, std::memory_order_release);
}

void ClockLink::read (float* const* data, int numChannels, int n, const CardClock& writer, const CardClock& reader)
{
    const auto w = writer.read(), r = reader.read();
    const double start = w.positionAt (r.time) - delay;
    const double step = w.rate / r.rate;
    const auto available = written.load (std::memory_order_acquire);

    auto silence = [&] { for (int c = 0; c < numChannels; ++c) if (data[c] != nullptr) juce::FloatVectorOperations::clear (data[c], n); };

    // Los dos relojes necesitan unas decimas para asentarse
    const bool ready = w.seconds > 0.25 && r.seconds > 0.25;

    if (running && (! ready || w.epoch != writerEpoch || r.epoch != readerEpoch || std::abs (start - readPosition) > 0.004 * sampleRate))
    {
        running = false;
        dropouts.fetch_add (1, std::memory_order_relaxed);
    }

    const bool starting = ! running;

    if (starting)
    {
        locked = false;

        if (! ready || start < taps)
            return silence();

        readPosition = start;
        writerEpoch = w.epoch;
        readerEpoch = r.epoch;
        running = true;
        gain = 0;
    }

    // Corrige poco a poco lo que se aparta de la posicion ideal (tarda unos 20 bloques)
    const double ratio = juce::jlimit (0.99, 1.01, step + 0.05 * (start - readPosition) / n);
    const auto first = (std::int64_t) std::floor (readPosition) - (taps / 2 - 1);
    const auto last = (std::int64_t) std::floor (readPosition + ratio * n) + taps / 2 + 1;

    if (last > available || available - first > (std::int64_t) mask - 2 * readerBlockSize)
    {
        // La otra tarjeta no ha llegado a tiempo (o el lector se quedo atras): hueco y a enganchar de nuevo
        running = false;
        locked = false;
        if (! starting) dropouts.fetch_add (1, std::memory_order_relaxed);        // una parada larga cuenta como un corte
        return silence();
    }

    const auto& t = table();
    const int channels = juce::jmin (numChannels, (int) ring.size());
    float h[taps];

    for (int i = 0; i < n; ++i)
    {
        const double pos = readPosition + ratio * i;
        const auto whole = (std::int64_t) std::floor (pos);
        const double f = (pos - (double) whole) * phases;
        const int p = juce::jmin (phases - 1, (int) f);
        const float frac = (float) (f - p);
        const float* a = t.data() + p * taps;
        const float* b = a + taps;

        for (int k = 0; k < taps; ++k)
            h[k] = a[k] + frac * (b[k] - a[k]);

        gain = juce::jmin (1.0f, gain + gainStep);
        const auto base = whole - (taps / 2 - 1);

        for (int c = 0; c < channels; ++c)
        {
            if (data[c] == nullptr) continue;
            const float* x = ring[(size_t) c].data();
            float s = 0;

            for (int k = 0; k < taps; ++k)
                s += h[k] * x[(size_t) ((base + k) & mask)];

            data[c][i] = s * gain;
        }
    }

    for (int c = channels; c < numChannels; ++c)
        if (data[c] != nullptr)
            juce::FloatVectorOperations::clear (data[c], n);

    readPosition += ratio * n;
    shownRatio.store (step, std::memory_order_relaxed);
    locked = true;
}

//==============================================================================
namespace DelayProbe
{
std::vector<float> signal (double rate)
{
    std::vector<float> s ((size_t) (rate * 0.1));
    const double f0 = 300.0, f1 = 8000.0, len = s.size() / rate;

    for (size_t i = 0; i < s.size(); ++i)
    {
        const double t = i / rate;
        const double phase = juce::MathConstants<double>::twoPi * (f0 * t + (f1 - f0) * t * t / (2 * len));
        const double edge = juce::jmin (1.0, juce::jmin (t, len - t) / 0.01);
        s[i] = (float) (0.25 * edge * std::sin (phase));
    }

    return s;
}

Result find (const std::vector<float>& sent, const std::vector<float>& rec)
{
    Result best;
    const int n = (int) sent.size(), lags = (int) rec.size() - n;
    if (n == 0 || lags < 3) return best;

    double es = 0, er = 0;
    for (float v : sent) es += (double) v * v;
    for (int i = 0; i < n; ++i) er += (double) rec[(size_t) i] * rec[(size_t) i];

    std::vector<float> corr ((size_t) lags), norm ((size_t) lags);
    int peak = 0;

    for (int lag = 0; lag < lags; ++lag)
    {
        const float* r = rec.data() + lag;
        float s = 0;
        for (int i = 0; i < n; ++i) s += sent[(size_t) i] * r[i];
        corr[(size_t) lag] = std::abs (s);                                           // el cable puede invertir la fase
        norm[(size_t) lag] = (float) (std::abs (s) / std::sqrt (es * juce::jmax (er, 1.0e-9)));
        if (corr[(size_t) lag] > corr[(size_t) peak]) peak = lag;
        er += (double) r[n] * r[n] - (double) r[0] * r[0];
    }

    best.quality = norm[(size_t) peak];
    best.level = (float) (corr[(size_t) peak] / es);                                 // ganancia del cable: 1 = igual que salio
    best.samples = peak;

    if (peak > 0 && peak < lags - 1)
    {
        const double a = corr[(size_t) peak - 1], b = corr[(size_t) peak], c = corr[(size_t) peak + 1];
        if (const double d = a - 2 * b + c; std::abs (d) > 1e-12) best.samples += 0.5 * (a - c) / d;
    }

    best.found = best.quality > 0.5f && best.level > 0.003f;                          // -50 dB: la entrada esta cerrada o es otro ruido
    return best;
}
} // namespace DelayProbe

} // namespace txs
