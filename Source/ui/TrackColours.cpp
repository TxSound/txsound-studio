#include "TrackColours.h"
#include "engine/ClipOps.h"
#include "engine/TrackHelpers.h"

namespace txs::TrackColours
{

const std::vector<Swatch>& palette()
{
    static const std::vector<Swatch> p {
        { juce::Colour (0xffe0524f), "Rojo" },
        { juce::Colour (0xffe8803a), "Naranja" },
        { juce::Colour (0xffe8c547), "Amarillo" },
        { juce::Colour (0xff9bc53d), "Lima" },
        { juce::Colour (0xff4caf6a), "Verde" },
        { juce::Colour (0xff3fa7a0), "Turquesa" },
        { juce::Colour (0xff3fb8d8), "Cian" },
        { juce::Colour (0xff4f8be0), "Azul" },
        { juce::Colour (0xff6c6fe0), "Índigo" },
        { juce::Colour (0xff9b6fd6), "Violeta" },
        { juce::Colour (0xffd86fc0), "Rosa" },
        { juce::Colour (0xffe0708a), "Frambuesa" },
        { juce::Colour (0xffb08a5a), "Marrón" },
        { juce::Colour (0xff8a9aa8), "Pizarra" },
        { juce::Colour (0xffc9cdd2), "Gris claro" },
        { juce::Colour (0xff5d6b7a), "Gris oscuro" },
    };
    return p;
}

juce::Colour forIndex (int n)
{
    return TrackHelpers::defaultColour (n);
}

juce::Colour of (const te::Track& t)
{
    auto c = t.getColour();
    return c.isTransparent() ? txui::accent : c.withAlpha (1.0f);
}

juce::Colour textOn (juce::Colour c)
{
    return c.getPerceivedBrightness() > 0.62f ? juce::Colour (0xff101215) : juce::Colours::white;
}

namespace
{
    std::unique_ptr<juce::Drawable> swatchImage (juce::Colour c)
    {
        juce::Image img (juce::Image::ARGB, 18, 18, true);
        juce::Graphics g (img);
        g.setColour (c);
        g.fillRoundedRectangle (1.0f, 1.0f, 16.0f, 16.0f, 3.0f);
        g.setColour (juce::Colours::white.withAlpha (0.35f));
        g.drawRoundedRectangle (1.0f, 1.0f, 16.0f, 16.0f, 3.0f, 1.0f);
        auto d = std::make_unique<juce::DrawableImage>();
        d->setImage (img);
        return d;
    }

    /** Selector libre: se aplica mientras se mueve y queda en un solo paso de deshacer. */
    class Picker : public juce::Component,
                   private juce::ChangeListener
    {
    public:
        Picker (juce::Colour current, std::function<void (juce::Colour)> f) : apply (std::move (f))
        {
            selector.setCurrentColour (current, juce::dontSendNotification);
            selector.addChangeListener (this);
            addAndMakeVisible (selector);
            setSize (300, 280);
        }

        void resized() override { selector.setBounds (getLocalBounds()); }

    private:
        void changeListenerCallback (juce::ChangeBroadcaster*) override
        {
            apply (selector.getCurrentColour().withAlpha (1.0f));
        }

        std::function<void (juce::Colour)> apply;
        juce::ColourSelector selector { juce::ColourSelector::showColourAtTop
                                      | juce::ColourSelector::showSliders
                                      | juce::ColourSelector::showColourspace };
    };
}

void addToMenu (juce::PopupMenu& menu, te::Track& track, juce::Component* target, const juce::Array<te::AudioTrack*>& all)
{
    juce::PopupMenu colours;
    te::Track::Ptr t (&track);
    juce::Array<te::Track::Ptr> set;
    for (auto a : all) set.add (a);
    if (set.isEmpty()) set.add (t);
    const auto current = track.getColour().withAlpha (1.0f);

    for (auto& s : palette())
    {
        juce::PopupMenu::Item item (T (s.name));
        item.image = swatchImage (s.colour);
        item.isTicked = current == s.colour;
        item.action = [set, c = s.colour]
        {
            set.getFirst()->edit.getUndoManager().beginNewTransaction (T ("Color de pista"));
            for (auto& x : set) x->setColour (c);
        };
        colours.addItem (std::move (item));
    }

    colours.addSeparator();
    juce::Component::SafePointer<juce::Component> safeTarget (target);
    colours.addItem (T ("Otro color…"), [t, set, safeTarget]
    {
        if (t == nullptr || safeTarget == nullptr)
            return;

        t->edit.getUndoManager().beginNewTransaction (T ("Color de pista"));
        juce::CallOutBox::launchAsynchronously (std::make_unique<Picker> (of (*t), [set] (juce::Colour c) { for (auto& x : set) x->setColour (c); }),
                                                safeTarget->getScreenBounds(), nullptr);
    });

    menu.addSubMenu (T ("Color de pista"), colours);
}

juce::Colour of (const te::MarkerClip& m)
{
    const auto c = Markers::colour (m);
    return ! c.isTransparent() ? c : Markers::isCycle (m) ? txui::accent : txui::warm;
}

juce::PopupMenu markerMenu (const juce::Array<te::MarkerClip*>& markers, std::function<void()> onChange, juce::Component* target)
{
    juce::PopupMenu menu;

    if (markers.isEmpty())
        return menu;

    juce::Array<Markers::Ptr> keep;
    for (auto m : markers) keep.add (m);

    auto change = [keep, onChange] (juce::Colour c)
    {
        for (auto& m : keep) Markers::setColour (*m, c);
        if (onChange) onChange();
    };
    auto begin = [keep] { keep.getFirst()->edit.getUndoManager().beginNewTransaction (T ("Color de marcador")); };

    const auto current = Markers::colour (*markers.getFirst());
    menu.addItem (T ("El de siempre"), true, current.isTransparent(), [begin, change] { begin(); change ({}); });
    menu.addSeparator();

    for (auto& s : palette())
    {
        juce::PopupMenu::Item item (T (s.name));
        item.image = swatchImage (s.colour);
        item.isTicked = current == s.colour;
        item.action = [begin, change, c = s.colour] { begin(); change (c); };
        menu.addItem (std::move (item));
    }

    menu.addSeparator();
    juce::Component::SafePointer<juce::Component> safeTarget (target);
    menu.addItem (T ("Otro color…"), [begin, change, safeTarget, now = of (*markers.getFirst())]
    {
        if (safeTarget == nullptr)
            return;

        begin();
        juce::CallOutBox::launchAsynchronously (std::make_unique<Picker> (now, change), safeTarget->getScreenBounds(), nullptr);
    });
    return menu;
}

void addToMenu (juce::PopupMenu& menu, const juce::Array<te::Clip*>& clips)
{
    if (clips.isEmpty())
        return;

    juce::Array<te::Clip::Ptr> keep;
    for (auto c : clips) keep.add (c);

    auto apply = [keep] (juce::Colour c)
    {
        keep.getFirst()->edit.getUndoManager().beginNewTransaction (T ("Color de clip"));
        for (auto& k : keep) ClipOps::setColour (*k, c);
    };

    const auto current = ClipOps::colour (*clips.getFirst());
    juce::PopupMenu colours;
    colours.addItem (T ("Como la pista"), true, current.isTransparent(), [apply] { apply ({}); });
    colours.addSeparator();

    for (auto& s : palette())
    {
        juce::PopupMenu::Item item (T (s.name));
        item.image = swatchImage (s.colour);
        item.isTicked = current == s.colour;
        item.action = [apply, c = s.colour] { apply (c); };
        colours.addItem (std::move (item));
    }

    menu.addSubMenu (T ("Color de clip"), colours);
}

} // namespace txs::TrackColours
