#include "ZipIn.h"
#include "ui/Text.h"
#include <array>
#include <set>

using tx::T;

namespace txs::ZipIn
{
namespace
{
juce::uint16 u16 (const void* p)    { return juce::ByteOrder::littleEndianShort (p); }
juce::uint32 u32 (const void* p)    { return juce::ByteOrder::littleEndianInt (p); }
juce::int64 i64 (const void* p)     { return (juce::int64) juce::ByteOrder::littleEndianInt64 (p); }

// Los 128 signos de arriba de cada pagina. Las minusculas con tilde y la ene coinciden; las mayusculas con tilde solo estan en la 850
const char* const cp850 = "ÇüéâäàåçêëèïîìÄÅÉæÆôöòûùÿÖÜø£Ø×ƒáíóúñÑªº¿®¬½¼¡«»░▒▓│┤ÁÂÀ©╣║╗╝¢¥┐└┴┬├─┼ãÃ╚╔╩╦╠═╬¤ðÐÊËÈıÍÎÏ┘┌█▄¦Ì▀ÓßÔÒõÕµþÞÚÛÙýÝ¯´\xc2\xad±‗¾¶§÷¸°¨·¹³²■\xc2\xa0";
const char* const cp437 = "ÇüéâäàåçêëèïîìÄÅÉæÆôöòûùÿÖÜ¢£¥₧ƒáíóúñÑªº¿⌐¬½¼¡«»░▒▓│┤╡╢╖╕╣║╗╝╜╛┐└┴┬├─┼╞╟╚╔╩╦╠═╬╧╨╤╥╙╘╒╓╫╪┘┌█▄▌▐▀αßΓπΣσµτΦΘΩδ∞φε∩≡±≥≤⌠⌡÷≈°∙·√ⁿ²■\xc2\xa0";

juce::String decode (const juce::MemoryBlock& b, const char* page)
{
    const auto table = juce::String::fromUTF8 (page);
    juce::String s;
    for (size_t i = 0; i < b.getSize(); ++i)
        {
        const auto c = (juce::uint8) b[i];
        s << juce::String::charToString (c < 128 ? (juce::juce_wchar) c : table[c - 128]);
    }
    return s;
}

int strange (const juce::String& s)
{
    int n = 0;
    for (auto p = s.getCharPointer(); ! p.isEmpty(); ++p) n += *p >= 128 && ! juce::CharacterFunctions::isLetter (*p) && *p != 0xaa && *p != 0xba && *p != 0xbf && *p != 0xa1 ? 1 : 0;
    return n;
}

} // namespace

juce::uint32 crc32 (const void* data, size_t bytes, juce::uint32 soFar)
{
    static const auto table = []
    {
        std::array<juce::uint32, 256> t {};
        for (juce::uint32 i = 0; i < 256; ++i) { auto c = i; for (int k = 0; k < 8; ++k) c = (c & 1) ? 0xedb88320u ^ (c >> 1) : c >> 1; t[i] = c; }
        return t;
    }();
    auto c = ~soFar;
    for (auto* p = static_cast<const juce::uint8*> (data); bytes-- > 0; ++p) c = table[(c ^ *p) & 255] ^ (c >> 8);
    return ~c;
}

/** Letra y tilde sueltas (asi las escribe Mac), en un solo signo: es como lo escribe Windows. */
juce::String composed (const juce::String& s)
{
    struct Mark { juce::juce_wchar mark; const char *plain, *full; };
    static const Mark marks[] = { { 0x300, "aeiouAEIOU", "àèìòùÀÈÌÒÙ" }, { 0x301, "aeiouyAEIOUY", "áéíóúýÁÉÍÓÚÝ" }, { 0x302, "aeiouAEIOU", "âêîôûÂÊÎÔÛ" },
                                  { 0x303, "anoANO", "ãñõÃÑÕ" }, { 0x308, "aeiouyAEIOU", "äëïöüÿÄËÏÖÜ" }, { 0x30a, "aA", "åÅ" }, { 0x327, "cC", "çÇ" } };
    juce::String out;
    for (auto p = s.getCharPointer(); ! p.isEmpty(); ++p)
    {
        juce::juce_wchar joined = 0;
        for (auto& m : marks)
            if (*p == m.mark && out.isNotEmpty())
                if (const int i = juce::String (m.plain).indexOfChar (out.getLastCharacter()); i >= 0)
                    joined = juce::String::fromUTF8 (m.full)[i];
        if (joined != 0) out = out.dropLastCharacters (1);
        out << juce::String::charToString (joined != 0 ? joined : *p);
    }
    return out;
}

juce::String nameFrom (const juce::MemoryBlock& b, bool utf8)
{
    const auto* text = static_cast<const char*> (b.getData());
    const int n = (int) b.getSize();
    if (n == 0) return {};

    // Tambien sin la marca: los de Mac son UTF-8 y no la llevan. Con las tildes sueltas, que Windows ensenaria aparte
    if (juce::CharPointer_UTF8::isValidString (text, n)) return composed (juce::String::fromUTF8 (text, n));
    juce::ignoreUnused (utf8);          // la lleva y no lo es: mejor adivinar que perder el archivo
    const auto a = decode (b, cp850), z = decode (b, cp437);
    return strange (z) < strange (a) ? z : a;
}

juce::String cleanPath (const juce::String& path)
{
    static const juce::StringArray reserved { "con", "prn", "aux", "nul", "com1", "com2", "com3", "com4", "com5", "com6", "com7", "com8", "com9",
                                              "lpt1", "lpt2", "lpt3", "lpt4", "lpt5", "lpt6", "lpt7", "lpt8", "lpt9" };
    juce::StringArray r;

    for (auto part : juce::StringArray::fromTokens (path.replaceCharacter ('\\', '/'), "/", {}))
    {
        juce::String s;
        for (auto p = part.getCharPointer(); ! p.isEmpty(); ++p)
            s << (*p < 32 || *p == 127 || juce::String ("<>:\"|?*").containsChar (*p) ? juce::String ("_") : juce::String::charToString (*p));

        s = s.trimCharactersAtEnd (". ").trimStart();
        if (s.isEmpty()) continue;              // «.», «..» y los huecos: nunca fuera de la carpeta
        if (reserved.contains (s.upToFirstOccurrenceOf (".", false, false), true)) s = "_" + s;

        if (s.length() > 180)
        {
            const auto ext = s.fromLastOccurrenceOf (".", true, false);
            s = ext.length() < 10 && s.containsChar ('.') ? s.substring (0, 180 - ext.length()) + ext : s.substring (0, 180);
        }

        r.add (s);
    }

    return r.joinIntoString ("/");
}

std::vector<Item> read (const juce::File& f)
{
    std::vector<Item> r;
    juce::FileInputStream in (f);
    if (in.failedToOpen()) return r;
    const auto total = in.getTotalLength();

    // El final del indice: 22 bytes y, si lo lleva, un comentario
    const auto tail = (int) juce::jmin (total, (juce::int64) 65557);
    juce::MemoryBlock end ((size_t) tail);
    in.setPosition (total - tail);
    if (tail < 22 || in.read (end.getData(), tail) != tail) return r;
    const auto* e = static_cast<const char*> (end.getData());
    int at = tail - 22;
    while (at >= 0 && u32 (e + at) != 0x06054b50) --at;
    if (at < 0) return r;

    juce::int64 count = u16 (e + at + 10), length = u32 (e + at + 12), start = u32 (e + at + 16);
    const auto endAt = total - tail + at;
    bool big = false;

    // Mas de 4 GB o de 65535 archivos
    if ((count == 0xffff || length == 0xffffffff || start == 0xffffffff) && at >= 20 && u32 (e + at - 20) == 0x07064b50)
    {
        char b[56];
        if (in.setPosition (i64 (e + at - 12)) && in.read (b, 56) == 56 && u32 (b) == 0x06064b50)
        {
            count = i64 (b + 32); length = i64 (b + 40); start = i64 (b + 48);
            big = true;
        }
    }

    if (length <= 0 || length > 256 * 1024 * 1024 || start < 0) return r;
    juce::MemoryBlock dir ((size_t) length);
    auto load = [&] (juce::int64 from) { return in.setPosition (from) && in.read (dir.getData(), (int) length) == (int) length && u32 (dir.getData()) == 0x02014b50; };
    juce::int64 shift = 0;
    if (! load (start))                         // con algo pegado delante, los sitios van corridos
    {
        shift = endAt - length - start;
        if (big || shift == 0 || ! load (start + shift)) return r;
    }

    std::set<juce::String> used;
    const auto* d = static_cast<const char*> (dir.getData());

    for (juce::int64 pos = 0, i = 0; i < count && pos + 46 <= length && u32 (d + pos) == 0x02014b50; ++i)
    {
        const int nameLength = u16 (d + pos + 28), extra = u16 (d + pos + 30), comment = u16 (d + pos + 32), flags = u16 (d + pos + 8);
        if (pos + 46 + nameLength + extra > length) break;
        Item x;
        x.method = u16 (d + pos + 10);
        x.crc = u32 (d + pos + 16);
        x.packed = u32 (d + pos + 20);
        x.size = u32 (d + pos + 24);
        x.offset = u32 (d + pos + 42);
        x.locked = (flags & 1) != 0;
        const juce::MemoryBlock name (d + pos + 46, (size_t) nameLength);
        juce::String own;

        for (int k = 0; k + 4 <= extra;)
        {
            const auto* p = d + pos + 46 + nameLength + k;
            const int id = u16 (p), n = u16 (p + 2);
            if (k + 4 + n > extra) break;

            if (id == 1)
            {
                int q = 4;
                for (auto* v : { &x.size, &x.packed, &x.offset })
                    if (*v == 0xffffffff && q + 8 <= n + 4) { *v = i64 (p + q); q += 8; }
            }
            else if (id == 0x7075 && n > 5 && u32 (p + 5) == crc32 (name.getData(), name.getSize()) && juce::CharPointer_UTF8::isValidString (p + 9, n - 5))
                own = composed (juce::String::fromUTF8 (p + 9, n - 5));          // el nombre bueno, aparte (Info-ZIP y otros)

            k += 4 + n;
        }

        x.offset += shift;
        x.original = own.isNotEmpty() ? own : nameFrom (name, (flags & 0x800) != 0);
        x.folder = x.original.endsWithChar ('/') || x.original.endsWithChar ('\\');
        x.path = cleanPath (x.original);

        if (! x.folder && x.path.isNotEmpty())
        {
            const auto wanted = x.path;
            const auto dot = wanted.lastIndexOfChar ('.') > wanted.lastIndexOfChar ('/') ? wanted.lastIndexOfChar ('.') : wanted.length();
            for (int n = 2; ! used.insert (x.path.toLowerCase()).second; ++n)
                x.path = wanted.substring (0, dot) + " (" + juce::String (n) + ")" + wanted.substring (dot);
        }

        r.push_back (std::move (x));
        pos += 46 + nameLength + extra + comment;
    }

    return r;
}

juce::Result extract (const juce::File& zip, const Item& x, const juce::File& to, const std::function<bool (juce::int64)>& progress)
{
    if (x.folder) return to.createDirectory();
    if (x.locked) return juce::Result::fail (T ("tiene contraseña"));
    if (x.method != 0 && x.method != 8) return juce::Result::fail (T ("está comprimido de una forma que Studio no conoce. Sácalo con 7-Zip"));

    auto in = std::make_unique<juce::FileInputStream> (zip);
    char head[30];
    if (in->failedToOpen() || ! in->setPosition (x.offset) || in->read (head, 30) != 30 || u32 (head) != 0x04034b50)
        return juce::Result::fail (T ("está dañado en el zip"));

    const auto from = x.offset + 30 + u16 (head + 26) + u16 (head + 28);
    std::unique_ptr<juce::InputStream> source = std::make_unique<juce::SubregionStream> (in.release(), from, x.packed, true);
    if (x.method == 8)
        source = std::make_unique<juce::GZIPDecompressorInputStream> (source.release(), true, juce::GZIPDecompressorInputStream::deflateFormat, x.size);

    if (auto r = to.getParentDirectory().createDirectory(); r.failed()) return juce::Result::fail (T ("no se puede crear su carpeta"));
    auto fail = [&] (const juce::String& why) { to.deleteFile(); return juce::Result::fail (why); };
    juce::int64 done = 0;
    juce::uint32 crc = 0;

    {
        juce::FileOutputStream out (to);
        if (out.failedToOpen()) return juce::Result::fail (T ("no se puede crear con ese nombre"));
        out.setPosition (0);
        out.truncate();
        juce::HeapBlock<char> buffer (1 << 18);

        while (done < x.size)
        {
            const int n = source->read (buffer, (int) juce::jmin ((juce::int64) (1 << 18), x.size - done));
            if (n <= 0) break;
            if (! out.write (buffer, (size_t) n)) { done = -1; break; }
            crc = crc32 (buffer, (size_t) n, crc);
            done += n;
            if (! progress (done)) { done = -2; break; }
        }

        out.flush();
        if (done >= 0 && out.getStatus().failed()) done = -1;
    }

    if (done == -2) return fail (T ("Cancelado."));
    if (done == -1) return fail (T ("no cabe en el disco"));
    if (done != x.size || crc != x.crc) return fail (T ("está dañado en el zip"));
    return juce::Result::ok();
}
} // namespace txs::ZipIn
