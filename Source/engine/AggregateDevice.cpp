#include "AggregateDevice.h"
#include <algorithm>

namespace txs
{

//==============================================================================
juce::String AggregateCard::getName() const
{
    auto n = (output.isNotEmpty() ? output : input).trim();
    juce::String number;

    // JUCE numera los repetidos: «Altavoces (Focusrite USB Audio) (2)»
    if (n.endsWithChar (')'))
        if (const auto in = n.fromLastOccurrenceOf ("(", false, false).dropLastCharacters (1); in.isNotEmpty() && in.containsOnly ("0123456789"))
        {
            number = " (" + in + ")";
            n = n.upToLastOccurrenceOf ("(", false, false).trim();
        }

    if (n.endsWithChar (')') && n.containsChar ('('))
        n = n.fromFirstOccurrenceOf ("(", false, false).dropLastCharacters (1);

    return n + number;
}

juce::String AggregateConfig::toString() const
{
    juce::XmlElement x ("TARJETAS");

    for (auto& c : cards)
    {
        auto* e = x.createNewChildElement ("TARJETA");
        e->setAttribute ("salida", c.output);
        e->setAttribute ("entrada", c.input);
        e->setAttribute ("retardoEntrada", c.inputDelay);
        e->setAttribute ("retardoSalida", c.outputDelay);
        e->setAttribute ("frecuencia", c.measuredRate);
        e->setAttribute ("bufer", c.measuredBuffer);
    }

    return x.toString (juce::XmlElement::TextFormat().singleLine().withoutHeader());
}

AggregateConfig AggregateConfig::fromString (const juce::String& s)
{
    AggregateConfig c;

    if (const auto x = juce::parseXML (s); x != nullptr && x->hasTagName ("TARJETAS"))
        for (auto* e : x->getChildIterator())
        {
            AggregateCard a;
            a.output = e->getStringAttribute ("salida");
            a.input = e->getStringAttribute ("entrada");
            a.inputDelay = e->getDoubleAttribute ("retardoEntrada");
            a.outputDelay = e->getDoubleAttribute ("retardoSalida");
            a.measuredRate = e->getDoubleAttribute ("frecuencia");
            a.measuredBuffer = e->getIntAttribute ("bufer");

            if (a.output.isNotEmpty() || a.input.isNotEmpty())
                c.cards.push_back (a);
        }

    return c;
}

//==============================================================================
/** Una tarjeta del conjunto: su dispositivo, su reloj y sus dos enlaces con la principal. */
double (*AggregateDevice::now)() = [] { return juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks()); };

struct AggregateDevice::Card : public juce::AudioIODeviceCallback
{
    Card (AggregateDevice& o, const AggregateCard& c, bool isMain) : owner (o), config (c), main (isMain) {}

    AggregateDevice& owner;
    AggregateCard config;
    const bool main;
    std::unique_ptr<juce::AudioIODevice> device;
    bool exclusive = false;
    std::atomic<bool> failed { false };
    int inputs = 0, outputs = 0, firstInput = 0, firstOutput = 0, block = 0;
    juce::String name;

    CardClock clock;
    ClockLink fromCard, toCard;                         // entradas hacia la principal; salidas desde ella
    double inputDelay = 0, outputDelay = 0;             // de los enlaces, o los de la principal para esperar a las demas
    juce::AudioBuffer<float> delayed[2];                // principal: espera de entradas (0) y salidas (1)
    int delayPosition[2] {};

    juce::CriticalSection problemLock;
    juce::String problem;

    void setProblem (const juce::String& p)
    {
        const juce::ScopedLock sl (problemLock);
        problem = p;
    }

    bool create (bool wantExclusive)
    {
        device = owner.factory (config, wantExclusive);
        exclusive = wantExclusive && device != nullptr;
        return device != nullptr && ! device->getAvailableSampleRates().isEmpty();
    }

    juce::String openDevice (double rate, int wanted)
    {
        if (device == nullptr)
            return "no se encuentra";

        if (! device->getAvailableSampleRates().contains (rate))
            return "no admite " + juce::String (rate / 1000.0, 1) + " kHz";

        int best = 0;
        for (int b : device->getAvailableBufferSizes())
            if (best == 0 || std::abs (b - wanted) < std::abs (best - wanted)) best = b;

        juce::BigInteger in, out;
        in.setRange (0, device->getInputChannelNames().size(), true);
        out.setRange (0, device->getOutputChannelNames().size(), true);
        const auto error = device->open (in, out, rate, best > 0 ? best : wanted);

        if (error.isEmpty() && ! device->isOpen())
            return "no se ha podido abrir";

        block = device->getCurrentBufferSizeSamples();
        return error;
    }

    /** Principal: retrasa un bloque «amount» muestras (entero). */
    void delay (int which, float* const* data, int channels, int n, int amount)
    {
        auto& ring = delayed[which];
        const int size = ring.getNumSamples();
        if (amount <= 0 || size <= amount) return;

        for (int c = 0; c < juce::jmin (channels, ring.getNumChannels()); ++c)
        {
            auto* r = ring.getWritePointer (c);
            int p = delayPosition[which];

            for (int i = 0; i < n; ++i)
            {
                r[p] = data[c][i];
                data[c][i] = r[(p - amount + size) % size];
                if (++p == size) p = 0;
            }
        }

        delayPosition[which] = (delayPosition[which] + n) % size;
    }

    void audioDeviceIOCallbackWithContext (const float* const* in, int numIn, float* const* out, int numOut, int n,
                                           const juce::AudioIODeviceCallbackContext&) override
    {
        const juce::ScopedNoDenormals noDenormals;
        clock.tick (now(), n);

        if (main)
            return owner.mainCallback (in, numIn, out, numOut, n);

        fromCard.write (in, numIn, n);
        toCard.read (out, numOut, n, owner.cards[0]->clock, clock);
    }

    void audioDeviceAboutToStart (juce::AudioIODevice*) override    { failed = false; setProblem ({}); }
    void audioDeviceStopped() override                              {}

    void audioDeviceError (const juce::String& message) override
    {
        failed = true;
        setProblem (message.isNotEmpty() ? message : juce::String ("la tarjeta ha dejado de responder"));

        if (main)
            if (auto* cb = owner.callback.load())
                cb->audioDeviceError (message);
    }
};

//==============================================================================
AggregateDevice::AggregateDevice (const AggregateConfig& c, Factory f)
    : juce::AudioIODevice (deviceName, AggregateDeviceType::typeName), config (c), factory (std::move (f))
{
    juce::StringArray used;

    for (auto& card : config.cards)
    {
        auto x = std::make_unique<Card> (*this, card, cards.empty());

        if (! x->create (true))
            x->create (false);

        x->name = card.getName();
        for (int k = 2; used.contains (x->name); ++k)
            x->name = card.getName() + " [" + juce::String (k) + "]";
        used.add (x->name);

        x->firstInput = inputNames.size();
        x->firstOutput = outputNames.size();

        if (x->device != nullptr)
        {
            x->inputs = x->device->getInputChannelNames().size();
            x->outputs = x->device->getOutputChannelNames().size();
        }

        for (int i = 0; i < x->inputs; ++i)     inputNames.add (x->name + " " + juce::String (i + 1));
        for (int i = 0; i < x->outputs; ++i)    outputNames.add (x->name + " " + juce::String (i + 1));
        cards.push_back (std::move (x));
    }
}

AggregateDevice::~AggregateDevice()
{
    close();
}

juce::Array<double> AggregateDevice::getAvailableSampleRates()
{
    juce::Array<double> rates;

    for (auto& c : cards)
        if (c->device != nullptr)
        {
            const auto r = c->device->getAvailableSampleRates();
            if (c == cards.front()) { rates = r; continue; }
            auto common = rates;
            common.removeIf ([&] (double x) { return ! r.contains (x); });
            if (! common.isEmpty()) rates = common;             // sin ninguna en comun, mandan las de la principal
        }

    return rates;
}

juce::Array<int> AggregateDevice::getAvailableBufferSizes()
{
    return cards.empty() || cards[0]->device == nullptr ? juce::Array<int>() : cards[0]->device->getAvailableBufferSizes();
}

int AggregateDevice::getDefaultBufferSize()
{
    return cards.empty() || cards[0]->device == nullptr ? 512 : cards[0]->device->getDefaultBufferSize();
}

int AggregateDevice::getCurrentBitDepth()
{
    return cards.empty() || cards[0]->device == nullptr ? 0 : cards[0]->device->getCurrentBitDepth();
}

juce::String AggregateDevice::open (const juce::BigInteger& ins, const juce::BigInteger& outs, double rate, int buffer)
{
    close();

    if (cards.empty())
        return lastError = "No hay ninguna tarjeta elegida";

    if (rate <= 0) rate = getAvailableSampleRates().isEmpty() ? 48000.0 : getAvailableSampleRates()[0];
    if (buffer <= 0) buffer = getDefaultBufferSize();
    lastError = {};

    for (auto& c : cards)
    {
        c->failed = false;
        c->setProblem ({});

        // Un intento anterior pudo dejarla en compartido: se vuelve a probar el exclusivo
        if (! c->exclusive) c->create (true);
        auto error = c->openDevice (rate, buffer);

        if (error.isNotEmpty() && c->exclusive)
        {
            const auto why = error;
            c->device.reset();                              // suelta la tarjeta antes de abrirla en compartido
            c->create (false);
            error = c->openDevice (rate, buffer);
            if (error.isEmpty()) c->setProblem (why);
        }

        if (error.isNotEmpty())
        {
            c->failed = true;
            c->setProblem (error);

            if (c->main)
            {
                releaseCards();
                return lastError = c->name + ": " + error;
            }
        }
    }

    sampleRate = rate;
    blockSize = cards[0]->block;
    activeInputs = ins;
    activeInputs.setRange (inputNames.size(), juce::jmax (0, activeInputs.getHighestBit() + 1 - inputNames.size()), false);
    activeOutputs = outs;
    activeOutputs.setRange (outputNames.size(), juce::jmax (0, activeOutputs.getHighestBit() + 1 - outputNames.size()), false);
    allInputs.setSize (juce::jmax (1, inputNames.size()), blockSize);
    allOutputs.setSize (juce::jmax (1, outputNames.size()), blockSize);
    engineInputs.clear();
    engineOutputs.clear();
    for (int i = 0; i < inputNames.size(); ++i)     if (activeInputs[i])    engineInputs.push_back (allInputs.getReadPointer (i));
    for (int i = 0; i < outputNames.size(); ++i)    if (activeOutputs[i])   engineOutputs.push_back (allOutputs.getWritePointer (i));
    align();
    opened = true;
    return {};
}

/** Retardo de cada enlace para que todas las tarjetas graben y suenen a la vez: se espera a la mas lenta. */
void AggregateDevice::align()
{
    auto& m = *cards[0];
    const int mainIn = m.device->getInputLatencyInSamples(), mainOut = m.device->getOutputLatencyInSamples();
    double lateIn = mainIn, lateOut = mainOut;

    // Lo que declara un controlador incluye un bufer, que aqui ya cuenta dentro del enlace
    auto ownIn = [] (Card& c)            { return c.device->getInputLatencyInSamples() - c.block + c.config.inputDelay; };
    auto ownOut = [this] (Card& c)       { return c.device->getOutputLatencyInSamples() - blockSize + c.config.outputDelay; };

    for (auto& c : cards)
        if (! c->main && ! c->failed)
        {
            const double least = ClockLink::minimumDelay (sampleRate, juce::jmax (blockSize, c->block), juce::jmax (blockSize, c->block));
            if (c->inputs > 0)  lateIn = juce::jmax (lateIn, ownIn (*c) + least);
            if (c->outputs > 0) lateOut = juce::jmax (lateOut, ownOut (*c) + least);
        }

    lateIn = std::ceil (lateIn);
    lateOut = std::ceil (lateOut);
    m.inputDelay = lateIn - mainIn;
    m.outputDelay = lateOut - mainOut;
    m.delayed[0].setSize (juce::jmax (1, m.inputs), (int) m.inputDelay + 1);
    m.delayed[1].setSize (juce::jmax (1, m.outputs), (int) m.outputDelay + 1);
    for (auto& d : m.delayed) d.clear();
    m.delayPosition[0] = m.delayPosition[1] = 0;

    for (auto& c : cards)
    {
        c->clock.prepare (sampleRate);

        if (! c->main && ! c->failed)
        {
            c->inputDelay = lateIn - ownIn (*c);
            c->outputDelay = lateOut - ownOut (*c);
            c->fromCard.prepare (juce::jmax (1, c->inputs), sampleRate, c->block, blockSize, c->inputDelay);
            c->toCard.prepare (juce::jmax (1, c->outputs), sampleRate, blockSize, c->block, c->outputDelay);
        }
    }

    // La correccion medida del total (principal) va en la entrada: es la que coloca lo grabado
    reportedInput = juce::jmax (0, juce::roundToInt (lateIn + (m.config.isMeasured (sampleRate, blockSize) ? m.config.inputDelay : 0.0)));
    reportedOutput = juce::roundToInt (lateOut);
}

void AggregateDevice::releaseCards()
{
    for (auto& c : cards)
        if (c->device != nullptr)
            c->device->close();
}

void AggregateDevice::close()
{
    stop();
    releaseCards();
    opened = false;
}

void AggregateDevice::start (juce::AudioIODeviceCallback* cb)
{
    if (! opened || cb == nullptr) return;
    stop();
    cb->audioDeviceAboutToStart (this);
    callback = cb;

    for (size_t i = cards.size(); i-- > 0;)             // la principal, la ultima
        if (! cards[i]->failed)
            cards[i]->device->start (cards[i].get());
}

void AggregateDevice::stop()
{
    cancelProbe();

    if (callback.load() == nullptr) return;

    for (auto& c : cards)                               // la principal, la primera: despues ya nadie llama al motor
        if (c->device != nullptr)
            c->device->stop();

    if (auto* cb = callback.exchange (nullptr))
        cb->audioDeviceStopped();
}

//==============================================================================
void AggregateDevice::mainCallback (const float* const* in, int numIn, float* const* out, int numOut, int total)
{
    auto& m = *cards[0];

    for (int c = 0; c < numOut; ++c)
        if (out[c] != nullptr)
            juce::FloatVectorOperations::clear (out[c], total);

    auto* cb = callback.load();
    if (cb == nullptr || total > blockSize) return;

    const int n = total;
    allInputs.clear();
    allOutputs.clear();

    for (int c = 0; c < juce::jmin (numIn, m.inputs); ++c)
        if (in[c] != nullptr)
            allInputs.copyFrom (c, 0, in[c], n);

    if (m.inputs > 0) m.delay (0, allInputs.getArrayOfWritePointers(), m.inputs, n, (int) m.inputDelay);

    for (auto& c : cards)
        if (! c->main && ! c->failed && c->inputs > 0)
            c->fromCard.read (allInputs.getArrayOfWritePointers() + c->firstInput, c->inputs, n, c->clock, m.clock);

    juce::AudioIODeviceCallbackContext context;
    cb->audioDeviceIOCallbackWithContext (engineInputs.data(), (int) engineInputs.size(), engineOutputs.data(), (int) engineOutputs.size(), n, context);

    if (probeState.load (std::memory_order_acquire) == 1)
        runProbe (n);

    for (auto& c : cards)
        if (! c->main && ! c->failed && c->outputs > 0)
            c->toCard.write (allOutputs.getArrayOfReadPointers() + c->firstOutput, c->outputs, n);

    if (m.outputs > 0) m.delay (1, allOutputs.getArrayOfWritePointers(), m.outputs, n, (int) m.outputDelay);

    for (int c = 0; c < juce::jmin (numOut, m.outputs); ++c)
        if (out[c] != nullptr)
            juce::FloatVectorOperations::copy (out[c], allOutputs.getReadPointer (c), n);
}

//==============================================================================
bool AggregateDevice::startProbe (int o, int i)
{
    if (! isPlaying() || isProbeRunning() || ! juce::isPositiveAndBelow (o, outputNames.size()) || ! juce::isPositiveAndBelow (i, inputNames.size()))
        return false;

    probeOut = o;
    probeIn = i;
    probeSignal = DelayProbe::signal (sampleRate);
    // 0,4 s de silencio (que se vacie lo que sonaba) + barrido + hasta 0,6 s de retardo
    probeRecording.assign (probeSignal.size() + (size_t) (sampleRate * 1.0), 0.0f);
    probePosition = 0;
    probeState.store (1, std::memory_order_release);
    return true;
}

void AggregateDevice::cancelProbe()
{
    int running = 1;
    probeState.compare_exchange_strong (running, 0);
}

void AggregateDevice::runProbe (int n)
{
    const auto wait = (size_t) (sampleRate * 0.4);
    allOutputs.clear();                                         // el motor calla mientras se mide
    auto* o = allOutputs.getWritePointer (probeOut);
    const auto* i = allInputs.getReadPointer (probeIn);

    for (int k = 0; k < n && probePosition < probeRecording.size(); ++k, ++probePosition)
    {
        if (probePosition >= wait && probePosition - wait < probeSignal.size())
            o[k] = probeSignal[probePosition - wait];

        probeRecording[probePosition] = i[k];
    }

    if (probePosition >= probeRecording.size())
    {
        int running = 1;
        probeState.compare_exchange_strong (running, 2);
    }
}

DelayProbe::Result AggregateDevice::getProbeResult()
{
    if (probeState.load (std::memory_order_acquire) != 2) return {};
    probeState = 0;
    const auto wait = (std::ptrdiff_t) (sampleRate * 0.4);
    return DelayProbe::find (probeSignal, std::vector<float> (probeRecording.begin() + wait, probeRecording.end()));
}

//==============================================================================
std::vector<AggregateDevice::Status> AggregateDevice::getStatus() const
{
    std::vector<Status> r;

    for (auto& c : cards)
    {
        Status s;
        s.name = c->name;
        s.main = c->main;
        s.inputs = c->inputs;
        s.outputs = c->outputs;
        s.firstInput = c->firstInput;
        s.firstOutput = c->firstOutput;
        const bool gone = callback.load() != nullptr && ! c->failed && ! c->device->isPlaying();        // WASAPI la cierra sin avisar al desenchufarla
        s.state = c->failed || gone ? State::failed : ! opened ? State::closed : c->exclusive ? State::exclusive : State::shared;
        s.measured = c->config.isMeasured (sampleRate, blockSize);
        {
            const juce::ScopedLock sl (c->problemLock);
            s.problem = gone ? juce::String ("desconectada") : c->problem;
        }

        if (! c->main)
        {
            const auto a = c->clock.read(), b = cards[0]->clock.read();
            if (a.seconds > 1.0 && b.seconds > 1.0) s.driftPpm = (a.rate / b.rate - 1.0) * 1e6;
            s.dropouts = juce::jmax (c->inputs > 0 ? c->fromCard.getDropouts() : 0, c->outputs > 0 ? c->toCard.getDropouts() : 0);
            s.locked = (c->inputs == 0 || c->fromCard.isLocked()) && (c->outputs == 0 || c->toCard.isLocked());
        }
        else
            s.locked = opened;

        r.push_back (s);
    }

    return r;
}

int AggregateDevice::getXRunCount() const noexcept
{
    int n = 0;

    for (auto& c : cards)
        n += juce::jmax (0, c->device != nullptr ? c->device->getXRunCount() : 0) + c->fromCard.getDropouts() + c->toCard.getDropouts();

    return n;
}

//==============================================================================
AggregateDeviceType::AggregateDeviceType (std::unique_ptr<juce::AudioIODeviceType> exclusive, std::unique_ptr<juce::AudioIODeviceType> shared)
    : juce::AudioIODeviceType (typeName), exclusiveType (std::move (exclusive)), sharedType (std::move (shared))
{
   #if JUCE_WINDOWS
    if (exclusiveType == nullptr && sharedType == nullptr)
    {
        exclusiveType.reset (juce::AudioIODeviceType::createAudioIODeviceType_WASAPI (juce::WASAPIDeviceMode::exclusive));
        sharedType.reset (juce::AudioIODeviceType::createAudioIODeviceType_WASAPI (juce::WASAPIDeviceMode::shared));
    }
   #elif JUCE_MAC
    if (sharedType == nullptr)
        sharedType.reset (juce::AudioIODeviceType::createAudioIODeviceType_CoreAudio());
   #endif

    if (sharedType != nullptr)
        sharedType->addListener (this);
}

AggregateDeviceType::~AggregateDeviceType()
{
    if (sharedType != nullptr)
        sharedType->removeListener (this);
}

void AggregateDeviceType::audioDeviceListChanged()      { callDeviceChangeListeners(); }

void AggregateDeviceType::scanForDevices()
{
    for (auto* t : { exclusiveType.get(), sharedType.get() })
        if (t != nullptr)
            t->scanForDevices();
}

juce::StringArray AggregateDeviceType::getDeviceNames (bool) const
{
    // Sin la principal no hay reloj: no se ofrece, y Studio se queda con otra tarjeta
    if (config.cards.empty()) return {};
    const auto& m = config.cards.front();
    const bool there = (m.output.isEmpty() || getSystemDevices (false).contains (m.output))
                    && (m.input.isEmpty() || getSystemDevices (true).contains (m.input));
    return there ? juce::StringArray { AggregateDevice::deviceName } : juce::StringArray();
}

juce::StringArray AggregateDeviceType::getSystemDevices (bool inputs) const
{
    return sharedType != nullptr ? sharedType->getDeviceNames (inputs) : juce::StringArray();
}

std::vector<AggregateCard> AggregateDeviceType::getSuggestedCards() const
{
    std::vector<AggregateCard> r;
    auto ins = getSystemDevices (true);

    for (auto& o : getSystemDevices (false))
    {
        AggregateCard c;
        c.output = o;

        for (int i = 0; i < ins.size(); ++i)
        {
            AggregateCard x;
            x.input = ins[i];

            if (x.getName() == c.getName())
            {
                c.input = ins[i];
                ins.remove (i);
                break;
            }
        }

        r.push_back (c);
    }

    for (auto& i : ins)
    {
        AggregateCard c;
        c.input = i;
        r.push_back (c);
    }

    // Primero las que tienen entrada y salida
    std::stable_partition (r.begin(), r.end(), [] (const AggregateCard& c) { return c.input.isNotEmpty() && c.output.isNotEmpty(); });
    return r;
}

juce::AudioIODevice* AggregateDeviceType::createDevice (const juce::String&, const juce::String&)
{
    if (config.cards.empty()) return nullptr;

    return new AggregateDevice (config, [this] (const AggregateCard& c, bool exclusive)
    {
        auto* t = exclusive ? exclusiveType.get() : sharedType.get();
        return std::unique_ptr<juce::AudioIODevice> (t != nullptr ? t->createDevice (c.output, c.input) : nullptr);
    });
}

//==============================================================================
DelayWizard::DelayWizard (std::vector<AggregateDevice::Status> cards)
{
    if (cards.empty() || cards[0].inputs == 0 || cards[0].outputs == 0) return;
    const auto& m = cards[0];
    steps.push_back ({ 0, true, m.firstOutput, m.firstInput });

    for (size_t i = 1; i < cards.size(); ++i)
    {
        const auto& c = cards[i];
        if (c.state == AggregateDevice::State::failed) continue;
        if (c.inputs > 0)   steps.push_back ({ (int) i, true, m.firstOutput, c.firstInput });
        if (c.outputs > 0)  steps.push_back ({ (int) i, false, c.firstOutput, m.firstInput });
    }

    results.assign (steps.size(), -1.0);
}

AggregateConfig DelayWizard::apply (AggregateConfig c, double rate, int buffer, int reportedRoundTrip) const
{
    if (steps.empty() || results[0] < 0) return c;
    const double main = results[0];

    for (size_t i = 0; i < steps.size(); ++i)
    {
        if (results[i] < 0) continue;
        auto& card = c.cards[(size_t) steps[i].card];

        if (steps[i].card == 0)     card.inputDelay = (card.isMeasured (rate, buffer) ? card.inputDelay : 0.0) + main - reportedRoundTrip;
        else if (steps[i].toCard)   card.inputDelay += results[i] - main;
        else                        card.outputDelay += results[i] - main;
    }

    for (size_t i = 0; i < steps.size(); ++i)
        if (results[i] >= 0)
        {
            c.cards[(size_t) steps[i].card].measuredRate = rate;
            c.cards[(size_t) steps[i].card].measuredBuffer = buffer;
        }

    return c;
}

} // namespace txs
