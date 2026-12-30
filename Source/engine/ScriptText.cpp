#include "ScriptText.h"
#include "ui/Text.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <memory>
#include <string>

namespace txs::ScriptText
{
using tx::T;

/** Como parseXML, pero sin quitar los textos que son solo un espacio: separan palabras con formato distinto. */
static std::unique_ptr<juce::XmlElement> parseKeepingSpaces (const juce::String& text)
{
    juce::XmlDocument d (text);
    d.setEmptyTextElementsIgnored (false);
    return d.getDocumentElement();
}
//==============================================================================
//  PDF: lo justo para sacar el texto. Se recorren los objetos del archivo sin fiarse de su indice, que a menudo esta mal
//==============================================================================
namespace pdf
{
using Bytes = std::string;

struct Value;
using Dict = std::map<Bytes, Value>;

struct Value
{
    enum Type { null, number, name, string, array, dict, ref, op } type = null;
    double num = 0.0;                   // o el numero del objeto, en ref
    Bytes str;                          // name, string y op
    std::vector<Value> items;
    std::shared_ptr<Dict> map;

    const Value* get (const char* k) const
    {
        if (map == nullptr) return nullptr;
        auto it = map->find (k);
        return it != map->end() ? &it->second : nullptr;
    }
    bool isName (const char* n) const   { return type == name && str == n; }
};

struct Lexer
{
    const char* p; const char* end;
    int depth = 0;

    static bool space (char c)      { return c == ' ' || c == '\n' || c == '\r' || c == '\t' || c == '\f' || c == 0; }
    static bool delim (char c)      { return std::strchr ("()<>[]{}/%", c) != nullptr && c != 0; }

    void skip()
    {
        while (p < end)
            if (space (*p)) ++p;
            else if (*p == '%') while (p < end && *p != '\n' && *p != '\r') ++p;
            else break;
    }

    static int hex (char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; }

    bool next (Value& v)
    {
        skip();
        v = {};
        if (p >= end || depth > 60) return false;
        const char c = *p;

        if (c == '/')
        {
            ++p;
            v.type = Value::name;
            while (p < end && ! space (*p) && ! delim (*p))
                if (*p == '#' && p + 2 < end && hex (p[1]) >= 0 && hex (p[2]) >= 0) { v.str += (char) (hex (p[1]) * 16 + hex (p[2])); p += 3; }
                else v.str += *p++;
            return true;
        }

        if (c == '(')
        {
            ++p;
            v.type = Value::string;
            for (int level = 1; p < end;)
            {
                char x = *p++;
                if (x == '\\' && p < end)
                {
                    x = *p++;
                    if (x == 'n') v.str += '\n';
                    else if (x == 'r') v.str += '\r';
                    else if (x == 't') v.str += '\t';
                    else if (x == 'b' || x == 'f') v.str += ' ';
                    else if (x >= '0' && x <= '7')
                    {
                        int n = x - '0';
                        for (int i = 0; i < 2 && p < end && *p >= '0' && *p <= '7'; ++i) n = n * 8 + (*p++ - '0');
                        v.str += (char) n;
                    }
                    else if (x == '\r') { if (p < end && *p == '\n') ++p; }
                    else if (x != '\n') v.str += x;
                    continue;
                }
                if (x == '(') ++level;
                if (x == ')' && --level == 0) break;
                v.str += x;
            }
            return true;
        }

        if (c == '<' && p + 1 < end && p[1] == '<')
        {
            p += 2;
            v.type = Value::dict;
            v.map = std::make_shared<Dict>();
            ++depth;
            for (;;)
            {
                skip();
                if (p + 1 < end && p[0] == '>' && p[1] == '>') { p += 2; break; }
                Value k, x;
                if (! next (k) || k.type != Value::name || ! object (x)) break;
                (*v.map)[k.str] = std::move (x);
            }
            --depth;
            return true;
        }

        if (c == '<')
        {
            ++p;
            v.type = Value::string;
            int half = -1;
            while (p < end && *p != '>')
            {
                const int h = hex (*p++);
                if (h < 0) continue;
                if (half < 0) half = h; else { v.str += (char) (half * 16 + h); half = -1; }
            }
            if (p < end) ++p;
            if (half >= 0) v.str += (char) (half * 16);
            return true;
        }

        if (c == '[')
        {
            ++p;
            v.type = Value::array;
            ++depth;
            for (;;)
            {
                skip();
                if (p >= end) break;
                if (*p == ']') { ++p; break; }
                Value x;
                if (! object (x)) break;
                v.items.push_back (std::move (x));
            }
            --depth;
            return true;
        }

        if (delim (c)) { ++p; v.type = Value::op; v.str = c; return true; }

        Bytes w;
        while (p < end && ! space (*p) && ! delim (*p)) w += *p++;

        if ((w[0] >= '0' && w[0] <= '9') || w[0] == '-' || w[0] == '+' || w[0] == '.')
        {
            v.type = Value::number;
            v.num = std::atof (w.c_str());
        }
        else
        {
            v.type = Value::op;
            v.str = std::move (w);
        }
        return true;
    }

    /** Como next, pero reconoce «12 0 R». */
    bool object (Value& v)
    {
        if (! next (v)) return false;

        if (v.type == Value::number && v.num >= 0.0 && v.num == std::floor (v.num))
        {
            const char* back = p;
            Value g, r;
            if (next (g) && g.type == Value::number && next (r) && r.type == Value::op && r.str == "R") v.type = Value::ref;
            else p = back;
        }
        return true;
    }
};

struct Object { Value value; const char* stream = nullptr; };

struct Font
{
    std::map<int, juce::String> map;
    bool twoBytes = false, known = false, bold = false;
    std::map<int, double> widths;
    double usual = 0.5;
};

static juce::juce_wchar winAnsi (int c)
{
    static const juce::uint16 high[] { 0x20ac, 0, 0x201a, 0x192, 0x201e, 0x2026, 0x2020, 0x2021, 0x2c6, 0x2030, 0x160, 0x2039, 0x152, 0, 0x17d, 0,
                                       0, 0x2018, 0x2019, 0x201c, 0x201d, 0x2022, 0x2013, 0x2014, 0x2dc, 0x2122, 0x161, 0x203a, 0x153, 0, 0x17e, 0x178 };
    return c >= 0x80 && c < 0xa0 ? (juce::juce_wchar) high[c - 0x80] : (juce::juce_wchar) c;
}

static juce::juce_wchar macRoman (int c)
{
    static const juce::uint16 high[] { 0xc4,0xc5,0xc7,0xc9,0xd1,0xd6,0xdc,0xe1,0xe0,0xe2,0xe4,0xe3,0xe5,0xe7,0xe9,0xe8,0xea,0xeb,0xed,0xec,0xee,0xef,0xf1,0xf3,0xf2,0xf4,0xf6,0xf5,0xfa,0xf9,0xfb,0xfc,
        0x2020,0xb0,0xa2,0xa3,0xa7,0x2022,0xb6,0xdf,0xae,0xa9,0x2122,0xb4,0xa8,0x2260,0xc6,0xd8,0x221e,0xb1,0x2264,0x2265,0xa5,0xb5,0x2202,0x2211,0x220f,0x3c0,0x222b,0xaa,0xba,0x3a9,0xe6,0xf8,
        0xbf,0xa1,0xac,0x221a,0x192,0x2248,0x2206,0xab,0xbb,0x2026,0xa0,0xc0,0xc3,0xd5,0x152,0x153,0x2013,0x2014,0x201c,0x201d,0x2018,0x2019,0xf7,0x25ca,0xff,0x178,0x2044,0x20ac,0x2039,0x203a,0xfb01,0xfb02,
        0x2021,0xb7,0x201a,0x201e,0x2030,0xc2,0xca,0xc1,0xcb,0xc8,0xcd,0xce,0xcf,0xcc,0xd3,0xd4,0xf8ff,0xd2,0xda,0xdb,0xd9,0x131,0x2c6,0x2dc,0xaf,0x2d8,0x2d9,0x2da,0xb8,0x2dd,0x2db,0x2c7 };
    return c >= 0x80 && c < 0x100 ? (juce::juce_wchar) high[c - 0x80] : (juce::juce_wchar) c;
}

/** Nombre de una letra en /Differences. */
static juce::juce_wchar glyphNamed (const Bytes& n)
{
    if (n.size() == 1) return (juce::juce_wchar) (unsigned char) n[0];
    if (n.size() >= 7 && n.compare (0, 3, "uni") == 0) return (juce::juce_wchar) juce::String (n.substr (3, 4)).getHexValue32();

    static const std::map<Bytes, juce::juce_wchar> names {
        { "space", ' ' }, { "period", '.' }, { "comma", ',' }, { "colon", ':' }, { "semicolon", ';' }, { "hyphen", '-' }, { "endash", 0x2013 }, { "emdash", 0x2014 },
        { "exclam", '!' }, { "exclamdown", 0xa1 }, { "question", '?' }, { "questiondown", 0xbf }, { "parenleft", '(' }, { "parenright", ')' }, { "quotedbl", '"' },
        { "quotesingle", '\'' }, { "quoteright", 0x2019 }, { "quoteleft", 0x2018 }, { "quotedblleft", 0x201c }, { "quotedblright", 0x201d }, { "guillemotleft", 0xab },
        { "guillemotright", 0xbb }, { "slash", '/' }, { "percent", '%' }, { "ampersand", '&' }, { "ellipsis", 0x2026 }, { "bullet", 0x2022 }, { "at", '@' }, { "numbersign", '#' },
        { "plus", '+' }, { "equal", '=' }, { "asterisk", '*' }, { "underscore", '_' }, { "Euro", 0x20ac }, { "ordfeminine", 0xaa }, { "ordmasculine", 0xba }, { "degree", 0xb0 },
        { "zero", '0' }, { "one", '1' }, { "two", '2' }, { "three", '3' }, { "four", '4' }, { "five", '5' }, { "six", '6' }, { "seven", '7' }, { "eight", '8' }, { "nine", '9' },
        { "aacute", 0xe1 }, { "eacute", 0xe9 }, { "iacute", 0xed }, { "oacute", 0xf3 }, { "uacute", 0xfa }, { "ntilde", 0xf1 }, { "udieresis", 0xfc }, { "ccedilla", 0xe7 },
        { "Aacute", 0xc1 }, { "Eacute", 0xc9 }, { "Iacute", 0xcd }, { "Oacute", 0xd3 }, { "Uacute", 0xda }, { "Ntilde", 0xd1 }, { "Udieresis", 0xdc }, { "Ccedilla", 0xc7 },
        { "agrave", 0xe0 }, { "egrave", 0xe8 }, { "ograve", 0xf2 }, { "Agrave", 0xc0 }, { "Egrave", 0xc8 }, { "Ograve", 0xd2 }, { "idieresis", 0xef }, { "fi", 0xfb01 }, { "fl", 0xfb02 } };
    auto it = names.find (n);
    return it != names.end() ? it->second : 0;
}

struct Matrix
{
    double a = 1, b = 0, c = 0, d = 1, e = 0, f = 0;
    Matrix after (const Matrix& m) const        // esta y despues m
    {
        return { a * m.a + b * m.c, a * m.b + b * m.d, c * m.a + d * m.c, c * m.b + d * m.d, e * m.a + f * m.c + m.e, e * m.b + f * m.d + m.f };
    }
};

/** Un trozo de renglon, con su sitio en la pagina. */
struct Chunk { int page = 0; double x0 = 0, x1 = 0, y = 0, tall = 0; juce::String text; bool bold = false; };

struct Document
{
    const char* data; const char* end;
    std::map<int, Object> objects;
    std::vector<Bytes> unpacked;            // los objetos metidos en otros apuntan aqui
    juce::StringArray lines;
    juce::String line;
    double lastX = 0.0, lastY = 0.0, lastSize = 0.0;
    bool any = false, unreadable = false, encrypted = false;
    std::map<int, Font> fonts;
    std::vector<Chunk> chunks;
    int pageNumber = 0;

    const Value& follow (const Value* v)
    {
        static const Value nothing;
        for (int i = 0; v != nullptr && v->type == Value::ref && i < 20; ++i)
        {
            auto it = objects.find ((int) v->num);
            v = it != objects.end() ? &it->second.value : nullptr;
        }
        return v != nullptr ? *v : nothing;
    }

    const Object* objectOf (const Value* v)
    {
        for (int i = 0; v != nullptr && v->type == Value::ref && i < 20; ++i)
        {
            auto it = objects.find ((int) v->num);
            if (it == objects.end()) return nullptr;
            if (it->second.value.type != Value::ref) return &it->second;
            v = &it->second.value;
        }
        return nullptr;
    }

    //==========================================================================
    static const char* find (const char* p, const char* end, const char* what)
    {
        const auto n = std::strlen (what);
        auto it = std::search (p, end, what, what + n);
        return it;
    }

    void scan()
    {
        // «n g obj» en cualquier sitio. Los ultimos mandan: son las correcciones que se anaden al guardar
        for (const char* p = data; (p = find (p, end, "obj")) < end; p += 3)
        {
            if (p - data >= 3 && std::strncmp (p - 3, "end", 3) == 0) continue;
            const char* q = p;
            auto back = [&] { while (q > data && Lexer::space (q[-1])) --q; const char* e = q; while (q > data && q[-1] >= '0' && q[-1] <= '9') --q; return e > q ? std::atoi (Bytes (q, e).c_str()) : -1; };
            const int gen = back(), num = gen >= 0 ? back() : -1;
            if (num < 0) continue;

            Lexer x { p + 3, end };
            Object o;
            if (! x.object (o.value)) continue;
            x.skip();
            if (x.end - x.p > 6 && std::strncmp (x.p, "stream", 6) == 0)
            {
                o.stream = x.p + 6;
                if (o.stream < end && *o.stream == '\r') ++o.stream;
                if (o.stream < end && *o.stream == '\n') ++o.stream;
            }
            if (const char* after = o.stream != nullptr ? find (o.stream, end, "endstream") : x.p; after > p) p = juce::jmin (after, end) - 3;
            objects[num] = std::move (o);
        }

        encrypted = find (data, end, "/Encrypt") < end;

        // Objetos metidos dentro de otros
        std::vector<int> packs;
        for (auto& [n, o] : objects) if (o.stream != nullptr && follow (o.value.get ("Type")).isName ("ObjStm")) packs.push_back (n);

        for (int n : packs)
        {
            auto o = objects[n];
            const int count = (int) follow (o.value.get ("N")).num, first = (int) follow (o.value.get ("First")).num;
            unpacked.push_back (contents (o));
            const auto& b = unpacked.back();
            Lexer head { b.data(), b.data() + b.size() };

            for (int i = 0; i < count; ++i)
            {
                Value num, at;
                if (! head.next (num) || ! head.next (at) || first + at.num >= (double) b.size()) break;
                Lexer x { b.data() + first + (int) at.num, b.data() + b.size() };
                Object inner;
                if (x.object (inner.value) && objects.count ((int) num.num) == 0) objects[(int) num.num] = std::move (inner);
            }
        }
    }

    Bytes contents (const Object& o)
    {
        if (o.stream == nullptr) return {};
        size_t size = (size_t) juce::jmax (0.0, follow (o.value.get ("Length")).num);

        // El tamano dicho puede no ser el de verdad
        if (size == 0 || o.stream + size > end || find (o.stream + size, juce::jmin (end, o.stream + size + 20), "endstream") >= juce::jmin (end, o.stream + size + 20))
            size = (size_t) (find (o.stream, end, "endstream") - o.stream);

        Bytes b (o.stream, size);
        const auto& f = follow (o.value.get ("Filter"));
        std::vector<Bytes> filters;
        if (f.type == Value::name) filters.push_back (f.str);
        for (auto& i : f.items) filters.push_back (follow (&i).str);

        for (auto& name : filters)
        {
            if (name == "FlateDecode" || name == "Fl")
            {
                juce::MemoryInputStream in (b.data(), b.size(), false);
                juce::GZIPDecompressorInputStream z (&in, false, juce::GZIPDecompressorInputStream::zlibFormat);
                Bytes out;
                char block[16384];
                for (int n; (n = z.read (block, sizeof (block))) > 0 && out.size() < 200u * 1024u * 1024u;) out.append (block, (size_t) n);
                b = std::move (out);
            }
            else if (name == "ASCIIHexDecode" || name == "AHx")
            {
                b.insert (b.begin(), '<');
                Lexer x { b.data(), b.data() + b.size() };
                Value v;
                x.next (v);
                b = v.str;
            }
            else if (name == "ASCII85Decode" || name == "A85")
            {
                Bytes out;
                juce::uint32 n = 0;
                int k = 0;
                for (char c : b)
                {
                    if (c == '~') break;
                    if (c == 'z' && k == 0) { out.append (4, '\0'); continue; }
                    if (c < '!' || c > 'u') continue;
                    n = n * 85 + (juce::uint32) (c - '!');
                    if (++k == 5) { for (int i = 3; i >= 0; --i) out += (char) (n >> (8 * i)); n = 0; k = 0; }
                }
                if (k > 1)
                {
                    for (int i = k; i < 5; ++i) n = n * 85 + 84;
                    for (int i = 0; i < k - 1; ++i) out += (char) (n >> (8 * (3 - i)));
                }
                b = std::move (out);
            }
            else return {};         // una imagen
        }

        // Con prediccion (raro fuera del indice)
        const auto& parms = follow (o.value.get ("DecodeParms"));
        if (parms.type == Value::dict && follow (parms.get ("Predictor")).num >= 10.0)
        {
            const int cols = juce::jmax (1, (int) follow (parms.get ("Columns")).num);
            Bytes out, prev ((size_t) cols, '\0');
            for (size_t at = 0; at + 1 + (size_t) cols <= b.size(); at += 1 + (size_t) cols)
            {
                Bytes row = b.substr (at + 1, (size_t) cols);
                const int kind = b[at];
                for (int i = 0; i < cols; ++i)
                {
                    const int up = (juce::uint8) prev[(size_t) i], left = i > 0 ? (juce::uint8) row[(size_t) i - 1] : 0;
                    row[(size_t) i] = (char) ((juce::uint8) row[(size_t) i] + (kind == 2 ? up : kind == 1 ? left : kind == 3 ? (up + left) / 2 : 0));
                }
                out += row;
                prev = row;
            }
            b = std::move (out);
        }

        return b;
    }

    //==========================================================================
    static juce::String utf16 (const Bytes& s)
    {
        juce::String r;
        for (size_t i = 0; i + 1 < s.size(); i += 2)
        {
            juce::uint32 c = (juce::uint32) (((juce::uint8) s[i] << 8) | (juce::uint8) s[i + 1]);
            if (c >= 0xd800 && c < 0xdc00 && i + 3 < s.size())
            {
                c = 0x10000 + ((c - 0xd800) << 10) + ((juce::uint32) (((juce::uint8) s[i + 2] << 8) | (juce::uint8) s[i + 3]) - 0xdc00);
                i += 2;
            }
            if (c != 0) r << juce::String::charToString ((juce::juce_wchar) c);
        }
        return r;
    }

    static int code (const Bytes& s) { int n = 0; for (char c : s) n = n * 256 + (juce::uint8) c; return n; }

    static void readCMap (const Bytes& b, Font& f)
    {
        Lexer x { b.data(), b.data() + b.size() };
        std::vector<Value> stack;
        for (Value v; x.next (v);)
        {
            if (v.type != Value::op) { stack.push_back (v); continue; }

            if (v.str == "endbfchar")
                for (size_t i = 0; i + 1 < stack.size(); i += 2) f.map[code (stack[i].str)] = utf16 (stack[i + 1].str);
            else if (v.str == "endbfrange")
                for (size_t i = 0; i + 2 < stack.size(); i += 3)
                {
                    const int from = code (stack[i].str), to = juce::jmin (code (stack[i + 1].str), from + 65535);
                    for (int c = from; c <= to; ++c)
                        if (stack[i + 2].type == Value::array)
                        {
                            if ((size_t) (c - from) < stack[i + 2].items.size()) f.map[c] = utf16 (stack[i + 2].items[(size_t) (c - from)].str);
                        }
                        else if (auto s = stack[i + 2].str; ! s.empty())
                        {
                            const int last = (juce::uint8) s.back() + (c - from);
                            s.back() = (char) last;
                            if (last > 255 && s.size() > 1) s[s.size() - 2] = (char) ((juce::uint8) s[s.size() - 2] + (last >> 8));
                            f.map[c] = utf16 (s);
                        }
                }
            stack.clear();
        }
    }

    Font readFont (const Value& v)
    {
        Font f;
        f.bold = juce::String (follow (v.get ("BaseFont")).str).containsIgnoreCase ("bold");
        f.twoBytes = follow (v.get ("Subtype")).isName ("Type0");

        if (! f.twoBytes)
        {
            const auto& enc = follow (v.get ("Encoding"));
            const auto& base = enc.type == Value::dict ? follow (enc.get ("BaseEncoding")) : enc;
            for (int c = 32; c < 256; ++c)
                if (auto u = base.isName ("MacRomanEncoding") ? macRoman (c) : winAnsi (c)) f.map[c] = juce::String::charToString (u);

            int c = 0;
            for (auto& d : follow (enc.get ("Differences")).items)
                if (d.type == Value::number) c = (int) d.num;
                else if (d.type == Value::name) { if (auto u = glyphNamed (d.str)) f.map[c] = juce::String::charToString (u); ++c; }

            const int first = (int) follow (v.get ("FirstChar")).num;
            const auto& w = follow (v.get ("Widths")).items;
            for (size_t i = 0; i < w.size(); ++i) f.widths[first + (int) i] = follow (&w[i]).num / 1000.0;
            f.known = true;
        }
        else if (const auto& kids = follow (v.get ("DescendantFonts")).items; ! kids.empty())
        {
            const auto& d = follow (&kids[0]);
            if (auto dw = follow (d.get ("DW")); dw.type == Value::number) f.usual = dw.num / 1000.0; else f.usual = 1.0;
            const auto& w = follow (d.get ("W")).items;
            for (size_t i = 0; i + 1 < w.size();)
            {
                const int from = (int) follow (&w[i]).num;
                const auto& second = follow (&w[i + 1]);
                if (second.type == Value::array)
                {
                    for (size_t k = 0; k < second.items.size(); ++k) f.widths[from + (int) k] = follow (&second.items[k]).num / 1000.0;
                    i += 2;
                }
                else if (i + 2 < w.size())
                {
                    const double value = follow (&w[i + 2]).num / 1000.0;
                    for (int c = from; c <= juce::jmin ((int) second.num, from + 65535); ++c) f.widths[c] = value;
                    i += 3;
                }
                else break;
            }
        }

        if (auto* u = objectOf (v.get ("ToUnicode")))
        {
            readCMap (contents (*u), f);
            f.known = true;
        }
        return f;
    }

    //==========================================================================
    void flush()
    {
        line = line.replaceCharacter ((juce::juce_wchar) 0xa0, ' ').trim();
        if (line.isNotEmpty()) lines.add (line);
        line = {};
    }

    void show (const Bytes& s, const Font* f, Matrix& tm, const Matrix& ctm, double size, double charGap, double wordGap, double stretch, double rise)
    {
        if (f == nullptr) return;
        const auto at = Matrix { 1, 0, 0, 1, 0, rise }.after (tm).after (ctm);
        const double tall = juce::jmax (0.1, size * std::sqrt (at.c * at.c + at.d * at.d));

        if (any)
        {
            const double dy = std::abs (at.f - lastY), gap = at.e - lastX;
            if (dy > juce::jmax (tall, lastSize) * 0.55) breakLine (dy, juce::jmax (tall, lastSize));
            else if (gap > tall * 1.8 || gap < -tall * 2.0) flush();                // otra columna
            else if (gap > tall * 0.17 && ! line.endsWithChar (' ')) line << ' ';
        }

        any = true;
        juce::String own;
        double inkEnd = 0.0, inkStart = -1.0;
        const int step = f->twoBytes ? 2 : 1;
        double x = 0.0;
        for (size_t i = 0; i + (size_t) step <= s.size(); i += (size_t) step)
        {
            const double before = x;
            const int c = f->twoBytes ? ((juce::uint8) s[i] << 8) | (juce::uint8) s[i + 1] : (juce::uint8) s[i];
            if (auto it = f->map.find (c); it != f->map.end())
            {
                const auto shown = it->second == juce::String::charToString (0xfb01) ? juce::String ("fi") : it->second == juce::String::charToString (0xfb02) ? juce::String ("fl") : it->second;
                line << shown;
                own << shown;
            }
            else if (! f->known) unreadable = true;
            auto w = f->widths.find (c);
            x += ((w != f->widths.end() ? w->second : f->usual) * size + charGap + (step == 1 && c == ' ' ? wordGap : 0.0)) * stretch;
            if (own.isNotEmpty() && ! juce::CharacterFunctions::isWhitespace (own.getLastCharacter()) && own.getLastCharacter() != 0xa0) { inkEnd = x; if (inkStart < 0.0) inkStart = before; }
        }
        if (inkStart >= 0.0)
        {
            auto place = [&] (double along) { return Matrix { 1, 0, 0, 1, along, rise }.after (tm).after (ctm).e; };
            chunks.push_back ({ pageNumber, place (inkStart), place (inkEnd), at.f, tall, own.replaceCharacter ((juce::juce_wchar) 0xa0, ' ').trim(), f->bold });
        }

        tm = Matrix { 1, 0, 0, 1, x, 0 }.after (tm);
        const auto after = Matrix { 1, 0, 0, 1, 0, rise }.after (tm).after (ctm);
        lastX = after.e;
        lastY = at.f;
        lastSize = tall;
    }

    /** Fin de renglon: si es el mismo parrafo (sin hueco y sin punto al final), sigue la frase. */
    void breakLine (double dy, double tall)
    {
        const auto t = line.trimEnd();
        if (dy < tall * 1.65 && t.isNotEmpty() && ! juce::String (".!?:;").containsChar (t.getLastCharacter()) && t.length() > 25)
        {
            if (t.endsWithChar ('-') && ! t.endsWith (" -")) line = t.dropLastCharacters (1);
            else line = t + " ";
        }
        else flush();
    }

    void run (const Bytes& b, const Value& resources, Matrix ctm, int level)
    {
        if (level > 8) return;
        struct State { Matrix ctm; const Font* font = nullptr; double size = 1, charGap = 0, wordGap = 0, stretch = 1, leading = 0, rise = 0; };
        State s;
        s.ctm = ctm;
        std::vector<State> saved;
        Matrix tm, lm;
        std::vector<Value> a;
        Lexer x { b.data(), b.data() + b.size() };

        auto n = [&] (size_t i) { return i < a.size() ? a[i].num : 0.0; };
        auto down = [&] (double tx, double ty) { lm = Matrix { 1, 0, 0, 1, tx, ty }.after (lm); tm = lm; };
        auto put = [&] (const Bytes& t) { show (t, s.font, tm, s.ctm, s.size, s.charGap, s.wordGap, s.stretch, s.rise); };

        for (Value v; x.next (v);)
        {
            if (v.type != Value::op) { a.push_back (std::move (v)); if (a.size() > 200000) a.clear(); continue; }
            const auto& o = v.str;

            if (o == "q") saved.push_back (s);
            else if (o == "Q") { if (! saved.empty()) { s = saved.back(); saved.pop_back(); } }
            else if (o == "cm") s.ctm = Matrix { n (0), n (1), n (2), n (3), n (4), n (5) }.after (s.ctm);
            else if (o == "BT") tm = lm = {};
            else if (o == "Tf" && a.size() >= 2)
            {
                s.size = n (1);
                s.font = nullptr;
                const auto& all = follow (resources.get ("Font"));
                if (const auto* which = all.get (a[0].str.c_str()))
                {
                    const int key = which->type == Value::ref ? (int) which->num : -1 - (int) fonts.size();
                    if (fonts.count (key) == 0) fonts[key] = readFont (follow (which));
                    s.font = &fonts[key];
                }
            }
            else if (o == "Tc") s.charGap = n (0);
            else if (o == "Tw") s.wordGap = n (0);
            else if (o == "Tz") s.stretch = n (0) / 100.0;
            else if (o == "TL") s.leading = n (0);
            else if (o == "Ts") s.rise = n (0);
            else if (o == "Td") down (n (0), n (1));
            else if (o == "TD") { s.leading = -n (1); down (n (0), n (1)); }
            else if (o == "Tm") tm = lm = { n (0), n (1), n (2), n (3), n (4), n (5) };
            else if (o == "T*") down (0, -s.leading);
            else if (o == "Tj" && ! a.empty()) put (a.back().str);
            else if (o == "'" && ! a.empty()) { down (0, -s.leading); put (a.back().str); }
            else if (o == "\"" && a.size() >= 3) { s.wordGap = n (0); s.charGap = n (1); down (0, -s.leading); put (a[2].str); }
            else if (o == "TJ" && ! a.empty())
            {
                for (auto& i : a.back().items)
                    if (i.type == Value::number) tm = Matrix { 1, 0, 0, 1, -i.num / 1000.0 * s.size * s.stretch, 0 }.after (tm);
                    else put (i.str);
            }
            else if (o == "Do" && ! a.empty())
            {
                if (auto* form = objectOf (follow (resources.get ("XObject")).get (a[0].str.c_str())); form != nullptr && follow (form->value.get ("Subtype")).isName ("Form"))
                {
                    Matrix m;
                    if (const auto& mm = follow (form->value.get ("Matrix")).items; mm.size() == 6) m = { mm[0].num, mm[1].num, mm[2].num, mm[3].num, mm[4].num, mm[5].num };
                    const auto& own = follow (form->value.get ("Resources"));
                    run (contents (*form), own.type == Value::dict ? own : resources, m.after (s.ctm), level + 1);
                }
            }
            else if (o == "BI")         // una imagen dentro del texto: se salta
            {
                x.p = find (x.p, x.end, "EI");
                x.p = juce::jmin (x.p + 2, x.end);
            }
            a.clear();
        }
    }

    void page (const Value& v, Value resources, int level, int& count)
    {
        if (v.type != Value::dict || level > 40 || count > 3000) return;
        if (const auto& r = follow (v.get ("Resources")); r.type == Value::dict) resources = r;

        if (const auto& kids = follow (v.get ("Kids")); kids.type == Value::array)
        {
            for (auto& k : kids.items) page (follow (&k), resources, level + 1, count);
            return;
        }

        pageNumber = ++count;
        Bytes b;
        const auto* c = v.get ("Contents");
        if (auto* one = objectOf (c); one != nullptr && one->stream != nullptr) b = contents (*one);
        else for (auto& i : follow (c).items) if (auto* part = objectOf (&i)) b += contents (*part) + "\n";
        run (b, resources, {}, 0);
        flush();
        any = false;
    }
};
} // namespace pdf

//==============================================================================
//  La forma de la pagina: renglones, columnas y tablas
//==============================================================================
namespace
{
using pdf::Chunk;
struct Row { std::vector<Chunk> items; double y = 0, tall = 0; };
struct Gap { double a = 0, b = 0; };

bool ends (const juce::String& t)       { return t.isEmpty() || juce::String (".!?:;").containsChar (t.getLastCharacter()) || t.endsWithChar ((juce::juce_wchar) 0x2026); }

std::vector<Row> rowsOf (std::vector<Chunk> c)
{
    std::stable_sort (c.begin(), c.end(), [] (auto& a, auto& b) { return a.y > b.y; });        // en un PDF, y sube
    std::vector<Row> rows;

    for (auto& k : c)
    {
        if (rows.empty() || rows.back().y - k.y > juce::jmax (rows.back().tall, k.tall) * 0.5) rows.push_back ({ {}, k.y, k.tall });
        rows.back().items.push_back (k);
        rows.back().tall = juce::jmax (rows.back().tall, k.tall);
    }

    for (auto& r : rows)
    {
        std::stable_sort (r.items.begin(), r.items.end(), [] (auto& a, auto& b) { return a.x0 < b.x0; });
        std::vector<Chunk> joined;
        for (auto& k : r.items)
        {
            const double gap = joined.empty() ? 0.0 : k.x0 - joined.back().x1;
            if (! joined.empty() && gap < juce::jmax (k.tall, joined.back().tall) * 1.8)
            {
                auto& j = joined.back();
                if (gap > k.tall * 0.12 && ! j.text.endsWithChar (' ')) j.text << ' ';
                j.text << k.text;
                j.x1 = juce::jmax (j.x1, k.x1);
                j.bold = j.bold && k.bold;
            }
            else joined.push_back (k);
        }
        r.items = std::move (joined);
    }
    return rows;
}

bool crosses (const Chunk& c, const Gap& g)     { return c.x0 < g.b - 0.01 && c.x1 > g.a + 0.01; }

/** Lo que queda de los huecos si ese renglon los respeta; vacio si pisa alguno del todo. */
std::vector<Gap> narrowed (const std::vector<Gap>& gaps, const Row& r)
{
    std::vector<Gap> out;
    for (auto g : gaps)
    {
        for (auto& c : r.items)
            if (crosses (c, g))
            {
                if (c.x0 > g.a && c.x1 < g.b) { if (c.x0 - g.a > g.b - c.x1) g.b = c.x0; else g.a = c.x1; }     // cae dentro: a un lado
                else if (c.x0 <= g.a && c.x1 >= g.b) return {};
                else if (c.x0 <= g.a) g.a = c.x1;
                else g.b = c.x0;
            }
        if (g.b - g.a < r.tall * 0.6) return {};
        out.push_back (g);
    }
    return out;
}

struct Builder
{
    std::vector<Cell>& out;
    double usual = 10.0;
    int tables = 0;

    bool isHeading (const Chunk& c) const
    {
        const int words = juce::StringArray::fromTokens (c.text, " ", {}).size();
        return words <= 14 && (c.tall > usual * 1.18 || (c.bold && words <= 10));
    }

    /** Renglones de una misma columna, en parrafos. */
    void flow (const std::vector<Chunk>& lines, int table, int column, int* row)
    {
        const Chunk* last = nullptr;
        for (auto& c : lines)
        {
            const bool same = last != nullptr && last->y - c.y > 0.0 && last->y - c.y < juce::jmax (last->tall, c.tall) * 1.65 && std::abs (last->tall - c.tall) < 1.0
                                && last->bold == c.bold && ! ends (out.back().text) && out.back().text.length() > 25;
            if (same)
            {
                auto& t = out.back().text;
                if (t.endsWithChar ('-') && ! t.endsWith (" -")) t = t.dropLastCharacters (1) + c.text; else t << ' ' << c.text;
            }
            else out.push_back ({ c.text, table, row != nullptr ? (*row)++ : 0, column, isHeading (c) });
            last = &c;
        }
    }

    void table (const std::vector<Row>& rows)
    {
        // Los huecos que respetan todos los renglones (menos los que van de lado a lado)
        double left = 1.0e9, right = -1.0e9, tall = 1.0;
        for (auto& r : rows) for (auto& c : r.items) { left = juce::jmin (left, c.x0); right = juce::jmax (right, c.x1); tall = juce::jmax (tall, c.tall); }
        std::vector<std::pair<double, double>> ink;
        for (auto& r : rows) if (r.items.size() > 1) for (auto& c : r.items) ink.push_back ({ c.x0, c.x1 });
        std::sort (ink.begin(), ink.end());
        std::vector<Gap> gaps;
        double reach = left;
        for (auto& [a, b] : ink) { if (a - reach > tall * 0.6 && reach > left) gaps.push_back ({ reach, a }); reach = juce::jmax (reach, b); }
        auto columnOf = [&gaps] (const Chunk& c) { int n = 0; for (auto& g : gaps) if (c.x0 >= g.b - 0.01) ++n; return n; };
        const int id = tables++;

        double words = 0; int n = 0;
        bool header = rows[0].items.size() > 1;
        for (size_t i = 0; i < rows.size(); ++i)
            for (auto& c : rows[i].items)
            {
                const int w = juce::StringArray::fromTokens (c.text, " ", {}).size();
                if (i == 0) header = header && w <= 6;
                else if (columnOf (c) == 0) { words += w; ++n; }
            }

        if (n > 0 && words / n > 4.0)       // columnas de texto corrido: cada una por su lado
        {
            int row = 0;
            size_t from = 0;
            if (header) { for (auto& c : rows[0].items) out.push_back ({ c.text, id, 0, columnOf (c), true }); row = 1; from = 1; }
            for (int k = 0; k <= (int) gaps.size(); ++k)
            {
                std::vector<Chunk> mine;
                for (size_t i = from; i < rows.size(); ++i) for (auto& c : rows[i].items) if (columnOf (c) == k) mine.push_back (c);
                flow (mine, header ? id : -1, header ? k : 0, header ? &row : nullptr);
            }
            return;
        }

        // Con la primera columna de etiquetas: cada una empieza una fila
        int row = -1;
        std::map<int, size_t> open;         // columna -> su parrafo abierto
        double y = 0.0;
        for (auto& r : rows)
        {
            const bool starts = row < 0 || columnOf (r.items[0]) == 0 || y - r.y > r.tall * 1.9;
            if (starts) { ++row; open.clear(); }
            for (auto& c : r.items)
            {
                const int k = columnOf (c);
                if (auto o = open.find (k); o != open.end() && ! ends (out[o->second].text) && out[o->second].text.length() > 25)
                {
                    auto& t = out[o->second].text;
                    if (t.endsWithChar ('-') && ! t.endsWith (" -")) t = t.dropLastCharacters (1) + c.text; else t << ' ' << c.text;
                    continue;
                }
                out.push_back ({ c.text, id, row, k, isHeading (c) });
                open[k] = out.size() - 1;
            }
            y = r.y;
        }
    }

    void page (const std::vector<Row>& rows)
    {
        std::vector<Chunk> plain;
        auto flushPlain = [&] { flow (plain, -1, 0, nullptr); plain.clear(); };

        for (size_t i = 0; i < rows.size();)
        {
            if (rows[i].items.size() < 2) { plain.push_back (rows[i].items[0]); ++i; continue; }

            std::vector<Gap> gaps;
            for (size_t k = 0; k + 1 < rows[i].items.size(); ++k) gaps.push_back ({ rows[i].items[k].x1, rows[i].items[k + 1].x0 });
            size_t end = i + 1, several = 1;
            while (end < rows.size() && rows[end - 1].y - rows[end].y < juce::jmax (rows[end].tall, rows[end - 1].tall) * 6.0)
            {
                if (auto g = narrowed (gaps, rows[end]); ! g.empty()) { gaps = g; several += rows[end].items.size() > 1 ? 1 : 0; ++end; continue; }
                // Un rotulo de lado a lado, y la tabla sigue debajo
                if (rows[end].items.size() == 1 && rows[end].items[0].text.length() < 40 && end + 1 < rows.size() && rows[end + 1].items.size() > 1 && ! narrowed (gaps, rows[end + 1]).empty()) { ++end; continue; }
                break;
            }
            while (end > i + 1 && rows[end - 1].items.size() == 1 && rows[end - 1].items[0].x0 < gaps[0].a && rows[end - 2].y - rows[end - 1].y > rows[end - 1].tall * 2.5) --end;     // un parrafo suelto detras de la tabla

            if (several < 2) { for (auto& c : rows[i].items) plain.push_back (c); ++i; continue; }
            flushPlain();
            table ({ rows.begin() + (std::ptrdiff_t) i, rows.begin() + (std::ptrdiff_t) end });
            i = end;
        }
        flushPlain();
    }
};
} // namespace

static juce::Result openPdf (pdf::Document&, size_t size);

juce::Result readPdfCells (const void* data, size_t size, std::vector<Cell>& cells)
{
    cells.clear();
    pdf::Document d { (const char*) data, (const char*) data + size };
    if (const auto r = openPdf (d, size); r.failed()) return r;

    std::vector<double> sizes;
    std::map<int, std::vector<pdf::Chunk>> pages;
    for (auto& c : d.chunks) { pages[c.page].push_back (c); for (int i = 0; i < c.text.length(); i += 8) sizes.push_back (c.tall); }
    Builder b { cells };
    if (! sizes.empty()) { std::nth_element (sizes.begin(), sizes.begin() + (std::ptrdiff_t) (sizes.size() / 2), sizes.end()); b.usual = sizes[sizes.size() / 2]; }

    for (auto& [n, c] : pages) b.page (rowsOf (c));
    return juce::Result::ok();
}

juce::Result readPdf (const void* data, size_t size, juce::StringArray& lines)
{
    pdf::Document d { (const char*) data, (const char*) data + size };
    const auto r = openPdf (d, size);
    lines = d.lines;
    return r;
}

static juce::Result openPdf (pdf::Document& d, size_t size)
{
    if (size < 8 || pdf::Document::find (d.data, juce::jmin (d.end, d.data + 1024), "%PDF") == juce::jmin (d.end, d.data + 1024))
        return juce::Result::fail (T ("No es un PDF."));

    d.scan();
    if (d.encrypted)
        return juce::Result::fail (T ("El PDF está protegido. Ábrelo, copia el texto y pégalo aquí."));

    int pages = 0;
    for (auto& [n, o] : d.objects)
        if (d.follow (o.value.get ("Type")).isName ("Catalog"))
            d.page (d.follow (o.value.get ("Pages")), {}, 0, pages);

    if (pages == 0)     // sin arbol de paginas: tal como vengan
        for (auto& [n, o] : d.objects)
            if (d.follow (o.value.get ("Type")).isName ("Page"))
                d.page (o.value, {}, 0, pages);

    if (d.lines.isEmpty())
        return juce::Result::fail (d.unreadable ? T ("Este PDF guarda las letras de una forma que no se puede leer. Ábrelo, copia el texto y pégalo aquí.")
                                                : T ("El PDF no lleva texto: parece escaneado. Pega aquí el texto del guion."));
    return juce::Result::ok();
}

//==============================================================================
static juce::Result readDocx (const juce::File& f, juce::StringArray& lines)
{
    juce::ZipFile zip (f);
    const int i = zip.getIndexOfFileName ("word/document.xml");
    std::unique_ptr<juce::InputStream> in (i >= 0 ? zip.createStreamForEntry (i) : nullptr);
    auto xml = in != nullptr ? parseKeepingSpaces (in->readEntireStreamAsString()) : nullptr;
    if (xml == nullptr) return juce::Result::fail (T ("No se puede leer ese documento de Word."));

    std::function<void (const juce::XmlElement&, juce::String&)> walk = [&] (const juce::XmlElement& x, juce::String& text)
    {
        for (auto* c : x.getChildIterator())
        {
            if (c->hasTagName ("w:p"))
            {
                juce::String own;
                walk (*c, own);
                if (own.trim().isNotEmpty()) lines.add (own.trim());
            }
            else if (c->hasTagName ("w:t"))         text << c->getAllSubText();
            else if (c->hasTagName ("w:tab"))       text << " ";
            else if (c->hasTagName ("w:br"))        { if (text.trim().isNotEmpty()) lines.add (text.trim()); text = {}; }
            else if (! c->hasTagName ("w:del"))     walk (*c, text);
        }
    };
    juce::String rest;
    walk (*xml, rest);
    return lines.isEmpty() ? juce::Result::fail (T ("El documento no lleva texto.")) : juce::Result::ok();
}

static juce::Result readDocxCells (const juce::File& f, std::vector<Cell>& cells)
{
    juce::ZipFile zip (f);
    const int i = zip.getIndexOfFileName ("word/document.xml");
    std::unique_ptr<juce::InputStream> in (i >= 0 ? zip.createStreamForEntry (i) : nullptr);
    auto xml = in != nullptr ? parseKeepingSpaces (in->readEntireStreamAsString()) : nullptr;
    if (xml == nullptr) return juce::Result::fail (T ("No se puede leer ese documento de Word."));
    int tables = 0;

    struct Place { int table = -1, row = 0, column = 0; };
    struct Text { juce::String text; int bold = 0, letters = 0; };

    std::function<void (const juce::XmlElement&, Text&, bool, const Place&)> inside;
    std::function<void (const juce::XmlElement&, const Place&)> body = [&] (const juce::XmlElement& x, const Place& at)
    {
        for (auto* c : x.getChildIterator())
        {
            if (c->hasTagName ("w:p"))
            {
                Text t;
                inside (*c, t, false, at);
                bool title = false;
                if (auto* pr = c->getChildByName ("w:pPr"))
                    if (auto* st = pr->getChildByName ("w:pStyle"))
                        for (auto* w : { "Heading", "Title", "Titulo", "Ttulo" }) title = title || st->getStringAttribute ("w:val").startsWithIgnoreCase (w);
                const bool bold = t.letters > 0 && t.bold == t.letters && juce::StringArray::fromTokens (t.text.trim(), " ", {}).size() <= 10;
                for (auto& l : juce::StringArray::fromLines (t.text))
                    if (l.trim().isNotEmpty()) cells.push_back ({ l.trim(), at.table, at.row, at.column, title || bold });
            }
            else if (c->hasTagName ("w:tbl") && at.table < 0)
            {
                const int id = tables++;
                int row = 0;
                for (auto* r : c->getChildIterator())
                {
                    if (! r->hasTagName ("w:tr")) continue;
                    int column = 0;
                    for (auto* k : r->getChildIterator())
                    {
                        if (! k->hasTagName ("w:tc")) continue;
                        int span = 1;
                        if (auto* pr = k->getChildByName ("w:tcPr")) if (auto* g = pr->getChildByName ("w:gridSpan")) span = juce::jmax (1, g->getIntAttribute ("w:val", 1));
                        body (*k, { id, row, column });
                        column += span;
                    }
                    ++row;
                }
            }
            else if (! c->hasTagName ("w:del") && ! c->hasTagName ("mc:Fallback")) body (*c, at);
        }
    };

    inside = [&] (const juce::XmlElement& x, Text& t, bool bold, const Place& at)
    {
        for (auto* c : x.getChildIterator())
        {
            if (c->hasTagName ("w:t"))
            {
                const auto s = c->getAllSubText();
                t.text << s;
                const int n = s.removeCharacters (" \t").length();
                t.letters += n;
                if (bold) t.bold += n;
            }
            else if (c->hasTagName ("w:tab"))   t.text << "\t";
            else if (c->hasTagName ("w:br"))    t.text << "\n";
            else if (c->hasTagName ("w:r"))
            {
                bool b = false;
                if (auto* pr = c->getChildByName ("w:rPr"))
                    if (auto* w = pr->getChildByName ("w:b")) b = w->getStringAttribute ("w:val", "1") != "0" && w->getStringAttribute ("w:val") != "false";
                inside (*c, t, b, at);
            }
            else if (c->hasTagName ("w:txbxContent")) body (*c, at);        // un cuadro de texto
            else if (! c->hasTagName ("w:del") && ! c->hasTagName ("w:pPr") && ! c->hasTagName ("w:rPr") && ! c->hasTagName ("mc:Fallback")) inside (*c, t, bold, at);
        }
    };

    body (*xml, {});
    return cells.empty() ? juce::Result::fail (T ("El documento no lleva texto.")) : juce::Result::ok();
}

//==============================================================================
//  OpenDocument (.odt): content.xml, con los estilos de styles.xml para saber que va en negrita
//==============================================================================
static juce::Result readOdtCells (const juce::File& f, std::vector<Cell>& cells)
{
    juce::ZipFile zip (f);
    auto open = [&zip] (const char* name) -> std::unique_ptr<juce::XmlElement>
    {
        const int i = zip.getIndexOfFileName (name);
        std::unique_ptr<juce::InputStream> in (i >= 0 ? zip.createStreamForEntry (i) : nullptr);
        return in != nullptr ? parseKeepingSpaces (in->readEntireStreamAsString()) : nullptr;
    };
    const auto xml = open ("content.xml");
    if (xml == nullptr)
    {
        const auto manifest = open ("META-INF/manifest.xml");
        const bool locked = manifest != nullptr && manifest->toString().contains ("encryption-data");
        return juce::Result::fail (locked ? T ("El documento de LibreOffice lleva contraseña. Quítasela, o copia el texto y pégalo aquí.") : T ("No se puede leer ese documento de LibreOffice."));
    }

    // Estilos: nombre -> negrita y el estilo del que sale
    struct Style { juce::String parent; int bold = -1; };
    std::map<juce::String, Style> styles;
    std::function<void (const juce::XmlElement&)> collect = [&] (const juce::XmlElement& x)
    {
        for (auto* c : x.getChildIterator())
        {
            if (c->hasTagName ("style:style"))
            {
                Style s;
                s.parent = c->getStringAttribute ("style:parent-style-name");
                if (auto* t = c->getChildByName ("style:text-properties"); t != nullptr && t->hasAttribute ("fo:font-weight"))
                {
                    const auto w = t->getStringAttribute ("fo:font-weight");
                    s.bold = w == "bold" || w.getIntValue() >= 600 ? 1 : 0;
                }
                styles[c->getStringAttribute ("style:name")] = s;
            }
            else if (c->getNumChildElements() > 0 && ! c->hasTagName ("office:body")) collect (*c);
        }
    };
    if (auto s = open ("styles.xml")) collect (*s);
    collect (*xml);

    auto boldOf = [&styles] (juce::String name, bool otherwise)
    {
        for (int i = 0; i < 12 && name.isNotEmpty(); ++i)
        {
            const auto s = styles.find (name);
            if (s == styles.end()) break;
            if (s->second.bold >= 0) return s->second.bold == 1;
            name = s->second.parent;
        }
        return otherwise;
    };
    auto isTitle = [&styles] (juce::String name)
    {
        for (int i = 0; i < 12 && name.isNotEmpty(); ++i)
        {
            if (name.startsWithIgnoreCase ("Heading") || name.equalsIgnoreCase ("Title") || name.equalsIgnoreCase ("Subtitle") || name.startsWithIgnoreCase ("T_c3_ad")) return true;
            const auto s = styles.find (name);
            if (s == styles.end()) break;
            name = s->second.parent;
        }
        return false;
    };

    struct Place { int table = -1, row = 0, column = 0; };
    struct Text { juce::String text; int bold = 0, letters = 0; };
    int tables = 0;
    std::function<void (const juce::XmlElement&, const Place&, int, int*)> body;
    std::function<void (const juce::XmlElement&, Text&, bool, const Place&)> inside = [&] (const juce::XmlElement& x, Text& t, bool bold, const Place& at)
    {
        for (auto* c : x.getChildIterator())
        {
            if (c->isTextElement())
            {
                // En OpenDocument los saltos y los espacios repetidos del XML no cuentan
                juce::String s;
                for (auto k : c->getText())
                {
                    const bool space = k == ' ' || k == '\n' || k == '\r' || k == '\t';
                    if (! space) s << juce::String::charToString (k);
                    else if (! (s.isEmpty() ? t.text.endsWithChar (' ') : s.endsWithChar (' '))) s << ' ';
                }
                t.text << s;
                const int n = s.removeCharacters (" ").length();
                t.letters += n;
                if (bold) t.bold += n;
            }
            else if (c->hasTagName ("text:s"))              t.text << juce::String::repeatedString (" ", juce::jlimit (1, 200, c->getIntAttribute ("text:c", 1)));
            else if (c->hasTagName ("text:tab"))            t.text << "\t";
            else if (c->hasTagName ("text:line-break"))     t.text << "\n";
            else if (c->hasTagName ("text:span"))           inside (*c, t, boldOf (c->getStringAttribute ("text:style-name"), bold), at);
            else if (c->hasTagName ("draw:text-box"))       body (*c, at, 0, nullptr);
            else if (c->hasTagName ("office:annotation") || c->hasTagName ("text:note") || c->hasTagName ("text:tracked-changes")) {}      // comentarios y notas al pie: no son guion
            else inside (*c, t, bold, at);
        }
    };
    auto paragraph = [&] (const juce::XmlElement& c, const Place& at, const juce::String& mark)
    {
        const auto style = c.getStringAttribute ("text:style-name");
        Text t;
        inside (c, t, boldOf (style, false), at);
        const bool bold = t.letters > 0 && t.bold == t.letters && juce::StringArray::fromTokens (t.text.trim(), " ", {}).size() <= 10;
        const bool title = c.hasTagName ("text:h") || isTitle (style);
        bool first = true;
        for (auto& l : juce::StringArray::fromLines (t.text))
            if (l.trim().isNotEmpty()) { cells.push_back ({ (first ? mark : juce::String()) + l.trim(), at.table, at.row, at.column, title || bold }); first = false; }
    };
    auto numbered = [&xml] (const juce::String& style)      // una lista con numeros los lleva en el estilo, no en el texto
    {
        std::function<int (const juce::XmlElement&)> look = [&] (const juce::XmlElement& x) -> int
        {
            for (auto* c : x.getChildIterator())
            {
                if (c->hasTagName ("text:list-style") && c->getStringAttribute ("style:name") == style)
                    return c->getChildByName ("text:list-level-style-number") != nullptr && c->getChildByName ("text:list-level-style-bullet") == nullptr ? 1 : 0;
                if (const int r = look (*c); r >= 0) return r;
            }
            return -1;
        };
        return look (*xml) == 1;
    };

    body = [&] (const juce::XmlElement& x, const Place& at, int level, int* count)
    {
        if (level > 60) return;
        for (auto* c : x.getChildIterator())
        {
            if (c->hasTagName ("text:p") || c->hasTagName ("text:h"))
            {
                paragraph (*c, at, count != nullptr && *count > 0 ? juce::String (*count) + ". " : juce::String());
                if (count != nullptr) count = nullptr;
            }
            else if (c->hasTagName ("text:list"))
            {
                const bool numbers = numbered (c->getStringAttribute ("text:style-name"));
                int n = 0;
                for (auto* item : c->getChildIterator())
                    if (item->hasTagName ("text:list-item") || item->hasTagName ("text:list-header")) { ++n; int own = numbers ? n : 0; body (*item, at, level + 1, &own); }
            }
            else if (c->hasTagName ("table:table") && at.table < 0)
            {
                const int id = tables++;
                int row = 0;
                std::function<void (const juce::XmlElement&)> rows = [&] (const juce::XmlElement& t)
                {
                    for (auto* r : t.getChildIterator())
                    {
                        if (! r->hasTagName ("table:table-row")) { rows (*r); continue; }       // table-header-rows, table-rows...
                        int column = 0;
                        for (auto* k : r->getChildIterator())
                        {
                            if (! k->getTagName().endsWith ("table-cell")) continue;
                            body (*k, { id, row, column }, level + 1, nullptr);
                            column += juce::jlimit (1, 1000, k->getIntAttribute ("table:number-columns-repeated", 1));      // las tapadas por otra mas ancha tambien cuentan
                        }
                        ++row;
                    }
                };
                rows (*c);
            }
            else if (! c->hasTagName ("text:tracked-changes") && ! c->hasTagName ("office:annotation") && ! c->hasTagName ("office:forms") && ! c->isTextElement()) body (*c, at, level + 1, count);
        }
    };

    if (auto* b = xml->getChildByName ("office:body")) body (*b, {}, 0, nullptr);
    return cells.empty() ? juce::Result::fail (T ("El documento no lleva texto.")) : juce::Result::ok();
}

//==============================================================================
//  RTF: ordenes con barra y grupos entre llaves. Se siguen el texto, la negrita y las tablas; lo demas se salta
//==============================================================================
static juce::Result readRtfCells (const char* p, const char* end, std::vector<Cell>& cells)
{
    if (end - p < 6 || std::strncmp (p, "{\\rtf", 5) != 0) return juce::Result::fail (T ("No es un documento RTF."));
    struct State { bool skip = false, bold = false; int unicodeSkip = 1; };
    std::vector<State> saved;
    State s;
    struct Piece { juce::String text; int bold = 0, letters = 0; bool heading = false; };
    Piece now;
    int table = -1, tables = 0, row = 0, column = 0, toSkip = 0;
    bool inTable = false, wasInTable = false, heading = false;
    juce::juce_wchar high = 0;

    auto put = [&] (juce::juce_wchar c)
    {
        if (s.skip || c == 0) return;
        now.text << juce::String::charToString (c);
        if (! juce::CharacterFunctions::isWhitespace (c)) { ++now.letters; now.bold += s.bold ? 1 : 0; }
    };
    auto flush = [&]
    {
        const auto t = now.text.replaceCharacter ((juce::juce_wchar) 0xa0, ' ').trim();
        const bool title = heading || (now.letters > 0 && now.bold == now.letters && juce::StringArray::fromTokens (t, " ", {}).size() <= 10);
        if (t.isNotEmpty())
            for (auto& l : juce::StringArray::fromLines (t))
                if (l.trim().isNotEmpty()) cells.push_back ({ l.trim(), inTable ? table : -1, inTable ? row : 0, inTable ? column : 0, title });
        now = {};
    };

    static const juce::StringArray ignored { "fonttbl", "colortbl", "stylesheet", "info", "pict", "header", "footer", "headerl", "headerr", "headerf", "footerl", "footerr", "footerf", "footnote",
                                             "listtable", "listoverridetable", "revtbl", "rsidtbl", "generator", "themedata", "colorschememapping", "latentstyles", "datastore", "object", "fldinst",
                                             "xmlnstbl", "mmathPr", "bkmkstart", "bkmkend", "annotation", "atnid", "atnauthor", "pntext", "deleted" };
    while (p < end)
    {
        const char c = *p++;
        if (c == '{') { saved.push_back (s); if (saved.size() > 2000) break; continue; }
        if (c == '}') { if (saved.empty()) break; s = saved.back(); saved.pop_back(); toSkip = 0; continue; }
        if (c == '\r' || c == '\n') continue;
        if (c != '\\')
        {
            if (toSkip > 0) { --toSkip; continue; }
            if (inTable && ! wasInTable && ! s.skip) { table = tables++; row = column = 0; wasInTable = true; }
            if (! inTable && ! s.skip) wasInTable = false;
            put (pdf::winAnsi ((juce::uint8) c));
            continue;
        }
        if (p >= end) break;

        if (*p == '\'')
        {
            if (end - p < 3) break;
            const int h = pdf::Lexer::hex (p[1]), l = pdf::Lexer::hex (p[2]);
            p += 3;
            if (toSkip > 0) { --toSkip; continue; }
            if (h >= 0 && l >= 0) put (pdf::winAnsi (h * 16 + l));
            continue;
        }
        if (! juce::CharacterFunctions::isLetter (*p))
        {
            const char k = *p++;
            if (k == '*') s.skip = true;                        // un destino que no se conoce
            else if (k == '~') put (' ');
            else if (k == '_') put ('-');
            else if (k == '\\' || k == '{' || k == '}') { if (toSkip > 0) --toSkip; else put ((juce::juce_wchar) k); }
            else if (k == '\n' || k == '\r') { if (! s.skip) flush(); }
            continue;
        }

        std::string word;
        while (p < end && ((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z'))) word += *p++;
        bool has = false, minus = false;
        int n = 0;
        if (p < end && *p == '-') { minus = true; ++p; }
        while (p < end && *p >= '0' && *p <= '9' && n < 100000000) { n = n * 10 + (*p++ - '0'); has = true; }
        if (minus) n = -n;
        if (p < end && *p == ' ') ++p;

        if (word == "bin") { p += juce::jlimit ((std::ptrdiff_t) 0, end - p, (std::ptrdiff_t) n); continue; }
        if (ignored.contains (juce::String (word))) { s.skip = true; continue; }
        if (word == "uc") { s.unicodeSkip = n; continue; }
        if (s.skip) continue;

        if (word == "u")
        {
            const auto u = (juce::juce_wchar) (n < 0 ? n + 65536 : n);
            if (u >= 0xd800 && u < 0xdc00) high = u;
            else if (u >= 0xdc00 && u < 0xe000) { if (high != 0) put (0x10000 + ((high - 0xd800) << 10) + (u - 0xdc00)); high = 0; }
            else put (u);
            toSkip = s.unicodeSkip;
        }
        else if (word == "par" || word == "sect" || word == "page") flush();
        else if (word == "line")        put ('\n');
        else if (word == "tab")         put ('\t');
        else if (word == "b")           s.bold = ! has || n != 0;
        else if (word == "plain")       s.bold = false;
        else if (word == "outlinelevel") heading = true;
        else if (word == "pard")        { heading = false; inTable = false; }
        else if (word == "intbl")       { inTable = true; if (! wasInTable) { table = tables++; row = column = 0; wasInTable = true; } }
        else if (word == "cell")        { inTable = true; if (! wasInTable) { table = tables++; row = column = 0; wasInTable = true; } flush(); ++column; }
        else if (word == "row")         { now = {}; ++row; column = 0; }
        else if (word == "emdash")      put (0x2014);
        else if (word == "endash")      put (0x2013);
        else if (word == "lquote")      put (0x2018);
        else if (word == "rquote")      put (0x2019);
        else if (word == "ldblquote")   put (0x201c);
        else if (word == "rdblquote")   put (0x201d);
        else if (word == "bullet")      put (0x2022);
    }
    flush();
    return cells.empty() ? juce::Result::fail (T ("El documento no lleva texto.")) : juce::Result::ok();
}

std::vector<Cell> cellsOf (const juce::StringArray& lines)
{
    std::vector<Cell> r;
    int table = -1, tables = 0, row = 0;

    for (auto& l : lines)
    {
        juce::StringArray parts;
        parts.addTokens (l, l.containsChar ('|') ? "|" : "\t", {});
        for (auto& p : parts) p = p.trim();
        if (l.containsChar ('|')) { if (parts.size() > 1 && parts[0].isEmpty()) parts.remove (0); if (parts.size() > 1 && parts[parts.size() - 1].isEmpty()) parts.remove (parts.size() - 1); }
        const bool columns = parts.size() > 1 && l.trim().containsAnyOf ("|\t");

        if (! columns) { table = -1; r.push_back ({ l.trim() }); continue; }
        if (table < 0) { table = tables++; row = 0; }
        for (int i = 0; i < parts.size(); ++i) if (parts[i].isNotEmpty() && ! parts[i].containsOnly ("-=:")) r.push_back ({ parts[i], table, row, i, false });
        ++row;
    }
    return r;
}

juce::Result readCells (const juce::File& f, std::vector<Cell>& cells)
{
    cells.clear();
    if (f.hasFileExtension ("docx")) return readDocxCells (f, cells);
    if (f.hasFileExtension ("odt;ott"))  return readOdtCells (f, cells);
    if (f.hasFileExtension ("rtf"))
    {
        juce::MemoryBlock m;
        if (f.getSize() > 300 * 1024 * 1024 || ! f.loadFileAsData (m)) return juce::Result::fail (T ("No se puede abrir el archivo."));
        return readRtfCells ((const char*) m.getData(), (const char*) m.getData() + m.getSize(), cells);
    }

    if (f.hasFileExtension ("pdf"))
    {
        juce::MemoryBlock m;
        if (f.getSize() > 300 * 1024 * 1024 || ! f.loadFileAsData (m)) return juce::Result::fail (T ("No se puede abrir el archivo."));
        return readPdfCells (m.getData(), m.getSize(), cells);
    }

    juce::StringArray lines;
    const auto r = read (f, lines);
    if (r.wasOk()) cells = cellsOf (lines);
    return r;
}

juce::Result read (const juce::File& f, juce::StringArray& lines)
{
    lines.clear();
    if (f.hasFileExtension ("docx")) return readDocx (f, lines);
    if (f.hasFileExtension ("odt;ott;rtf"))
    {
        std::vector<Cell> cells;
        const auto r = readCells (f, cells);
        for (auto& c : cells) lines.add (c.text);
        return r;
    }
    if (f.hasFileExtension ("doc"))  return juce::Result::fail (T ("Es un Word antiguo (.doc). Guárdalo como .docx o PDF, o pega el texto."));
    if (f.hasFileExtension ("pages")) return juce::Result::fail (T ("Es un documento de Pages. Expórtalo como PDF o Word, o pega el texto."));

    juce::MemoryBlock m;
    if (f.getSize() > 300 * 1024 * 1024 || ! f.loadFileAsData (m)) return juce::Result::fail (T ("No se puede abrir el archivo."));
    if (f.hasFileExtension ("pdf")) return readPdf (m.getData(), m.getSize(), lines);

    // Texto: UTF-8 o UTF-16; si no es valido, el de Windows
    juce::String text;
    auto* d = (const char*) m.getData();
    if (m.getSize() >= 2 && (((juce::uint8) d[0] == 0xff && (juce::uint8) d[1] == 0xfe) || ((juce::uint8) d[0] == 0xfe && (juce::uint8) d[1] == 0xff))) text = m.toString();
    else if (juce::CharPointer_UTF8::isValidString (d, (int) m.getSize())) text = juce::String::fromUTF8 (d, (int) m.getSize());
    else for (size_t i = 0; i < m.getSize(); ++i) if (auto c = pdf::winAnsi ((juce::uint8) d[i])) text << juce::String::charToString (c);

    for (auto& l : juce::StringArray::fromLines (text)) if (l.trim().isNotEmpty()) lines.add (l.trim());
    return lines.isEmpty() ? juce::Result::fail (T ("El archivo está vacío.")) : juce::Result::ok();
}

//==============================================================================
juce::String simple (const juce::String& s)
{
    static const juce::String from = juce::String::fromUTF8 ("áàäâéèëêíìïîóòöôúùüûñç"), to ("aaaaeeeeiiiioooouuuunc");
    juce::String r;
    for (auto c : s.toLowerCase())
    {
        if (const int i = from.indexOfChar (c); i >= 0) c = to[i];
        if (juce::CharacterFunctions::isLetterOrDigit (c)) r << juce::String::charToString (c);
    }
    return r;
}

static bool endsSentence (const juce::String& w)
{
    const auto t = w.trimCharactersAtEnd (juce::String::fromUTF8 ("\"'»”)"));
    return t.endsWithChar ('.') || t.endsWithChar ('!') || t.endsWithChar ('?') || t.endsWith (juce::String::fromUTF8 ("…"));
}

std::vector<Phrase> phrases (const std::vector<Word>& words, double pause, int maxLetters)
{
    std::vector<Phrase> r;
    bool open = false;

    for (auto& w : words)
    {
        const auto text = w.text.trim();
        if (text.isEmpty()) continue;

        if (open)
        {
            auto& p = r.back();
            const bool longish = p.text.length() > maxLetters || (p.text.length() > maxLetters * 6 / 10 && p.text.endsWithChar (','));
            if (w.start - p.end > pause || endsSentence (p.text) || longish) open = false;
        }

        if (! open) { r.push_back ({ text, w.start, w.end }); open = true; }
        else { r.back().text << " " << text; r.back().end = juce::jmax (r.back().end, w.end); }
    }

    return r;
}

/** 0 a 1: lo que se parecen dos palabras ya simplificadas. */
static double likeness (const juce::String& a, const juce::String& b)
{
    if (a == b) return 1.0;
    const int n = a.length(), m = b.length();
    if (juce::jmax (n, m) < 4 || std::abs (n - m) > 3) return 0.0;
    std::vector<int> row ((size_t) m + 1);
    for (int j = 0; j <= m; ++j) row[(size_t) j] = j;
    for (int i = 1; i <= n; ++i)
    {
        int diagonal = row[0];
        row[0] = i;
        for (int j = 1; j <= m; ++j)
        {
            const int up = row[(size_t) j];
            row[(size_t) j] = juce::jmin (juce::jmin (up, row[(size_t) j - 1]) + 1, diagonal + (a[i - 1] == b[j - 1] ? 0 : 1));
            diagonal = up;
        }
    }
    const double s = 1.0 - row[(size_t) m] / (double) juce::jmax (n, m);
    return s >= 0.6 ? s : 0.0;
}

std::vector<Phrase> align (const std::vector<Word>& words, const juce::StringArray& script)
{
    struct S { juce::String shown, plain; int line; };
    std::vector<S> s;
    for (int i = 0; i < script.size(); ++i)
        for (auto& w : juce::StringArray::fromTokens (script[i], " \t", {}))
            if (auto p = simple (w); p.isNotEmpty()) s.push_back ({ w, p, i });
            else if (w.isNotEmpty() && ! s.empty() && s.back().line == i && ! w.containsOnly (juce::String::fromUTF8 ("-–—•*"))) s.back().shown << w;     // un signo suelto va con la de antes

    auto r = phrases (words);
    const int m = (int) s.size();
    if (m == 0) return r;

    for (auto& p : r)
    {
        std::vector<juce::String> said;
        for (auto& w : juce::StringArray::fromTokens (p.text, " ", {})) if (auto x = simple (w); x.isNotEmpty()) said.push_back (x);
        const int n = (int) said.size();
        if (n == 0) continue;

        // El trozo del guion que mejor encaja con la frase (alineado local, palabra a palabra)
        std::vector<double> score ((size_t) ((n + 1) * (m + 1)), 0.0);
        std::vector<char> from (score.size(), 0);
        auto at = [&] (int i, int j) { return (size_t) (i * (m + 1) + j); };
        double best = 0.0;
        int bi = 0, bj = 0;
        for (int i = 1; i <= n; ++i)
            for (int j = 1; j <= m; ++j)
            {
                const double like = likeness (said[(size_t) i - 1], s[(size_t) j - 1].plain);
                const double d = score[at (i - 1, j - 1)] + (like > 0.0 ? like * 2.0 - 0.6 : -0.7);
                const double u = score[at (i - 1, j)] - 0.6, l = score[at (i, j - 1)] - (s[(size_t) j - 1].line != s[(size_t) juce::jmin (j, m - 1)].line ? 0.9 : 0.6);
                double v = 0.0; char k = 0;
                if (d > v) { v = d; k = 1; }
                if (u > v) { v = u; k = 2; }
                if (l > v) { v = l; k = 3; }
                score[at (i, j)] = v;
                from[at (i, j)] = k;
                if (v > best + 1.0e-9) { best = v; bi = i; bj = j; }
            }

        int i = bi, j = bj, same = 0;
        while (i > 0 && j > 0 && from[at (i, j)] != 0)
        {
            const char k = from[at (i, j)];
            if (k == 1) { same += likeness (said[(size_t) i - 1], s[(size_t) j - 1].plain) > 0.0 ? 1 : 0; --i; --j; }
            else if (k == 2) --i;
            else --j;
        }

        // Tiene que coincidir la mayor parte; las muy cortas, enteras
        if (same < (n <= 2 ? n : (int) std::ceil (n * 0.6))) continue;

        // Las palabras del principio o del final que no se han reconocido tambien se dijeron: se cogen del guion, sin salir de la linea
        int first = j, last = bj - 1;       // s[first..last]
        for (int k = 0; k < i && first > 0 && s[(size_t) first - 1].line == s[(size_t) first].line && ! endsSentence (s[(size_t) first - 1].shown); ++k) --first;
        for (int k = bi; k < n && last + 1 < m && s[(size_t) last + 1].line == s[(size_t) last].line && ! endsSentence (s[(size_t) last].shown); ++k) ++last;

        juce::String text;
        for (int k = first; k <= last; ++k) text << (text.isEmpty() ? "" : " ") << s[(size_t) k].shown;
        p.text = text;
        p.fromScript = true;
    }

    return r;
}

double found (const std::vector<Word>& words, const juce::StringArray& lines, int* line)
{
    std::vector<juce::String> said, script;
    std::vector<int> from;
    for (auto& w : words) if (auto x = simple (w.text); x.isNotEmpty() && said.size() < 1500) said.push_back (x);
    for (int i = 0; i < lines.size(); ++i)
        for (auto& w : juce::StringArray::fromTokens (lines[i], " \t", {})) if (auto x = simple (w); x.isNotEmpty()) { script.push_back (x); from.push_back (i); }
    if (said.empty() || script.empty()) return 0.0;

    // Alineado local: cuantas palabras de lo dicho se encuentran seguidas en el guion
    struct Cell { double score = 0.0; int same = 0, start = -1; };
    std::vector<Cell> last (script.size() + 1), now (script.size() + 1);
    Cell best;
    for (auto& s : said)
    {
        now[0] = {};
        for (size_t j = 1; j <= script.size(); ++j)
        {
            const double like = likeness (s, script[j - 1]);
            Cell c = last[j - 1];
            if (c.start < 0) c.start = (int) j - 1;
            c.score += like > 0.0 ? like * 2.0 - 0.6 : -0.7;
            c.same += like > 0.0 ? 1 : 0;
            if (last[j].score - 0.6 > c.score)    { c = last[j];    c.score -= 0.6; }
            if (now[j - 1].score - 0.6 > c.score) { c = now[j - 1]; c.score -= 0.6; }
            now[j] = c.score > 0.0 ? c : Cell();
            if (now[j].score > best.score) best = now[j];
        }
        std::swap (last, now);
    }
    if (line != nullptr && best.start >= 0) *line = from[(size_t) best.start];
    return (double) best.same / (double) said.size();
}

std::vector<Line> spoken (const juce::StringArray& script)
{
    std::vector<Line> r;
    juce::String waiting;

    for (auto l : script)
    {
        l = l.trim();
        // «10:00:05:12 texto», «00:05 - texto» o el TC solo en su linea
        const auto head = l.initialSectionContainingOnly ("0123456789:;.,");
        juce::String code;
        if (head.containsChar (':') && head.length() >= 4 && head.retainCharacters ("0123456789").length() >= 3)
        {
            code = head.replaceCharacter (';', ':').trimCharactersAtEnd (":.,");
            l = l.substring (head.length()).trimCharactersAtStart (juce::String::fromUTF8 (" \t-–—|>:"));
        }

        if (l.isEmpty()) { if (code.isNotEmpty()) waiting = code; continue; }
        r.push_back ({ l, code.isNotEmpty() ? code : waiting });
        waiting = {};
    }

    return r;
}
} // namespace txs::ScriptText
