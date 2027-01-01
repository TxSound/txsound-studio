#include "UiScale.h"
#include "Menus.h"

namespace txs
{

namespace UiScale
{
static int current = 100, helpPoints = 15;

const std::vector<int>& steps()         { static const std::vector<int> v { 100, 110, 125, 150, 175, 200 }; return v; }
const std::vector<int>& helpSizes()     { static const std::vector<int> v { 13, 15, 18, 22, 26 }; return v; }
int percent()                           { return current; }
int helpSize()                          { return helpPoints; }
juce::ChangeBroadcaster& changes()      { static juce::ChangeBroadcaster b; return b; }

juce::Rectangle<int> screenFor (const juce::Component* c)
{
    auto& displays = juce::Desktop::getInstance().getDisplays();
    auto d = c != nullptr && c->isOnDesktop() ? displays.getDisplayForRect (c->getScreenBounds()) : displays.getPrimaryDisplay();
    return d != nullptr ? d->userArea : juce::Rectangle<int> (1920, 1040);
}

void set (int p, juce::PropertiesFile& props)
{
    p = juce::jlimit (100, 200, p);
    props.setValue ("txUiScale", p);

    if (p == current)
        return;

    // Cada ventana conserva su sitio y su tamano en la pantalla: lo que cambia es cuanto cabe dentro
    struct Item { juce::Component::SafePointer<juce::DocumentWindow> w; juce::Rectangle<int> bounds; bool full, wasShown; };
    std::vector<Item> windows;
    auto& desktop = juce::Desktop::getInstance();

    for (int i = 0; i < desktop.getNumComponents(); ++i)
        if (auto w = dynamic_cast<juce::DocumentWindow*> (desktop.getComponent (i)))
        {
            const bool full = w->isFullScreen();
            if (full) w->setFullScreen (false);
            windows.push_back ({ w, w->getBounds(), full, w->isVisible() });
        }

    const float ratio = (float) current / (float) p;
    current = p;
    desktop.setGlobalScaleFactor ((float) p / 100.0f);

    for (auto& i : windows)
        if (i.w != nullptr)
        {
            // Los cuadros de ajustes crecen; las ventanas de trabajo se quedan como estaban
            const bool dialog = dynamic_cast<juce::DialogWindow*> (i.w.getComponent()) != nullptr;
            auto b = dialog ? i.bounds.withCentre ((i.bounds.getCentre().toFloat() * ratio).toInt()) : (i.bounds.toFloat() * ratio).toNearestInt();
            const auto* d = desktop.getDisplays().getDisplayForPoint (b.getCentre());
            i.w->setBounds (b.constrainedWithin (d != nullptr ? d->userArea.withTrimmedTop (30) : screenFor (nullptr)));
            if (i.full) i.w->setFullScreen (true);
        }

    changes().sendSynchronousChangeMessage();
}

void load (juce::PropertiesFile& props)
{
    current = juce::jlimit (100, 200, props.getIntValue ("txUiScale", 100));
    helpPoints = juce::jlimit (12, 30, props.getIntValue ("txHelpSize", 15));
    juce::Desktop::getInstance().setGlobalScaleFactor ((float) current / 100.0f);
}

void setHelpSize (int points, juce::PropertiesFile& props)
{
    helpPoints = juce::jlimit (12, 30, points);
    props.setValue ("txHelpSize", helpPoints);
    changes().sendSynchronousChangeMessage();
}

static juce::String helpName (int points)
{
    return points == 13 ? T ("Pequeño") : points == 15 ? T ("Normal") : points == 18 ? T ("Grande") : points == 22 ? T ("Muy grande") : T ("Enorme (proyector)");
}

void addSizeMenu (juce::PopupMenu& menu, AppContext& ctx)
{
    auto& props = ctx.studio.getEngine().getPropertyStorage().getPropertiesFile();
    juce::PopupMenu size;

    // En diferido: el menu tiene que haberse cerrado antes de cambiar la escala
    for (int p : steps())
        size.addItem (juce::String (p) + " %", true, p == current, [p, &props] { juce::MessageManager::callAsync ([p, &props] { set (p, props); }); });

    menu.addSubMenu (T ("Tamaño de la interfaz"), size);
}

void addHelpMenu (juce::PopupMenu& menu, AppContext& ctx)
{
    auto& props = ctx.studio.getEngine().getPropertyStorage().getPropertiesFile();
    juce::PopupMenu help;

    for (int h : helpSizes())
        help.addItem (helpName (h), true, h == helpPoints, [h, &props] { setHelpSize (h, props); });

    menu.addSubMenu (T ("Texto de la barra de ayuda"), help);
}

namespace
{
    struct Fitted : juce::Component
    {
        Fitted (std::unique_ptr<juce::Component> c, juce::Rectangle<int> screen) : natural (c->getLocalBounds()), content (c.get())
        {
            const int bar = view.getScrollBarThickness();
            view.setViewedComponent (c.release(), true);
            addAndMakeVisible (view);
            const bool tall = natural.getHeight() > screen.getHeight(), wide = natural.getWidth() > screen.getWidth();
            setSize (juce::jmin (screen.getWidth(), natural.getWidth() + (tall ? bar : 0)), juce::jmin (screen.getHeight(), natural.getHeight() + (wide ? bar : 0)));
        }

        void resized() override
        {
            const int bar = view.getScrollBarThickness();
            const bool tall = natural.getHeight() > getHeight(), wide = natural.getWidth() > getWidth() - (tall ? bar : 0);
            view.setBounds (getLocalBounds());
            content->setSize (juce::jmax (natural.getWidth(), getWidth() - (tall ? bar : 0)), juce::jmax (natural.getHeight(), getHeight() - (wide ? bar : 0)));
        }

        juce::Rectangle<int> natural;
        juce::Component* content;
        juce::Viewport view;
    };
}

std::unique_ptr<juce::Component> fitted (std::unique_ptr<juce::Component> c, juce::Rectangle<int> screen)
{
    screen = screen.withTrimmedTop (40).reduced (6, 4);       // barra de titulo y bordes

    if (c->getWidth() <= screen.getWidth() && c->getHeight() <= screen.getHeight())
        return c;

    return std::make_unique<Fitted> (std::move (c), screen);
}
} // namespace UiScale

//==============================================================================
InterfaceSettings::InterfaceSettings (AppContext& c) : ctx (c)
{
    for (int p : UiScale::steps()) scale.addItem (juce::String (p) + " %", p);
    for (int h : UiScale::helpSizes()) help.addItem (UiScale::helpName (h), h);

    auto& props = ctx.studio.getEngine().getPropertyStorage().getPropertiesFile();
    scale.onChange = [this, &props] { juce::MessageManager::callAsync ([p = scale.getSelectedId(), &props] { if (p > 0) UiScale::set (p, props); }); };
    help.onChange = [this, &props] { if (help.getSelectedId() > 0) UiScale::setHelpSize (help.getSelectedId(), props); };

    info.setText (T ("Todo crece a la vez: la regla de timecode, los nombres de los clips, los botones de pista, la barra de inicio, final y duración, "
                     "los menús y el mezclador. Se suma a la escala de pantalla de Windows.\n\n"
                     "También está en el menú Ver, para cambiarlo deprisa al conectar un proyector. Las ventanas de los plugins conservan "
                     "su propio tamaño: cada fabricante pone el ajuste en su plugin."), juce::dontSendNotification);
    info.setColour (juce::Label::textColourId, txui::dim);
    info.setJustificationType (juce::Justification::topLeft);

    for (juce::Component* k : { (juce::Component*) &scaleLabel, (juce::Component*) &helpLabel, (juce::Component*) &info, (juce::Component*) &scale, (juce::Component*) &help, (juce::Component*) &promo })
        addAndMakeVisible (k);

    promo.setToggleState (Menus::isPromoShown(), juce::dontSendNotification);
    promo.setTooltip (T ("Sin él, sus órdenes siguen funcionando con su tecla."));
    promo.onClick = [this, &props] { Menus::setPromoShown (promo.getToggleState(), props); ctx.commands.commandStatusChanged(); };

    UiScale::changes().addChangeListener (this);
    changeListenerCallback (nullptr);
}

InterfaceSettings::~InterfaceSettings()     { UiScale::changes().removeChangeListener (this); }

void InterfaceSettings::changeListenerCallback (juce::ChangeBroadcaster*)
{
    scale.setSelectedId (UiScale::percent(), juce::dontSendNotification);
    help.setSelectedId (UiScale::helpSize(), juce::dontSendNotification);
}

void InterfaceSettings::resized()
{
    auto r = getLocalBounds().reduced (18);

    for (auto [l, c] : { std::pair (&scaleLabel, &scale), { &helpLabel, &help } })
    {
        auto row = r.removeFromTop (30);
        l->setBounds (row.removeFromLeft (210));
        c->setBounds (row.removeFromLeft (220).reduced (0, 1));
        r.removeFromTop (8);
    }

    promo.setBounds (r.removeFromTop (28));
    r.removeFromTop (8);
    info.setBounds (r.removeFromTop (180));
}

} // namespace txs
