#include "VersionName.h"
#include "ui/Text.h"

using tx::T;

namespace txs::VersionName
{
namespace
{
const char* const days[] { "lunes", "martes", "miercoles", "jueves", "viernes", "sabado", "domingo" };
const char* const months[] { "enero", "febrero", "marzo", "abril", "mayo", "junio", "julio", "agosto", "septiembre", "octubre", "noviembre", "diciembre" };
const char* const hours[] { "", "una", "dos", "tres", "cuatro", "cinco", "seis", "siete", "ocho", "nueve", "diez", "once", "doce" };

juce::String plain (const juce::String& s)
{
    return s.toLowerCase().replaceCharacters (T ("áàäâéèëêíìïîóòöôúùüûñç"), "aaaaeeeeiiiioooouuuunc");
}

int dayOf (const juce::String& w)
{
    for (int i = 0; i < 7; ++i) if (w == days[i] || w == juce::String (days[i]) + "s") return i;
    return -1;
}

int monthOf (const juce::String& w)
{
    if (w == "setiembre") return 8;
    for (int i = 0; i < 12; ++i) if (w == months[i]) return i;
    return -1;
}

bool isNumber (const juce::String& w)       { return w.isNotEmpty() && w.containsOnly ("0123456789"); }

struct Phrase
{
    juce::StringArray words, shape;         // shape: las mismas, con los datos en su lugar
    int day = -1, number = 0, month = -1;
    juce::String hour;
    int from = -1, to = -1;                 // lo que se ha entendido

    void used (int a, int b)                { from = from < 0 ? a : juce::jmin (from, a); to = juce::jmax (to, b); }
};

juce::StringArray wordsOf (const juce::String& s)
{
    juce::StringArray r;
    juce::String now;
    const auto t = plain (s);
    for (int i = 0; i <= t.length(); ++i)
    {
        const auto c = i < t.length() ? t[i] : (juce::juce_wchar) ' ';
        const bool digit = juce::CharacterFunctions::isDigit (c);
        // «22:00» y «22.00» son una palabra; «22h», dos
        if (juce::CharacterFunctions::isLetterOrDigit (c) && (now.isEmpty() || juce::CharacterFunctions::isDigit (now.getLastCharacter()) == digit)) now << juce::String::charToString (c);
        else if ((c == ':' || c == '.') && isNumber (now) && i + 1 < t.length() && juce::CharacterFunctions::isDigit (t[i + 1])) now << ":";
        else if (digit && now.endsWithChar (':')) now << juce::String::charToString (c);
        else
        {
            if (now.isNotEmpty()) r.add (now);
            now = juce::CharacterFunctions::isLetterOrDigit (c) ? juce::String::charToString (c) : juce::String();
        }
    }
    return r;
}

/** La hora, en cuatro cifras. Despues de «a las», o escrita con dos puntos. */
void findHour (Phrase& p)
{
    auto& w = p.words;
    auto says = [&] (int i, const char* x) { return i >= 0 && i < w.size() && w[i] == x; };
    auto put = [&] (int a, int b, int h, int m)
    {
        p.hour = juce::String ((h % 24) * 100 + m).paddedLeft ('0', 4);
        p.shape.set (a, "{hora}");
        for (int i = a + 1; i <= b; ++i) p.shape.set (i, {});
        p.used (a, b);
    };

    for (int i = 0; i < w.size(); ++i)
    {
        if (says (i, "medianoche")) return put (i, i, 0, 0);
        if (says (i, "mediodia") && ! says (i - 1, "del")) return put (i, i, 12, 0);
        const bool after = (says (i - 1, "las") || says (i - 1, "la")) && says (i - 2, "a");
        int h = -1, m = 0;
        if (w[i].containsChar (':') && isNumber (w[i].upToFirstOccurrenceOf (":", false, false)))
        {
            h = w[i].getIntValue();
            m = w[i].fromFirstOccurrenceOf (":", false, false).getIntValue();
        }
        else if (after && isNumber (w[i])) h = w[i].getIntValue();
        else if (after) for (int k = 1; k <= 12; ++k) if (w[i] == hours[k]) h = k;
        if (h < 0 || h > 24 || m > 59) continue;

        int last = i;
        if (says (last + 1, "y") && says (last + 2, "media"))       { m = 30; last += 2; }
        else if (says (last + 1, "y") && says (last + 2, "cuarto")) { m = 15; last += 2; }
        else if (says (last + 1, "menos") && says (last + 2, "cuarto")) { m = 45; h = (h + 23) % 24; last += 2; }
        if (says (last + 1, "h") || says (last + 1, "horas") || says (last + 1, "hs")) ++last;
        if ((says (last + 1, "de") || says (last + 1, "por")) && says (last + 2, "la") && last + 3 < w.size())
        {
            const auto& part = w[last + 3];
            if (part == "tarde" && h < 12)      h += 12;
            else if (part == "noche")           h = h == 12 ? 0 : h < 12 ? h + 12 : h;
            if (part == "tarde" || part == "noche" || part == "madrugada" || part == "manana") last += 3;
        }
        else if (w.contains ("noche") && h >= 6 && h < 12) h += 12;       // «esta noche a las diez»
        return put (i, last, h, m);
    }
}

/** Cuantas palabras ocupa la regla desde ahi; 0 si no se cumple. */
int matches (Phrase& p, const juce::String& rule, int at)
{
    int i = at;
    int day = p.day, number = p.number, month = p.month;
    for (auto& token : juce::StringArray::fromTokens (rule, " ", {}))
    {
        if (token.startsWithChar ('!')) { if (i > 0 && p.words[i - 1] == token.substring (1)) return 0; continue; }
        if (i >= p.words.size() || p.shape[i].isEmpty()) return 0;
        const auto& w = p.words[i];
        if (token == "{dia}")       { if ((day = dayOf (w)) < 0) return 0; }
        else if (token == "{num}")  { if (! isNumber (w) || (number = w.getIntValue()) < 1 || number > 31) return 0; }
        else if (token == "{mes}")  { if ((month = monthOf (w)) < 0) return 0; }
        else
        {
            bool any = false;
            for (auto& x : juce::StringArray::fromTokens (token, "|", {})) any = any || (x.endsWithChar ('*') ? w.startsWith (x.dropLastCharacters (1)) : w == x);
            if (! any) return 0;
        }
        ++i;
    }
    p.day = day;
    p.number = number;
    p.month = month;
    return i - at;
}

juce::String filled (const juce::String& name, const Phrase& p)
{
    auto day = p.day >= 0 ? juce::String (days[p.day]).toUpperCase() : juce::String();
    return name.replace ("{DIAS}", day.isEmpty() || day.endsWithChar ('S') ? day : day + "S").replace ("{DIA}", day.substring (0, 3)).replace ("{NUM}", juce::String (p.number))
               .replace ("{MES}", p.month >= 0 ? juce::String (months[p.month]).substring (0, 3).toUpperCase() : juce::String()).replace ("{HORA}", p.hour);
}

struct Read { Phrase phrase; juce::String name, shape; };

Read read (const juce::String& text, const Rules& rules)
{
    Read r;
    auto& p = r.phrase;
    p.words = wordsOf (text);
    p.shape = p.words;
    findHour (p);

    juce::String date;
    for (auto& rule : rules.date)
    {
        for (int i = 0; i < p.words.size() && date.isEmpty(); ++i)
            if (const int n = matches (p, plain (rule.when), i); n > 0) { date = rule.name; p.used (i, i + n - 1); }
        if (date.isNotEmpty()) break;
    }

    juce::StringArray parts;
    for (int i = 0; i < p.words.size(); ++i)
        for (auto& rule : rules.first)
            if (const int n = matches (p, plain (rule.when), i); n > 0) { parts.add (rule.name); p.used (i, i + n - 1); i += n - 1; break; }

    parts.removeDuplicates (false);
    if (date.isNotEmpty()) parts.add (date);
    if (p.hour.isNotEmpty()) parts.add ("{HORA}");
    r.name = tidy (filled (parts.joinIntoString (" "), p));

    // La frase sin sus datos ni lo de alrededor (titulo, cadena): asi vale para la del mes que viene
    juce::StringArray shape;
    for (int i = juce::jmax (0, p.from); i <= (p.to < 0 ? p.words.size() - 1 : p.to); ++i)
    {
        if (p.shape[i].isEmpty()) continue;
        const auto& w = p.words[i];
        shape.add (p.shape[i] == "{hora}" ? p.shape[i] : dayOf (w) >= 0 ? juce::String (w.endsWith ("s") && dayOf (w.dropLastCharacters (1)) >= 0 ? "{dias}" : "{dia}") : monthOf (w) >= 0 ? juce::String ("{mes}") : isNumber (w) ? juce::String ("{num}") : w);
    }
    r.shape = shape.joinIntoString (" ");
    return r;
}
} // namespace

juce::String tidy (const juce::String& s)
{
    const auto t = s.replaceCharacters (T ("áàäâéèëêíìïîóòöôúùüûÁÀÄÂÉÈËÊÍÌÏÎÓÒÖÔÚÙÜÛñÑçÇ"), "aaaaeeeeiiiioooouuuuAAAAEEEEIIIIOOOOUUUUnNcC").toUpperCase();
    return juce::StringArray::fromTokens (juce::File::createLegalFileName (t.replaceCharacters ("\"'", "  ")), " ", {}).joinIntoString (" ").replace ("  ", " ").trim();
}

Rules factory()
{
    Rules r;
    r.first = { { "nueva temporada", "NT" }, { "nuevos episodios|capitulos|programas", "NUEVOS" }, { "estren*", "EST" }, { "gran final", "FINAL" }, { "ultimo|ultimos episodio|episodios|capitulo|capitulos", "FINAL" } };
    r.date = { { "{dia} {num} de {mes}", "{DIA} {NUM} {MES}" }, { "{num} de {mes}", "{NUM} {MES}" },
               { "proximo {dia}", "PX {DIA}" }, { "{dia} proximo", "PX {DIA}" }, { "este {dia}", "{DIA}" },
               { "de lunes a viernes", "LUN A VIE" }, { "de lunes a jueves", "LUN A JUE" }, { "los {dia} y {dia}", "{DIAS}" }, { "los|cada {dia}", "{DIAS}" },
               { "cada dia|noche|tarde", "DIARIO" }, { "todos|todas los|las dias|noches|tardes", "DIARIO" },
               { "esta noche|tarde", "HOY" }, { "hoy", "HOY" }, { "!la manana", "MAN" }, { "proximamente", "PX" }, { "muy pronto", "PX" }, { "{dia}", "{DIA}" } };
    return r;
}

static juce::File fileIn (const juce::File& folder)     { return folder.getChildFile ("versiones.json"); }

Rules load (const juce::File& folder)
{
    auto r = factory();
    if (folder == juce::File()) return r;
    const auto v = juce::JSON::parse (fileIn (folder).loadFileAsString());
    auto list = [&] (const char* key, std::vector<Rule>& to)
    {
        if (auto* a = v[key].getArray(); a != nullptr && ! a->isEmpty())
        {
            to.clear();
            for (auto& x : *a) if (x["frase"].toString().trim().isNotEmpty()) to.push_back ({ x["frase"].toString().trim(), x["nombre"].toString().trim() });
        }
    };
    list ("delante", r.first);
    list ("fecha", r.date);
    if (auto* o = v["aprendido"].getDynamicObject()) for (auto& x : o->getProperties()) r.learned[x.name.toString()] = x.value.toString();
    return r;
}

juce::Result save (const juce::File& folder, const Rules& r)
{
    auto list = [] (const std::vector<Rule>& from)
    {
        juce::Array<juce::var> a;
        for (auto& x : from) { auto* o = new juce::DynamicObject(); o->setProperty ("frase", x.when); o->setProperty ("nombre", x.name); a.add (o); }
        return juce::var (a);
    };
    auto* learned = new juce::DynamicObject();
    for (auto& [k, n] : r.learned) learned->setProperty (k, n);
    auto* o = new juce::DynamicObject();
    o->setProperty ("delante", list (r.first));
    o->setProperty ("fecha", list (r.date));
    o->setProperty ("aprendido", learned);
    if (const auto d = folder.createDirectory(); d.failed()) return d;
    return fileIn (folder).replaceWithText (juce::JSON::toString (juce::var (o))) ? juce::Result::ok() : juce::Result::fail (T ("No se puede escribir en ") + folder.getFullPathName());
}

juce::String of (const juce::String& phrase, const Rules& rules)
{
    const auto r = read (phrase, rules);
    if (const auto i = rules.learned.find (r.shape); i != rules.learned.end()) return tidy (filled (i->second, r.phrase));
    return r.name;
}

bool learn (Rules& rules, const juce::String& phrase, const juce::String& corrected)
{
    const auto name = tidy (corrected);
    if (name.isEmpty() || phrase.trim().isEmpty() || name == of (phrase, rules)) return false;
    const auto r = read (phrase, rules);
    if (r.shape.isEmpty()) return false;

    juce::StringArray parts;
    auto left = juce::StringArray::fromTokens (name, " ", {});
    const auto& p = r.phrase;
    for (auto& w : left)
    {
        if (p.hour.isNotEmpty() && w == p.hour)                                         parts.add ("{HORA}");
        else if (p.day >= 0 && w == filled ("{DIAS}", p) && w.length() > 3)             parts.add ("{DIAS}");
        else if (p.day >= 0 && w == filled ("{DIA}", p))                                parts.add ("{DIA}");
        else if (p.month >= 0 && w == filled ("{MES}", p))                              parts.add ("{MES}");
        else if (p.number > 0 && w == juce::String (p.number))                          parts.add ("{NUM}");
        else                                                                            parts.add (w);
    }
    rules.learned[r.shape] = parts.joinIntoString (" ");
    return true;
}
} // namespace txs::VersionName
