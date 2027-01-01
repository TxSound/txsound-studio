#pragma once

#include "AppContext.h"
#include "engine/Orders.h"
#include "engine/SessionCheck.h"
#include "engine/SessionGuard.h"

namespace txs
{
/** Ordenes escritas (prototipo): se escribe, se ensena lo que va a tocar y solo se hace con el si. A la derecha, lo que entiende.
    «Comprueba todo» solo lee: cada aviso lleva a su sitio. */
class OrdersPanel : public juce::Component, private juce::Timer
{
public:
    /** Lo que pone la ventana principal: ir a un sitio de la sesion. */
    using GoTo = std::function<void (te::EditItemID track, te::EditItemID clip, double time)>;

    static void show (AppContext&, GoTo, const juce::String& phrase = {});
    static OrdersPanel* active();

    OrdersPanel (AppContext&, GoTo);
    ~OrdersPanel() override;

    void ask (const juce::String& phrase);          // como escribirla y pulsar Intro
    void confirm (bool yes);
    bool isBusy() const;
    bool isWaitingForYes() const                    { return yes.isVisible(); }
    juce::StringArray getLines() const;             // lo que se lee, de arriba abajo
    bool pressLine (const juce::String& startsWith);

    void resized() override;
    void paint (juce::Graphics&) override;

private:
    class Rows;
    struct Line { juce::String text, detail; juce::uint32 colour = 0; std::function<void()> onClick; };

    void timerCallback() override;
    void showLines (std::vector<Line>);
    void say (const juce::String& text, const juce::String& detail = {}, juce::uint32 colour = 0);
    void run (const Orders::Order&);
    void check();
    void close();
    void drop();                                    // lo que estuviera preparado
    bool isBlocked();

    AppContext& ctx;
    GoTo goTo;
    juce::File session;
    te::Edit* edit = nullptr;
    std::unique_ptr<Orders::Proposal> proposal;     // guarda clips: hay que soltarlos antes de que se vaya la sesion
    SessionGuard guard { [this] { close(); } };
    bool explained = false, checking = false;
    juce::Label title, known;
    juce::TextEditor box;
    juce::TextButton send, yes, no, forgotten;
    double progress = 0.0;
    juce::ProgressBar bar { progress };
    juce::Viewport left, right;
    std::unique_ptr<Rows> lines, phrases;
};
} // namespace txs
