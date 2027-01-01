#include "ShortcutEditor.h"
#include "Menus.h"
#include "Notice.h"
#include "PlayKey.h"
#include "Dialogs.h"

namespace txs
{

/** Tapa la tabla y espera una tecla. Si ya es de otra funcion, pregunta antes de quitarsela. */
class ShortcutEditor::Capture : public juce::Component
{
public:
    Capture (ShortcutEditor& o, juce::CommandID c, const juce::String& n) : owner (o), cmd (c), name (n)
    {
        setWantsKeyboardFocus (true);
        PlayKey::keepsKeys (*this);
        addChildComponent (yes);
        addAndMakeVisible (no);
        yes.setWantsKeyboardFocus (false);
        no.setWantsKeyboardFocus (false);
        yes.onClick = [this] { finish (true); };
        no.onClick = [this] { finish (false); };
    }

    bool keyPressed (const juce::KeyPress& k) override
    {
        if (k == juce::KeyPress::escapeKey)
        {
            finish (false);
            return true;
        }

        if (key.isValid() && k == juce::KeyPress::returnKey)     // confirma la pregunta
        {
            finish (true);
            return true;
        }

        key = k;
        const auto other = Shortcuts::commandFor (owner.current, key);

        if (other == 0 || other == cmd)
        {
            finish (true);
            return true;
        }

        question = T ("«") + Shortcuts::keyText (key) + T ("» ya es la tecla de «") + owner.ctx.commands.getNameOfCommand (other) + T ("».");
        yes.setVisible (true);
        repaint();
        return true;
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colour (0xf0101215));
        g.setColour (txui::accent);
        g.drawRect (getLocalBounds(), 1);
        auto r = getLocalBounds().reduced (24).withTrimmedBottom (getHeight() / 2 - 10);
        g.setFont (juce::FontOptions (17.0f, juce::Font::bold));
        g.setColour (txui::text);
        g.drawFittedText (question.isEmpty() ? T ("Pulsa la tecla para «") + name + T ("»") : question, r.removeFromBottom (56), juce::Justification::centred, 2);
    }

    void resized() override
    {
        auto r = getLocalBounds().withTrimmedTop (getHeight() / 2 + 4).removeFromTop (32).withSizeKeepingCentre (330, 30);
        yes.setBounds (r.removeFromLeft (160));
        no.setBounds (r.removeFromRight (160));
    }

private:
    void finish (bool ok)
    {
        // Se borra a si mismo: nada despues de esto
        juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<ShortcutEditor> (&owner), ok, c = cmd, k = key]
        {
            if (safe == nullptr) return;
            safe->capturing.reset();
            if (ok) safe->assign (c, k);
            safe->table.grabKeyboardFocus();
        });
    }

    ShortcutEditor& owner;
    juce::CommandID cmd;
    juce::String name, question;
    juce::KeyPress key;
    juce::TextButton yes { T ("Cambiarla") }, no { T ("Cancelar") };
};

ShortcutEditor::ShortcutEditor (AppContext& c, std::function<void()> changedFn)
    : ctx (c), onChanged (std::move (changedFn)), current (Dialogs::getShortcutProfile (c.studio.getEngine()))
{
    for (juce::Component* k : { (juce::Component*) &label, (juce::Component*) &profile, (juce::Component*) &search, (juce::Component*) &table, (juce::Component*) &hint })
        addAndMakeVisible (k);

    for (auto* b : { &copyButton, &renameButton, &removeButton, &importButton, &exportButton, &assignButton, &clearButton, &restoreButton })
        addAndMakeVisible (b);

    hint.setColour (juce::Label::textColourId, txui::dim);
    hint.setText (T ("Doble clic en una función: asignarle una tecla."), juce::dontSendNotification);
    search.setTextToShowWhenEmpty (T ("Buscar función o tecla"), txui::dim);
    search.onTextChange = [this] { refresh(); };

    auto& h = table.getHeader();
    const auto flags = juce::TableHeaderComponent::visible | juce::TableHeaderComponent::resizable;
    h.addColumn (T ("Menú"), 1, 110, 80, 200, flags);
    h.addColumn (T ("Función"), 2, 370, 150, 900, flags);
    h.addColumn ("Teclas", 3, 220, 100, 900, flags);
    h.setStretchToFitActive (true);
    h.setColour (juce::TableHeaderComponent::backgroundColourId, juce::Colour (0xff252930));
    h.setColour (juce::TableHeaderComponent::textColourId, txui::dim);
    h.setColour (juce::TableHeaderComponent::outlineColourId, txui::border);
    h.setColour (juce::TableHeaderComponent::highlightColourId, juce::Colour (0xff30353e));
    table.setModel (this);
    table.setRowHeight (24);
    table.setColour (juce::ListBox::backgroundColourId, juce::Colour (0xff15181c));

    profile.onChange = [this]
    {
        const auto ids = Shortcuts::getProfileIds();
        if (juce::isPositiveAndBelow (profile.getSelectedItemIndex(), ids.size()))
            choose (ids[profile.getSelectedItemIndex()]);
    };

    copyButton.onClick = [this]
    {
        askName (T ("Nuevo perfil, copia de «") + Shortcuts::getProfileName (current) + T ("»"), "Mi perfil", [this] (const juce::String& n)
        {
            choose (Shortcuts::createOwn (n, current));
        });
    };
    renameButton.onClick = [this]
    {
        askName (T ("Cambiar nombre"), Shortcuts::getProfileName (current), [this] (const juce::String& n)
        {
            Shortcuts::renameOwn (current, n);
            changed();
        });
    };
    removeButton.onClick = [this]
    {
        txs::danger (T ("Eliminar perfil"), T ("¿Eliminar el perfil «") + Shortcuts::getProfileName (current) + T ("»? No se puede deshacer."), T ("Eliminar"), this,
                     [safe = juce::Component::SafePointer<ShortcutEditor> (this)]
        {
            if (safe == nullptr) return;
            Shortcuts::removeOwn (safe->current);
            safe->choose (Shortcuts::getProfileIds()[0]);
        });
    };
    exportButton.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> (T ("Guardar el perfil de atajos"), juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
                      .getChildFile (juce::File::createLegalFileName (Shortcuts::getProfileName (current)) + ".txatajos"), "*.txatajos");
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
                              [this] (const juce::FileChooser& f)
        {
            if (f.getResult() != juce::File() && ! Shortcuts::exportOwn (current, f.getResult()))
                txs::notice (juce::MessageBoxIconType::WarningIcon, "Atajos", T ("No se ha podido guardar el archivo."));
        });
    };
    importButton.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> (T ("Abrir un perfil de atajos"), juce::File::getSpecialLocation (juce::File::userDocumentsDirectory), "*.txatajos");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this] (const juce::FileChooser& f)
        {
            if (f.getResult() == juce::File()) return;

            if (const auto id = Shortcuts::importOwn (f.getResult()); id.isNotEmpty())
                choose (id);
            else
                txs::notice (juce::MessageBoxIconType::WarningIcon, "Atajos", T ("Ese archivo no es un perfil de atajos de Studio."));
        });
    };

    assignButton.onClick = [this] { capture(); };
    clearButton.onClick = [this]
    {
        if (const auto cmd = selected(); cmd != 0 && ensureOwn()) { Shortcuts::removeKeys (current, cmd); changed(); }
    };
    restoreButton.onClick = [this]
    {
        if (const auto cmd = selected(); cmd != 0) { Shortcuts::restoreKeys (current, cmd); changed(); }
    };

    fillProfiles();
    refresh();
}

ShortcutEditor::~ShortcutEditor() = default;

void ShortcutEditor::resized()
{
    auto r = getLocalBounds().reduced (10);
    auto top = r.removeFromTop (30);
    label.setBounds (top.removeFromLeft (52));
    profile.setBounds (top.removeFromLeft (220).reduced (0, 1));
    top.removeFromLeft (8);
    copyButton.setBounds (top.removeFromLeft (120).reduced (2, 1));
    renameButton.setBounds (top.removeFromLeft (130).reduced (2, 1));
    removeButton.setBounds (top.removeFromLeft (90).reduced (2, 1));
    r.removeFromTop (6);
    auto second = r.removeFromTop (28);
    search.setBounds (second.removeFromLeft (272));
    second.removeFromLeft (8);
    importButton.setBounds (second.removeFromLeft (120).reduced (2, 0));
    exportButton.setBounds (second.removeFromLeft (130).reduced (2, 0));
    r.removeFromTop (8);
    auto bottom = r.removeFromBottom (32);
    assignButton.setBounds (bottom.removeFromLeft (150).reduced (2, 1));
    clearButton.setBounds (bottom.removeFromLeft (150).reduced (2, 1));
    restoreButton.setBounds (bottom.removeFromLeft (150).reduced (2, 1));
    hint.setBounds (bottom.withTrimmedLeft (8));
    r.removeFromBottom (6);
    table.setBounds (r);

    if (capturing != nullptr)
        capturing->setBounds (r);
}

void ShortcutEditor::fillProfiles()
{
    profile.clear (juce::dontSendNotification);
    const auto ids = Shortcuts::getProfileIds();
    bool ownHeading = false;

    for (int i = 0; i < ids.size(); ++i)
    {
        if (Shortcuts::isOwn (ids[i]) && ! std::exchange (ownHeading, true))
            profile.addSectionHeading (T ("Propios"));

        profile.addItem (Shortcuts::isOwn (ids[i]) ? Shortcuts::getProfileName (ids[i]) : T ("Estilo ") + Shortcuts::getProfileName (ids[i]), i + 1);
    }

    profile.setSelectedId (juce::jmax (0, ids.indexOf (current)) + 1, juce::dontSendNotification);
}

void ShortcutEditor::choose (const juce::String& id)
{
    current = id;
    Dialogs::setShortcutProfile (ctx.studio.getEngine(), id);
    changed();
}

/** Los de fabrica no se tocan: el primer cambio hace una copia propia. */
bool ShortcutEditor::ensureOwn()
{
    if (! Shortcuts::isOwn (current))
    {
        current = Shortcuts::createOwn ("Mi perfil (" + Shortcuts::getProfileName (current) + ")", current);
        Dialogs::setShortcutProfile (ctx.studio.getEngine(), current);
    }

    return true;
}

void ShortcutEditor::assign (juce::CommandID cmd, const juce::KeyPress& k)
{
    if (! k.isValid() || ! ensureOwn())
        return;

    Shortcuts::addKey (current, cmd, k);
    changed();
}

void ShortcutEditor::changed()
{
    Shortcuts::saveOwn (ctx.studio.getEngine().getPropertyStorage().getPropertiesFile());

    Shortcuts::applyProfile (ctx.commands, current);

    if (onChanged)
        onChanged();

    fillProfiles();
    refresh();
}

void ShortcutEditor::refresh()
{
    const auto keep = selected();
    const auto wanted = search.getText().trim();
    rows.clear();

    for (auto& menu : Menus::all())
        for (auto& item : menu.items)
        {
            if (item.kind != Menus::Item::Kind::command) continue;
            const auto cmd = item.id;
            const auto category = Menus::routeOf (cmd);
            juce::StringArray keys;
            for (auto& k : Shortcuts::keysOf (current, cmd))
                keys.add (Shortcuts::keyText (k));

            Row row { cmd, category, ctx.commands.getNameOfCommand (cmd), keys.joinIntoString ("   ·   ") };

            if (wanted.isEmpty() || (category + " " + row.name + " " + row.keys).containsIgnoreCase (wanted))
                rows.push_back (row);
        }

    // Buscar tambien mira el menu: primero, las que se llaman asi
    if (wanted.isNotEmpty())
        std::stable_partition (rows.begin(), rows.end(), [&] (const Row& r) { return r.name.containsIgnoreCase (wanted); });

    table.updateContent();
    table.deselectAllRows();

    for (size_t i = 0; i < rows.size(); ++i)
        if (rows[i].cmd == keep)
            table.selectRow ((int) i);

    updateButtons();
    table.repaint();
}

juce::CommandID ShortcutEditor::selected() const
{
    const int r = table.getSelectedRow();
    return juce::isPositiveAndBelow (r, (int) rows.size()) ? rows[(size_t) r].cmd : 0;
}

void ShortcutEditor::updateButtons()
{
    const bool own = Shortcuts::isOwn (current), any = selected() != 0;
    renameButton.setEnabled (own);
    removeButton.setEnabled (own);
    exportButton.setEnabled (own);
    assignButton.setEnabled (any);
    clearButton.setEnabled (any && Shortcuts::hasKey (current, selected()));
    restoreButton.setEnabled (any && own);
}

void ShortcutEditor::capture()
{
    const int r = table.getSelectedRow();

    if (! juce::isPositiveAndBelow (r, (int) rows.size()))
        return;

    capturing = std::make_unique<Capture> (*this, rows[(size_t) r].cmd, rows[(size_t) r].name);
    addAndMakeVisible (*capturing);
    capturing->setBounds (table.getBounds());
    capturing->grabKeyboardFocus();
}

void ShortcutEditor::askName (const juce::String& title, const juce::String& initial, std::function<void (const juce::String&)> done)
{
    auto* w = new juce::AlertWindow (title, {}, juce::MessageBoxIconType::NoIcon, this);
    w->addTextEditor ("name", initial, T ("Nombre"));
    w->addButton (T ("Aceptar"), 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton (T ("Cancelar"), 0, juce::KeyPress (juce::KeyPress::escapeKey));
    w->setLookAndFeel (&ctx.lnf);
    w->enterModalState (true, juce::ModalCallbackFunction::create ([w, done, safe = juce::Component::SafePointer<ShortcutEditor> (this)] (int r)
    {
        if (r == 1 && safe != nullptr && w->getTextEditorContents ("name").trim().isNotEmpty())
            done (w->getTextEditorContents ("name"));
    }), true);
}

void ShortcutEditor::paintRowBackground (juce::Graphics& g, int row, int, int, bool sel)
{
    if (sel)                    g.fillAll (txui::accent.withAlpha (0.2f));
    else if (row % 2 == 1)      g.fillAll (juce::Colours::white.withAlpha (0.02f));
}

void ShortcutEditor::paintCell (juce::Graphics& g, int row, int column, int w, int h, bool)
{
    if (! juce::isPositiveAndBelow (row, (int) rows.size())) return;
    auto& r = rows[(size_t) row];
    g.setColour (column == 1 ? txui::dim : column == 2 ? txui::text : txui::accent);
    g.setFont (juce::FontOptions (14.0f));
    g.drawText (column == 1 ? r.category : column == 2 ? r.name : r.keys, 6, 0, w - 8, h, juce::Justification::centredLeft, true);
}

void ShortcutEditor::cellDoubleClicked (int row, int, const juce::MouseEvent&)
{
    table.selectRow (row);
    capture();
}

} // namespace txs
