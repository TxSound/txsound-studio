#pragma once

#include "AppContext.h"
#include "engine/OutputCheck.h"

namespace txs
{

/** Ajustes > Audio > «Comprobar salidas…»: diez segundos de lo que sale por cada salida, y lo que quiere decir. */
class OutputCheckPanel : public juce::Component,
                         private juce::Timer
{
public:
    explicit OutputCheckPanel (AppContext&);

    void paint (juce::Graphics&) override;
    void resized() override;
    static void show (AppContext&, juce::Component* owner);

private:
    void timerCallback() override;
    void start();

    AppContext& ctx;
    std::unique_ptr<OutputCheck> check;
    te::Edit* session = nullptr;
    double amount = 0.0;
    int idle = 0;
    juce::Label intro;
    juce::TextEditor result;
    juce::ProgressBar bar { amount };
    juce::TextButton go, open;
};

} // namespace txs
