#include "WindowMemory.h"

namespace txs
{
namespace WindowMemory
{
static std::vector<Screen>& pretended()     { static std::vector<Screen> s; return s; }
void setScreensForTests (std::vector<Screen> s)     { pretended() = std::move (s); }

std::vector<Screen> screens()
{
    if (! pretended().empty()) return pretended();
    std::vector<Screen> r;

    for (auto& d : juce::Desktop::getInstance().getDisplays().displays)
        r.push_back ({ { d.topLeftPhysical.x, d.topLeftPhysical.y, juce::roundToInt (d.totalArea.getWidth() * d.scale), juce::roundToInt (d.totalArea.getHeight() * d.scale) },
                       d.totalArea, d.userArea, d.scale, d.isMain });
    return r;
}

/** Con la escala, el ancho puede salir un pixel arriba o abajo. */
static bool same (const juce::Rectangle<int>& a, const juce::Rectangle<int>& b)
{
    return a.getPosition() == b.getPosition() && std::abs (a.getWidth() - b.getWidth()) <= 2 && std::abs (a.getHeight() - b.getHeight()) <= 2;
}

juce::String layoutOf (const std::vector<Screen>& all)
{
    juce::StringArray s;
    for (auto& d : all)
        s.add (juce::String (d.pixels.getX()) + "," + juce::String (d.pixels.getY()) + "," + juce::String ((d.pixels.getWidth() + 2) / 8) + "," + juce::String ((d.pixels.getHeight() + 2) / 8));
    s.sort (false);
    return juce::String::toHexString (s.joinIntoString (";").hashCode64());
}

juce::String Place::toString() const
{
    return "v2 " + juce::String (maximised ? 1 : 0) + " " + screen.toString() + " " + window.toString();
}

std::optional<Place> Place::parse (const juce::String& text)
{
    const auto t = juce::StringArray::fromTokens (text, " ", {});
    if (t.size() != 10 || t[0] != "v2") return {};
    auto n = [&t] (int i) { return t[i].getIntValue(); };
    Place p { { n (2), n (3), n (4), n (5) }, { n (6), n (7), n (8), n (9) }, n (1) != 0 };
    if (p.screen.isEmpty() || p.window.isEmpty()) return {};
    return p;
}

static const Screen* screenAt (juce::Rectangle<int> b, const std::vector<Screen>& all)
{
    const Screen* best = nullptr;
    int most = 0;
    for (auto& s : all)
        if (const auto i = s.total.getIntersection (b); i.getWidth() * i.getHeight() > most) { most = i.getWidth() * i.getHeight(); best = &s; }
    return best;
}

static const Screen* mainScreen (const std::vector<Screen>& all)
{
    for (auto& s : all) if (s.main) return &s;
    return all.empty() ? nullptr : &all.front();
}

Place describe (juce::Rectangle<int> b, bool maximised, const std::vector<Screen>& all)
{
    const auto* s = screenAt (b, all);
    if (s == nullptr) s = mainScreen (all);
    if (s == nullptr) return {};
    const auto inside = (b - s->total.getPosition()).toDouble() * s->scale;
    return { s->pixels, inside.toNearestInt(), maximised };
}

juce::Rectangle<int> resolve (const Place& p, const std::vector<Screen>& all, bool& exact)
{
    const Screen* s = nullptr;
    for (auto& x : all) if (same (x.pixels, p.screen)) s = &x;
    exact = s != nullptr;
    for (auto& x : all) if (s == nullptr && x.pixels.getPosition() == p.screen.getPosition()) s = &x;     // el mismo, con otra resolucion
    if (s == nullptr) s = mainScreen (all);
    if (s == nullptr) return p.window;

    auto r = (p.window.toDouble() / s->scale).toNearestInt() + s->total.getPosition();
    const auto area = s->user.withTrimmedTop (juce::jmin (32, s->user.getHeight() / 4));        // la barra de titulo va por encima de la ventana

    // Donde la dejo el usuario vale aunque asome por un lado, si se puede coger por la barra. Si no, entera dentro
    const bool reachable = exact && r.getY() >= s->user.getY() && r.getY() < area.getBottom() - 40
                            && juce::jmin (r.getRight(), area.getRight()) - juce::jmax (r.getX(), area.getX()) >= 120;
    if (! reachable || r.getWidth() > area.getWidth() + 16 || r.getHeight() > area.getHeight() + 16)
        r = r.withSize (juce::jmin (r.getWidth(), area.getWidth()), juce::jmin (r.getHeight(), area.getHeight())).constrainedWithin (area);
    return r;
}

/** Lo de antes de la 0.73.2: «fs x y ancho alto» o «x y [ancho alto]», en las coordenadas de JUCE. */
static std::optional<Place> parseOld (const juce::String& text, const std::vector<Screen>& all)
{
    auto t = juce::StringArray::fromTokens (text, " ", {});
    t.removeEmptyStrings();
    const bool full = t[0].startsWithIgnoreCase ("fs");
    if (full) t.remove (0);
    if (t.size() < 2) return {};
    juce::Rectangle<int> b (t[0].getIntValue(), t[1].getIntValue(), t.size() >= 4 ? t[2].getIntValue() : 1, t.size() >= 4 ? t[3].getIntValue() : 1);
    const auto* s = b.isEmpty() ? nullptr : screenAt (b, all);
    if (s == nullptr) return {};
    // Aquellas guardaban mal el tamano normal de una maximizada: si es un sello, uno razonable
    if (full && t.size() >= 4 && b.getWidth() < s->user.getWidth() / 2) b = s->user.withSizeKeepingCentre (s->user.getWidth() * 2 / 3, s->user.getHeight() * 2 / 3);
    return describe (b, full, all);
}

std::optional<Place> load (const juce::PropertiesFile& props, const juce::String& key, const juce::String& oldKey, const std::vector<Screen>& all)
{
    if (auto p = Place::parse (props.getValue (key + "." + layoutOf (all)))) return p;
    const auto last = Place::parse (props.getValue (key));
    if (last)
        for (auto& s : all) if (same (s.pixels, last->screen)) return last;
    if (auto p = oldKey.isNotEmpty() ? parseOld (props.getValue (oldKey), all) : std::nullopt) return p;
    return last;
}

void store (juce::PropertiesFile& props, const juce::String& key, const Place& p, const std::vector<Screen>& all)
{
    props.setValue (key, p.toString());
    props.setValue (key + "." + layoutOf (all), p.toString());
}
} // namespace WindowMemory

using namespace WindowMemory;

WindowKeeper::WindowKeeper (juce::ResizableWindow& w, juce::PropertiesFile& p, juce::String k, juce::String old)
    : window (w), props (p), key (std::move (k)), oldKey (std::move (old)), layout (layoutOf (screens())), normal (w.getBounds())
{
    window.addComponentListener (this);
    startTimer (250);
}

WindowKeeper::~WindowKeeper()
{
    flush();                                                // aqui la ventana ya puede estar a medio borrar: vale lo ultimo que se vio
    window.removeComponentListener (this);
}

void WindowKeeper::flush()
{
    const auto all = screens();
    if (justPlaced || ! seen || (saved && *seen == *saved) || layoutOf (all) != layout) return;
    store (props, key, *seen, all);
    saved = seen;
}

bool WindowKeeper::isMaximised() const
{
    return window.isVisible() && window.isFullScreen();
}

bool WindowKeeper::restore()
{
    const auto p = load (props, key, oldKey, screens());
    if (! p) { normal = window.getBounds(); return false; }
    apply (*p);
    return true;
}

void WindowKeeper::apply (const Place& p)
{
    bool exact = false;
    auto b = resolve (p, screens(), exact);
    if (! window.isResizable()) b = b.withSize (window.getWidth(), window.getHeight());

    if (isMaximised()) window.setFullScreen (false);
    window.setBounds (b);
    target = b;
    normal = window.getBounds();
    checkTarget = justPlaced = true;
    saved = seen = {};

    // Maximizar una ventana que aun no se ve la deja con un tamano cualquiera al restaurarla
    maximiseWhenShown = p.maximised && window.isResizable();
    if (maximiseWhenShown && window.isVisible()) { maximiseWhenShown = false; window.setFullScreen (true); }
}

void WindowKeeper::componentVisibilityChanged (juce::Component&)
{
    if (! window.isVisible()) return flush();
    if (std::exchange (maximiseWhenShown, false)) window.setFullScreen (true);
}

std::optional<Place> WindowKeeper::current()
{
    if (! window.isVisible() || ! window.isOnDesktop() || window.isMinimised() || (isPaused && isPaused())) return {};
    const auto all = screens();
    const bool max = isMaximised();
    if (! max) normal = window.getBounds();

    auto p = describe (normal, max, all);
    if (max)        // se ha podido maximizar en otro monitor que el de su tamano normal
        p.screen = describe (window.getBounds(), true, all).screen;
    return p;
}

void WindowKeeper::saveNow()
{
    if (layoutOf (screens()) != layout) return;             // recien cambiados los monitores: no la ha puesto ahi el usuario
    const auto p = current();
    if (! p || (justPlaced && (seen ? *p == *seen : window.getBounds() == target))) return;
    justPlaced = false;
    seen = p;
    flush();
}

void WindowKeeper::look()
{
    const auto all = screens();

    // Se ha encendido o apagado un monitor: a donde estaba con los que hay ahora
    if (const auto now = layoutOf (all); now != layout)
    {
        layout = now;
        if (isPaused && isPaused()) { if (onScreensChanged) onScreensChanged(); return; }
        if (const auto p = Place::parse (props.getValue (key + "." + layout)); p && ! window.isMinimised()) apply (*p);
        else { saved = seen = {}; checkTarget = false; justPlaced = true; }
        if (onScreensChanged) onScreensChanged();
        return;
    }

    // Al pasar a un monitor con otra escala, Windows puede cambiarle el tamano: se pone otra vez, una sola
    if (std::exchange (checkTarget, false) && window.isVisible() && ! isMaximised() && ! (isPaused && isPaused()) && window.getBounds() != target
        && window.getPosition().getDistanceFrom (target.getPosition()) < 8)
    {
        window.setBounds (target);
        return;
    }

    // Dos veces seguidas en el mismo sitio: ahi la ha dejado. La primera es donde la ha puesto Studio: no se guarda
    const auto p = current();
    if (! p) return;
    if (seen && *seen == *p) return flush();
    if (seen) justPlaced = false;
    seen = p;
}
} // namespace txs
