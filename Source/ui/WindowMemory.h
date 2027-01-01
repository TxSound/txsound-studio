#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <optional>
#include <vector>

/**
    Donde estaba cada ventana (0.73.2): en que monitor, en que sitio de el, de que tamano y si estaba maximizada.

    - Los monitores se reconocen por su sitio y su resolucion de verdad, en pixeles, y el sitio de la ventana se guarda dentro de su
      monitor: no importa que tengan escalas distintas ni que unos queden a la izquierda del principal (coordenadas negativas).
    - Se guarda uno por cada juego de monitores. Con uno apagado, o por escritorio remoto, la ventana se pone donde se pueda, y eso no
      borra donde estaba con todos: cuando vuelven, vuelve ella.
    - De una ventana maximizada se guarda tambien el tamano que tenia antes.
*/
namespace txs
{
namespace WindowMemory
{
    struct Screen
    {
        juce::Rectangle<int> pixels;        // en pixeles de verdad
        juce::Rectangle<int> total, user;   // como las da JUCE
        double scale = 1.0;
        bool main = false;
    };

    std::vector<Screen> screens();
    void setScreensForTests (std::vector<Screen>);          // vacio: los de verdad

    /** El mismo texto siempre que haya los mismos monitores en el mismo sitio. */
    juce::String layoutOf (const std::vector<Screen>&);

    struct Place
    {
        juce::Rectangle<int> screen;        // el monitor, en pixeles
        juce::Rectangle<int> window;        // dentro del monitor, en pixeles
        bool maximised = false;

        juce::String toString() const;
        static std::optional<Place> parse (const juce::String&);
        bool operator== (const Place&) const = default;
    };

    Place describe (juce::Rectangle<int> bounds, bool maximised, const std::vector<Screen>&);

    /** Donde va, entera y con la barra de titulo a mano. Si su monitor no esta, en el principal, y exact sale falso. */
    juce::Rectangle<int> resolve (const Place&, const std::vector<Screen>&, bool& exact);

    /** Lo guardado para estos monitores; si con estos no se ha usado nunca, lo ultimo. Lee tambien lo de las versiones de antes (oldKey). */
    std::optional<Place> load (const juce::PropertiesFile&, const juce::String& key, const juce::String& oldKey, const std::vector<Screen>&);
    void store (juce::PropertiesFile&, const juce::String& key, const Place&, const std::vector<Screen>&);
}

/** Cuida de una ventana: la pone donde estaba y va guardando donde la deja el usuario. Se borra antes que ella. */
class WindowKeeper : private juce::ComponentListener,
                     private juce::Timer
{
public:
    /** key: «txPlace2.mixer». oldKey: donde lo guardaban las versiones de antes. Si no hay nada guardado, la deja como esta. */
    WindowKeeper (juce::ResizableWindow&, juce::PropertiesFile&, juce::String key, juce::String oldKey);
    ~WindowKeeper() override;

    bool restore();                                         // false: no habia nada guardado
    void saveNow();                                         // sin esperar: al cerrar
    juce::Rectangle<int> normalBounds() const               { return normal; }
    void setNormalBounds (juce::Rectangle<int> b)           { normal = b; }

    /** Mientras diga que si, no se guarda nada (el video a pantalla completa). */
    std::function<bool()> isPaused;
    /** Han cambiado los monitores y la ventana se ha vuelto a poner en su sitio. */
    std::function<void()> onScreensChanged;

    void look();                                            // lo que hace cada cuarto de segundo

private:
    void componentVisibilityChanged (juce::Component&) override;
    void timerCallback() override                           { look(); }
    void apply (const WindowMemory::Place&);
    std::optional<WindowMemory::Place> current();
    bool isMaximised() const;

    juce::ResizableWindow& window;
    juce::PropertiesFile& props;
    const juce::String key, oldKey;
    juce::String layout;
    juce::Rectangle<int> normal, target;
    std::optional<WindowMemory::Place> saved, seen;
    void flush();
    bool maximiseWhenShown = false, checkTarget = false, justPlaced = true;     // justPlaced: donde la ha puesto Studio, no el usuario
};
} // namespace txs
