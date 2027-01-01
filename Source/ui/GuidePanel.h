#pragma once

#include "AppContext.h"
#include "engine/Guide.h"

namespace txs
{

/** Aro que senala un control: se pone encima de su ventana y lo sigue si se mueve. No recibe el raton. */
class Spotlight : public juce::Component,
                  private juce::Timer
{
public:
    Spotlight();

    /** area: dentro del control; vacia: entero. nullptr: nada. */
    void point (juce::Component*, juce::Rectangle<int> area = {});
    juce::Component* target() const                 { return on.getComponent(); }
    void paint (juce::Graphics&) override;

private:
    void timerCallback() override;
    void place();

    juce::Component::SafePointer<juce::Component> on;
    juce::Rectangle<int> part;
    double since = 0.0;
};

/**
    Asistente guiado: pregunta que se quiere hacer, y da los pasos uno a uno. Cada paso explica que hacer y por que, senala
    el boton (o abre el menu por su sitio) y se marca solo cuando esta hecho.
*/
class GuidePanel : public juce::Component,
                   private juce::Timer
{
public:
    /** Lo que hace la ventana principal cuando el Asistente se lo pide. */
    struct Host
    {
        std::function<void (bool mixer)> showView;
        std::function<void (te::AudioTrack&)> reveal;           // que la pista se vea en Edicion
        std::function<void (const juce::String& templateId)> prepareStart;
        std::function<juce::String (juce::CommandID)> menuPath; // «Pista > Nueva pista > Nueva pista mono»
        std::function<void (juce::CommandID)> openMenu;         // abierto, y con esa orden elegida
        std::function<juce::Component*()> menuBar;              // puede no haber
        std::function<int (juce::CommandID)> menuIndex;         // -1: no esta en ninguno
        std::function<void()> close;
    };

    static constexpr int width = 348;

    GuidePanel (AppContext&, juce::Component& main, Host);
    ~GuidePanel() override;

    void sessionChanged();
    void setActive (bool);                          // cerrado no senala nada
    void resized() override;
    void paint (juce::Graphics&) override;

    // Tambien para las pruebas
    void choose (const juce::String& routeId);
    void answer (const juce::String& questionId, const juce::String& optionId);
    void go (int step);
    void show();                                    // senala el control del paso (cambia de ventana si hace falta)
    const Guide::Progress& getProgress() const      { return progress; }
    const std::vector<Guide::Step>& getSteps() const { return steps; }
    bool isStepDone() const                         { return done; }
    juce::Component* pointingAt() const             { return light.target(); }
    static juce::CommandID commandFor (const juce::String& name);       // 0: no existe
    static juce::Component* findTagged (juce::Component& root, const juce::String& helpId, const juce::String& trackId = {});

private:
    class Body;

    void timerCallback() override;
    void rebuild();                                 // la pagina entera
    void keep();                                    // en la sesion, si la hay
    void enter();                                   // al llegar a un paso
    void back();
    void next();
    void allSteps();
    juce::Component* findTarget() const;
    const Guide::Step* step() const                 { return juce::isPositiveAndBelow (progress.step, (int) steps.size()) ? &steps[(size_t) progress.step] : nullptr; }

    AppContext& ctx;
    juce::Component& main;
    Host host;
    Guide::Progress progress;
    std::vector<Guide::Step> steps;
    Guide::Snapshot before;
    bool active = false, done = false, wasDone = false, finished = false;

    juce::Label title;
    juce::TextButton close { T ("✕") }, showButton { T ("Enséñamelo") }, backButton { T ("Atrás") }, nextButton { T ("Siguiente") }, listButton { T ("Pasos") };
    juce::Viewport viewport;
    std::unique_ptr<Body> body;
    Spotlight light;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GuidePanel)
};

} // namespace txs
