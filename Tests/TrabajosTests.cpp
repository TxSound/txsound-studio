// «TxStudioEngineTests trabajos <voces> <salida> [cuantos]» (0.69): cuanto acierta el reparto de un zip con guion.
// Inventa trabajos que imitan el material que llega de verdad (desorden, contrapeo, parejas mono, VO mezclada o aparte, guiones de
// varios formatos) y cuenta en que pista acaba cada clip. Las voces son sinteticas y los textos, inventados. No va en las baterias.
#include "Comun.h"
#include "engine/AafSort.h"
#include "engine/Identify.h"
#include "engine/StudioEngine.h"
#if __has_include("engine/PairUp.h")
 #include "engine/PairUp.h"
 #define TXS_NUEVO 1
#endif

using namespace txs;
using Identify::Role;

namespace trabajos
{
constexpr double sr = 48000.0;
using Buf = std::vector<float>;

Buf leer (const juce::File& f)
{
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));
    if (r == nullptr) return {};
    juce::AudioBuffer<float> b (1, (int) r->lengthInSamples);
    r->read (&b, 0, b.getNumSamples(), 0, true, false);
    Buf o (b.getReadPointer (0), b.getReadPointer (0) + b.getNumSamples());
    // Sin el silencio de los extremos
    size_t a = 0, z = o.size();
    while (a < z && std::abs (o[a]) < 0.003f) ++a;
    while (z > a && std::abs (o[z - 1]) < 0.003f) --z;
    return { o.begin() + (std::ptrdiff_t) a, o.begin() + (std::ptrdiff_t) z };
}

void escribe (const juce::File& f, const Buf& l, const Buf* r = nullptr)
{
    juce::WavAudioFormat wav;
    f.deleteFile();
    std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (f.createOutputStream().release(), sr, r != nullptr ? 2 : 1, 24, {}, 0));
    const float* c[] { l.data(), r != nullptr ? r->data() : nullptr };
    w->writeFromFloatArrays (c, r != nullptr ? 2 : 1, (int) l.size());
}

/** Musica inventada: acordes, bajo y caja, con los dos lados distintos. */
void musica (Buf& l, Buf& r, double dura, juce::Random& z)
{
    const int n = (int) (dura * sr);
    l.assign ((size_t) n, 0.0f); r = l;
    const double pulso = 60.0 / (84 + z.nextInt (60)), raiz = 98.0 * std::pow (2.0, z.nextInt (12) / 12.0);
    const int grados[4] { 0, z.nextBool() ? 5 : 9, z.nextBool() ? 7 : 3, z.nextBool() ? 5 : 10 };
    double ruidoso = 0.0;
    for (int i = 0; i < n; ++i)
    {
        const double t = i / sr, compas = t / (pulso * 4.0), en = std::fmod (t, pulso);
        const double base = raiz * std::pow (2.0, grados[(int) compas % 4] / 12.0);
        double a = 0.0, b = 0.0;
        const int notas[3] { 0, 4, 7 };
        for (int k = 0; k < 3; ++k)
        {
            const double f = 2.0 * base * std::pow (2.0, notas[k] / 12.0);
            for (int h = 1; h < 5; ++h)
            {
                a += std::sin (juce::MathConstants<double>::twoPi * f * h * t * 1.001 + k) / h * 0.05;
                b += std::sin (juce::MathConstants<double>::twoPi * f * h * t * 0.999 + k * 2 + h) / h * 0.05;
            }
        }
        const double bajo = std::sin (juce::MathConstants<double>::twoPi * base * 0.5 * t) * 0.2 * std::exp (-en * 3.0);
        ruidoso = z.nextFloat() * 2.0 - 1.0;
        const double caja = ((int) (t / pulso) % 2 == 1 ? 0.18 : 0.05) * ruidoso * std::exp (-en * 30.0);
        l[(size_t) i] = (float) (a + bajo + caja);
        r[(size_t) i] = (float) (b + bajo + caja * 0.9);
    }
}

/** Efecto inventado: 0 barrido, 1 golpe, 2 ambiente, 3 subida. */
void efecto (Buf& l, Buf& r, int que, double dura, juce::Random& z)
{
    const int n = (int) (dura * sr);
    l.assign ((size_t) n, 0.0f); r = l;
    double p1 = 0, p2 = 0, q1 = 0, q2 = 0;
    for (int i = 0; i < n; ++i)
    {
        const double t = i / sr, x = t / dura, a = z.nextFloat() * 2.0 - 1.0, b = que == 2 ? z.nextFloat() * 2.0 - 1.0 : a;
        const double corte = que == 0 ? 0.02 + 0.5 * std::sin (x * 3.1416) : que == 1 ? 0.03 : que == 2 ? 0.08 : 0.01 + 0.5 * x * x;
        const double nivel = que == 0 ? std::pow (std::sin (x * 3.1416), 2.0) : que == 1 ? std::exp (-t * 6.0) : que == 2 ? 0.25 * juce::jmin (1.0, t * 4.0) : x * x;
        p1 += corte * (a - p1); p2 += corte * (p1 - p2);
        q1 += corte * (b - q1); q2 += corte * (q1 - q2);
        const double grave = que == 1 ? std::sin (juce::MathConstants<double>::twoPi * 55.0 * t * (1.0 - 0.2 * x)) * 0.6 : 0.0;
        const double lado = que == 0 ? x : 0.5;
        l[(size_t) i] = (float) ((p2 * 1.6 + grave) * nivel * (0.5 + 0.5 * (1.0 - lado)));
        r[(size_t) i] = (float) ((q2 * 1.6 + grave) * nivel * (0.5 + 0.5 * lado));
    }
}

/** Una referencia grabada con prisas: ruido, sala y sin agudos. */
Buf casera (const Buf& v, juce::Random& z)
{
    Buf o (v.size() + 4000, 0.0f);
    double bajo = 0.0;
    for (size_t i = 0; i < o.size(); ++i)
    {
        double x = i < v.size() ? v[i] : 0.0;
        for (auto [d, g] : { std::pair (677, 0.32), { 1311, 0.22 }, { 2203, 0.15 }, { 3571, 0.1 } }) if (i >= (size_t) d && i - (size_t) d < v.size()) x += v[i - (size_t) d] * g;
        bajo += 0.35 * (x + (z.nextFloat() - 0.5) * 0.012 - bajo);
        o[i] = (float) bajo;
    }
    return o;
}

struct Verdad { juce::String clip; Role role; int pareja = -1; bool cantada = false; };
struct Linea { bool total; juce::String id, texto; };
struct Pieza { int segundos; std::vector<Linea> lineas; };

struct Trabajo
{
    std::vector<std::shared_ptr<Aaf::Document>> aafs;
    std::vector<Verdad> verdad;
    juce::File guion;
    juce::String resumen;
};

juce::String esc (const juce::String& s)    { return s.replace ("&", "&amp;").replace ("<", "&lt;").replace (">", "&gt;").replace ("\"", "&quot;"); }

/** El guion en ese formato y con esa maquetacion. */
juce::File guion (const juce::File& dir, const juce::String& titulo, const std::vector<Pieza>& piezas, int versiones, int formato, int forma, const std::map<juce::String, juce::String>& textos)
{
    // forma 0: etiquetas en cada linea; 1: tabla etiqueta-texto; 2: tabla con columnas Totales y Locucion; 3: titulos de seccion
    struct Fila { juce::StringArray celdas; bool titulo = false; };
    std::vector<Fila> f;
    auto comi = [] (int s) { return juce::String (s) + "\""; };
    juce::StringArray d; for (auto& p : piezas) d.add (comi (p.segundos));
    f.push_back ({ { titulo }, true });
    f.push_back ({ { juce::String::fromUTF8 ("Duración: ") + d.joinIntoString (" y ") } });
    f.push_back ({ { "Versiones: " + juce::String (versiones) } });
    const juce::StringArray cierres { textos.at ("L09"), textos.at ("L10"), textos.at ("L11"), textos.at ("L12") };

    for (auto& p : piezas)
    {
        f.push_back ({ { "SPOT " + comi (p.segundos) }, true });
        if (forma == 2) f.push_back ({ { "TOTALES", juce::String::fromUTF8 ("LOCUCIÓN") }, true });
        for (auto& l : p.lineas)
        {
            if (forma == 0)      f.push_back ({ { (l.total ? "TOTAL: " : "LOC: ") + l.texto } });
            else if (forma == 1) f.push_back ({ { l.total ? "TOTAL" : "LOC", l.texto } });
            else if (forma == 2) f.push_back ({ { l.total ? l.texto : juce::String(), l.total ? juce::String() : l.texto } });
            else { f.push_back ({ { l.total ? "TOTALES" : juce::String::fromUTF8 ("LOCUCIÓN") }, true }); f.push_back ({ { l.texto } }); }
        }
        if (forma == 0) f.push_back ({ { "GFX: ESTRENO LUNES" } });
        if (forma == 1) f.push_back ({ { "GFX", "ESTRENO LUNES" } });
        f.push_back ({ { "Cierres:" }, true });
        for (int v = 0; v < versiones; ++v) f.push_back ({ { juce::String (v + 1) + ". " + cierres[v % 4] } });
    }

    if (formato == 0)       // odt
    {
        juce::String x ("<?xml version=\"1.0\" encoding=\"UTF-8\"?><office:document-content xmlns:office=\"o\" xmlns:text=\"t\" xmlns:table=\"b\" xmlns:style=\"s\" xmlns:fo=\"f\"><office:automatic-styles>"
                        "<style:style style:name=\"P1\" style:family=\"paragraph\"><style:text-properties fo:font-weight=\"bold\"/></style:style></office:automatic-styles><office:body><office:text>");
        bool dentro = false;
        for (auto& r : f)
        {
            const bool tabla = r.celdas.size() > 1;
            if (tabla && ! dentro) x << "<table:table>";
            if (! tabla && dentro) x << "</table:table>";
            dentro = tabla;
            if (tabla) x << "<table:table-row>";
            for (auto& c : r.celdas)
            {
                if (tabla) x << "<table:table-cell>";
                x << (r.titulo ? "<text:p text:style-name=\"P1\">" : "<text:p>") << esc (c) << "</text:p>";
                if (tabla) x << "</table:table-cell>";
            }
            if (tabla) x << "</table:table-row>";
        }
        x << (dentro ? "</table:table>" : "") << "</office:text></office:body></office:document-content>";
        juce::ZipFile::Builder b;
        b.addEntry (new juce::MemoryInputStream (x.toRawUTF8(), x.getNumBytesAsUTF8(), true), 5, "content.xml", {});
        const auto file = dir.getChildFile ("Guion.odt");
        file.deleteFile();
        juce::FileOutputStream o (file);
        b.writeToStream (o, nullptr);
        return file;
    }
    if (formato == 1)       // docx
    {
        juce::String x ("<?xml version=\"1.0\" encoding=\"UTF-8\"?><w:document xmlns:w=\"x\" xmlns:mc=\"y\"><w:body>");
        bool dentro = false;
        for (auto& r : f)
        {
            const bool tabla = r.celdas.size() > 1;
            if (tabla && ! dentro) x << "<w:tbl>";
            if (! tabla && dentro) x << "</w:tbl>";
            dentro = tabla;
            if (tabla) x << "<w:tr>";
            for (auto& c : r.celdas)
                x << (tabla ? "<w:tc>" : "") << "<w:p><w:r>" << (r.titulo ? "<w:rPr><w:b/></w:rPr>" : "") << "<w:t>" << esc (c) << "</w:t></w:r></w:p>" << (tabla ? "</w:tc>" : "");
            if (tabla) x << "</w:tr>";
        }
        x << (dentro ? "</w:tbl>" : "") << "</w:body></w:document>";
        juce::ZipFile::Builder b;
        b.addEntry (new juce::MemoryInputStream (x.toRawUTF8(), x.getNumBytesAsUTF8(), true), 5, "word/document.xml", {});
        const auto file = dir.getChildFile ("Guion.docx");
        file.deleteFile();
        juce::FileOutputStream o (file);
        b.writeToStream (o, nullptr);
        return file;
    }

    // pdf: Helvetica, con las columnas en su sitio
    juce::MemoryOutputStream m, cuerpo;
    double y = 50.0;
    for (auto& r : f)
    {
        double alto = 14.0;
        for (int c = 0; c < r.celdas.size(); ++c)
        {
            juce::StringArray lineas; juce::String ahora;
            const int cabe = r.celdas.size() > 1 ? 44 : 90;
            for (auto& w : juce::StringArray::fromTokens (r.celdas[c], " ", {})) { if (ahora.length() + w.length() > cabe) { lineas.add (ahora.trim()); ahora = {}; } ahora << w << ' '; }
            lineas.add (ahora.trim());
            for (int k = 0; k < lineas.size(); ++k)
            {
                if (lineas[k].isEmpty()) continue;
                cuerpo << "BT /" << (r.titulo ? "F2" : "F1") << " 10 Tf 1 0 0 1 " << (forma == 1 && c == 1 ? 130 : 50 + c * 260) << " " << (800.0 - y - k * 12.0) << " Tm (";
                for (auto ch : lineas[k]) { if (ch == '(' || ch == ')' || ch == '\\') cuerpo.writeByte ('\\'); cuerpo.writeByte ((char) ch); }
                cuerpo << ") Tj ET\n";
            }
            alto = juce::jmax (alto, 12.0 * lineas.size() + 8.0);
        }
        y += alto;
    }
    m << "%PDF-1.4\n1 0 obj <</Type/Catalog/Pages 2 0 R>> endobj\n2 0 obj <</Type/Pages/Kids[3 0 R]/Count 1/Resources<</Font<</F1 5 0 R/F2 6 0 R>>>>>> endobj\n"
      << "3 0 obj <</Type/Page/Parent 2 0 R/Contents 4 0 R>> endobj\n4 0 obj <</Length " << (int) cuerpo.getDataSize() << ">> stream\n";
    m.write (cuerpo.getData(), cuerpo.getDataSize());
    m << "\nendstream endobj\n5 0 obj <</Type/Font/Subtype/Type1/BaseFont/Helvetica/Encoding/WinAnsiEncoding>> endobj\n6 0 obj <</Type/Font/Subtype/Type1/BaseFont/Helvetica-Bold/Encoding/WinAnsiEncoding>> endobj\n";
    const auto file = dir.getChildFile ("Guion.pdf");
    file.replaceWithData (m.getData(), m.getDataSize());
    return file;
}

Trabajo inventa (int numero, const juce::File& voces, const juce::File& dir)
{
    Trabajo t;
    juce::Random z (7001 + numero * 97);
    auto uno = [&z] (int n) { return z.nextInt (n); };
    std::map<juce::String, juce::String> es, en;
    for (auto& l : juce::StringArray::fromLines (voces.getChildFile ("textos.txt").loadFileAsString()))
    {
        const auto p = juce::StringArray::fromTokens (l, "\t", {});
        if (p.size() == 3) (p[0].contains ("es") ? es : en)[p[1]] = p[2];
    }

    // Como es este trabajo
    const bool mezclados = numero % 3 == 0, estereo = numero % 4 < 2, refLocal = numero % 2 == 1, cantada = numero % 5 == 4;
    const int orden = numero % 3;           // 0 desastre, 1 regular, 2 ordenado
    const int nombres = (numero / 2) % 3;   // 0 no dicen nada, 1 algunos, 2 claros
    const int versiones = 2 + uno (3);
    std::vector<int> duras = numero % 10 == 7 ? std::vector<int> { 60, 30 } : numero % 10 == 3 ? std::vector<int> { 30, 20 } : std::vector<int> { 30, 15 };

    dir.createDirectory();
    juce::StringArray tt { "T01", "T02", "T03", "T04", "T05", "T06", "T07", "T08", "T09", "T10", "T11", "T12" }, ll { "L01", "L02", "L03", "L04", "L05", "L06", "L07", "L08" };
    for (auto* l : { &tt, &ll }) for (int i = l->size(); --i > 0;) l->move (uno (i + 1), i);

    // La musica es la misma en todas las duraciones: un archivo largo
    const int cuantas = 1 + uno (2);
    std::vector<std::pair<Buf, Buf>> mus ((size_t) cuantas);
    for (auto& m : mus)
    {
        musica (m.first, m.second, 70.0, z);
        if (cantada && &m == &mus[0])
        {
            const auto v = leer (voces.getChildFile (numero % 2 ? "es_song_0.wav" : "en_song_0.wav"));
            for (size_t at = 24000; at + v.size() < m.first.size(); at += v.size() + 48000)
                for (size_t i = 0; i < v.size(); ++i)
                {
                    // Un eco corto y una modulacion regular: suena a cantado, no a hablado
                    const float s = (v[i] + (i > 5000 ? 0.4f * v[i - 5000] : 0.0f)) * 0.55f;
                    m.first[at + i] += s; m.second[at + i] += s;
                }
        }
    }

    int cuenta = numero * 1000;
    int pareja = 0;
    std::vector<Pieza> piezas;

    for (size_t a = 0; a < duras.size(); ++a)
    {
        auto doc = std::make_shared<Aaf::Document>();
        doc->name = "Trabajo " + juce::String (numero) + " " + juce::String (duras[a]) + "s";
        doc->startTc = "10:00:00:00";
        doc->rate = tc::defaultRate();
        const int pistas = 8 + uno (5);
        for (int i = 0; i < pistas; ++i) { Aaf::Track k; k.number = i + 1; k.name = "Audio " + juce::String (i + 1); doc->tracks.push_back (k); }

        auto cabe = [&] (int pista, double de, double hasta) { for (auto& c : doc->tracks[(size_t) pista].clips) if (c.start < hasta - 0.0001 && c.start + c.length > de + 0.0001) return false; return true; };
        auto poner = [&] (const juce::File& f, int canales, Role role, const juce::String& claro, double at, double len, double off, int casa, float pan, int par, bool canta, int junto) -> int
        {
            // casa: la pista en la que tocaria; con desorden, cualquiera que tenga sitio
            int p = junto >= 0 ? junto : casa;
            if (junto < 0 && (orden == 0 || (orden == 1 && uno (4) == 0))) p = uno (pistas);
            for (int k = 0; k < pistas && ! cabe (p, at, at + len); ++k) p = (p + 1) % pistas;
            if (! cabe (p, at, at + len)) { Aaf::Track n; n.number = (int) doc->tracks.size() + 1; n.name = "Audio " + juce::String (n.number); doc->tracks.push_back (n); p = (int) doc->tracks.size() - 1; }

            int s = -1;
            for (size_t i = 0; i < doc->sources.size(); ++i) if (doc->sources[i].file == f) s = (int) i;
            if (s < 0) { Aaf::Source x; x.name = f.getFileName(); x.original = f.getFullPathName(); x.file = f; x.channels = canales; x.sampleRate = sr; doc->sources.push_back (x); s = (int) doc->sources.size() - 1; }

            Aaf::Clip c;
            const bool dice = nombres == 2 || (nombres == 1 && uno (2) == 0);
            c.name = (dice ? claro : juce::String (uno (2) ? "A0" : "clip_")) + " " + juce::String (++cuenta);
            c.start = at; c.length = len; c.offset = off;
            c.gainDb = 0.0f;
            c.audio = { { s, 0 } };
            doc->tracks[(size_t) p].clips.push_back (c);
            if (pan != 0.0f && doc->tracks[(size_t) p].clips.size() == 1) doc->tracks[(size_t) p].pan = pan;
            t.verdad.push_back ({ c.name, role, par, canta });
            return p;
        };
        // Un sonido estereo: en un archivo, o en dos mono (con sus lados en el nombre o sin decirlo)
        auto ponerEstereo = [&] (const juce::String& base, const Buf& l, const Buf& r, Role role, const juce::String& claro, double at, double len, double off, int casa, bool canta)
        {
            const bool dos = uno (10) < 7;
            if (! dos) { const auto f = dir.getChildFile (base + ".wav"); if (! f.existsAsFile()) escribe (f, l, &r); poner (f, 2, role, claro, at, len, off, casa, 0.0f, -1, canta, -1); return; }
            const int como = uno (3);
            const char* lados[3][2] { { ".L", ".R" }, { "_1", "_2" }, { " A1", " A2" } };
            const auto fl = dir.getChildFile (base + lados[como][0] + ".wav"), fr = dir.getChildFile (base + lados[como][1] + ".wav");
            if (! fl.existsAsFile()) { escribe (fl, l); escribe (fr, r); }
            const int id = ++pareja;
            const int p = poner (fl, 1, role, claro + (como == 0 ? ".L" : ""), at, len, off, casa, 0.0f, id, canta, -1);
            poner (fr, 1, role, claro + (como == 0 ? ".R" : ""), at, len, off, (p + 1) % pistas, 0.0f, id, canta, (p + 1) % pistas);
        };

        Pieza pieza { duras[a], {} };
        double at = 0.4;
        const int hueco = duras[a] >= 30 ? 99 : 1;
        int nt = 0, nl = 0;
        const double fin = duras[a] - 5.0;

        for (int k = 0; k < 40; ++k)
        {
            const bool total = k % 2 == (numero % 2);
            const auto id = total ? tt[(int) (nt % 12)] : ll[(int) (nl % 8)];
            const int quien = total ? uno (2) : 0;
            const auto vEs = leer (voces.getChildFile ("es_" + id + "_" + juce::String (quien) + ".wav")), vEn = leer (voces.getChildFile ("en_" + id + "_" + juce::String (quien) + ".wav"));
            const double len = juce::jmax (vEs.size(), vEn.size()) / sr;
            if (at + len > fin) break;
            juce::ignoreUnused (hueco);

            if (total && mezclados)
            {
                Buf m (juce::jmax (vEs.size() + 9600, vEn.size()), 0.0f);
                for (size_t i = 0; i < vEn.size(); ++i) m[i] += vEn[i] * 0.22f;
                for (size_t i = 0; i < vEs.size(); ++i) m[i + 9600] += vEs[i];
                const auto f = dir.getChildFile ("m" + juce::String (numero) + "_" + id + "_" + juce::String (quien) + ".wav");
                escribe (f, m, estereo ? &m : nullptr);
                poner (f, estereo ? 2 : 1, Role::totales, "TOT", at, m.size() / sr, 0.0, 0, 0.0f, -1, false, -1);
            }
            else if (total)
            {
                const auto f = dir.getChildFile ("d" + juce::String (numero) + "_" + id + "_" + juce::String (quien) + ".wav"), g = dir.getChildFile ("o" + juce::String (numero) + "_" + id + "_" + juce::String (quien) + ".wav");
                escribe (f, vEs, estereo ? &vEs : nullptr);
                escribe (g, vEn, estereo ? &vEn : nullptr);
                poner (f, estereo ? 2 : 1, Role::totales, "TOT ESP", at + 0.2, vEs.size() / sr, 0.0, 0, 0.0f, -1, false, -1);
                poner (g, estereo ? 2 : 1, Role::original, "TOT VO", at, vEn.size() / sr, 0.0, 1, 0.0f, -1, false, -1);
            }
            else
            {
                const auto v = casera (refLocal ? vEs : vEn, z);
                const auto f = dir.getChildFile ("r" + juce::String (numero) + "_" + id + ".wav");
                escribe (f, v);
                poner (f, 1, Role::reference, "LOC REF", at, v.size() / sr, 0.0, 2, 0.0f, -1, false, -1);
            }
            pieza.lineas.push_back ({ total, id, es[id] });
            ++(total ? nt : nl);
            at += len + 0.5 + 0.6 * z.nextFloat();
        }

        // La musica: entera o a trozos que se alternan entre dos parejas de pistas
        double desde = 0.0;
        for (int m = 0; m < cuantas; ++m)
        {
            const double hasta = m + 1 == cuantas ? (double) duras[a] : duras[a] * 0.55;
            const int trozos = 1 + uno (3);
            const double cada = (hasta - desde) / trozos;
            for (int k = 0; k < trozos; ++k)
            {
                const double en = desde + k * cada, off = en + a * 3.0;
                const auto base = "s" + juce::String (numero) + "_" + juce::String (m);
                auto &l = mus[(size_t) m].first, &r = mus[(size_t) m].second;
                if ((numero / 3) % 2 == 0) { ponerEstereo (base, l, r, Role::music, "MUS", en, cada, off, 3 + (k % 2) * 2, cantada && m == 0); continue; }
                // Consolidado: cada clip trae solo su trozo, con medio segundo de margen
                const double antes = juce::jmin (0.5, off);
                const auto x = (std::ptrdiff_t) ((off - antes) * sr), y = juce::jmin ((std::ptrdiff_t) l.size(), (std::ptrdiff_t) ((off + cada + 0.5) * sr));
                ponerEstereo (base + "_" + juce::String (a) + juce::String (k), { l.begin() + x, l.begin() + y }, { r.begin() + x, r.begin() + y }, Role::music, "MUS", en, cada, antes, 3 + (k % 2) * 2, cantada && m == 0);
            }

            desde = hasta;
        }

        for (int k = 0, n = 3 + uno (5); k < n; ++k)
        {
            Buf l, r;
            const int que = uno (4);
            const double len = que == 2 ? 4.0 + uno (5) : 0.7 + z.nextFloat() * 1.8;
            efecto (l, r, que, len, z);
            ponerEstereo ("f" + juce::String (numero) + "_" + juce::String (a) + "_" + juce::String (k), l, r, Role::effects, que == 2 ? "AMB" : "FX", z.nextFloat() * (float) (duras[a] - len - 0.2), len, 0.0, 6 + (k % 2), false);
        }
        for (auto& k : doc->tracks) std::sort (k.clips.begin(), k.clips.end(), [] (auto& x, auto& y) { return x.start < y.start; });
        piezas.push_back (pieza);
        t.aafs.push_back (doc);
    }

    const int formato = numero % 3, forma = (numero / 3) % 4;
    t.guion = guion (dir, "La pieza " + juce::String (numero), piezas, versiones, formato, forma, es);
    t.resumen << (mezclados ? "VO mezclada" : "VO aparte") << ", ref " << (refLocal ? "local" : "VO") << ", " << (orden == 0 ? "desastre" : orden == 1 ? "regular" : "ordenado") << ", nombres "
              << (nombres == 0 ? "mudos" : nombres == 1 ? "a medias" : "claros") << ", " << t.guion.getFileExtension() << " forma " << forma << (cantada ? ", cantada" : "") << ((numero / 3) % 2 ? ", consolidado" : "");
    return t;
}

juce::String nombre (Role r)    { return r == Role::totales ? "Totales" : r == Role::original ? "Totales VO" : r == Role::reference ? "Loc. referencia" : r == Role::music ? "Musica" : r == Role::effects ? "Efectos" : "Locucion"; }
} // namespace trabajos

int pruebasTrabajos (const juce::File& voces, const juce::File& salida, int primero, int cuantos)
{
    using namespace trabajos;
    salida.createDirectory();
    WorkProfile::setRootForTests (salida.getChildFile ("Perfiles"));
    te::Engine engine ("TxSound Studio Pruebas Trabajos", std::make_unique<UiPruebas>(), std::make_unique<MotorPruebas>());
    engine.getPropertyStorage().getPropertiesFile().setValue ("txTranscriptionFolder", "C:\\Program Files\\TxSound\\Studio\\Transcripcion");
    const auto tools = Transcriber::Tools::find (engine);
    const auto profile = WorkProfile::load ("General");
    std::map<Role, std::pair<int, int>> tipo;
    std::map<std::pair<Role, juce::String>, int> confunde;
    int parejas = 0, bien = 0, malUnidas = 0, seguras = 0, segurasMal = 0;
    juce::String detalle;

    for (int n = primero; n < primero + cuantos; ++n)
    {
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        const auto dir = salida.getChildFile ("trabajo" + juce::String (n));
        dir.deleteRecursively();
        auto t = inventa (n, voces, dir.getChildFile ("material"));

        std::vector<ScriptText::Cell> celdas;
        const auto leido = ScriptText::readCells (t.guion, celdas);
        ScriptPlan::Plan plan;
        if (leido.wasOk()) plan = ScriptPlan::read (celdas);

        const auto archivo = dir.getChildFile ("sesion.tracktionedit");
        auto edit = te::createEmptyEdit (engine, archivo);
        for (auto* x : te::getAudioTracks (*edit)) edit->deleteTrack (x);
        double at = 0.0;
        juce::StringArray unidas;

        for (size_t i = 0; i < t.aafs.size(); ++i)
        {
            auto& d = *t.aafs[i];
            Aaf::Placement w;
            w.start = at;
            w.sessionAtStart = i == 0;
            w.startTc = d.startTc;
            AafSort::joinPairs (d);
            Aaf::Prepared p;
            Aaf::prepare (engine, d, dir, true, p, [] (double, const juce::String&) { return true; });
            auto kinds = AafSort::listen (p, [] (double) { return true; });
           #if TXS_NUEVO
            for (auto& u : PairUp::join (engine, d, p, kinds, [] (double) { return true; })) unidas.add (u.left + "|" + u.right);
           #endif
            const auto s = AafSort::sort (*edit, d, p, kinds, profile, w);
            Aaf::apply (*edit, s->document, s->prepared, s->where);
            at = std::ceil (at + d.end() + 5.0);
        }

        std::map<juce::uint64, Identify::Decision> dicho;
        juce::String fallo = leido.failed() ? "guion: " + leido.getErrorMessage() : juce::String();
        {
            Identify::Listener listener;
            bool acabo = false;
            listener.onFinish = [&] (juce::Result r, std::vector<Identify::Entry> all)
            {
                if (r.failed()) fallo << r.getErrorMessage();
                else { Identify::apply (*edit, all, profile); for (auto& x : all) dicho[x.clip.getRawID()] = x.decision; }
                acabo = true;
            };
            if (const auto r = listener.start (*edit, tools, plan, profile); r.failed()) { fallo << " " << r.getErrorMessage(); acabo = true; }
            while (! acabo) juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
        }

        // Donde ha quedado cada uno
        std::map<juce::String, std::pair<Role, const Identify::Decision*>> queda;
        std::map<juce::String, juce::String> pista;
        for (auto* k : te::getAudioTracks (*edit))
            for (auto* c : k->getClips())
            {
                auto clave = c->state[Aaf::sortedAsId].toString();
                const auto d = dicho.find (c->itemID.getRawID());
                queda[clave] = { Identify::roleOfTrack (k->getName(), profile), d != dicho.end() ? &d->second : nullptr };
                pista[clave] = k->getName();
            }
        for (auto& u : unidas)
        {
            const auto l = u.upToFirstOccurrenceOf ("|", false, false), r = u.fromFirstOccurrenceOf ("|", false, false);
            queda[r] = queda[l]; pista[r] = pista[l];
        }

        int mal = 0;
        for (auto& v : t.verdad)
        {
            const auto q = queda.find (v.clip);
            auto& c = tipo[v.role];
            ++c.second;
            const bool ok = q != queda.end() && q->second.first == v.role;
            c.first += ok ? 1 : 0;
            if (q != queda.end() && q->second.second != nullptr && q->second.second->trust == Identify::Trust::high) { ++seguras; segurasMal += ok ? 0 : 1; }
            if (! ok)
            {
                ++mal;
                ++confunde[{ v.role, q != queda.end() ? pista[v.clip].trimCharactersAtEnd ("0123456789 ") : juce::String ("(perdido)") }];
                detalle << "  " << n << "  " << v.clip << (v.cantada ? " (cantada)" : "") << ": es " << nombre (v.role) << " y va a " << pista[v.clip]
                        << (q != queda.end() && q->second.second != nullptr ? " [" + Identify::nameOf (q->second.second->trust) + "] " + q->second.second->why : juce::String()) << "\n";
            }
        }
        std::map<int, juce::StringArray> por;
        for (auto& v : t.verdad) if (v.pareja > 0) por[v.pareja].add (v.clip);
        for (auto& [id, dos] : por)
        {
            ++parejas;
            const bool ok = unidas.contains (dos[0] + "|" + dos[1]) || unidas.contains (dos[1] + "|" + dos[0]);
            bien += ok ? 1 : 0;
            if (! ok) detalle << "  " << n << "  pareja sin unir: " << dos.joinIntoString (" + ") << "\n";
        }
        for (auto& u : unidas)
        {
            bool buena = false;
            for (auto& [id, dos] : por) buena = buena || (dos.contains (u.upToFirstOccurrenceOf ("|", false, false)) && dos.contains (u.fromFirstOccurrenceOf ("|", false, false)));
            if (! buena) { ++malUnidas; detalle << "  " << n << "  unidas sin serlo: " << u << "\n"; }
        }
        std::printf ("%2d  %3d clips, %2d mal  %4.1f s  %s%s\n", n, (int) t.verdad.size(), mal, (juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0, t.resumen.toRawUTF8(), fallo.isNotEmpty() ? ("  !! " + fallo).toRawUTF8() : "");
        edit.reset();
        if (cuantos > 3) dir.deleteRecursively();
    }

    juce::String s;
    int a = 0, b = 0;
    for (auto& [r, c] : tipo) { s << nombre (r).paddedRight (' ', 18) << c.first << "/" << c.second << "  " << juce::String (100.0 * c.first / juce::jmax (1, c.second), 1) << " %\n"; a += c.first; b += c.second; }
    s << "TOTAL             " << a << "/" << b << "  " << juce::String (100.0 * a / juce::jmax (1, b), 1) << " %\n"
      << "Parejas mono      " << bien << "/" << parejas << ", y " << malUnidas << " unidas sin serlo\n"
      << "Con seguridad alta " << seguras << ", de ellas mal " << segurasMal << "\n\nConfusiones:\n";
    for (auto& [k, n] : confunde) s << "  " << nombre (k.first) << " -> " << k.second << ": " << n << "\n";
    std::printf ("\n%s", s.toRawUTF8());
    salida.getChildFile ("resultado.txt").replaceWithText (s + "\n" + detalle);
    return 0;
}
