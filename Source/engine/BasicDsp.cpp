#include "BasicDsp.h"

#include <complex>

namespace txs::basics
{
//==============================================================================
namespace
{
/** Polos por respuesta al impulso y constantes de Vicanek. */
struct Matched
{
    double a1, a2, A0, A1, A2, p0, p1, p2;

    Matched (double w, double damping)
    {
        const double e = std::exp (-damping * w);
        a1 = damping <= 1.0 ? -2.0 * e * std::cos (std::sqrt (1.0 - damping * damping) * w)
                            : -2.0 * e * std::cosh (std::sqrt (damping * damping - 1.0) * w);
        a2 = e * e;
        A0 = (1.0 + a1 + a2) * (1.0 + a1 + a2);
        A1 = (1.0 - a1 + a2) * (1.0 - a1 + a2);
        A2 = -4.0 * a2;
        p1 = std::sin (w * 0.5) * std::sin (w * 0.5);
        p0 = 1.0 - p1;
        p2 = 4.0 * p0 * p1;
    }
};

double omega (double f, double rate)        { return 2.0 * pi * std::clamp (f, 5.0, 0.49 * rate) / rate; }
}

Coeffs Coeffs::bell (double f, double db, double q, double rate)
{
    if (std::abs (db) < 0.005)
        return {};

    const double g = std::pow (10.0, db / 20.0);
    const Matched m (omega (f, rate), 0.5 / (q * std::sqrt (g)));       // con esa anchura, subir y bajar son curvas espejo
    const double r1 = (m.A0 * m.p0 + m.A1 * m.p1 + m.A2 * m.p2) * g * g;
    const double r2 = (-m.A0 + m.A1 + 4.0 * (m.p0 - m.p1) * m.A2) * g * g;
    const double b0 = m.A0, b2 = (r1 - r2 * m.p1 - b0) / (4.0 * m.p1 * m.p1), b1 = std::max (0.0, r2 + b0 + 4.0 * (m.p1 - m.p0) * b2);
    const double w = 0.5 * (std::sqrt (b0) + std::sqrt (b1));
    Coeffs c;
    c.a1 = m.a1;
    c.a2 = m.a2;
    c.b0 = 0.5 * (w + std::sqrt (std::max (0.0, w * w + b2)));
    c.b1 = 0.5 * (std::sqrt (b0) - std::sqrt (b1));
    c.b2 = -b2 / (4.0 * c.b0);
    return c;
}

Coeffs Coeffs::lowPass (double f, double q, double rate)
{
    const Matched m (omega (f, rate), 0.5 / q);
    const double r1 = (m.A0 * m.p0 + m.A1 * m.p1 + m.A2 * m.p2) * q * q;
    const double b0 = m.A0, b1 = std::max (0.0, (r1 - b0 * m.p0) / m.p1);
    Coeffs c;
    c.a1 = m.a1;
    c.a2 = m.a2;
    c.b0 = 0.5 * (std::sqrt (b0) + std::sqrt (b1));
    c.b1 = std::sqrt (b0) - c.b0;
    c.b2 = 0;
    return c;
}

Coeffs Coeffs::highPass (double f, double q, double rate)
{
    const Matched m (omega (f, rate), 0.5 / q);
    Coeffs c;
    c.a1 = m.a1;
    c.a2 = m.a2;
    c.b0 = q * std::sqrt (std::max (0.0, m.A0 * m.p0 + m.A1 * m.p1 + m.A2 * m.p2)) / (4.0 * m.p1);
    c.b1 = -2.0 * c.b0;
    c.b2 = c.b0;
    return c;
}

static Coeffs shelf (double f, double db, double rate, bool high)
{
    if (std::abs (db) < 0.005)
        return {};

    const double A = std::pow (10.0, db / 40.0), w = omega (f, rate), co = std::cos (w) * (high ? -1.0 : 1.0);
    const double alpha = std::sin (w) * 0.5 * std::sqrt (2.0), s = 2.0 * std::sqrt (A) * alpha;
    const double sign = high ? -1.0 : 1.0;
    const double a0 = (A + 1) + (A - 1) * co + s;
    Coeffs c;
    c.b0 = A * ((A + 1) - (A - 1) * co + s) / a0;
    c.b1 = sign * 2 * A * ((A - 1) - (A + 1) * co) / a0;
    c.b2 = A * ((A + 1) - (A - 1) * co - s) / a0;
    c.a1 = sign * -2 * ((A - 1) + (A + 1) * co) / a0;
    c.a2 = ((A + 1) + (A - 1) * co - s) / a0;
    return c;
}

Coeffs Coeffs::lowShelf (double f, double db, double rate)      { return shelf (f, db, rate, false); }
Coeffs Coeffs::highShelf (double f, double db, double rate)     { return shelf (f, db, rate, true); }

double Coeffs::magnitude (double f, double rate) const
{
    const auto z = std::polar (1.0, -2.0 * pi * f / rate);
    return std::abs ((b0 + z * (b1 + z * b2)) / (1.0 + z * (a1 + z * a2)));
}

//==============================================================================
Eq::Filters Eq::all (const Settings& s, double rate, std::array<bool, numFilters>& used)
{
    Filters f;
    used.fill (false);
    const bool low = s.lowCut > 20.5f, high = s.highCut < 19900.0f;

    if (low)
    {
        const bool steep = s.lowCutSlope > 0.5f;
        f[0] = Coeffs::highPass (s.lowCut, steep ? 0.5411961 : 0.7071068, rate);
        used[0] = true;
        if (steep) { f[1] = Coeffs::highPass (s.lowCut, 1.3065630, rate); used[1] = true; }
    }

    if (high)
    {
        const bool steep = s.highCutSlope > 0.5f;
        f[2] = Coeffs::lowPass (s.highCut, steep ? 0.5411961 : 0.7071068, rate);
        used[2] = true;
        if (steep) { f[3] = Coeffs::lowPass (s.highCut, 1.3065630, rate); used[3] = true; }
    }

    for (size_t i = 0; i < 3; ++i)
        if (std::abs (s.gain[i]) >= 0.005f) { f[4 + i] = Coeffs::bell (s.freq[i], s.gain[i], s.q[i], rate); used[4 + i] = true; }

    if (std::abs (s.lowGain) >= 0.005f)  { f[7] = Coeffs::lowShelf (s.lowFreq, s.lowGain, rate); used[7] = true; }
    if (std::abs (s.highGain) >= 0.005f) { f[8] = Coeffs::highShelf (s.highFreq, s.highGain, rate); used[8] = true; }
    return f;
}

int Eq::design (const Settings& s, double rate, Filters& out)
{
    std::array<bool, numFilters> used;
    const auto f = all (s, rate, used);
    int n = 0;
    for (size_t i = 0; i < numFilters; ++i) if (used[i]) out[(size_t) n++] = f[i];
    return n;
}

double Eq::response (const Settings& s, double freq, double rate)
{
    Filters f;
    const int n = design (s, rate, f);
    double g = 1.0;
    for (int i = 0; i < n; ++i) g *= f[(size_t) i].magnitude (freq, rate);
    return g;
}

void Eq::prepare (double rate)
{
    sampleRate = rate;
    for (auto& s : smooth) s.prepare (rate, 15.0);
    out.prepare (rate);
    reset();
}

void Eq::reset()
{
    for (auto& c : state) for (auto& b : c) b.reset();
    first = true;
}

void Eq::process (float* const* ch, int channels, int n, const Settings& s)
{
    // Las frecuencias se suavizan en octavas
    const float targets[] { std::log2 (s.lowCut), std::log2 (s.lowFreq), s.lowGain, std::log2 (s.freq[0]), s.gain[0], std::log2 (s.q[0]), std::log2 (s.freq[1]), s.gain[1],
                            std::log2 (s.q[1]), std::log2 (s.freq[2]), s.gain[2], std::log2 (s.q[2]), std::log2 (s.highFreq), s.highGain, std::log2 (s.highCut) };
    for (size_t i = 0; i < std::size (targets); ++i) smooth[i].set (targets[i], first);
    out.set (toGain (s.output), first);
    first = false;

    for (int at = 0; at < n;)
    {
        const int num = std::min (32, n - at);
        for (auto& x : smooth) x.skip (num);
        Settings v = s;
        auto oct = [this] (size_t i) { return std::exp2 (smooth[i].value); };
        v.lowCut = oct (0); v.lowFreq = oct (1); v.lowGain = smooth[2].value;
        for (size_t b = 0; b < 3; ++b) { v.freq[b] = oct (3 + 3 * b); v.gain[b] = smooth[4 + 3 * b].value; v.q[b] = oct (5 + 3 * b); }
        v.highFreq = oct (12); v.highGain = smooth[13].value; v.highCut = oct (14);
        std::array<bool, numFilters> used;
        const auto f = all (v, sampleRate, used);

        for (size_t i = 0; i < numFilters; ++i)
        {
            if (used[i] && ! wasUsed[i])
                for (auto& c : state) c[i].reset();

            wasUsed[i] = used[i];

            if (used[i])
                for (int c = 0; c < channels; ++c)
                    for (int k = at; k < at + num; ++k)
                        ch[c][k] = state[(size_t) c][i].process (ch[c][k], f[i]);
        }

        for (int k = at; k < at + num; ++k)
        {
            const float g = out.next();
            for (int c = 0; c < channels; ++c) ch[c][k] *= g;
        }

        at += num;
    }
}

//==============================================================================
void Compressor::prepare (double rate)
{
    sampleRate = rate;
    makeup.prepare (rate);
    mix.prepare (rate);
    makeup.set (1.0f, true);
    mix.set (1.0f, true);
    reset();
}

void Compressor::reset()
{
    gr = hold = 0.0f;
    for (auto& f : keyFilter) f.reset();
}

float Compressor::curve (float x, const Settings& s)
{
    const float over = x - s.threshold, slope = 1.0f / std::max (1.0f, s.ratio) - 1.0f, half = 0.5f * s.knee;

    if (over <= -half)
        return x;

    if (over < half)
        return x + slope * (over + half) * (over + half) / (2.0f * s.knee);

    return x + slope * over;
}

/** Devuelve la mitad de lo que se quitaria a una senal a 0 dBFS: a oido, deja el volumen parecido. */
float Compressor::automaticMakeup (const Settings& s)       { return s.automatic ? -0.5f * curve (0.0f, s) : 0.0f; }

float Compressor::process (float* const* ch, int channels, int n, const float* const* key, int keyChannels, const Settings& s)
{
    const float attack = 1.0f - (float) std::exp (-1.0 / (0.001 * std::max (0.05f, s.attack) * sampleRate));
    const float release = 1.0f - (float) std::exp (-1.0 / (0.001 * std::max (1.0f, s.release) * sampleRate));
    const float fall = (float) std::exp (-1.0 / (0.005 * sampleRate));     // el pico aguanta 5 ms: los graves no hacen temblar la ganancia
    const bool filter = s.keyLowCut > 20.5f;
    const auto hp = filter ? Coeffs::highPass (s.keyLowCut, 0.7071068, sampleRate) : Coeffs();
    const float* const* side = key != nullptr && keyChannels > 0 ? key : ch;
    const int sides = std::min (2, key != nullptr && keyChannels > 0 ? keyChannels : channels);
    makeup.set (toGain (s.makeup + automaticMakeup (s)));
    mix.set (s.mix * 0.01f);
    float most = 0.0f;
    inputPeak = 0.0f;

    for (int i = 0; i < n; ++i)
    {
        float level = 0.0f;

        for (int c = 0; c < sides; ++c)
        {
            const float x = side[c][i];
            level = std::max (level, std::abs (filter ? keyFilter[(size_t) c].process (x, hp) : x));
        }

        hold = std::max (level, hold * fall);
        inputPeak = std::max (inputPeak, hold);
        const float in = toDb (hold), wanted = in - curve (in, s);
        gr += (wanted - gr) * (wanted > gr ? attack : release);
        most = std::max (most, gr);
        const float m = mix.next(), g = (1.0f - m) + m * toGain (-gr) * makeup.next();

        for (int c = 0; c < channels; ++c)
            ch[c][i] *= g;
    }

    return most;
}

//==============================================================================
void DynamicEq::prepare (double rate)
{
    sampleRate = rate;
    out.prepare (rate);
    reset();
}

void DynamicEq::reset()
{
    gain.fill (0.0f);
    level.fill (-100.0f);
    hold.fill (0.0f);
    for (auto* set : { &detector, &second, &bell }) for (auto& c : *set) for (auto& b : c) b.reset();
    left = 0;
    first = true;
}

StateFilter::Shape StateFilter::bell (double f, double db, double q, double rate)
{
    const double A = std::pow (10.0, db / 40.0), g = std::tan (pi * std::min (f, 0.45 * rate) / rate), k = 1.0 / (q * A), a1 = 1.0 / (1.0 + g * (g + k));
    return { (float) a1, (float) (g * a1), (float) (g * g * a1), (float) (k * (A * A - 1.0)) };
}

StateFilter::Shape StateFilter::bandPass (double f, double q, double rate)
{
    const double g = std::tan (pi * std::min (f, 0.45 * rate) / rate), k = 1.0 / q, a1 = 1.0 / (1.0 + g * (g + k));
    return { (float) a1, (float) (g * a1), (float) (g * g * a1), (float) k };
}

/** Entra poco a poco: con 12 dB por encima del umbral ya hace todo lo que se le ha pedido. */
float DynamicEq::gainFor (float levelDb, float threshold, float amount)
{
    const float x = std::min (1.0f, std::max (0.0f, (levelDb - threshold) / 12.0f));
    return amount * x * (2.0f - x);
}

void DynamicEq::process (float* const* ch, int channels, int n, const float* const* key, int keyChannels, const Settings& s)
{
    const bool keyed = key != nullptr && keyChannels > 0;
    const float* const* side = keyed ? key : ch;
    const int sides = std::min (2, keyed ? keyChannels : channels);
    const float fall = (float) std::exp (-1.0 / (0.010 * sampleRate));
    const float attack = 1.0f - (float) std::exp (-(double) step / (0.001 * std::max (0.5f, s.attack) * sampleRate));
    const float release = 1.0f - (float) std::exp (-(double) step / (0.001 * std::max (5.0f, s.release) * sampleRate));
    const float glide = first ? 1.0f : 1.0f - (float) std::exp (-(double) step / (0.015 * sampleRate));
    out.set (toGain (s.output), first);
    first = false;

    for (int i = 0; i < n; ++i)
    {
        if (left-- <= 0)
        {
            left = step - 1;

            for (size_t b = 0; b < (size_t) bands; ++b)
            {
                level[b] = toDb (hold[b]);
                const float wanted = gainFor (level[b], s.threshold[b], s.amount[b]);
                gain[b] += (wanted - gain[b]) * (std::abs (wanted) > std::abs (gain[b]) ? attack : release);
                octave[b] += (std::log2 (s.freq[b]) - octave[b]) * glide;
                width[b] += (s.q[b] - width[b]) * glide;
                const double f = std::exp2 (octave[b]);
                const bool now = std::abs (gain[b]) >= 0.005f;
                if (now) shape[b] = StateFilter::bell (f, gain[b], width[b], sampleRate);
                else if (active[b]) for (auto& c : bell) c[b].reset();
                active[b] = now;
                pass[b] = StateFilter::bandPass (f, width[b], sampleRate);
            }
        }

        float heard[2] { 0.0f, 0.0f };

        for (size_t b = 0; b < (size_t) bands; ++b)
        {
            float most = 0.0f;

            for (int c = 0; c < sides; ++c)
            {
                const float y = second[(size_t) c][b].middle (detector[(size_t) c][b].middle (side[c][i], pass[b]), pass[b]);       // dos veces: 12 dB por octava a cada lado
                most = std::max (most, std::abs (y));
                if (std::abs (s.amount[b]) >= 0.05f) heard[c] += y;
            }

            hold[b] = std::max (most, hold[b] * fall);
        }

        const float g = out.next();

        for (int c = 0; c < channels; ++c)
        {
            float x = ch[c][i];
            for (size_t b = 0; b < (size_t) bands; ++b) if (active[b]) x += bell[(size_t) c][b].middle (x, shape[b]);
            ch[c][i] = (s.listen ? heard[std::min (c, sides - 1)] : x) * g;
        }
    }
}

//==============================================================================
void Ducker::prepare (double rate)      { sampleRate = rate; reset(); }

void Ducker::reset()
{
    gr = follow = held = 0.0f;
    waiting = 0;
    keyLevel = -100.0f;
    for (auto& f : filter) f.reset();
}

float Ducker::target (float levelDb, const Settings& s)            // de no bajar nada a bajarlo todo, en 6 dB
{
    return s.amount * std::min (1.0f, std::max (0.0f, (levelDb - s.threshold) / 6.0f + 0.5f));
}

float Ducker::process (float* const* ch, int channels, int n, const float* const* key, int keyChannels, const Settings& s)
{
    const auto k = [this] (float ms) { return 1.0f - (float) std::exp (-1.0 / (0.001 * std::max (1.0f, ms) * sampleRate)); };
    const float attack = k (s.attack / 3.0f), release = k (s.release / 3.0f), rise = k (2.0f), fall = k (40.0f);    // en ese tiempo hace el 95 %
    const bool cut = s.keyLowCut > 20.5f;
    const auto hp = cut ? Coeffs::highPass (s.keyLowCut, 0.7071068, sampleRate) : Coeffs();
    const int sides = key != nullptr ? std::min (2, keyChannels) : 0, holdSamples = (int) (0.001 * s.hold * sampleRate);
    float most = 0.0f, loudest = 0.0f;

    for (int i = 0; i < n; ++i)
    {
        float x = 0.0f;
        for (int c = 0; c < sides; ++c)
            x = std::max (x, std::abs (cut ? filter[(size_t) c].process (key[c][i], hp) : key[c][i]));

        follow += (x - follow) * (x > follow ? rise : fall);
        loudest = std::max (loudest, follow);
        const float now = sides > 0 ? target (toDb (follow), s) : 0.0f;

        if (now >= held)            { held = now; waiting = holdSamples; }
        else if (waiting > 0)       --waiting;
        else                        held = now;

        gr += (held - gr) * (held > gr ? attack : release);
        most = std::max (most, gr);
        const float g = gr > 0.001f ? toGain (-gr) : 1.0f;
        for (int c = 0; c < channels; ++c) ch[c][i] *= g;
    }

    keyLevel = toDb (loudest);
    return most;
}

//==============================================================================
namespace
{
// Milisegundos, sin divisores comunes a 48 kHz
constexpr float hallMs[]  { 41.23f, 47.94f, 53.69f, 60.31f, 67.77f, 74.65f, 82.94f, 91.19f };
constexpr float roomMs[]  { 17.27f, 20.35f, 23.81f, 27.60f, 31.15f, 34.48f, 38.69f, 42.77f };
constexpr float plateMs[] { 23.19f, 26.40f, 29.73f, 33.94f, 37.40f, 41.94f, 46.02f, 50.77f };
constexpr float diffuserMs[2][4] { { 4.77f, 3.60f, 12.73f, 9.31f }, { 4.94f, 3.44f, 12.27f, 9.69f } };
constexpr float tapMs[2][6] { { 7.1f, 13.3f, 19.7f, 27.9f, 37.1f, 49.3f }, { 8.9f, 11.7f, 22.3f, 25.1f, 41.9f, 46.7f } };
constexpr float tapGain[] { 0.80f, -0.66f, 0.56f, -0.46f, 0.36f, -0.28f };
}

void Reverb::prepare (double rate)
{
    sampleRate = rate;
    const auto ms = [rate] (double m) { return (int) (m * 0.001 * rate) + 8; };
    for (auto& l : line) l.prepare (ms (140.0));
    for (auto& c : diffuser) for (auto& d : c) d.prepare (ms (20.0));
    for (auto& p : pre) p.prepare (ms (300.0));
    for (auto& s : length) s.prepare (rate, 120.0);
    preLength.prepare (rate, 120.0);
    for (auto* s : { &dry, &wet, &width }) s->prepare (rate);
    reset();
}

void Reverb::reset()
{
    for (auto& l : line) l.clear();
    for (auto& c : diffuser) for (auto& d : c) d.clear();
    for (auto& p : pre) p.clear();
    for (auto& d : damp) d.z = 0;
    for (auto& l : low) l.z = 0;
    phase = 0;
    first = true;
}

void Reverb::process (float* const* ch, int channels, int n, const Settings& s)
{
    const auto* base = s.type == hall ? hallMs : s.type == plate ? plateMs : roomMs;
    const float scale = 0.4f + 0.012f * s.size;        // 0,4 a 1,6
    const float perMs = (float) (0.001 * sampleRate);
    std::array<float, lines> gain;
    float d, w;
    mixGains (s.mix, d, w);
    dry.set (d, first);
    wet.set (w, first);
    width.set (s.width * 0.01f, first);
    preLength.set (s.preDelay * perMs + 1.0f, first);
    double energy = 0.0;

    for (size_t i = 0; i < lines; ++i)
    {
        const float ms = std::min (135.0f, base[i] * scale);
        length[i].set (ms * perMs, first);
        gain[i] = (float) std::pow (10.0, -3.0 * ms * 0.001 / std::max (0.1f, s.decay));      // -60 dB al cabo de «decay»
        damp[i].set (s.damping, sampleRate);
        energy += gain[i] * gain[i] / lines;
    }

    for (auto& l : low) l.set (s.lowCut, sampleRate);

    first = false;
    const float level = (float) std::sqrt (1.0 - energy) * 1.6f;       // el mismo volumen con colas cortas y largas
    const float early = s.type == plate ? 0.0f : s.type == hall ? 0.35f : 0.6f;
    const float allpass = s.type == plate ? 0.7f : 0.62f;
    const float wobble = (s.type == plate ? 0.16f : 0.10f) * perMs;
    const double step = 2.0 * pi * 0.7 / sampleRate;

    for (int i = 0; i < n; ++i)
    {
        float in[2] { ch[0][i], ch[channels > 1 ? 1 : 0][i] }, first6[2] {};
        const float at = preLength.next();

        for (size_t c = 0; c < 2; ++c)
        {
            pre[c].push (low[c].high (in[c]));
            float x = pre[c].at (at);

            if (early > 0.0f)
                for (int t = 0; t < 6; ++t)
                    first6[c] += tapGain[t] * pre[c].at (std::min (at + tapMs[c][t] * scale * perMs, (float) (pre[c].mask - 4)));

            for (size_t k = 0; k < diffusers; ++k)
            {
                auto& l = diffuser[c][k];
                const float z = l.at (diffuserMs[c][k] * perMs), y = x - allpass * z;
                l.push (y);
                x = z + allpass * y;
            }

            in[c] = x;
        }

        phase += step;
        if (phase > 2.0 * pi) phase -= 2.0 * pi;
        std::array<float, lines> v;

        for (size_t k = 0; k < lines; ++k)
        {
            const float move = k % 2 == 0 ? wobble * (1.0f + (float) std::sin (phase + 0.7 * (double) k)) : 0.0f;
            v[k] = damp[k].low (line[k].at (length[k].next() + move)) * gain[k];
        }

        const float left = v[0] - v[2] + v[4] - v[6], right = v[1] - v[3] + v[5] - v[7];

        // Hadamard: cada linea alimenta a todas sin ganar ni perder energia
        for (size_t h = 1; h < lines; h *= 2)
            for (size_t a = 0; a < lines; a += 2 * h)
                for (size_t b = a; b < a + h; ++b)
                {
                    const float p = v[b], q = v[b + h];
                    v[b] = p + q;
                    v[b + h] = p - q;
                }

        for (size_t k = 0; k < lines; ++k)
            line[k].push (v[k] * 0.35355339f + in[k % 2] * 0.5f);

        float l = left * level + first6[0] * early, r = right * level + first6[1] * early;
        const float mid = 0.5f * (l + r), side = 0.5f * (l - r) * width.next(), g = dry.next(), e = wet.next();

        if (channels > 1)
        {
            ch[0][i] = ch[0][i] * g + (mid + side) * e;
            ch[1][i] = ch[1][i] * g + (mid - side) * e;
        }
        else
        {
            ch[0][i] = ch[0][i] * g + mid * 1.4142136f * e;
        }
    }
}

//==============================================================================
void Delay::prepare (double rate)
{
    sampleRate = rate;
    for (auto& l : line) l.prepare ((int) (longest * 0.001 * rate) + 8);
    for (auto* s : { &feedback, &dry, &wet }) s->prepare (rate);
    reset();
}

void Delay::reset()
{
    for (auto& l : line) l.clear();
    for (auto& f : low) f.z = 0;
    for (auto& f : high) f.z = 0;
    current = next = -1;
    fade = 0;
}

void Delay::process (float* const* ch, int channels, int n, const Settings& s)
{
    const float wanted = std::clamp (s.timeMs, 1.0f, longest) * (float) (0.001 * sampleRate);
    const bool first = current < 0;
    float d, w;
    mixGains (s.mix, d, w);
    dry.set (d, first);
    wet.set (w, first);
    feedback.set (s.feedback * 0.01f, first);
    if (first) current = next = wanted;
    for (auto& f : low) f.set (s.lowCut, sampleRate);
    for (auto& f : high) f.set (s.highCut, sampleRate);
    const float step = (float) (1.0 / (0.05 * sampleRate));

    for (int i = 0; i < n; ++i)
    {
        if (fade <= 0.0f && std::abs (wanted - current) > 0.5f)
        {
            next = wanted;
            fade = step;
        }

        float echo[2];

        for (size_t c = 0; c < 2; ++c)
        {
            echo[c] = line[c].at (current - 1.0f);
            if (fade > 0.0f) echo[c] += (line[c].at (next - 1.0f) - echo[c]) * fade;
            echo[c] = high[c].low (low[c].high (echo[c]));
        }

        if (fade > 0.0f && (fade += step) >= 1.0f)
        {
            current = next;
            fade = 0.0f;
        }

        const float f = feedback.next(), g = dry.next(), e = wet.next();

        if (channels > 1 && s.pingPong)
        {
            line[0].push (0.5f * (ch[0][i] + ch[1][i]) + echo[1] * f);     // entra por la izquierda y va cruzando
            line[1].push (echo[0]);
        }
        else
        {
            for (int c = 0; c < channels; ++c)
                line[(size_t) c].push (ch[c][i] + echo[c] * f);
        }

        for (int c = 0; c < channels; ++c)
            ch[c][i] = ch[c][i] * g + echo[c] * e;
    }
}

//==============================================================================
float Chorus::delayOf (int voice, double p, const Settings& s)
{
    // Cada voz con su fase y un poco mas lejos que la anterior
    const double a = p + 2.0 * pi * voice / maxVoices * 1.618;
    return s.delay * (1.0f + 0.22f * (float) voice) + 4.0f * s.depth * 0.01f * (float) (0.5 + 0.5 * std::sin (a));
}

void Chorus::prepare (double rate)
{
    sampleRate = rate;
    for (auto& l : line) l.prepare ((int) (0.080 * rate) + 8);
    for (auto* s : { &width, &dry, &wet }) s->prepare (rate);
    for (auto& s : level) s.prepare (rate);
    depth.prepare (rate, 60.0);
    delay.prepare (rate, 120.0);
    reset();
}

void Chorus::reset()
{
    for (auto& l : line) l.clear();
    for (auto& f : low) f.z = 0;
    phase = 0;
    delay.value = -1.0f;
}

void Chorus::process (float* const* ch, int channels, int n, const Settings& s)
{
    const bool first = delay.value < 0.0f;
    float d, w;
    mixGains (s.mix, d, w);
    const int voices = std::clamp (s.voices, 1, maxVoices);
    dry.set (d, first);
    wet.set (w, first);
    width.set (s.width * 0.01f, first);
    depth.set (s.depth, first);
    delay.set (s.delay, first);
    for (int v = 0; v < maxVoices; ++v) level[(size_t) v].set (v < voices ? 1.0f / std::sqrt ((float) voices) : 0.0f, first);
    for (auto& f : low) f.set (s.lowCut, sampleRate);
    const double step = 2.0 * pi * s.rate / sampleRate;
    Settings now = s;

    for (int i = 0; i < n; ++i)
    {
        for (int c = 0; c < channels; ++c)
            line[(size_t) c].push (low[(size_t) c].high (ch[c][i]));

        phase += step;
        if (phase > 2.0 * pi * 1000.0) phase -= 2.0 * pi * 1000.0;
        now.depth = depth.next();
        now.delay = delay.next();
        const float wide = width.next(), g = dry.next(), e = wet.next();
        float out[2] {};

        for (int v = 0; v < maxVoices; ++v)
        {
            const float amount = level[(size_t) v].next();

            if (amount < 1.0e-4f)
                continue;

            const float at = delayOf (v, phase, now) * (float) (0.001 * sampleRate);

            if (channels > 1)
            {
                const float pan = 0.5f + 0.5f * wide * (v % 2 == 0 ? -1.0f : 1.0f) * (v < 2 ? 1.0f : 0.6f);
                const float l = line[0].at (at), r = line[1].at (at), mono = 0.5f * (l + r);
                out[0] += amount * (mono + (l - mono) * (1.0f - 0.5f * wide)) * std::sqrt (1.0f - pan) * 1.4142136f;
                out[1] += amount * (mono + (r - mono) * (1.0f - 0.5f * wide)) * std::sqrt (pan) * 1.4142136f;
            }
            else
            {
                out[0] += amount * line[0].at (at);
            }
        }

        for (int c = 0; c < channels; ++c)
            ch[c][i] = ch[c][i] * g + out[c] * e;
    }
}

//==============================================================================
double Phaser::frequency (double p, const Settings& s)
{
    return std::clamp (s.centre * std::exp2 (1.8 * s.depth * 0.01 * std::sin (p)), 30.0, 16000.0);
}

double Phaser::response (double f, double p, const Settings& s, double rate)
{
    const double t = std::tan (pi * std::min (frequency (p, s), 0.45 * rate) / rate), a = (t - 1.0) / (t + 1.0);
    const auto z = std::polar (1.0, -2.0 * pi * f / rate);
    const auto one = (a + z) / (1.0 + a * z);
    std::complex<double> chain (1.0, 0.0);
    for (int i = 0; i < s.stages; ++i) chain *= one;
    float d, w;
    mixGains (s.mix, d, w);
    const double fb = s.feedback * 0.0095;
    return std::abs ((double) d + (double) w * chain * (1.0 - 0.5 * fb) / (1.0 - fb * z * chain)) / (d + w);
}

void Phaser::prepare (double rate)
{
    sampleRate = rate;
    for (auto* s : { &depth, &centre, &feedback, &dry, &wet }) s->prepare (rate, 40.0);
    reset();
}

void Phaser::reset()
{
    for (auto& c : state) c.fill (0.0f);
    last.fill (0.0f);
    phase = 0;
    centre.value = -1.0f;
}

void Phaser::process (float* const* ch, int channels, int n, const Settings& s)
{
    const bool first = centre.value < 0.0f;
    float d, w;
    mixGains (s.mix, d, w);
    dry.set (d / (d + w), first);
    wet.set (w / (d + w), first);
    depth.set (s.depth, first);
    centre.set (s.centre, first);
    feedback.set (s.feedback * 0.0095f, first);
    const double step = 2.0 * pi * s.rate / sampleRate;
    const int stages = std::clamp (s.stages, 2, maxStages);
    float a[2] {};
    Settings now = s;

    for (int i = 0; i < n; ++i)
    {
        now.depth = depth.next();
        now.centre = centre.next();
        phase += step;
        if (phase > 2.0 * pi) phase -= 2.0 * pi;

        if (i % 8 == 0)
            for (int c = 0; c < channels; ++c)
            {
                const double t = std::tan (pi * std::min (frequency (phase + (c == 1 ? s.spread * pi / 180.0 : 0.0), now), 0.45 * sampleRate) / sampleRate);
                a[c] = (float) ((t - 1.0) / (t + 1.0));
            }

        const float fb = feedback.next(), g = dry.next(), e = wet.next();

        for (int c = 0; c < channels; ++c)
        {
            auto& z = state[(size_t) c];
            float x = ch[c][i] + last[(size_t) c] * fb;

            for (int k = 0; k < stages; ++k)
            {
                const float y = a[c] * x + z[(size_t) k];
                z[(size_t) k] = x - a[c] * y;
                x = y;
            }

            last[(size_t) c] = x;
            ch[c][i] = ch[c][i] * g + x * (1.0f - 0.5f * fb) * e;
        }
    }
}
}
