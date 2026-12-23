#include "HelpCatalog.h"
#include "BinaryData.h"

namespace txs
{

static const juce::Identifier helpProp ("txHelp");

HelpCatalog::HelpCatalog()
{
    root = juce::JSON::parse (juce::String::fromUTF8 (BinaryData::es_json, BinaryData::es_jsonSize));
}

HelpCatalog::Entry HelpCatalog::get (const juce::String& id) const
{
    auto e = root["studio"][juce::Identifier (id)];

    if (! e.isObject())
        return {};

    return { e["t"].toString(), e["x"].toString(), e["pt"].toString(), e["nu"].toString() };
}

juce::StringArray HelpCatalog::ids() const
{
    juce::StringArray r;

    if (auto o = root["studio"].getDynamicObject())
        for (auto& p : o->getProperties())
            r.add (p.name.toString());

    return r;
}

void HelpCatalog::tag (juce::Component& c, const juce::String& id)
{
    c.getProperties().set (helpProp, id);
}

bool HelpCatalog::isTagged (const juce::Component& c, const juce::String& id)      { return c.getProperties()[helpProp].toString() == id; }

juce::String HelpCatalog::findTag (juce::Component* c)
{
    for (; c != nullptr; c = c->getParentComponent())
        if (c->getProperties().contains (helpProp))
            return c->getProperties()[helpProp].toString();

    return {};
}

} // namespace txs
