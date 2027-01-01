#include "engine/Listen.h"
#include "MainKey.h"
#include "engine/Reference.h"
#include "ExportDialog.h"
#include "TemplateUi.h"
#include "engine/Guide.h"
#include "engine/Markers.h"
#include "engine/Mp3.h"
#include "engine/Routing.h"
#include "engine/Templates.h"

namespace txs
{
//==============================================================================
//  Lista con casillas
//==============================================================================
CheckList::CheckList()
{
    list.setModel (this);
    list.setRowHeight (24);
    list.setColour (juce::ListBox::backgroundColourId, juce::Colour (0xff15181c));
    addAndMakeVisible (list);
}

void CheckList::enablementChanged()     { list.repaint(); }

void CheckList::setItems (std::vector<Item> i)
{
    items = std::move (i);
    list.updateContent();
    list.repaint();
}

void CheckList::setChecked (std::function<bool (const Item&)> f)
{
    for (auto& i : items) i.on = f (i);
    list.repaint();
    if (onChange) onChange();
}

juce::Array<te::EditItemID> CheckList::checked() const
{
    juce::Array<te::EditItemID> r;
    for (auto& i : items) if (i.on) r.add (i.id);
    return r;
}

void CheckList::paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool)
{
    if (! juce::isPositiveAndBelow (row, (int) items.size())) return;

    // Cada fila borra lo suyo entero: sin eso, al cambiar o al desplazar quedaba debajo el texto de antes
    g.fillAll (juce::Colour (0xff15181c));
    const auto& i = items[(size_t) row];
    const float strength = isEnabled() ? 1.0f : 0.45f;
    auto box = juce::Rectangle<float> (8.0f, (float) h * 0.5f - 7.0f, 14.0f, 14.0f);
    g.setColour ((i.on ? txui::accent : txui::dim).withMultipliedAlpha (strength));
    g.drawRoundedRectangle (box, 3.0f, 1.2f);

    if (i.on)
        g.fillRoundedRectangle (box.reduced (3.0f), 1.5f);

    auto r = juce::Rectangle<int> (30, 0, w - 36, h);
    g.setFont (juce::FontOptions (12.0f));
    g.setColour (txui::dim.withMultipliedAlpha (strength));
    g.drawText (i.detail, r.removeFromRight (juce::jmin (190, r.getWidth() / 2)), juce::Justification::centredRight, true);
    g.setColour (txui::text.withMultipliedAlpha (strength));
    g.setFont (juce::FontOptions (14.0f));
    g.drawText (i.name, r, juce::Justification::centredLeft, true);
}

void CheckList::listBoxItemClicked (int row, const juce::MouseEvent&)
{
    if (! juce::isPositiveAndBelow (row, (int) items.size())) return;
    items[(size_t) row].on = ! items[(size_t) row].on;
    list.repaintRow (row);
    if (onChange) onChange();
}

//==============================================================================
//  Exportar
//==============================================================================
namespace
{
struct FormatChoice { const char* name; Exporter::Type type; int bits; };
constexpr FormatChoice formats[] = { { "WAV 24 bits", Exporter::Type::wav, 24 },
                                     { "WAV 16 bits (con dither)", Exporter::Type::wav, 16 },
                                     { "WAV 32 bits (coma flotante)", Exporter::Type::wav, 32 },
                                     { "AIFF 24 bits", Exporter::Type::aiff, 24 },
                                     { "AIFF 16 bits (con dither)", Exporter::Type::aiff, 16 },
                                     { "FLAC 24 bits", Exporter::Type::flac, 24 },
                                     { "FLAC 16 bits (con dither)", Exporter::Type::flac, 16 },
                                     { "OGG Vorbis 320 kbps", Exporter::Type::ogg, 32 },
                                     { "MP3 320 kbps", Exporter::Type::mp3, 320 },
                                     { "MP3 192 kbps", Exporter::Type::mp3, 192 } };
constexpr int rates[] = { 44100, 48000, 88200, 96000 };
constexpr int levelLoudness = 1, levelPeak = 2, levelNone = 3;
constexpr int bySession = 1, byRange = 2, byLoop = 3, byCycles = 4;
}

ExportComponent::ExportComponent (AppContext& c, Selection s) : ctx (c), selection (s)
{
    auto e = ctx.edit();
    jassert (e != nullptr);

    for (auto [l, text] : { std::pair (&whatLabel, "Qué piezas"), { &channelLabel, "Qué sale de cada una" }, { &folderLabel, "Carpeta" },
                            { &patternLabel, "Nombre" }, { &formatLabel, "Formato" }, { &rateLabel, "Frecuencia" }, { &levelLabel, "Nivel de la mezcla" }, { &presetLabel, "Norma" },
                            { &targetLabel, "Objetivo (LUFS)" }, { &tpLabel, "Techo (dBTP)" }, { &queueLabel, "Cola" } })
    {
        l->setText (T (text), juce::dontSendNotification);
        l->setColour (juce::Label::textColourId, txui::dim);
        addAndMakeVisible (l);
    }

    // --- Piezas
    what.addItem (T ("Toda la sesión"), bySession);
    what.addItem (T ("El tramo o los clips seleccionados"), byRange);
    what.addItem (T ("La zona de ciclo"), byLoop);
    what.addItem (T ("Marcadores de ciclo"), byCycles);
    const auto loop = e->getTransport().getLoopRange();
    what.setItemEnabled (byRange, selection.end > selection.start);
    what.setItemEnabled (byLoop, loop.getLength() > te::TimeDuration());
    what.setItemEnabled (byCycles, ! Markers::getCycles (*e).isEmpty());
    // En la sesion entera, con la cola; en lo que tiene que durar exacto, no
    what.onChange = [this] { tail.setToggleState (what.getSelectedId() == bySession, juce::dontSendNotification); update(); };
    tail.onClick = [this] { update(); };
    for (int s : { 2, 5, 10, 20, 30, 60 }) tailMost.addItem (T ("Máximo ") + juce::String (s) + " s", s);
    tailMost.onChange = [this] { update(); };
    for (auto* c : std::initializer_list<juce::Component*> { &tail, &tailMost }) { HelpCatalog::tag (*c, "export.tail"); addAndMakeVisible (c); }
    HelpCatalog::tag (what, "export.pieces");
    HelpCatalog::tag (cycles, "export.pieces");
    addAndMakeVisible (what);
    addAndMakeVisible (cycles);

    std::vector<CheckList::Item> list;
    for (auto m : Markers::getCycles (*e))
        list.push_back ({ m->itemID, m->getName(), Fmt::minSec (Markers::endOf (*m) - Markers::timeOf (*m)), true });
    cycles.setItems (std::move (list));
    cycles.onChange = [this] { update(); };

    // --- Mezcla y pistas
    list = { { {}, T ("Mezcla (master)"), {}, true } };
    for (auto t : te::getAudioTracks (*e))
    {
        if (Reference::is (*t) || Listen::is (*t)) continue;       // solo son para escuchar
        const auto k = Routing::kind (*t);
        const auto out = Routing::currentOutput (*t);
        list.push_back ({ t->itemID, t->getName(), juce::String (k == Routing::Kind::fx ? "Efectos" : k == Routing::Kind::group ? "Grupo"
                                                                   : k == Routing::Kind::instrument ? "Instrumento" : "Audio") + T (" → ") + out.label, false });
    }
    channels.setItems (std::move (list));
    channels.onChange = [this] { update(); };
    HelpCatalog::tag (channels, "export.channels");
    addAndMakeVisible (channels);

    mixOnly.onClick = [this] { channels.setChecked ([] (auto& i) { return ! i.id.isValid(); }); };
    allStems.onClick = [this]
    {
        juce::Array<te::EditItemID> ids;
        if (auto ed = ctx.edit()) for (auto t : Exporter::stems (*ed)) ids.add (t->itemID);
        channels.setChecked ([ids] (auto& i) { return i.id.isValid() ? ids.contains (i.id) : i.on; });
    };
    allTracks.onClick = [this]
    {
        juce::Array<te::EditItemID> ids;
        if (auto ed = ctx.edit())
            for (auto t : te::getAudioTracks (*ed))
                if (Routing::isSourceTrack (*t) && ! Reference::is (*t) && ! Listen::is (*t)) ids.add (t->itemID);
        channels.setChecked ([ids] (auto& i) { return i.id.isValid() ? ids.contains (i.id) : i.on; });
    };
    HelpCatalog::tag (allStems, "export.stems");
    HelpCatalog::tag (allTracks, "export.channels");

    // --- Archivo
    folder.setMinimumHorizontalScale (0.7f);
    chooseButton.onClick = [this] { chooseFolder(); };
    pattern.onTextChange = [this] { update(); };
    HelpCatalog::tag (pattern, "export.names");
    HelpCatalog::tag (tokens, "export.names");
    tokens.onClick = [this]
    {
        juce::PopupMenu m;
        for (auto [text, token] : { std::pair ("Nombre de la sesión", "{sesion}"), { "Nombre de la pieza (el marcador de ciclo)", "{pieza}" },
                                    { "Mezcla o nombre de la pista", "{canal}" }, { "Fecha de la sesión (AAMMDD)", "{fecha}" }, { "Nombre de la promo", "{promo}" },
                                    { "Duración de la pieza", "{duracion}" }, { "Nombre de la versión", "{version}" }, { "Número de orden", "{n}" } })
            m.addItem (T (text) + "   " + token, [this, t = juce::String (token)] { pattern.insertTextAtCaret (t); });
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (tokens));
    };

    for (int i = 0; i < juce::numElementsInArray (formats); ++i)
        if (formats[i].type != Exporter::Type::mp3 || Mp3::available())
            format.addItem (T (formats[i].name), i + 1);
    for (auto* c : std::initializer_list<juce::Component*> { &format, &rate, &mono })
        HelpCatalog::tag (*c, "export.format");
    for (auto* c : std::initializer_list<juce::Component*> { &folder, &chooseButton, &replace, &revealButton })
        HelpCatalog::tag (*c, "export.folder");
    format.onChange = [this] { update(); };

    for (auto r : rates)
        rate.addItem (juce::String (r / 1000.0, r % 1000 == 0 ? 0 : 1).replaceCharacter ('.', ',') + " kHz", r);
    rate.onChange = [this] { update(); };
    mono.onClick = [this] { update(); };
    replace.onClick = [this] { update(); };

    // --- Sonoridad
    level.addItem (T ("Sonoridad + techo de pico real"), levelLoudness);
    level.addItem (T ("Solo pico real"), levelPeak);
    level.addItem (T ("Sin normalizar"), levelNone);
    level.onChange = [this] { update(); };
    for (auto* c : std::initializer_list<juce::Component*> { &level, &preset, &target })
        HelpCatalog::tag (*c, "export.loudness");
    for (auto& l : Templates::loudness()) preset.addItem (juce::String::fromUTF8 (l.name) + " (" + juce::String (juce::roundToInt (l.lufs)) + " LUFS / -1 dBTP)", l.id);
    preset.addItem ("Personalizada", 4);
    preset.onChange = [this] { applyPreset(); };
    HelpCatalog::tag (tp, "export.truepeak");

    for (auto* ed : { &target, &tp })
    {
        ed->setInputRestrictions (6, "-0123456789.,");
        ed->onTextChange = [this] { preset.setSelectedId (4, juce::dontSendNotification); };
    }

    // --- Cola
    queueList.setModel (this);
    queueList.setRowHeight (26);
    queueList.setColour (juce::ListBox::backgroundColourId, juce::Colour (0xff15181c));
    HelpCatalog::tag (queueList, "export.queue");
    for (auto* c : { &addButton, &removeButton, &queueButton, &clearDoneButton, &clearButton })
        HelpCatalog::tag (*c, "export.queue");
    HelpCatalog::tag (templatesButton, "export.templates");
    templatesButton.onClick = [this] { templatesMenu(); };
    addButton.onClick = [this] { addToQueue(); };
    removeButton.onClick = [this] { removeSelected(); };
    exportButton.onClick = [this] { exportNow(); };
    queueButton.onClick = [this] { exportQueue(); };
    clearDoneButton.onClick = [this] { clearQueue (true); };
    clearButton.onClick = [this] { clearQueue (false); };
    cleanButton.onClick = [this] { clean(); };
    HelpCatalog::tag (cleanButton, "export.clean");
    HelpCatalog::tag (warn, "export.check");
    warn.setColour (juce::Label::textColourId, txui::warm);
    warn.setFont (juce::FontOptions (12.5f));
    warn.setMinimumHorizontalScale (0.8f);
    warn.setJustificationType (juce::Justification::topLeft);
    revealButton.onClick = [this] { if (reveal != juce::File()) reveal.revealToUser(); };
    revealButton.setEnabled (false);

    report.setMultiLine (true);
    report.setReadOnly (true);
    report.setFont (juce::FontOptions (13.5f));

    for (auto* comp : std::initializer_list<juce::Component*> { &mixOnly, &allStems, &allTracks, &folder, &chooseButton, &pattern, &tokens, &format, &rate,
                                                                &mono, &replace, &level, &preset, &target, &tp, &queueList, &addButton, &removeButton, &clearDoneButton, &clearButton,
                                                                &exportButton, &queueButton, &revealButton, &templatesButton, &cleanButton, &report, &names, &warn })
        addAndMakeVisible (comp);

    names.setColour (juce::Label::textColourId, txui::dim);
    names.setFont (juce::FontOptions (12.5f));
    names.setJustificationType (juce::Justification::topLeft);

    show (Exporter::last (*e));
    refreshQueue();
    HelpCatalog::tag (*this, "export.mix");
    setSize (980, 720);
}

/** Lo ultimo elegido en la sesion; la primera vez, la mezcla con la sonoridad de la plantilla. */
void ExportComponent::show (const std::optional<Exporter::Job>& last)
{
    auto e = ctx.edit();
    Exporter::Job j;

    if (last)
        j = *last;
    else
    {
        j.folder = e->editFileRetriever().getParentDirectory().getChildFile ("Exportaciones");
        j.level = Templates::hasLoudnessTarget (*e) ? Exporter::Level::loudness : Exporter::Level::peak;
        j.lufs = Templates::getLoudnessTarget (*e);
        j.truePeak = Templates::getTruePeakCeiling (*e);
    }

    tailMost.setSelectedId (10, juce::dontSendNotification);
    for (int s : { 2, 5, 10, 20, 30, 60 }) if (std::abs (j.tailSeconds - s) < 0.5) tailMost.setSelectedId (s, juce::dontSendNotification);
    destination = j.folder;
    pattern.setText (j.pattern, juce::dontSendNotification);

    for (int i = 0; i < juce::numElementsInArray (formats); ++i)
        if (formats[i].type == j.format.type && (formats[i].bits == (j.format.type == Exporter::Type::mp3 ? (j.format.kbps > 256 ? 320 : 192) : j.format.bits)
                                                 || j.format.type == Exporter::Type::ogg))
            format.setSelectedId (i + 1, juce::dontSendNotification);

    rate.setSelectedId (juce::roundToInt (j.format.rate), juce::dontSendNotification);
    mono.setToggleState (j.format.mono, juce::dontSendNotification);
    replace.setToggleState (j.replace, juce::dontSendNotification);
    level.setSelectedId (j.level == Exporter::Level::loudness ? levelLoudness : j.level == Exporter::Level::peak ? levelPeak : levelNone, juce::dontSendNotification);
    target.setText (juce::String (j.lufs, 1), juce::dontSendNotification);
    tp.setText (juce::String (j.truePeak, 1), juce::dontSendNotification);
    int known = 4;
    if (std::abs (j.truePeak + 1.0f) < 0.05f) for (auto& l : Templates::loudness()) if (std::abs (j.lufs - l.lufs) < 0.05f) known = l.id;
    preset.setSelectedId (known, juce::dontSendNotification);
    channels.setChecked ([&j] (auto& i) { return i.id.isValid() ? j.tracks.contains (i.id) : j.mix; });

    // Si se viene de elegir un tramo o hay marcadores de ciclo, se propone eso
    const bool cyclesBefore = last && last->what == Exporter::What::cycles && what.isItemEnabled (byCycles);

    if (selection.cycle.isValid() && what.isItemEnabled (byCycles))
    {
        what.setSelectedId (byCycles, juce::dontSendNotification);
        cycles.setChecked ([this] (auto& i) { return i.id == selection.cycle; });
    }
    else
        what.setSelectedId (selection.isRange ? byRange : cyclesBefore ? byCycles : bySession, juce::dontSendNotification);

    // Si es el mismo tipo de trabajo que la ultima vez, como se dejo
    const auto now = job().what;
    tail.setToggleState (last && last->what == now ? last->tail : now == Exporter::What::session, juce::dontSendNotification);

    update();
}

Exporter::Job ExportComponent::job() const
{
    Exporter::Job j;
    const int w = what.getSelectedId();
    j.what = w == byCycles ? Exporter::What::cycles : w == bySession ? Exporter::What::session : Exporter::What::range;

    if (w == byRange)
    {
        j.start = selection.start;
        j.end = selection.end;
    }
    else if (auto e = ctx.edit(); w == byLoop && e != nullptr)
    {
        const auto loop = e->getTransport().getLoopRange();
        j.start = loop.getStart().inSeconds();
        j.end = loop.getEnd().inSeconds();
    }

    j.cycles = cycles.checked();
    j.tracks = channels.checked();
    j.mix = j.tracks.contains (te::EditItemID());
    j.tracks.removeAllInstancesOf (te::EditItemID());

    const auto& f = formats[juce::jmax (0, format.getSelectedId() - 1)];
    j.format = { f.type, f.bits, (double) juce::jmax (44100, rate.getSelectedId()), mono.getToggleState() };

    if (f.type == Exporter::Type::mp3)
    {
        j.format.bits = 24;
        j.format.kbps = f.bits;
    }

    j.folder = destination;
    j.pattern = pattern.getText();
    j.replace = replace.getToggleState();
    j.tail = tail.getToggleState();
    j.tailSeconds = juce::jmax (2, tailMost.getSelectedId());
    j.level = level.getSelectedId() == levelLoudness ? Exporter::Level::loudness : level.getSelectedId() == levelPeak ? Exporter::Level::peak : Exporter::Level::none;
    j.lufs = juce::jlimit (-60.0f, 0.0f, target.getText().replaceCharacter (',', '.').getFloatValue());
    j.truePeak = juce::jlimit (-20.0f, 0.0f, tp.getText().replaceCharacter (',', '.').getFloatValue());
    return j;
}

void ExportComponent::update()
{
    auto e = ctx.edit();
    if (e == nullptr) return;

    tailMost.setEnabled (tail.getToggleState());

    // El MP3 no pasa de 48 kHz
    const bool mp3 = formats[juce::jmax (0, format.getSelectedId() - 1)].type == Exporter::Type::mp3;
    for (int r : { 88200, 96000 }) rate.setItemEnabled (r, ! mp3);
    if (mp3 && rate.getSelectedId() > 48000) rate.setSelectedId (rate.getSelectedId() == 88200 ? 44100 : 48000, juce::dontSendNotification);

    const auto j = job();
    cycles.setEnabled (what.getSelectedId() == byCycles);
    folder.setText (destination.getFullPathName(), juce::dontSendNotification);
    level.setEnabled (j.mix);
    tp.setEnabled (j.mix && j.level != Exporter::Level::none);

    for (auto* c : std::initializer_list<juce::Component*> { &preset, &target })
        c->setEnabled (j.mix && j.level == Exporter::Level::loudness);

    // Lo que no cuenta en este modo se ve apagado
    for (auto* c : std::initializer_list<juce::Component*> { &preset, &target, &tp })
        c->setAlpha (c->isEnabled() ? 1.0f : 0.4f);

    const auto files = Exporter::preview (*e, j);
    juce::String s;

    if (files.isEmpty())
        s = T ("Elige al menos una pieza, y la mezcla o alguna pista.");
    else
    {
        s = files.size() == 1 ? juce::String ("1 archivo:\n") : juce::String (files.size()) + " archivos:\n";
        s << files.joinIntoString ("\n", 0, 4);
        if (files.size() > 4) s << T ("\n… y ") << files.size() - 4 << T (" más");
    }

    names.setText (s, juce::dontSendNotification);
    names.setTooltip (files.joinIntoString ("\n", 0, 40));
    const auto look = files.isEmpty() ? juce::StringArray() : Exporter::check (*e, j);
    warn.setText (look.joinIntoString ("\n"), juce::dontSendNotification);
    warn.setTooltip (look.joinIntoString ("\n"));
    exportButton.setEnabled (! files.isEmpty());
    MainKey::accept (exportButton, ! replace.getToggleState());         // Intro, nunca si va a sustituir archivos
    addButton.setEnabled (! files.isEmpty());
}

void ExportComponent::applyPreset()
{
    if (preset.getSelectedId() == 4) return;
    for (auto& l : Templates::loudness()) if (l.id == preset.getSelectedId()) target.setText (juce::String (l.lufs, 1), false);

    tp.setText ("-1.0", false);
}

void ExportComponent::chooseFolder()
{
    chooser = std::make_unique<juce::FileChooser> (T ("Carpeta de la exportación"), destination);
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                          [this] (const juce::FileChooser& fc)
                          {
                              if (fc.getResult() != juce::File())
                              {
                                  destination = fc.getResult();
                                  update();
                              }
                          });
}

//==============================================================================
void ExportComponent::remember (const Exporter::Job& j)
{
    if (auto e = ctx.edit())
    {
        Exporter::setLast (*e, j);

        // Lo que se entrega es tambien lo que miran los medidores
        if (j.mix && j.level == Exporter::Level::loudness)
            Templates::setLoudnessTarget (*e, j.lufs, j.truePeak, preset.getText());
        else if (j.mix && j.level == Exporter::Level::peak)
            Templates::setNoLoudnessTarget (*e, j.truePeak);
    }
}

void ExportComponent::refreshQueue()
{
    queue.clear();
    if (auto e = ctx.edit()) queue = Exporter::queue (*e);
    queueList.updateContent();
    queueList.repaint();
    queueButton.setEnabled (! queue.empty());
    removeButton.setEnabled (! queue.empty());
    clearButton.setEnabled (! queue.empty());
    clearDoneButton.setEnabled (std::any_of (queue.begin(), queue.end(), [this] (auto& j) { return isDone (j); }));
}

bool ExportComponent::isDone (const Exporter::Job& j) const
{
    const auto s = status.find (j.id);
    return s != status.end() ? s->second == T ("Hecho") : j.done;
}

void ExportComponent::clearQueue (bool onlyDone)
{
    auto e = ctx.edit();
    if (e == nullptr) return;
    for (auto& j : queue) if (! onlyDone || isDone (j)) { Exporter::removeFromQueue (*e, j.id); status.erase (j.id); }
    refreshQueue();
}

void ExportComponent::clean()
{
    clearQueue (false);
    status.clear();
    report.clear();
    selection = {};
    what.setItemEnabled (byRange, false);
    show ({});
    cycles.setChecked ([] (auto&) { return false; });
    update();
}

void ExportComponent::addToQueue()
{
    auto e = ctx.edit();
    if (e == nullptr) return;

    const auto j = job();
    remember (j);
    Exporter::addToQueue (*e, j);
    refreshQueue();
    queueList.selectRow ((int) queue.size() - 1);
}

void ExportComponent::templatesMenu()
{
    juce::PopupMenu m, remove;

    m.addSectionHeader (T ("Generales"));
    for (auto& t : UserTemplates::generalExports())
        m.addItem (t.label(), [this, t] { load (t); });

    const auto own = UserTemplates::exports();
    if (! own.empty()) m.addSectionHeader (T ("De tus perfiles"));
    for (auto& t : own)
    {
        m.addItem (t.label(), [this, t] { load (t); });
        remove.addItem (t.label(), [t] { t.file.moveToTrash(); });
    }

    if (m.getNumItems() > 0) m.addSeparator();
    m.addItem (T ("Guardar lo que hay en la ventana…"), exportButton.isEnabled(), false, [this] { saveTemplate (false); });
    m.addItem (T ("Guardar toda la cola…"), ! queue.empty(), false, [this] { saveTemplate (true); });
    if (remove.getNumItems() > 0) m.addSubMenu (T ("Borrar una"), remove);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (templatesButton).withDeletionCheck (*this));
}

/** Con un trabajo, a la ventana; con varios, a la cola. */
void ExportComponent::load (const UserTemplates::Entry& t)
{
    auto e = ctx.edit();
    if (e == nullptr) return;

    juce::StringArray missing;
    const auto jobs = UserTemplates::loadExport (*e, t, missing);
    juce::String s;

    if (jobs.empty())
        s = T ("La plantilla «") + t.name + T ("» está vacía o dañada.");
    else if (jobs.size() == 1)
    {
        selection = {};
        show (jobs[0]);
        s = T ("Plantilla «") + t.name + T ("» cargada.");
    }
    else
    {
        for (auto& j : jobs) Exporter::addToQueue (*e, j);
        refreshQueue();
        s = T ("Plantilla «") + t.name + T ("»: ") + juce::String ((int) jobs.size()) + T (" trabajos añadidos a la cola.");
    }

    if (! missing.isEmpty()) s << T ("\nEn esta sesión no hay ninguna pista llamada ") << missing.joinIntoString (", ") << ".";
    for (auto& j : jobs)
        if (j.what == Exporter::What::cycles && j.cycles.isEmpty()) { s << T ("\nPide los marcadores de ciclo, y esta sesión no tiene."); break; }
    report.setText (s, false);
}

void ExportComponent::saveTemplate (bool wholeQueue)
{
    const auto jobs = wholeQueue ? queue : std::vector<Exporter::Job> { job() };
    const auto session = ctx.studio.getSessionFile();
    TemplateUi::askName (ctx, T ("Plantilla de exportación"), T ("Guarda las pistas por su nombre, el formato, la carpeta, los nombres de archivo y el nivel."), {},
                         [] (const juce::String& p, const juce::String& n)
                         {
                             for (auto& t : UserTemplates::exports()) if (t.profile.equalsIgnoreCase (p) && t.name.equalsIgnoreCase (n)) return true;
                             return false;
                         },
                         [c = &ctx, session, jobs] (const juce::String& p, const juce::String& n)
                         {
                             if (c->edit() == nullptr || c->studio.getSessionFile() != session) return juce::Result::fail (T ("La sesión ya no está abierta."));
                             return UserTemplates::saveExport (*c->edit(), jobs, p, n);
                         },
                         [sp = juce::Component::SafePointer<ExportComponent> (this)] { if (sp != nullptr) sp->report.setText (T ("Plantilla guardada."), false); });
}

void ExportComponent::removeSelected()
{
    const int row = queueList.getSelectedRow();
    auto e = ctx.edit();

    if (e != nullptr && juce::isPositiveAndBelow (row, (int) queue.size()))
    {
        Exporter::removeFromQueue (*e, queue[(size_t) row].id);
        refreshQueue();
    }
}

juce::String ExportComponent::reportOf (const Exporter::Job& j, const Exporter::Result& r)
{
    juce::String s;

    if (r.error.isNotEmpty())   s << T ("✘ ") << r.error << "\n";
    if (r.cancelled)            s << T ("Cancelado. No queda ningún archivo a medias.\n");

    for (auto& f : r.files)
    {
        s << T ("✔ ") << f.file.getFileName() << "   " << Fmt::minSec (f.seconds);

        if (f.silent)
            s << T ("   en silencio");
        else if (f.measured)
        {
            if (f.lufs > -70.0f) s << "   " << juce::String (f.lufs, 1) << " LUFS";
            s << "   " << juce::String (f.truePeak, 1) << " dBTP";
            if (j.format.type == Exporter::Type::mp3) s << T (" ya descodificado");
            if (f.channel.isEmpty() && j.level != Exporter::Level::none) s << T ("   (ganancia ") << Fmt::db (f.gainDb) << " dB)";
        }

        for (auto& n : Exporter::notes (j, f)) s << T ("\n     ✘ ") << n;
        s << "\n";
    }

    for (auto& w : r.warnings)
        s << w << "\n";

    return s;
}

/** false: cancelado, no se sigue con los demas. */
bool ExportComponent::runJob (const Exporter::Job& j)
{
    auto e = ctx.edit();
    if (e == nullptr) return false;

    const auto r = Exporter::run (*e, j);

    if (! r.files.empty())
        reveal = r.files.front().file;

    if (r.ok)
        Guide::exported (*e);

    if (j.id.isNotEmpty())
    {
        if (r.ok) Exporter::setDone (*e, j.id);
        status[j.id] = r.ok ? T ("Hecho") : r.cancelled ? T ("Cancelado") : T ("Error");
    }

    report.moveCaretToEnd();
    report.insertTextAtCaret (reportOf (j, r) + "\n");
    revealButton.setEnabled (reveal != juce::File());
    queueList.repaint();
    return ! r.cancelled;
}

void ExportComponent::exportNow()
{
    const auto j = job();
    remember (j);
    report.clear();
    runJob (j);
    update();       // los nombres pueden haber cambiado: ya existen
}

void ExportComponent::exportQueue()
{
    report.clear();
    status.clear();
    const auto jobs = queue;

    for (auto& j : jobs)
        if (! runJob (j))
            break;

    refreshQueue();
    update();
}

//==============================================================================
void ExportComponent::paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected)
{
    auto e = ctx.edit();
    if (e == nullptr || ! juce::isPositiveAndBelow (row, (int) queue.size())) return;

    if (selected) g.fillAll (txui::accent.withAlpha (0.2f));

    const auto& j = queue[(size_t) row];
    const auto it = status.find (j.id);
    const auto s = it != status.end() ? it->second : T (j.done ? "Hecho" : "Pendiente");
    auto r = juce::Rectangle<int> (8, 0, w - 16, h);
    g.setFont (juce::FontOptions (13.0f));
    g.setColour (s == T ("Hecho") ? txui::ok : s == T ("Error") ? txui::hot : txui::dim);
    g.drawText (s, r.removeFromRight (80), juce::Justification::centredRight);
    g.setColour (txui::text);
    g.drawText (juce::String (row + 1) + ".  " + Exporter::describe (*e, j), r, juce::Justification::centredLeft, true);
}

void ExportComponent::listBoxItemDoubleClicked (int row, const juce::MouseEvent&)
{
    if (juce::isPositiveAndBelow (row, (int) queue.size()))
        queue[(size_t) row].folder.revealToUser();
}

void ExportComponent::resized()
{
    auto r = getLocalBounds().reduced (14);

    auto bottom = r.removeFromBottom (34);
    exportButton.setBounds (bottom.removeFromRight (150));
    bottom.removeFromRight (8);
    queueButton.setBounds (bottom.removeFromRight (150));
    bottom.removeFromRight (8);
    addButton.setBounds (bottom.removeFromRight (150));
    revealButton.setBounds (bottom.removeFromLeft (170));
    bottom.removeFromLeft (8);
    removeButton.setBounds (bottom.removeFromLeft (150));
    r.removeFromBottom (8);

    report.setBounds (r.removeFromBottom (110));
    r.removeFromBottom (8);
    queueList.setBounds (r.removeFromBottom (92));
    {
        auto head = r.removeFromBottom (26);
        templatesButton.setBounds (head.removeFromRight (130).withTrimmedBottom (3));
        cleanButton.setBounds (head.removeFromRight (90).withTrimmedBottom (3).withTrimmedRight (6));
        clearButton.setBounds (head.removeFromRight (116).withTrimmedBottom (3).withTrimmedRight (6));
        clearDoneButton.setBounds (head.removeFromRight (156).withTrimmedBottom (3).withTrimmedRight (6));
        queueLabel.setBounds (head);
    }
    r.removeFromBottom (4);

    auto left = r.removeFromLeft (r.getWidth() * 46 / 100);
    r.removeFromLeft (18);

    // Izquierda: piezas y canales
    whatLabel.setBounds (left.removeFromTop (22));
    what.setBounds (left.removeFromTop (28));
    left.removeFromTop (6);
    {
        auto t = left.removeFromTop (26);
        tailMost.setBounds (t.removeFromRight (130));
        tail.setBounds (t);
    }
    left.removeFromTop (6);
    cycles.setBounds (left.removeFromTop (juce::jmax (72, left.getHeight() * 32 / 100)));
    left.removeFromTop (6);
    channelLabel.setBounds (left.removeFromTop (22));
    auto quick = left.removeFromBottom (28);
    left.removeFromBottom (6);
    const int w = quick.getWidth() / 3;
    mixOnly.setBounds (quick.removeFromLeft (w).withTrimmedRight (6));
    allStems.setBounds (quick.removeFromLeft (w).withTrimmedRight (6));
    allTracks.setBounds (quick);
    channels.setBounds (left);

    // Derecha: archivo y sonoridad
    constexpr int labelW = 118;
    auto row = [&r] { auto l = r.removeFromTop (28); r.removeFromTop (6); return l; };
    auto l = row(); folderLabel.setBounds (l.removeFromLeft (labelW)); chooseButton.setBounds (l.removeFromRight (96)); folder.setBounds (l);
    l = row(); patternLabel.setBounds (l.removeFromLeft (labelW)); tokens.setBounds (l.removeFromRight (96)); l.removeFromRight (6); pattern.setBounds (l);
    l = row(); formatLabel.setBounds (l.removeFromLeft (labelW)); format.setBounds (l.removeFromLeft (230));
    l = row(); rateLabel.setBounds (l.removeFromLeft (labelW)); rate.setBounds (l.removeFromLeft (110)); l.removeFromLeft (12); mono.setBounds (l);
    l = row(); l.removeFromLeft (labelW); replace.setBounds (l);
    l = row(); levelLabel.setBounds (l.removeFromLeft (labelW)); level.setBounds (l.removeFromLeft (260));
    l = row(); presetLabel.setBounds (l.removeFromLeft (labelW)); preset.setBounds (l);
    l = row(); targetLabel.setBounds (l.removeFromLeft (labelW)); target.setBounds (l.removeFromLeft (70));
    l.removeFromLeft (20); tpLabel.setBounds (l.removeFromLeft (100)); tp.setBounds (l.removeFromLeft (70));
    warn.setBounds (r.removeFromBottom (juce::jmin (64, r.getHeight() / 2)));
    names.setBounds (r);
}
} // namespace txs
