#include "SessionName.h"
#include "VersionName.h"
#include "ScriptText.h"

namespace txs::SessionName
{
static const juce::Identifier promoId ("txPromo");

static bool isDate (const juce::String& w)
{
    if (w.length() != 6 || ! w.containsOnly ("0123456789")) return false;
    const int m = w.substring (2, 4).getIntValue(), d = w.substring (4).getIntValue();
    return m >= 1 && m <= 12 && d >= 1 && d <= 31;
}

static bool isMonth (const juce::String& w)
{
    static const juce::StringArray months { "enero", "febrero", "marzo", "abril", "mayo", "junio", "julio", "agosto", "septiembre", "octubre", "noviembre", "diciembre" };
    const auto s = ScriptText::simple (w);
    if (s.length() == 3) for (auto& m : months) if (m.startsWith (s)) return true;
    return months.contains (s);
}

static juce::StringArray wordsOf (const juce::String& s)
{
    auto w = juce::StringArray::fromTokens (s.trim(), " _", {});
    w.removeEmptyStrings();
    return w;
}

juce::String promoIn (const juce::String& name)
{
    auto w = wordsOf (name);
    const auto all = w;
    if (w.size() > 1 && isDate (w[0])) w.remove (0);
    if (w.size() > 2 && w[w.size() - 1].length() == 4 && w[w.size() - 1].startsWith ("20") && w[w.size() - 1].containsOnly ("0123456789") && isMonth (w[w.size() - 2])) w.removeRange (w.size() - 2, 2);
    else if (w.size() > 1 && isDate (all[0]) && isMonth (w[w.size() - 1])) w.remove (w.size() - 1);
    return (w.isEmpty() ? all : w).joinIntoString (" ");
}

juce::String dateIn (const juce::String& name)
{
    const auto w = wordsOf (name);
    return isDate (w[0]) ? w[0] : juce::String();
}

juce::String dateOf (juce::Time t)      { return t.formatted ("%y%m%d"); }

juce::String withDate (const juce::String& name, juce::Time t)
{
    return dateIn (name).isNotEmpty() || name.trim().isEmpty() ? name : dateOf (t) + " " + name.trim();
}

juce::String promo (te::Edit& e, const juce::File& f)
{
    const auto s = e.state[promoId].toString().trim();
    return s.isNotEmpty() ? s : VersionName::tidy (promoIn (f.getFileNameWithoutExtension()));
}

void setPromo (te::Edit& e, const juce::String& s)
{
    if (s.trim().isEmpty()) e.state.removeProperty (promoId, nullptr); else e.state.setProperty (promoId, VersionName::tidy (s), nullptr);
}

juce::String date (const juce::File& f)
{
    const auto d = dateIn (f.getFileNameWithoutExtension());
    return d.isNotEmpty() ? d : dateOf (f.existsAsFile() ? f.getCreationTime() : juce::Time::getCurrentTime());
}
} // namespace txs::SessionName
