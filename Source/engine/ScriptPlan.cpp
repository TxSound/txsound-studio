#include "ScriptPlan.h"
#include "VersionName.h"
#include "Versions.h"
#include "ui/Text.h"
#include <algorithm>
#include <set>

namespace txs::ScriptPlan
{
using tx::T;

namespace
{
using ScriptText::simple;

juce::juce_wchar plainLetter (juce::juce_wchar c)
{
    static const auto from = juce::String::fromUTF8 ("áàäâéèëêíìïîóòöôúùüûñçÁÀÄÂÉÈËÊÍÌÏÎÓÒÖÔÚÙÜÛÑÇ"), to = juce::String ("aaaaeeeeiiiioooouuuuncaaaaeeeeiiiioooouuuunc");
    const int i = from.indexOfChar (c);
    return i >= 0 ? to[i] : juce::CharacterFunctions::toLowerCase (c);
}

/** Sin tildes ni mayusculas, con sus signos: «Versión 2:» -> «version 2:». Mide lo mismo que el original. */
juce::String flat (const juce::String& s)
{
    juce::String r;
    for (auto c : s) r << juce::String::charToString (plainLetter (c));
    return r;
}

bool isLetter (juce::juce_wchar c)      { return juce::CharacterFunctions::isLetter (c); }
bool isDigit (juce::juce_wchar c)       { return c >= '0' && c <= '9'; }

struct Token { juce::String word; int from = 0, to = 0; };

std::vector<Token> tokens (const juce::String& f)
{
    std::vector<Token> r;
    const int n = f.length();
    for (int i = 0; i < n;)
    {
        const auto c = f[i];
        if (! isLetter (c) && ! isDigit (c)) { ++i; continue; }
        int k = i;
        while (k < n && (isDigit (c) ? isDigit (f[k]) : isLetter (f[k]))) ++k;
        r.push_back ({ f.substring (i, k), i, k });
        i = k;
    }
    return r;
}

bool shouted (const juce::String& s)
{
    int up = 0, low = 0;
    for (auto c : s) if (isLetter (c)) (juce::CharacterFunctions::isUpperCase (c) ? up : low)++;
    return up >= 3 && low <= up / 12;
}

int wordCount (const juce::String& s)   { return juce::StringArray::fromTokens (s, " \t", {}).size(); }

//==============================================================================
struct Label { const char* text; Use use; };

// Palabras de etiqueta genericas, sin tildes. Las largas primero: gana la que casa entera
const std::vector<Label>& labels()
{
    static const std::vector<Label> all {
        { "texto en pantalla", Use::silent }, { "voz en off", Use::narration }, { "voice over", Use::narration }, { "corte de voz", Use::totales }, { "on screen text", Use::silent },
        { "titulo y claim", Use::silent }, { "version original", Use::totales },
        { "totales", Use::totales }, { "total", Use::totales }, { "tot", Use::totales }, { "sot", Use::totales }, { "sots", Use::totales }, { "dialogo", Use::totales }, { "dialogos", Use::totales },
        { "dialogue", Use::totales }, { "directo", Use::totales }, { "directos", Use::totales }, { "corte", Use::totales }, { "declaracion", Use::totales }, { "bite", Use::totales }, { "soundbite", Use::totales },
        { "locucion", Use::narration }, { "locuciones", Use::narration }, { "locutor", Use::narration }, { "locutora", Use::narration }, { "loc", Use::narration }, { "locu", Use::narration },
        { "off", Use::narration }, { "voz off", Use::narration }, { "vo", Use::narration }, { "voiceover", Use::narration }, { "narrador", Use::narration }, { "narradora", Use::narration },
        { "narracion", Use::narration }, { "narrator", Use::narration }, { "voz", Use::narration }, { "copy locucion", Use::narration },
        { "gfx", Use::silent }, { "graf", Use::silent }, { "grafica", Use::silent }, { "graficas", Use::silent }, { "grafismo", Use::silent }, { "grafismos", Use::silent }, { "graphics", Use::silent }, { "rotulo", Use::silent }, { "rotulos", Use::silent },
        { "rotulacion", Use::silent }, { "super", Use::silent }, { "supers", Use::silent }, { "sobreimpresion", Use::silent }, { "cartela", Use::silent }, { "cartelas", Use::silent }, { "cartel", Use::silent },
        { "nota", Use::silent }, { "notas", Use::silent }, { "note", Use::silent }, { "notes", Use::silent }, { "observaciones", Use::silent }, { "comentarios", Use::silent }, { "indicaciones", Use::silent },
        { "video", Use::silent }, { "imagen", Use::silent }, { "imagenes", Use::silent }, { "plano", Use::silent }, { "visual", Use::silent }, { "accion", Use::silent }, { "escena", Use::silent },
        { "musica", Use::silent }, { "music", Use::silent }, { "fx", Use::silent }, { "sfx", Use::silent }, { "efectos", Use::silent }, { "sonido", Use::silent }, { "logo", Use::silent }, { "packshot", Use::silent },
        { "legal", Use::silent }, { "legales", Use::silent }, { "faldon", Use::silent }, { "mosca", Use::silent }, { "tc", Use::silent }, { "timecode", Use::silent } };
    return all;
}

/** La ficha del principio: no es guion. */
bool isInfo (const juce::String& f)
{
    static const juce::StringArray words { "cliente", "fecha", "agencia", "producto", "duracion", "duraciones", "referencia", "emision", "guionista", "realizador", "productor", "autor", "campana", "formato",
                                           "idioma", "client", "date", "duration", "product", "author", "language", "titulo", "title", "proyecto", "project", "pieza", "nombre", "version", "versiones", "pagina", "page" };
    const auto head = f.upToFirstOccurrenceOf (":", false, false).trim();
    return f.containsChar (':') && head.isNotEmpty() && words.contains (head.upToFirstOccurrenceOf (" ", false, false).trim()) && wordCount (head) <= 3;
}

struct Found { const Label* label = nullptr; juce::String word; int end = 0; bool separated = false; };

/** La etiqueta con la que empieza: «LOC: ...», «(TOTAL 2) ...», «Voz en off – ...». end: donde empieza el texto. */
Found oneLabelAt (const juce::String& s)
{
    const auto f = flat (s);
    const auto t = tokens (f);
    Found best;
    if (t.empty()) return best;

    // Delante solo puede haber signos: «- LOC», «(LOC)», «1. LOC»
    size_t first = 0;
    if (isDigit (t[0].word[0]) && t.size() > 1 && t[0].to < f.length() && juce::String (".)-").containsChar (f[t[0].to])) first = 1;
    if (t[first].from > 6) return best;

    for (auto& l : labels())
    {
        const auto parts = juce::StringArray::fromTokens (l.text, " ", {});
        if (first + (size_t) parts.size() > t.size()) continue;
        bool same = true;
        for (int i = 0; i < parts.size() && same; ++i)
            same = t[first + (size_t) i].word == parts[i] && (i == 0 || t[first + (size_t) i].from - t[first + (size_t) i - 1].to <= 3);
        if (! same || (best.label != nullptr && juce::String (best.label->text).length() >= juce::String (l.text).length())) continue;

        int end = t[first + (size_t) parts.size() - 1].to;
        // Su numero y su aclaracion: «TOTAL 2 (médico):», «LOC. V2 -»
        const int n = f.length();
        auto spaces = [&] { while (end < n && (f[end] == ' ' || f[end] == '\t')) ++end; };
        bool closed = false;
        for (int round = 0; round < 3; ++round)
        {
            const int before = end;
            spaces();
            if (end < n && juce::String (".)]").containsChar (f[end])) { closed = closed || f[end] != '.'; ++end; spaces(); }
            if (end < n && isDigit (f[end]))
            {
                int k = end;
                while (k < n && isDigit (f[k])) ++k;
                if (k - end <= 2 && (k == n || ! isLetter (f[k]))) { end = k; spaces(); } else { end = before; break; }
            }
            if (end < n && (f[end] == '(' || f[end] == '['))
            {
                const int close = f.indexOfChar (end, f[end] == '(' ? ')' : ']');
                if (close > 0 && close - end < 50) { end = close + 1; closed = true; spaces(); } else break;
            }
            if (end == before) break;
        }
        spaces();
        bool separated = closed || end >= n;
        while (end < n && (juce::String (":-|>/\t").containsChar (f[end]) || f[end] == 0x2013 || f[end] == 0x2014)) { ++end; separated = true; spaces(); }

        best.label = &l;
        best.word = l.text;
        best.end = end;
        best.separated = separated;

        // Sin separador, solo si la etiqueta va en mayusculas y lo que sigue no
        if (! separated)
        {
            const auto own = s.substring (t[first].from, t[first + (size_t) parts.size() - 1].to), rest = s.substring (end);
            const bool dot = s.substring (0, end).trimEnd().endsWithChar ('.');
            const bool upper = own == own.toUpperCase();
            if (! dot && ! (upper && ! shouted (rest))) best = {};
            else if (dot && upper) best.separated = true;           // «LOC. Texto»
        }
    }

    return best;
}

/** Igual, y las dobles: en «LOC/GRAF: ...» lo mismo se dice y se rotula, asi que manda lo que se dice. */
Found labelAt (const juce::String& s)
{
    const int cut = s.indexOfAnyOf ("/+&");
    if (cut > 0 && cut <= 24)
        if (const auto a = oneLabelAt (s.substring (0, cut)); a.label != nullptr && a.end >= s.substring (0, cut).trimEnd().length())
            if (auto b = oneLabelAt (s.substring (cut + 1)); b.label != nullptr && b.separated)
            {
                b.end += cut + 1;
                b.word = a.word + "/" + b.word;
                if (a.label->use != Use::silent && b.label->use != Use::totales) b.label = a.label;
                return b;
            }
    return oneLabelAt (s);
}

/** «30» solo en su linea: la duracion de lo que sigue. Un numero de pagina o de plano no suele ser una de estas. */
int loneDuration (const juce::String& s)
{
    static const std::vector<int> usual { 10, 15, 20, 25, 30, 35, 40, 45, 60, 90, 120 };
    const auto t = s.trim().trimCharactersAtEnd (":.").trimEnd();
    if (t.isEmpty() || ! t.containsOnly ("0123456789") || t.length() > 3) return 0;
    const int n = t.getIntValue();
    return std::find (usual.begin(), usual.end(), n) != usual.end() ? n : 0;
}

/** Un encabezado de columna: «LOCUCIÓN», «Audio / Locución», «VÍDEO». */
const Label* columnLabel (const juce::String& s)
{
    if (wordCount (s) > 5) return nullptr;
    for (auto& t : tokens (flat (s)))
        for (auto& l : labels())
            if (t.word == l.text) return &l;
    return nullptr;
}

/** Un encabezado de columna que no dice de que tipo es: «Tipo», «Audio», «Tiempo»… */
bool isHeaderWord (const juce::String& s)
{
    static const juce::StringArray words { "tipo", "audio", "sonido", "texto", "descripcion", "guion", "copy", "script", "tiempo", "duracion", "tc", "timecode", "type", "text", "time", "sound", "description", "plano", "escena", "num", "id" };
    const auto t = tokens (flat (s));
    return ! t.empty() && t.size() <= 3 && ! juce::String (".!?").containsChar (s.trim().getLastCharacter()) && words.contains (t[0].word);
}

bool startsNumbered (const juce::String& s, int& n, int& end)
{
    int i = 0;
    while (i < s.length() && isDigit (s[i])) ++i;
    if (i == 0 || i > 2 || i >= s.length() || ! juce::String (".)-").containsChar (s[i])) return false;
    n = s.substring (0, i).getIntValue();
    end = i + 1;
    while (end < s.length() && s[end] == ' ') ++end;
    return n > 0 && n <= 12 && end < s.length();
}

juce::String takeTimecode (juce::String& s)
{
    const auto head = s.initialSectionContainingOnly ("0123456789:;.,");
    if (! head.containsChar (':') || head.retainCharacters ("0123456789").length() < 3) return {};
    s = s.substring (head.length()).trimCharactersAtStart (juce::String::fromUTF8 (" \t-–—|>:"));
    return head.replaceCharacter (';', ':').trimCharactersAtEnd (":.,");
}

/** «3 versiones», «con dos cierres». */
int countSaid (const juce::String& s)
{
    static const juce::StringArray numbers { "", "una", "dos", "tres", "cuatro", "cinco", "seis" };
    static const juce::StringArray numbers2 { "", "un", "two", "three", "four", "five", "six" };
    static const juce::StringArray nouns { "versiones", "version", "cierres", "cierre", "finales", "versions", "opciones", "endings" };
    const auto t = tokens (flat (s));
    for (size_t i = 0; i + 1 < t.size(); ++i)
        if (nouns.contains (t[i + 1].word))
        {
            const int n = isDigit (t[i].word[0]) ? t[i].word.getIntValue() : juce::jmax (numbers.indexOf (t[i].word), numbers2.indexOf (t[i].word));
            if (n >= 1 && n <= 12 && (n == 1) == ! t[i + 1].word.endsWithChar ('s')) return n;
        }
    return 0;
}
} // namespace

//==============================================================================
juce::String nameOf (Use u)     { return T (u == Use::totales ? "Totales" : u == Use::narration ? "Locución" : "No hablado"); }

juce::StringArray Plan::textOf (Use u) const
{
    juce::StringArray r;
    for (auto& l : lines) if (l.use == u) r.add (l.text);
    return r;
}

juce::String Plan::phraseOf (int version) const
{
    // Una sola version: la frase que la nombra es una de las de siempre, casi seguro la ultima
    const bool only = versions <= 1;
    std::map<int, juce::StringArray, std::greater<int>> found;
    for (auto& l : lines)
        if (l.use == Use::narration && (l.version == version || (only && l.version <= 1))) found[l.seconds == 0 ? 100000 : l.seconds].add (l.text);
    if (found.empty()) return {};
    return only ? found.begin()->second[found.begin()->second.size() - 1] : found.begin()->second.joinIntoString (" ");
}

juce::StringArray Plan::phrases() const
{
    juce::StringArray r;
    for (int v = 1; v <= versions; ++v) r.add (phraseOf (v));
    return r;
}

juce::StringArray Plan::spokenText() const
{
    juce::StringArray r;
    for (auto& l : lines) if (l.use != Use::silent) r.add (l.text);
    return r;
}

std::vector<int> durationsIn (const juce::String& s)
{
    std::vector<int> r;
    const auto f = flat (s);
    const auto t = tokens (f);

    for (size_t i = 0; i < t.size(); ++i)
    {
        if (! isDigit (t[i].word[0]) || t[i].word.length() > 3) continue;
        if (t[i].from > 0 && juce::String (":.,").containsChar (f[t[i].from - 1]) && t[i].from > 1 && isDigit (f[t[i].from - 2])) continue;     // un TC o un decimal
        const auto rest = f.substring (t[i].to).trimStart();
        const auto c = rest[0];
        const int n = t[i].word.getIntValue();
        const auto unit = i + 1 < t.size() && t[i + 1].from - t[i].to <= 2 ? t[i + 1].word : juce::String();
        const bool seconds = c == '"' || c == 0x201d || c == 0x201c || c == 0x2033 || rest.startsWith ("''") || rest.startsWith (juce::String::charToString (0x2019) + juce::String::charToString (0x2019))
                              || juce::StringArray { "s", "sg", "seg", "segs", "segundos", "segundo", "sec", "secs", "seconds", "second" }.contains (unit);
        const bool minutes = juce::StringArray { "min", "minuto", "minutos", "minute", "minutes" }.contains (unit);
        const int value = seconds ? n : minutes ? n * 60 : 0;
        if (value >= 5 && value <= 600 && std::find (r.begin(), r.end(), value) == r.end()) r.push_back (value);
    }

    // «30 y 15"», «60/30»: con la unidad solo al final
    if (! r.empty())
        for (size_t i = 0; i + 1 < t.size(); ++i)
        {
            const auto between = f.substring (t[i].to, t[i + 1].from).trim();
            const bool joined = between == "/" || between == "," || between == "+" || between == "-" || (t[i + 1].word == "y" && i + 2 < t.size() && isDigit (t[i + 2].word[0]));
            const int n = isDigit (t[i].word[0]) && t[i].word.length() <= 3 ? t[i].word.getIntValue() : 0;
            if (joined && n >= 5 && n <= 180 && n % 5 == 0 && std::find (r.begin(), r.end(), n) == r.end()) r.push_back (n);
        }

    std::sort (r.rbegin(), r.rend());
    return r;
}

int versionIn (const juce::String& s)
{
    static const juce::StringArray nouns { "version", "versiones", "ver", "v", "cierre", "cierres", "final", "opcion", "option", "ending", "alt", "alternativa" };
    const auto f = flat (s);
    const auto t = tokens (f);

    for (size_t i = 0; i + 1 < t.size(); ++i)
    {
        if (! nouns.contains (t[i].word) || t[i + 1].from - t[i].to > 3) continue;
        const auto& w = t[i + 1].word;
        if (isDigit (w[0]) && w.length() <= 2 && w.getIntValue() >= 1 && w.getIntValue() <= 12)
        {
            // «final 30"» habla de la duracion
            if (! durationsIn (s.substring (t[i + 1].from)).empty() && w.getIntValue() == durationsIn (s.substring (t[i + 1].from)).front()) continue;
            return w.getIntValue();
        }
        if (w.length() == 1 && w[0] >= 'a' && w[0] <= 'f' && t[i].word != "v" && s[t[i + 1].from] == juce::CharacterFunctions::toUpperCase (s[t[i + 1].from])) return (int) (w[0] - 'a') + 1;
    }
    return 0;
}

juce::String languageOf (const juce::String& s)
{
    static const std::map<juce::String, juce::StringArray> common {
        { "es", { "el", "los", "las", "una", "que", "y", "en", "del", "por", "con", "para", "no", "es", "su", "se", "lo", "este", "esta", "muy", "pero", "todo", "hay" } },
        { "en", { "the", "and", "of", "to", "in", "is", "you", "that", "it", "for", "was", "on", "are", "with", "this", "we", "have", "what", "be", "they", "my", "your" } },
        { "fr", { "le", "les", "des", "et", "est", "une", "dans", "pas", "pour", "vous", "nous", "je", "il", "ce", "qui", "sur", "au", "avec", "du", "mais" } },
        { "it", { "il", "di", "che", "gli", "una", "per", "non", "sono", "con", "della", "nel", "mi", "piu", "questo", "ma", "ho", "come", "e", "si" } },
        { "pt", { "o", "os", "as", "uma", "que", "nao", "em", "do", "da", "para", "com", "um", "voce", "e", "mais", "dos", "isso", "eu", "mas", "foi" } },
        { "ca", { "els", "les", "una", "que", "i", "amb", "per", "del", "es", "no", "aquest", "aquesta", "molt", "pero", "tot", "som", "hi", "ha" } },
        { "de", { "der", "die", "das", "und", "ist", "nicht", "ein", "eine", "ich", "sie", "wir", "mit", "zu", "auf", "den", "es", "fur", "von" } } };
    std::map<juce::String, int> votes;
    int words = 0;
    for (auto& t : tokens (flat (s)))
    {
        ++words;
        for (auto& [k, list] : common) if (list.contains (t.word)) ++votes[k];
    }
    juce::String best; int top = 0, second = 0;
    for (auto& [k, n] : votes) if (n > top) { second = top; top = n; best = k; } else second = juce::jmax (second, n);
    return top >= 3 && top > second && top * 8 >= words ? best : juce::String();
}

//==============================================================================
void check (Plan& p)
{
    static const auto mark = T ("Las versiones no cuadran: ");
    for (int i = p.warnings.size(); --i >= 0;) if (p.warnings[i].startsWith (mark)) p.warnings.remove (i);

    std::map<int, std::set<int>> per;
    for (auto& l : p.lines) if (l.seconds > 0 && l.version > 0) per[l.seconds].insert (l.version);
    if (p.durations.size() < 2 || per.empty()) return;

    juce::StringArray say;
    bool same = true;
    for (int d : p.durations)
    {
        const int n = juce::jmax (1, (int) per[d].size());
        same = same && n == juce::jmax (1, (int) per[p.durations.front()].size());
        say.add (juce::String (d) + "\", " + juce::String (n));
    }
    if (! same) p.warnings.insert (0, mark + say.joinIntoString ("; ") + T (". Suelen ser las mismas en todas las duraciones."));
}

Plan read (const std::vector<ScriptText::Cell>& cells, const std::vector<Format>& formats)
{
    Plan p;
    std::set<int> durations;
    int said = 0, seconds = 0, version = 0, top = 0;
    const Label* section = nullptr;             // etiqueta sola en su linea: vale para lo que sigue
    juce::String sectionKey;
    bool closings = false;                      // dentro de «Cierres:», una lista
    int nextClosing = 0;                        // sin numerar, cada linea es una version; 0: van numeradas
    std::vector<size_t> listed;                 // las lineas de esas listas
    int uppers = 0, texts = 0;
    for (auto& c : cells) if (wordCount (c.text) > 3) { ++texts; uppers += shouted (c.text) ? 1 : 0; }
    const bool allUpper = uppers * 2 > texts;   // hay guiones enteros en mayusculas

    struct Column { const Label* label = nullptr; juce::String key; int seconds = 0, version = 0; bool named = false; };
    std::map<int, Column> columns;
    int table = -1, row = -1;
    const Label* rowLabel = nullptr;
    juce::String rowKey;
    int rowSeconds = 0, rowVersion = 0, tableSeconds = 0, tableVersion = 0;

    auto labelKey = [] (const juce::String& w) { return "etiqueta " + w; };

    for (size_t i = 0; i < cells.size(); ++i)
    {
        const auto& c = cells[i];
        auto text = c.text.trim();
        if (text.isEmpty()) continue;

        if (c.table != table)
        {
            table = c.table;
            row = -1;
            columns.clear();
            rowLabel = nullptr;
            rowKey = {};
            rowSeconds = rowVersion = 0;
            if (table >= 0) { tableSeconds = seconds; tableVersion = version; }
        }

        const bool inTable = table >= 0;

        if (inTable && c.row != row)
        {
            row = c.row;

            // Una fila de encabezados: celdas cortas, y por lo menos dos (o la unica) dicen que hay debajo
            std::vector<const ScriptText::Cell*> mine;
            for (size_t k = i; k < cells.size() && cells[k].table == table && cells[k].row == row; ++k) mine.push_back (&cells[k]);
            int named = 0, generic = 0;
            bool brief = true;
            std::map<int, Column> found;
            for (auto* m : mine)
            {
                brief = brief && wordCount (m->text) <= 6;
                Column x;
                x.label = columnLabel (m->text);
                const auto d = durationsIn (m->text);
                if (d.size() == 1) x.seconds = d[0];
                for (int v : d) durations.insert (v);
                x.version = versionIn (m->text);
                x.key = "columna " + flat (m->text).retainCharacters ("abcdefghijklmnopqrstuvwxyz ").trim();
                x.named = true;
                const bool says = x.label != nullptr || x.seconds > 0 || x.version > 0;
                named += says ? 1 : 0;
                generic += ! says && isHeaderWord (m->text) ? 1 : 0;
                found[m->column] = x;
            }

            if (mine.size() > 1 && brief && named > 0 && named + generic == (int) mine.size())
            {
                columns = found;
                for (auto& [k, x] : columns) top = juce::jmax (top, x.version);
                rowLabel = nullptr; rowKey = {}; rowSeconds = rowVersion = 0;
                i += mine.size() - 1;
                continue;
            }

            // «30"» en una fila entera: abre un grupo
            if (mine.size() == 1 && brief)
            {
                const auto d = durationsIn (text);
                const int v = versionIn (text);
                if (d.size() == 1 || v > 0)
                {
                    if (d.size() == 1) { tableSeconds = d[0]; durations.insert (d[0]); tableVersion = v; } else tableVersion = v;
                    top = juce::jmax (top, v);
                    rowLabel = nullptr; rowKey = {}; rowSeconds = rowVersion = 0;
                    continue;
                }
            }
        }

        if (const int alone = inTable ? 0 : loneDuration (text); alone > 0)
        {
            durations.insert (alone);
            seconds = alone;
            version = 0;
            section = nullptr;
            closings = false;
            continue;
        }

        // --- La ficha y los encabezados
        const auto f = flat (text);
        const auto d = durationsIn (text);
        const int v = versionIn (text), n = countSaid (text);
        const int words = wordCount (text);
        auto label = labelAt (text);
        const bool wholeLabel = label.label != nullptr && label.end >= text.length();

        if (isInfo (f) && ! (inTable && columns.count (c.column) != 0))
        {
            const auto head = f.upToFirstOccurrenceOf (":", false, false).trim(), value = text.fromFirstOccurrenceOf (":", false, false).trim();
            for (int x : d) durations.insert (x);
            if (head.startsWith ("duracion") || head.startsWith ("duration"))
                for (auto& w : tokens (flat (value))) if (isDigit (w.word[0]) && d.empty() && w.word.getIntValue() >= 5 && w.word.getIntValue() <= 180) durations.insert (w.word.getIntValue());
            said = juce::jmax (said, n);
            if (head.startsWith ("versiones") && value.initialSectionContainingOnly ("0123456789").isNotEmpty()) said = juce::jmax (said, juce::jlimit (1, 12, value.getIntValue()));
            if (p.title.isEmpty() && value.isNotEmpty() && juce::StringArray { "titulo", "title", "pieza", "nombre", "proyecto", "project" }.contains (head.upToFirstOccurrenceOf (" ", false, false))) p.title = value;
            if (d.size() == 1 && head.startsWith ("version")) { seconds = d[0]; version = v; }
            else if (head.startsWith ("version") && ! head.startsWith ("versiones") && v > 0) { version = v; top = juce::jmax (top, v); section = nullptr; }
            continue;
        }

        const bool headingLike = c.heading || words <= 4 || (words <= 8 && shouted (text)) || text.endsWithChar (':');

        // «CIERRES» y debajo, 1. 2. 3.
        if (! inTable && headingLike && words <= 5 && (f.startsWith ("cierres") || f.startsWith ("versiones") || f.startsWith ("finales") || (n > 1 && f.contains ("cierres"))))
        {
            closings = true;
            said = juce::jmax (said, n);
            version = 0;
            section = nullptr;
            for (int x : d) durations.insert (x);
            if (d.size() == 1) seconds = d[0];

            int plain = 0, numbered = 0;
            for (size_t k = i + 1; k < cells.size() && cells[k].table < 0; ++k)
            {
                const auto x = cells[k].text.trim();
                int a = 0, b = 0;
                if (x.isEmpty()) continue;
                if (loneDuration (x) > 0 || (wordCount (x) <= 4 && ! durationsIn (x).empty())) break;
                if (startsNumbered (x, a, b) || versionIn (x) > 0) ++numbered;
                else if (wordCount (x) >= 3 && (labelAt (x).label == nullptr || labelAt (x).label->use != Use::silent)) ++plain;
            }
            nextClosing = numbered == 0 && plain >= 2 && plain <= 12 ? 1 : 0;
            continue;
        }

        if (! inTable && headingLike && words <= 10 && (! d.empty() || v > 0) && (label.label == nullptr || wholeLabel))
        {
            for (int x : d) durations.insert (x);
            if (d.size() == 1) { if (seconds != d[0]) version = 0; seconds = d[0]; }
            else if (d.size() > 1) { seconds = 0; version = 0; }
            if (v > 0) { version = v; top = juce::jmax (top, v); }
            said = juce::jmax (said, n);
            closings = false;
            section = wholeLabel ? label.label : nullptr;
            sectionKey = wholeLabel ? labelKey (label.word) : juce::String();
            if (p.title.isEmpty() && p.lines.empty() && v == 0 && ! wholeLabel)
            {
                // «Título de la pieza 30" y 15"»: lo que hay antes de las duraciones
                int cut = text.length();
                for (auto& t : tokens (f)) if (isDigit (t.word[0]) && ! durationsIn (text.substring (t.from)).empty()) { cut = t.from; break; }
                const auto name = text.substring (0, cut).trimCharactersAtEnd (juce::String::fromUTF8 (" -–—(:,·"));
                if (wordCount (name) >= 1 && name.length() >= 3 && ! durations.empty() && ! juce::StringArray { "version", "duracion", "duraciones", "spot", "pieza" }.contains (flat (name))) p.title = name;
            }
            continue;
        }

        if (p.title.isEmpty() && p.lines.empty() && ! inTable && label.label == nullptr && (c.heading || (words <= 10 && ! juce::String (".!?").containsChar (text.getLastCharacter()))))
        {
            p.title = text;
            for (int x : d) durations.insert (x);
            said = juce::jmax (said, n);
            continue;
        }

        if (wholeLabel && (! inTable || columns.find (c.column) == columns.end() || columns[c.column].label == nullptr))
        {
            if (inTable) { rowLabel = label.label; rowKey = labelKey (label.word); if (v > 0) rowVersion = v; }
            else         { section = label.label; sectionKey = labelKey (label.word); closings = false; }
            continue;
        }

        // --- Una linea
        Line l;
        if (inTable && wordCount (text) <= 4 && c.column == 0 && (d.size() == 1 || v > 0) && label.label == nullptr)
        {
            if (d.size() == 1) { rowSeconds = d[0]; durations.insert (d[0]); if (v == 0) rowVersion = 0; }
            if (v > 0) { rowVersion = v; top = juce::jmax (top, v); }
            continue;
        }

        l.timecode = takeTimecode (text);
        if (l.timecode.isNotEmpty())
        {
            if (text.isEmpty()) continue;
            label = labelAt (text);
        }

        l.seconds = inTable ? tableSeconds : seconds;
        l.version = inTable ? tableVersion : version;

        int number = 0, end = 0;
        if (closings && startsNumbered (text, number, end))
        {
            l.version = number;
            top = juce::jmax (top, number);
            text = text.substring (end);
            label = labelAt (text);
        }
        else if (closings && nextClosing > 0 && wordCount (text) >= 3 && (label.label == nullptr || label.label->use != Use::silent))
        {
            l.version = nextClosing++;
            top = juce::jmax (top, l.version);
        }
        if (closings) listed.push_back (p.lines.size());

        const Column* column = nullptr;
        if (inTable)
        {
            if (auto k = columns.find (c.column); k != columns.end()) column = &k->second;
            if (rowSeconds > 0) l.seconds = rowSeconds;
            if (rowVersion > 0) l.version = rowVersion;
            if (column != nullptr && column->seconds > 0) l.seconds = column->seconds;
            if (column != nullptr && column->version > 0) l.version = column->version;
        }

        const bool aside = (text.startsWithChar ('(') && text.endsWithChar (')')) || (text.startsWithChar ('[') && text.endsWithChar (']'));

        if (label.label != nullptr && label.end < text.length())
        {
            const auto head = text.substring (0, label.end);
            if (const int own = versionIn (head); own > 0) { l.version = own; top = juce::jmax (top, own); }
            l.use = label.label->use;
            l.key = labelKey (label.word);
            l.sure = label.separated;
            text = text.substring (label.end);
            // Una etiqueta en una linea vale para las siguientes sin etiqueta solo si acaba en dos puntos y el texto sigue: no se supone
        }
        else if (aside)
        {
            l.use = Use::silent;
            l.key = T ("entre paréntesis");
            l.sure = true;
        }
        else if (column != nullptr && column->label != nullptr)
        {
            l.use = column->label->use;
            l.key = column->key;
            l.sure = true;
        }
        else if (rowLabel != nullptr)
        {
            l.use = rowLabel->use;
            l.key = rowKey;
            l.sure = true;
        }
        else if (section != nullptr)
        {
            l.use = section->use;
            l.key = sectionKey;
            l.sure = true;
        }
        else if (column != nullptr)
        {
            l.use = Use::narration;
            l.key = column->key;
        }
        else if (inTable)
        {
            l.use = Use::narration;
            l.key = "columna " + juce::String (c.column + 1);
        }
        else
        {
            const bool up = ! allUpper && shouted (text);
            l.use = up ? Use::silent : Use::narration;
            l.key = up ? T ("sin etiqueta, en mayúsculas") : T ("sin etiqueta");
        }

        l.text = text.replaceCharacter ('\t', ' ').trimCharactersAtStart (juce::String::fromUTF8 ("•*·\t ")).trim();
        if (simple (l.text).isEmpty()) continue;
        p.lines.push_back (std::move (l));
    }

    // Varias frases seguidas que dicen lo mismo con otra fecha son las versiones, aunque el guion no lo diga (0.72)
    {
        const auto rules = VersionName::factory();
        for (size_t k = 0; k < p.lines.size();)
        {
            juce::StringArray names, base;
            size_t end = k;
            for (; end < p.lines.size() && names.size() < 12; ++end)
            {
                const auto& l = p.lines[end];
                const auto name = l.use == Use::narration && l.version == 0 && l.seconds == p.lines[k].seconds ? VersionName::of (l.text, rules) : juce::String();
                if (name.isEmpty() || names.contains (name)) break;
                const auto words = Versions::wordsOf (l.text);
                if (names.isEmpty()) base = words;
                else
                {
                    int same = 0;
                    for (auto& w : words) same += base.contains (w) ? 1 : 0;
                    if (same * 10 < juce::jmin (words.size(), base.size()) * 4) break;
                }
                names.add (name);
            }
            if (names.size() < 2) { ++k; continue; }
            for (size_t j = k; j < end; ++j)
            {
                p.lines[j].version = (int) (j - k) + 1;
                p.lines[j].key = T ("la misma frase con otra fecha");
                p.lines[j].sure = true;
                listed.push_back (j);
            }
            top = juce::jmax (top, names.size());
            k = end;
        }
    }

    // Una sola lista de versiones vale para todas las duraciones, este donde este
    {
        std::set<int> withList, own;
        std::set<size_t> inList (listed.begin(), listed.end());
        for (size_t k = 0; k < p.lines.size(); ++k)
            if (p.lines[k].version > 0) (inList.count (k) > 0 ? withList : own).insert (p.lines[k].seconds);
        if (durations.size() > 1 && withList.size() == 1 && own.empty())
            for (size_t k : inList) if (k < p.lines.size() && p.lines[k].version > 0) p.lines[k].seconds = 0;
    }

    // Un formato ya corregido
    juce::StringArray keys;
    for (auto& l : p.lines) keys.addIfNotAlreadyThere (l.key);
    const Format* best = nullptr;
    double like = 0.6;
    for (auto& x : formats)
    {
        int common = 0;
        for (auto& k : keys) common += x.keys.contains (k) ? 1 : 0;
        const int all = keys.size() + x.keys.size() - common;
        if (const double s = all > 0 ? (double) common / all : 0.0; s > like - 1.0e-9) { like = s + 1.0e-6; best = &x; }
    }
    if (best != nullptr)
    {
        p.format = best->name;
        for (auto& l : p.lines) if (auto r = best->rules.find (l.key); r != best->rules.end()) { l.use = r->second; l.sure = true; }
    }

    p.durations.assign (durations.rbegin(), durations.rend());
    p.versions = juce::jlimit (1, 12, juce::jmax (top, said));
    if (said > 0 && top > 0 && said != top) p.warnings.add (T ("El guion dice ") + juce::String (said) + T (" versiones y se han encontrado ") + juce::String (top) + ".");
    if (p.durations.empty()) p.warnings.add (T ("No se ha encontrado ninguna duración."));

    int unsure = 0;
    for (auto& l : p.lines) unsure += l.sure ? 0 : 1;
    if (unsure > 0) p.warnings.add (juce::String (unsure) + T (unsure == 1 ? " línea no lleva etiqueta: revisa de qué tipo es." : " líneas no llevan etiqueta: revisa de qué tipo son."));
    check (p);
    return p;
}


//==============================================================================
Joined join (std::vector<Source> all)
{
    Joined r;
    static const std::vector<int> usual { 5, 6, 8, 10, 12, 15, 20, 25, 30, 35, 40, 45, 50, 60, 75, 90, 120, 180 };

    // Lo que dice el nombre del archivo: «guion_30s_V2.odt»
    for (auto& s : all)
    {
        const auto name = s.name.replaceCharacter ('\\', '/').fromLastOccurrenceOf ("/", false, false).upToLastOccurrenceOf (".", false, false).replaceCharacters ("_-.", "   ");
        auto d = durationsIn (name);
        if (d.empty())
            for (auto& t : tokens (flat (name)))
                if (isDigit (t.word[0]) && t.word.length() <= 3 && t.word.getIntValue() >= 10 && std::find (usual.begin(), usual.end(), t.word.getIntValue()) != usual.end()) d.push_back (t.word.getIntValue());

        auto& p = s.plan;
        if (p.durations.empty() && d.size() == 1)
        {
            p.durations = d;
            p.warnings.removeString (T ("No se ha encontrado ninguna duración."));
        }
        if (all.size() > 1 && p.durations.size() == 1) for (auto& l : p.lines) if (l.seconds == 0) l.seconds = p.durations[0];
        if (const int v = versionIn (name); v > 0 && all.size() > 1 && p.versions == 1) for (auto& l : p.lines) l.version = v;
    }

    auto scriptLike = [] (const Source& s)
    {
        const auto n = simple (s.name.fromLastOccurrenceOf ("/", false, false));
        int sure = 0;
        for (auto& l : s.plan.lines) sure += l.sure && l.use != Use::silent ? 1 : 0;
        const bool named = n.contains ("guion") || n.contains ("script") || n.contains ("texto") || n.contains ("cuna");
        return (named ? 1000 : 0) + sure * 10 + (s.plan.durations.empty() ? 0 : 20) + s.plan.spokenText().size();
    };
    std::stable_sort (all.begin(), all.end(), [&] (auto& a, auto& b) { return scriptLike (a) > scriptLike (b); });

    std::set<juce::String> said;                    // duracion, version y texto
    std::set<std::pair<int, int>> pieces;
    std::map<int, int> last;                        // duracion -> la version mas alta

    for (auto& s : all)
    {
        auto& p = s.plan;
        bool sure = false;
        std::set<std::pair<int, int>> own;
        for (auto& l : p.lines) if (l.use != Use::silent) { sure = sure || l.sure; own.insert ({ l.seconds, l.version }); }
        if (p.spokenText().isEmpty()) { r.others.add (s.name); continue; }

        if (r.used.isEmpty())
        {
            r.plan = p;
            r.used.add (s.name);
        }
        else
        {
            if (! sure && p.durations.empty()) { r.others.add (s.name); continue; }      // un correo o unas notas

            int same = 0, all2 = 0;
            for (auto& l : p.lines) if (l.use != Use::silent) { ++all2; same += said.count (simple (l.text)) > 0 ? 1 : 0; }
            const bool newPiece = std::any_of (own.begin(), own.end(), [&] (auto& x) { return pieces.count (x) == 0 && ! (x.second == 0 && pieces.count ({ x.first, 1 }) > 0); });
            if (same * 10 >= all2 * 8 && ! newPiece) { r.repeated.add (s.name); continue; }

            // Otra version sin numerar de una duracion que ya estaba
            if (! newPiece && own.size() == 1)
            {
                const int d = own.begin()->first, v = juce::jmax (1, last[d]) + 1;
                if (last[d] == 0) for (auto& l : r.plan.lines) if (l.seconds == d && l.version == 0) l.version = 1;
                for (auto& l : p.lines) l.version = v;
            }

            for (int d : p.durations) if (std::find (r.plan.durations.begin(), r.plan.durations.end(), d) == r.plan.durations.end()) r.plan.durations.push_back (d);
            r.plan.versions = juce::jmax (r.plan.versions, p.versions);
            r.plan.lines.insert (r.plan.lines.end(), p.lines.begin(), p.lines.end());
            for (auto& w : p.warnings) r.plan.warnings.addIfNotAlreadyThere (s.name + ": " + w);
            r.used.add (s.name);
        }

        pieces.clear();
        for (auto& l : r.plan.lines)
        {
            if (l.use == Use::silent) continue;
            said.insert (simple (l.text));
            pieces.insert ({ l.seconds, l.version });
            last[l.seconds] = juce::jmax (last[l.seconds], l.version);
        }
        for (auto& [d, v] : last) r.plan.versions = juce::jlimit (1, 12, juce::jmax (r.plan.versions, v));
    }

    std::sort (r.plan.durations.rbegin(), r.plan.durations.rend());
    if (r.used.size() > 1) check (r.plan);
    return r;
}
//==============================================================================
static const char* idOf (Use u)     { return u == Use::totales ? "totales" : u == Use::narration ? "locucion" : "no"; }

std::vector<Format> loadFormats (const juce::File& folder)
{
    std::vector<Format> r;
    const auto v = juce::JSON::parse (folder.getChildFile ("guiones.json"));
    if (auto* all = v["formatos"].getArray())
        for (auto& x : *all)
        {
            Format f;
            f.name = x["nombre"].toString();
            if (auto* k = x["claves"].getArray()) for (auto& i : *k) f.keys.add (i.toString());
            if (auto* o = x["reglas"].getDynamicObject())
                for (auto& i : o->getProperties())
                    f.rules[i.name.toString()] = i.value.toString() == "totales" ? Use::totales : i.value.toString() == "locucion" ? Use::narration : Use::silent;
            if (! f.keys.isEmpty()) r.push_back (std::move (f));
        }
    return r;
}

juce::Result saveFormats (const juce::File& folder, const std::vector<Format>& formats)
{
    juce::Array<juce::var> all;
    for (auto& f : formats)
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("nombre", f.name);
        juce::Array<juce::var> k;
        for (auto& i : f.keys) k.add (i);
        o->setProperty ("claves", k);
        auto* rules = new juce::DynamicObject();
        for (auto& [key, use] : f.rules) rules->setProperty (key, idOf (use));
        o->setProperty ("reglas", juce::var (rules));
        all.add (juce::var (o));
    }
    auto* o = new juce::DynamicObject();
    o->setProperty ("version", 1);
    o->setProperty ("formatos", all);
    if (const auto r = folder.createDirectory(); r.failed()) return r;
    const auto file = folder.getChildFile ("guiones.json");
    return file.replaceWithText (juce::JSON::toString (juce::var (o))) ? juce::Result::ok() : juce::Result::fail (T ("No se puede escribir ") + file.getFullPathName());
}

bool learn (std::vector<Format>& formats, const Plan& before, const Plan& after)
{
    if (before.lines.size() != after.lines.size()) return false;
    juce::StringArray keys;
    std::map<juce::String, std::map<Use, int>> votes;
    std::map<juce::String, bool> changed;

    for (size_t i = 0; i < after.lines.size(); ++i)
    {
        const auto& k = after.lines[i].key;
        keys.addIfNotAlreadyThere (k);
        ++votes[k][after.lines[i].use];
        changed[k] = changed[k] || before.lines[i].use != after.lines[i].use;
    }

    // Una clave se aprende si casi todas sus lineas han acabado igual: una linea suelta corregida no es una regla
    std::map<juce::String, Use> rules;
    for (auto& [k, v] : votes)
    {
        int total = 0, most = 0;
        Use use = Use::silent;
        for (auto& [u, n] : v) { total += n; if (n > most) { most = n; use = u; } }
        if (changed[k] && most * 4 >= total * 3) rules[k] = use;
    }
    if (rules.empty()) return false;

    Format* f = nullptr;
    for (auto& x : formats) if (after.format.isNotEmpty() && x.name == after.format) f = &x;
    if (f == nullptr)
    {
        int n = (int) formats.size() + 1;
        auto name = [&n] { return T ("Formato ") + juce::String (n); };
        while (std::any_of (formats.begin(), formats.end(), [&] (auto& x) { return x.name == name(); })) ++n;
        formats.push_back ({ name(), {}, {} });
        f = &formats.back();
    }
    f->keys = keys;
    for (auto& [k, u] : rules) f->rules[k] = u;
    return true;
}

} // namespace txs::ScriptPlan
