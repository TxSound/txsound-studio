#include "Folders.h"
#include <map>

namespace txs::Folders
{

static const juce::Identifier txFolder ("txFolder"), txParent ("txParent"), txCollapsed ("txCollapsed"), txHidden ("txHidden"), txHiddenEdit ("txHiddenEdit"), txHiddenMix ("txHiddenMix");

static juce::UndoManager* um (te::AudioTrack& t)    { return &t.edit.getUndoManager(); }

bool isFolder (const te::AudioTrack& t)     { return Routing::isGroup (t) && (bool) t.state.getProperty (txFolder, false); }

te::AudioTrack* add (te::Edit& edit, const juce::String& name)
{
    int n = 1;
    for (auto t : te::getAudioTracks (edit))
        if (isFolder (*t)) ++n;

    auto t = Routing::addGroupTrack (edit, name.isNotEmpty() ? name : "Carpeta " + juce::String (n));

    if (t != nullptr)
        t->state.setProperty (txFolder, true, um (*t));

    return t;
}

te::AudioTrack* parentOf (const te::AudioTrack& t)
{
    const auto id = te::EditItemID::fromVar (t.state[txParent]);

    if (! id.isValid())
        return nullptr;

    auto p = dynamic_cast<te::AudioTrack*> (te::findTrackForID (t.edit, id));
    return p != nullptr && p != &t && isFolder (*p) ? p : nullptr;
}

int repair (te::Edit& e)
{
    // La carpeta que buscaban, por su numero antiguo: la dicen las que salen por ella
    std::map<juce::String, te::AudioTrack*> wanted;
    juce::Array<te::AudioTrack*> lost;

    for (auto* t : te::getAudioTracks (e))
        if (t->state.hasProperty (txParent) && parentOf (*t) == nullptr)
        {
            lost.add (t);
            if (auto* to = dynamic_cast<te::AudioTrack*> (t->getOutput().getDestinationTrack()); to != nullptr && to != t && isFolder (*to))
                wanted[t->state[txParent].toString()] = to;
        }

    int n = 0;
    for (auto* t : lost)
        if (const auto i = wanted.find (t->state[txParent].toString()); i != wanted.end() && ! isInside (*i->second, *t) && i->second != t)
        {
            t->state.setProperty (txParent, i->second->itemID, nullptr);
            ++n;
        }

    // Y seguidas, detras de su carpeta
    for (auto& [old, folder] : wanted)
        for (auto* t : contents (*folder))
            if (lost.contains (t)) moveInto (*t, folder);

    if (n > 0) e.getUndoManager().clearUndoHistory();
    return n;
}

int depth (const te::AudioTrack& t)
{
    int d = 0;
    for (auto p = parentOf (t); p != nullptr && d < 16; p = parentOf (*p)) ++d;
    return d;
}

bool isInside (const te::AudioTrack& t, const te::AudioTrack& folder)
{
    int d = 0;
    for (auto p = parentOf (t); p != nullptr && d < 16; p = parentOf (*p), ++d)
        if (p == &folder)
            return true;

    return false;
}

juce::Array<te::AudioTrack*> contents (te::AudioTrack& folder)
{
    juce::Array<te::AudioTrack*> r;

    for (auto t : te::getAudioTracks (folder.edit))
        if (isInside (*t, folder))
            r.add (t);

    return r;
}

bool isCollapsed (const te::AudioTrack& t)  { return isFolder (t) && (bool) t.state.getProperty (txCollapsed, false); }
void setCollapsed (te::AudioTrack& t, bool c)   { t.state.setProperty (txCollapsed, c, nullptr); }

bool isHidden (const te::AudioTrack& t)     { return isHidden (t, View::edit) && isHidden (t, View::mix); }

bool isHidden (const te::AudioTrack& t, View v)
{
    return (bool) t.state.getProperty (txHidden, false) || (bool) t.state.getProperty (v == View::edit ? txHiddenEdit : txHiddenMix, false);
}

/** Oculta en las dos se guarda como siempre: una version anterior tambien lo entiende. */
static void store (te::AudioTrack& t, bool edit, bool mix)
{
    auto set = [&t] (const juce::Identifier& id, bool on)
    {
        if (on)                             t.state.setProperty (id, true, nullptr);
        else if (t.state.hasProperty (id))  t.state.removeProperty (id, nullptr);
    };
    set (txHidden, edit && mix);
    set (txHiddenEdit, edit && ! mix);
    set (txHiddenMix, mix && ! edit);
}

void setHidden (te::AudioTrack& t, View v, bool hidden)
{
    auto one = [v] (te::AudioTrack& x, bool h) { store (x, v == View::edit ? h : isHidden (x, View::edit), v == View::mix ? h : isHidden (x, View::mix)); };
    one (t, hidden);

    int d = 0;
    for (auto p = parentOf (t); ! hidden && p != nullptr && d < 16; p = parentOf (*p), ++d) one (*p, false);
}

void setHidden (te::AudioTrack& t, bool hidden)
{
    setHidden (t, View::edit, hidden);
    setHidden (t, View::mix, hidden);
}

int numHidden (te::Edit& edit, View v)
{
    int n = 0;

    for (auto t : te::getAudioTracks (edit))
    {
        bool hidden = isHidden (*t, v);
        int d = 0;
        for (auto p = parentOf (*t); ! hidden && p != nullptr && d < 16; p = parentOf (*p), ++d) hidden = isHidden (*p, v);
        n += hidden ? 1 : 0;
    }

    return n;
}

bool isVisible (const te::AudioTrack& t, View v)
{
    if (isHidden (t, v))
        return false;

    int d = 0;
    for (auto p = parentOf (t); p != nullptr && d < 16; p = parentOf (*p), ++d)
        if (isCollapsed (*p) || isHidden (*p, v))
            return false;

    return true;
}

juce::Array<te::AudioTrack*> visibleTracks (te::Edit& edit, View v)
{
    juce::Array<te::AudioTrack*> r;

    for (auto t : te::getAudioTracks (edit))
        if (isVisible (*t, v))
            r.add (t);

    return r;
}

//==============================================================================
/** Lleva a las pistas block (seguidas) justo detras de after; nullptr = antes de la primera pista de audio. */
static void reorder (te::Edit& edit, const juce::Array<te::AudioTrack*>& block, te::AudioTrack* after)
{
    auto parent = block.getFirst()->state.getParent();
    juce::ValueTree previous;

    if (after != nullptr)
    {
        previous = after->state;
    }
    else
    {
        for (auto t : te::getAudioTracks (edit))
        {
            if (! block.contains (t))
            {
                const int first = parent.indexOf (t->state);
                parent.moveChild (parent.indexOf (block.getFirst()->state), first, &edit.getUndoManager());
                previous = block.getFirst()->state;
                break;
            }
        }
    }

    for (auto t : block)
    {
        if (t->state == previous)
            continue;

        const int from = parent.indexOf (t->state);
        const int prev = previous.isValid() ? parent.indexOf (previous) : from - 1;
        const int to = prev < from ? prev + 1 : prev;

        if (from != to)
            parent.moveChild (from, to, &edit.getUndoManager());

        previous = t->state;
    }
}

/** Las pistas de una carpeta van siempre seguidas: corrige «detras de after» para que no parta ninguna. */
static te::AudioTrack* legalPlace (te::AudioTrack* after, te::AudioTrack* parent, const juce::Array<te::AudioTrack*>& block)
{
    if (after == nullptr || after == parent)
        return parent;

    int d = 0;
    auto a = after;

    while (a != nullptr && parentOf (*a) != parent && d++ < 16)
        a = parentOf (*a);

    if (a == nullptr || parentOf (*a) != parent)
        return parent;                  // after no esta en esa carpeta: la primera de dentro

    auto last = a;

    for (auto c : contents (*a))
        if (! block.contains (c))
            last = c;

    return last;
}

bool move (te::AudioTrack& t, te::AudioTrack* after, te::AudioTrack* newParent)
{
    juce::Array<te::AudioTrack*> block { &t };
    block.addArray (contents (t));

    if (newParent != nullptr && (! isFolder (*newParent) || block.contains (newParent)))
        return false;

    if (after != nullptr && block.contains (after))
    {
        // Detras de si misma: se queda donde esta
        auto all = te::getAudioTracks (t.edit);
        const int i = all.indexOf (&t);
        after = i > 0 ? all[i - 1] : nullptr;
    }

    after = legalPlace (after, newParent, block);
    auto oldParent = parentOf (t);

    if (newParent != oldParent)
    {
        if (newParent != nullptr)
        {
            // «Solo llave», «Sin salida», «Solo escucha» y las referencias siguen siendolo: por estar en una carpeta no pueden empezar a sonar en el master
            if (! Routing::hasOwnOutput (t) && ! Routing::setOutput (t, { Routing::Output::Type::group, newParent->itemID.toString(), {} }))
                return false;

            t.state.setProperty (txParent, newParent->itemID, um (t));
        }
        else
        {
            t.state.removeProperty (txParent, um (t));

            // Solo si salia por la carpeta: una salida elegida a mano se respeta
            if (t.getOutput().getDestinationTrack() == oldParent)
                Routing::setOutput (t, {});
        }
    }

    reorder (t.edit, block, after);
    return true;
}

bool moveInto (te::AudioTrack& t, te::AudioTrack* folder)
{
    if (folder != nullptr)
    {
        if (&t == folder || isInside (*folder, t))
            return false;

        te::AudioTrack* last = folder;
        for (auto c : contents (*folder))
            if (c != &t && ! isInside (*c, t))
                last = c;

        return move (t, last, folder);
    }

    auto p = parentOf (t);

    if (p == nullptr)
        return false;

    te::AudioTrack* last = p;
    for (auto c : contents (*p))
        if (c != &t && ! isInside (*c, t))
            last = c;

    return move (t, last, parentOf (*p));
}

bool makeFolder (te::AudioTrack& group)
{
    if (! Routing::isGroup (group) || isFolder (group))
        return false;

    juce::Array<te::AudioTrack*> feeders;

    for (auto t : te::getAudioTracks (group.edit))
        if (t->getOutput().getDestinationTrack() == &group)
            feeders.add (t);

    group.state.setProperty (txFolder, true, um (group));

    for (auto t : feeders)
        moveInto (*t, &group);

    return true;
}

void prepareForDeletion (te::AudioTrack& t)
{
    if (! isFolder (t))
        return;

    auto up = parentOf (t);
    auto out = Routing::currentOutput (t);

    if (out.type == Routing::Output::Type::keyOnly)
        out = {};                               // las pistas no pueden ser "solo llave": al master

    for (auto c : contents (t))
    {
        if (parentOf (*c) != &t)
            continue;

        if (up != nullptr) c->state.setProperty (txParent, up->itemID, um (*c));
        else               c->state.removeProperty (txParent, um (*c));

        if (c->getOutput().getDestinationTrack() == &t)
            Routing::setOutput (*c, out);       // sale por donde salia la carpeta
    }
}

} // namespace txs::Folders
