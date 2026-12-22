#pragma once

#include "AppContext.h"

namespace txs
{

/** Tarjetas agregadas: elegir las tarjetas, ver como van (modo, deriva, cortes) y medir su retardo. */
class AggregatePanel : public juce::Component,
                       private juce::Timer
{
public:
    explicit AggregatePanel (AppContext&);

    void paint (juce::Graphics&) override;
    void resized() override;

    static void show (AppContext&, juce::Component* owner);

    static constexpr int maxCards = 4;

    /** Lo que se lee debajo de cada tarjeta. */
    static juce::String describe (const AggregateDevice::Status&, double sampleRate);

private:
    struct Row
    {
        juce::Label title, status;
        juce::ComboBox output, input;
        juce::TextButton remove;
    };

    void timerCallback() override;
    void rebuild();
    void readRows();
    void apply();
    void addCard();

    AppContext& ctx;
    AggregateConfig config;
    juce::OwnedArray<Row> rows;
    juce::Label intro, outputTitle, inputTitle, message;
    juce::TextButton add, use, measure, close;
};

/** Asistente: un cable de una salida a una entrada, paso a paso. */
class DelayWizardPanel : public juce::Component,
                         private juce::Timer
{
public:
    explicit DelayWizardPanel (AppContext&);
    ~DelayWizardPanel() override;

    void resized() override;

private:
    void timerCallback() override;
    void update();
    void next();
    void finish();

    AppContext& ctx;
    std::vector<AggregateDevice::Status> cards;
    DelayWizard wizard;
    size_t step = 0;
    bool measuring = false, finished = false;
    juce::Label progress, instruction, warning, result;
    juce::TextButton measureButton, skipButton, cancelButton;
};

} // namespace txs
