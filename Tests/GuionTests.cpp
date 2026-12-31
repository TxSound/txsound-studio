// «TxStudioEngineTests guion» (0.62): el guion por su estructura y que es cada audio. Todos los textos son inventados.
#include "Tarjeta.h"
#include "engine/Identify.h"
#include "engine/Listen.h"
#include "engine/PieceCopy.h"
#include "engine/ScriptPlan.h"
#include "engine/Texts.h"
#include "engine/TrackHelpers.h"

using namespace txs;
using ScriptPlan::Use;
using Identify::Role;
using Identify::Trust;

namespace
{
juce::String u (const char* s)      { return juce::String::fromUTF8 (s); }

struct Letra { double x, y, cuerpo; juce::String texto; bool negrita = false; };

/** Un PDF de una pagina, con cada texto en su sitio (y, desde arriba). */
juce::MemoryBlock pdfDe (const std::vector<Letra>& todo)
{
    juce::MemoryOutputStream m, cuerpo;
    for (auto& l : todo)
    {
        cuerpo << "BT /" << (l.negrita ? "F2 " : "F1 ") << l.cuerpo << " Tf 1 0 0 1 " << l.x << " " << (800.0 - l.y) << " Tm (";
        for (auto c : l.texto)
            if (c == '(' || c == ')' || c == '\\') { cuerpo.writeByte ('\\'); cuerpo.writeByte ((char) c); }
            else cuerpo.writeByte ((char) (c == 0x201d ? 0x94 : c));
        cuerpo << ") Tj ET\n";
    }
    m << "%PDF-1.4\n1 0 obj <</Type/Catalog/Pages 2 0 R>> endobj\n2 0 obj <</Type/Pages/Kids[3 0 R]/Count 1/Resources<</Font<</F1 5 0 R/F2 6 0 R>>>>>> endobj\n"
      << "3 0 obj <</Type/Page/Parent 2 0 R/Contents 4 0 R>> endobj\n4 0 obj <</Length " << (int) cuerpo.getDataSize() << ">> stream\n";
    m.write (cuerpo.getData(), cuerpo.getDataSize());
    m << "\nendstream endobj\n5 0 obj <</Type/Font/Subtype/Type1/BaseFont/Helvetica/Encoding/WinAnsiEncoding>> endobj\n6 0 obj <</Type/Font/Subtype/Type1/BaseFont/Helvetica-Bold/Encoding/WinAnsiEncoding>> endobj\n";
    return m.getMemoryBlock();
}

ScriptPlan::Plan dePdf (const std::vector<Letra>& t)
{
    const auto m = pdfDe (t);
    std::vector<ScriptText::Cell> c;
    ScriptText::readPdfCells (m.getData(), m.getSize(), c);
    return ScriptPlan::read (c);
}

ScriptPlan::Plan deTexto (const juce::String& t, const std::vector<ScriptPlan::Format>& f = {})
{
    juce::StringArray l;
    for (auto& x : juce::StringArray::fromLines (t)) if (x.trim().isNotEmpty()) l.add (x);
    return ScriptPlan::read (ScriptText::cellsOf (l), f);
}

/** «T30.1 texto | L30.2 texto | N0.0 texto» */
juce::String dice (const ScriptPlan::Plan& p)
{
    juce::StringArray s;
    for (auto& l : p.lines) s.add ((l.use == Use::totales ? "T" : l.use == Use::narration ? "L" : "N") + juce::String (l.seconds) + "." + juce::String (l.version) + " " + l.text);
    return s.joinIntoString (" | ");
}

juce::String cabeza (const ScriptPlan::Plan& p)
{
    juce::String s (p.title + " /");
    for (int d : p.durations) s << " " << d;
    return s + " / " + juce::String (p.versions);
}

void igual (const juce::String& hay, const juce::String& debe, const char* que)     { ver (hay == debe, que, hay == debe ? juce::String() : "\n         hay:  " + hay + "\n         debe: " + debe); }

juce::File docxDe (const juce::File& f, const juce::String& cuerpo)
{
    juce::ZipFile::Builder b;
    const auto xml = "<?xml version=\"1.0\" encoding=\"UTF-8\"?><w:document xmlns:w=\"x\" xmlns:mc=\"y\"><w:body>" + cuerpo + "</w:body></w:document>";
    b.addEntry (new juce::MemoryInputStream (xml.toRawUTF8(), xml.getNumBytesAsUTF8(), true), 5, "word/document.xml", {});
    juce::FileOutputStream s (f);
    b.writeToStream (s, nullptr);
    return f;
}

std::vector<ScriptText::Word> palabras (const juce::String& s, double desde = 0.0)
{
    std::vector<ScriptText::Word> r;
    for (auto& w : juce::StringArray::fromTokens (s, " ", {})) { r.push_back ({ w, desde, desde + 0.3 }); desde += 0.35; }
    return r;
}

/** Algo parecido a una voz: tono que se mueve, armonicos, silabas y pausas. */
std::vector<float> voz (double segundos, double hz, int semilla)
{
    juce::Random r (semilla);
    std::vector<float> x ((size_t) (segundos * 16000.0));
    double fase = 0.0, f = hz, meta = hz, nivel = 0.0, metaNivel = 0.0;
    float formante = 0.3f;
    double ruido = 0.0;
    for (size_t i = 0; i < x.size(); ++i)
    {
        if (i % 2900 == 0) { meta = hz * (0.85 + 0.3 * r.nextDouble()); metaNivel = r.nextFloat() < 0.25f ? 0.0 : 0.4 + 0.6 * r.nextDouble(); formante = 0.1f + 0.8f * r.nextFloat(); }
        f += (meta - f) * 0.0006;
        nivel += (metaNivel - nivel) * 0.002;
        fase += f / 16000.0;
        double s = 0.0;
        for (int k = 1; k < 18; ++k) s += std::sin (juce::MathConstants<double>::twoPi * fase * k) * std::pow (formante, 0.25 * std::abs (k - 4 - 8 * formante)) / k;
        ruido = 0.6 * ruido + 0.4 * (r.nextDouble() - 0.5);
        x[i] = (float) (nivel * (0.22 * s + 0.05 * ruido));
    }
    return x;
}
} // namespace

int pruebasGuion()
{
    // --- Numeros
    ver (ScriptPlan::durationsIn (u ("Spot de 30” y 15”")) == std::vector<int> { 30, 15 } && ScriptPlan::durationsIn ("60/30 seg") == std::vector<int> { 60, 30 } && ScriptPlan::durationsIn ("1 min") == std::vector<int> { 60 }
          && ScriptPlan::durationsIn ("20''") == std::vector<int> { 20 }, "guion: duraciones escritas de varias formas");
    ver (ScriptPlan::durationsIn ("El 12/05 a las 10:30 cumple 40 años").empty() && ScriptPlan::durationsIn ("10:00:05:12").empty(), "guion: una fecha, una hora o una edad no son duraciones");
    ver (ScriptPlan::versionIn (u ("Versión 2")) == 2 && ScriptPlan::versionIn ("CIERRE B") == 2 && ScriptPlan::versionIn ("V3") == 3 && ScriptPlan::versionIn ("Final 30\"") == 0 && ScriptPlan::versionIn ("un final feliz") == 0, "guion: que version nombra");
    ver (ScriptPlan::languageOf (u ("El sábado por la noche no te lo pierdas, es una historia que hay que ver")) == "es" && ScriptPlan::languageOf ("What are you doing with the car that we have in the garage?") == "en"
          && ScriptPlan::languageOf ("Pim pam").isEmpty(), "guion: el idioma, por sus palabras");

    // --- Etiquetas al principio de linea
    {
        const auto p = deTexto (u ("TÍTULO: La casa del faro\nDURACIONES: 30\" y 15\"\n\n30\"\nVERSIÓN 1\nLOC: Este domingo vuelve el misterio.\nTOTAL (Marta): Nadie sale de aquí.\nTOTAL 2 - ¿Quién apagó la luz?\nGFX: Domingo, 22:00\nLOC: La casa del faro.\n"
                                    "VERSIÓN 2\nLOC: Mañana vuelve el misterio.\nTOT. Nadie sale de aquí.\n15\"\nVERSIÓN 1\nLOC: Este domingo.\nVERSIÓN 2\nLOC: Mañana.\n(música arriba)\n"));
        igual (cabeza (p), u ("La casa del faro / 30 15 / 2"), "guion: titulo, duraciones y versiones");
        igual (dice (p), u ("L30.1 Este domingo vuelve el misterio. | T30.1 Nadie sale de aquí. | T30.1 ¿Quién apagó la luz? | N30.1 Domingo, 22:00 | L30.1 La casa del faro. | L30.2 Mañana vuelve el misterio. | T30.2 Nadie sale de aquí. | "
                            "L15.1 Este domingo. | L15.2 Mañana. | N15.2 (música arriba)"), "guion: cada linea con su tipo y sin la etiqueta");
        ver (p.warnings.isEmpty() && std::all_of (p.lines.begin(), p.lines.end(), [] (auto& l) { return l.sure; }), "guion: con todo etiquetado no hay avisos", p.warnings.joinIntoString (" / "));
    }
    {
        const auto p = deTexto (u ("El bosque 20\"\nLOCUCIÓN\nUna noche en el bosque.\nNadie volvió igual.\nTOTALES\nYo no estuve allí.\nCIERRES\n1. Esta noche.\n2. Mañana.\n3. El viernes.\n"));
        igual (cabeza (p), "El bosque / 20 / 3", "guion: los cierres numerados son versiones");
        igual (dice (p), u ("L20.0 Una noche en el bosque. | L20.0 Nadie volvió igual. | T20.0 Yo no estuve allí. | L20.1 Esta noche. | L20.2 Mañana. | L20.3 El viernes."), "guion: una etiqueta sola vale para lo que sigue");
    }
    {
        const auto p = deTexto (u ("Prueba\n30\"\nV1\nLOC: Uno.\nV2\nLOC: Dos.\n15\"\nV1\nLOC: Tres.\n"));
        ver (p.warnings.size() == 1 && p.warnings[0].contains ("30\", 2; 15\", 1"), "guion: avisa si las versiones no cuadran entre duraciones", p.warnings.joinIntoString (" / "));
        const auto q = deTexto (u ("LOC La isla vuelve a abrir sus puertas.\nTOTAL DIVERSIÓN PARA TODOS\nLocos por la música\n"));
        ver (q.lines.size() >= 1 && q.lines[0].text == u ("La isla vuelve a abrir sus puertas.") && ! dice (q).contains ("T0.0 DIV"), "guion: sin signo detras, solo es etiqueta si esta claro", dice (q));
    }

    {
        const auto p = deTexto (u ("La casa del faro\n30\"\nTOTAL: Yo lo vi.\nNADIE SE FUE\nLOC: La isla no perdona.\nLa casa del faro, estreno el sábado 9 de enero a las 24:00\nLa casa del faro, estreno este sábado a las 24:00\nLa casa del faro, los sábados a las 24:00\n15\"\nTOTAL: Yo lo vi.\n"));
        igual (cabeza (p), "La casa del faro / 30 15 / 3", "guion: la misma frase con otra fecha son versiones");
        ver (dice (p).contains (u ("L0.1 La casa del faro, estreno el sábado 9")) && dice (p).contains (u ("L0.3 La casa del faro, los sábados")) && dice (p).contains ("L30.0 La isla no perdona."), "guion: y valen para todas las duraciones", dice (p));
        const auto q = deTexto (u ("Fiesta\n20\"\nLOC: El viernes a las 22:00 empieza todo.\nLOC: Y no acaba hasta el domingo.\n"));
        igual (cabeza (q), "Fiesta / 20 / 1", "guion: dos fechas en frases distintas no son versiones");
    }

    // --- Tabla de texto, y la de Word
    {
        const auto p = deTexto (u ("El tren\nTIPO | 30\" | 15\"\nLOC | Sale el último tren. | El último tren.\nTOTAL | No llegamos. | No llegamos.\nROTULO | Jueves | Jueves\n"));
        igual (cabeza (p), "El tren / 30 15 / 1", "tabla: las duraciones, en columnas");
        igual (dice (p), u ("L30.0 Sale el último tren. | L15.0 El último tren. | T30.0 No llegamos. | T15.0 No llegamos. | N30.0 Jueves | N15.0 Jueves"), "tabla: tipo por filas y duracion por columnas");
    }
    const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("txstudio-guion-" + juce::Uuid().toString());
    dir.createDirectory();
    {
        auto par = [] (const char* t) { return "<w:p><w:r><w:t>" + u (t) + "</w:t></w:r></w:p>"; };
        auto celda = [&] (const juce::String& d) { return "<w:tc><w:p><w:pPr><w:tabs><w:tab w:val=\"left\"/></w:tabs></w:pPr></w:p>" + d + "</w:tc>"; };
        const auto f = docxDe (dir.getChildFile ("tabla.docx"), "<w:p><w:pPr><w:pStyle w:val=\"Ttulo1\"/></w:pPr><w:r><w:t>El puerto</w:t></w:r></w:p>" + par ("20&quot;") + "<w:tbl><w:tr>" + celda (par ("VÍDEO")) + celda (par ("LOCUCIÓN")) + celda (par ("TOTALES")) + "</w:tr><w:tr>"
                                 + celda (par ("Barcos al amanecer.")) + celda (par ("Todo empezó en el puerto.") + par ("Una tarde.")) + celda ({}) + "</w:tr><w:tr>" + celda (par ("Primer plano de ella.")) + celda ({}) + celda (par ("Yo le vi primero.")) + "</w:tr></w:tbl>"
                                 + "<mc:AlternateContent><mc:Choice><w:p><w:r><w:txbxContent>" + par ("NOTA: sin música") + "</w:txbxContent></w:r></w:p></mc:Choice><mc:Fallback>" + par ("NOTA: sin música") + "</mc:Fallback></mc:AlternateContent>");
        std::vector<ScriptText::Cell> c;
        const auto r = ScriptText::readCells (f, c);
        const auto p = ScriptPlan::read (c);
        igual (cabeza (p), "El puerto / 20 / 1", "word: titulo y duracion");
        igual (dice (p), u ("N20.0 Barcos al amanecer. | L20.0 Todo empezó en el puerto. | L20.0 Una tarde. | N20.0 Primer plano de ella. | T20.0 Yo le vi primero. | N20.0 sin música"), "word: la columna decide, y un cuadro de texto sale una vez");
        ver (r.wasOk(), "word: se lee", r.getErrorMessage());
    }

    // --- PDF
    {
        const auto p = dePdf ({ { 60, 50, 18, "La isla", true }, { 60, 80, 11, "30\"", true },
                                { 60, 110, 11, "LOC" }, { 160, 110, 11, u ("Hay lugares que no salen en los mapas y") }, { 160, 124, 11, u ("que nadie quiere recordar.") },
                                { 60, 138, 11, "TOTAL" }, { 160, 138, 11, u ("Aquí no hay cobertura.") },
                                { 60, 152, 11, "GFX" }, { 160, 152, 11, "Estreno el lunes" },
                                { 60, 166, 11, "LOC" }, { 160, 166, 11, "La isla. Lunes." } });
        igual (cabeza (p), "La isla / 30 / 1", "pdf: titulo grande y duracion");
        igual (dice (p), u ("L30.0 Hay lugares que no salen en los mapas y que nadie quiere recordar. | T30.0 Aquí no hay cobertura. | N30.0 Estreno el lunes | L30.0 La isla. Lunes."), "pdf: etiquetas en la primera columna y el texto en la segunda");
    }
    {
        const auto p = dePdf ({ { 60, 50, 18, "El reloj", true }, { 60, 90, 11, "30\"", true }, { 330, 90, 11, "15\"", true },
                                { 60, 110, 11, "LOC: Cada segundo cuenta cuando el" }, { 330, 110, 11, "LOC: Cada segundo cuenta." }, { 60, 124, 11, "reloj se pone en marcha." }, { 330, 124, 11, "TOTAL: Corre, no mires a nadie." },
                                { 60, 138, 11, "TOTAL: Corre, no mires a nadie." }, { 330, 138, 11, "LOC: El reloj, muy pronto." }, { 60, 152, 11, "LOC: El reloj, muy pronto." } });
        igual (cabeza (p), "El reloj / 30 15 / 1", "pdf: dos columnas de texto corrido, una por duracion");
        igual (dice (p), "L30.0 Cada segundo cuenta cuando el reloj se pone en marcha. | T30.0 Corre, no mires a nadie. | L30.0 El reloj, muy pronto. | L15.0 Cada segundo cuenta. | T15.0 Corre, no mires a nadie. | L15.0 El reloj, muy pronto.",
               "pdf: cada columna se lee entera, sin mezclarlas");
    }
    {
        const auto p = dePdf ({ { 60, 60, 11, "VIDEO", true }, { 330, 60, 11, "LOCUCION", true }, { 60, 80, 11, "Una calle vacia de noche, con lluvia" }, { 330, 80, 11, "Esta noche no salgas de casa sin" }, { 60, 94, 11, "y un coche que pasa muy despacio." }, { 330, 94, 11, "mirar atras." } });
        igual (dice (p), "N0.0 Una calle vacia de noche, con lluvia y un coche que pasa muy despacio. | L0.0 Esta noche no salgas de casa sin mirar atras.", "pdf: columnas con encabezado");
    }
    for (int corte = 0; corte < 700; corte += 13) { const auto m = pdfDe ({ { 60, 60, 11, "LOC" }, { 160, 60, 11, "Uno" }, { 60, 74, 11, "TOTAL" }, { 160, 74, 11, "Dos" } }); std::vector<ScriptText::Cell> c; ScriptText::readPdfCells (m.getData(), juce::jmin ((size_t) corte, m.getSize()), c); }
    ver (true, "pdf: cortado por cualquier sitio, no se cierra");

    // --- Lo que se corrige, se aprende
    {
        const auto uno = u ("Uno\n30\"\nMARTA: Hola a todos.\nPLATÓ: Entra Marta.\nMARTA: Adiós.\nLOC: Muy pronto.\nPLATÓ: Se apaga la luz.\n");
        const auto leido = deTexto (uno);
        auto bien = leido;
        const auto tabla1 = deTexto (u ("Uno\nA | Hola a todos.\nB | Entra Marta con prisa.\n"));
        std::vector<ScriptPlan::Format> f;
        ver (! ScriptPlan::learn (f, leido, bien), "formato: sin corregir nada, no aprende");
        // Un guion sin etiquetas en el que todo era Totales
        const auto sin = deTexto (u ("Dos\n20\"\nNo me esperaba esto.\nYo tampoco te esperaba.\nPues aquí estamos otra vez.\nLOC: Muy pronto.\n"));
        auto corregido = sin;
        for (auto& l : corregido.lines) if (l.key == "sin etiqueta") l.use = Use::totales;
        ver (ScriptPlan::learn (f, sin, corregido) && f.size() == 1, "formato: aprende de lo corregido");
        ver (ScriptPlan::saveFormats (dir, f).wasOk(), "formato: se guarda");
        const auto otra = deTexto (u ("Tres\n30\"\nNunca digas nunca.\nEso ya lo veremos.\nLOC: El martes.\n"), ScriptPlan::loadFormats (dir));
        igual (dice (otra), "T30.0 Nunca digas nunca. | T30.0 Eso ya lo veremos. | L30.0 El martes.", "formato: el siguiente guion igual sale bien solo");
        ver (otra.format.isNotEmpty() && std::all_of (otra.lines.begin(), otra.lines.end(), [] (auto& l) { return l.sure; }), "formato: y dice cual ha usado");
        const auto distinto = deTexto (u ("Cuatro\nLOC | Vuelve el otoño a casa.\nTOTAL | Ya era hora.\n"), ScriptPlan::loadFormats (dir));
        ver (distinto.format.isEmpty(), "formato: en un guion de otro tipo no se aplica");
        auto una = sin;
        una.lines[0].use = Use::silent;
        std::vector<ScriptPlan::Format> g;
        ver (! ScriptPlan::learn (g, sin, una), "formato: una sola linea corregida no es una regla");
    }

    // --- Lo dicho, contra el guion
    {
        const juce::StringArray l { u ("Este domingo vuelve el misterio a la casa del faro."), u ("Nadie sale de aquí con vida.") };
        int linea = -1;
        ver (ScriptText::found (palabras (u ("nadie sale de aqui con bida")), l, &linea) > 0.95 && linea == 1, "cotejo: aunque se haya oido algo mal", juce::String (linea));
        ver (ScriptText::found (palabras ("what are you doing here my friend"), l) < 0.35, "cotejo: en otro idioma no coincide", juce::String (ScriptText::found (palabras ("what are you doing here my friend"), l)));
    }

    // --- Que es cada audio
    const auto plan = deTexto (u ("Pieza\n30\"\nLOC: Este domingo vuelve el misterio a la casa del faro.\nTOTAL: Nadie sale de aquí con vida.\nLOC: Una historia que no podrás olvidar.\nTOTAL: Apaga la luz y no hagas ruido.\nLOC: La casa del faro, muy pronto.\n"));
    auto oido = [] (const char* texto, const char* idioma, double a, double z, Role antes = Role::narration)
    {
        Identify::Heard h;
        h.name = texto; h.voice = h.listened = true; h.language = idioma; h.start = a; h.end = z; h.before = antes; h.words = palabras (u (texto));
        return h;
    };
    {
        // Todo barajado: el reparto por nombre los tiene mal. En otro idioma: uno a la vez que su doblaje, uno donde va la Locucion y uno en un hueco de Totales
        Identify::Heard musica; musica.name = "tema"; musica.before = Role::music; musica.start = 0; musica.end = 30;
        const std::vector<Identify::Heard> todo { oido ("Este domingo vuelve el misterio a la casa del faro", "es", 0, 4, Role::totales), oido ("Nadie sale de aquí con vida", "es", 5, 7), oido ("Nobody gets out of here alive", "en", 5.1, 7.2),
                                                  oido ("A story that you will never forget", "en", 8, 11, Role::totales), oido ("Una historia que no podrás olvidar", "es", 8, 11), oido ("Turn off the light and do not make a sound", "en", 14, 17), oido ("La casa del faro muy pronto", "es", 20, 23), musica };
        const auto r = Identify::decide (todo, plan);
        const Role debe[] { Role::narration, Role::totales, Role::original, Role::reference, Role::narration, Role::original, Role::narration, Role::music };
        bool bien = r.size() == 8;
        juce::String como;
        for (size_t i = 0; i < r.size() && i < 8; ++i) { bien = bien && r[i].role == debe[i]; como << "\n         " << todo[i].name << " -> " << Identify::nameOf (r[i].role) << " (" << Identify::nameOf (r[i].trust) << ") " << r[i].why; }
        ver (bien, "audios: cada uno es lo que dice el guion", como);
        ver (r[0].trust == Trust::high && r[2].trust == Trust::high && r[2].partner == 1 && r[5].trust == Trust::medium, "audios: con su seguridad", como);
        ver (r[2].mute && r[3].mute && r[5].mute && ! r[0].mute && ! r[1].mute && ! r[7].mute, "audios: la VO y la referencia, calladas hasta comprobar");
    }
    {
        // Todo en ingles, sin doblar: por orden
        const auto r = Identify::decide ({ oido ("This Sunday the mystery is back", "en", 0, 4), oido ("Nobody gets out of here", "en", 5, 7), oido ("A story to remember", "en", 8, 11), oido ("Turn off the light", "en", 14, 17), oido ("The lighthouse, coming soon", "en", 20, 23) }, plan);
        ver (r[0].role == Role::reference && r[1].role == Role::original && r[2].role == Role::reference && r[3].role == Role::original && r[4].role == Role::reference && r[0].trust == Trust::medium, "audios: todo en otro idioma, por su orden en el guion");
        // Sin nada que lo aclare: en duda y callado
        const auto s = Identify::decide ({ oido ("Something else entirely", "en", 50, 52), oido ("And another thing", "en", 60, 62) }, plan);
        ver (s[0].trust == Trust::low && s[0].mute && s[0].role == Role::reference, "audios: si no se sabe, en duda y en Mute", s[0].why);
        const auto t = Identify::decide ({ oido ("Esto no lo ha escrito nadie en ningún sitio", "es", 0, 4) }, plan);
        ver (t[0].trust == Trust::low && ! t[0].mute && t[0].role == Role::narration, "audios: voz que no esta en el guion, donde estaba y marcada", t[0].why);
        auto mudo = oido ("", "es", 0, 1, Role::effects);
        ver (Identify::decide ({ mudo }, plan)[0].role == Role::effects, "audios: lo que no se entiende no se mueve");

        // De punta a punta, en otro idioma: si habla en los huecos de los Totales es la referencia; si habla con ellos, la version original (0.72)
        auto larga = [&] (std::initializer_list<std::pair<double, const char*>> frases)
        {
            auto h = oido ("", "en", 0, 30);
            h.words.clear();
            h.fromAaf = true;
            for (auto& [en, texto] : frases) { double at = en; for (auto& w : juce::StringArray::fromTokens (texto, " ", {})) { h.words.push_back ({ w, at, at + 0.4 }); at += 0.4; } }
            return h;
        };
        auto total = [&] (const char* texto, double a, double b) { auto h = oido (texto, "es", a, b, Role::totales); h.fromAaf = true; return h; };
        const auto t1 = total ("Nadie sale de aquí con vida", 0, 4), t2 = total ("Apaga la luz y no hagas ruido", 10, 13);
        const auto hueco = Identify::decide ({ t1, t2, larga ({ { 5.0, "a story to remember" }, { 15.0, "turn off the light" }, { 22.0, "the lighthouse coming soon" } }) }, plan);
        ver (hueco[2].role == Role::reference, "audios: una voz larga que habla en los huecos es la referencia", hueco[2].why);
        const auto encima = Identify::decide ({ t1, t2, larga ({ { 0.2, "nobody gets out of here alive" }, { 10.1, "turn off the light and be quiet" } }) }, plan);
        ver (encima[2].role == Role::original, "audios: y si habla a la vez que ellos, la version original", encima[2].why);

        // Dos sonidos de punta a punta que parecen musica: el ruidoso son los efectos, si va con uno tranquilo
        auto fondo = [&] (const char* archivo, double ruido, bool aaf) { Identify::Heard h; h.name = "tema"; h.source = "tema.mov"; h.file = archivo; h.lane = archivo; h.start = 0; h.end = 30; h.fileSeconds = 30; h.kind = AudioKind::music; h.roughness = ruido; h.fromAaf = aaf; h.before = Role::music; return h; };
        const auto dos = Identify::decide ({ t1, fondo ("a", 2.3, true), fondo ("b", 0.8, true) }, plan), suelta = Identify::decide ({ t1, fondo ("a", 2.3, true), fondo ("b", 0.8, false) }, plan),
                   sola = Identify::decide ({ t1, fondo ("a", 2.3, true) }, plan), iguales = Identify::decide ({ t1, fondo ("a", 1.0, true), fondo ("b", 0.8, true) }, plan);
        ver (dos[1].role == Role::effects && dos[2].role == Role::music, "audios: la mezcla de efectos, distinta de la musica aunque se llamen igual", dos[1].why);
        ver (suelta[1].role == Role::effects, "audios: tambien si la musica llego suelta", suelta[1].why);
        ver (sola[1].role == Role::music && iguales[1].role == Role::music && iguales[2].role == Role::music, "audios: una sola, o dos parecidas, siguen siendo musica");
    }

    // --- La VO, dentro del doblaje o no
    {
        const auto doblaje = voz (4.0, 190.0, 1), vo = voz (4.0, 120.0, 2);
        auto mezcla = [&] (float g, int retraso) { auto m = doblaje; for (size_t i = (size_t) retraso; i < m.size(); ++i) m[i] += g * vo[i - (size_t) retraso]; return m; };
        using S = Identify::Blend::State;
        juce::String c;
        bool si = true;
        for (auto [db, retraso] : { std::pair<float, int> (-6.0f, 0), { -12.0f, 0 }, { -12.0f, 700 }, { -18.0f, 0 } })
        {
            const auto b = Identify::blendOf (mezcla (juce::Decibels::decibelsToGain (db), retraso), vo, 16000.0);
            si = si && b.state == S::yes && std::abs (b.level - db) < 3.0;
            c << juce::String (db, 0) << ": " << juce::String (b.clarity, 1) << ", " << juce::String (b.level, 1) << " dB; ";
        }
        ver (si, "VO: ya mezclada por debajo, se nota y a que nivel", c);
        c = {};
        bool no = true;
        for (int s = 3; s < 11; ++s) { const auto b = Identify::blendOf (voz (4.0, 150.0 + 10 * s, s), vo, 16000.0); no = no && b.state != S::yes; c << juce::String (b.clarity, 1) << (b.state == S::doubt ? "? " : " "); }
        ver (no && Identify::blendOf (doblaje, vo, 16000.0).state == S::no, "VO: sin mezclar, nunca dice que si", c);
        ver (Identify::blendOf (voz (0.4, 190.0, 1), voz (0.4, 120.0, 2), 16000.0).state == S::doubt, "VO: demasiado corta, en duda");
        ver (std::abs (Identify::pitchOf (voz (4.0, 120.0, 5), 16000.0) - 120.0) < 14.0, "voz: su altura", juce::String (Identify::pitchOf (voz (4.0, 120.0, 5), 16000.0)));
    }

    // --- En la sesion: pistas, deshacer y cambiar de opinion
    {
        te::Engine engine ("TxSound Studio Pruebas Guion", std::make_unique<UiPruebas>(), std::make_unique<MotorPruebas>());
        engine.getPluginManager().createBuiltInType<AutoMutePlugin>();
        auto edit = te::createEmptyEdit (engine, dir.getChildFile ("Sesion.txstudio"));
        auto& e = *edit;
        for (auto t : te::getAudioTracks (e)) e.deleteTrack (t);
        const auto f = dir.getChildFile ("Audio/a.wav");
        escribir (f, 6.0, [] (double t) { return 0.3f * (float) std::sin (t * 2500.0); });
        auto* loc = TrackHelpers::addAudioTrack (e, false, u ("Locución"));
        auto* mus = TrackHelpers::addAudioTrack (e, false, u ("Música"));
        auto poner = [&] (te::AudioTrack* t, const char* n, double a) { return t->insertWaveClip (n, f, { { te::TimePosition::fromSeconds (a), te::TimePosition::fromSeconds (a + 3.0) }, {} }, false); };
        auto a = poner (loc, "uno", 0), b = poner (loc, "dos", 4), c = poner (loc, "tres", 8);
        poner (mus, "tema", 0);
        const auto perfil = WorkProfile::load ("General");
        std::vector<Identify::Entry> todo;
        auto entra = [&] (te::Clip& k, Role r, bool mute, float g) { Identify::Entry x; x.clip = k.itemID; x.heard.voice = true; x.heard.name = k.getName(); x.decision.role = r; x.decision.mute = mute; x.decision.gainDb = g; todo.push_back (x); };
        entra (*a, Role::totales, false, 0.0f);
        entra (*b, Role::original, false, -12.0f);
        entra (*c, Role::reference, true, 0.0f);
        e.getUndoManager().beginNewTransaction();
        const auto problemas = Identify::apply (e, todo, perfil);
        auto donde = [&] (te::Clip& k) { return k.getTrack() != nullptr ? k.getTrack()->getName() : juce::String(); };
        ver (problemas.isEmpty() && donde (*a) == "Totales" && donde (*b) == "Totales VO" && donde (*c) == "Loc referencia", "sesion: cada clip, a su pista", donde (*a) + ", " + donde (*b) + ", " + donde (*c));
        ver (Listen::is (*dynamic_cast<te::AudioTrack*> (c->getTrack())) && ! c->isMuted() && ! b->isMuted() && std::abs (dynamic_cast<te::AudioClipBase&> (*b).getGainDB() + 12.0f) < 0.01f && std::abs (a->getPosition().getStart().inSeconds()) < 1.0e-6, "sesion: la VO a -12 dB, la referencia en Solo escucha y todo en su sitio");
        ver (Identify::roleOfTrack ("Totales 2", perfil) == Role::totales && Identify::roleOfTrack ("Totales VO", perfil) == Role::original && Identify::roleOfTrack (u ("Música 3"), perfil) == Role::music && Identify::roleOfTrack ("Loc referencia", perfil) == Role::reference, "sesion: y de la pista se sabe que es");
        const auto total = [&] { int n = 0; for (auto t : te::getAudioTracks (e)) n += t->getClips().size(); return n; };
        ver (total() == 4, "sesion: nada se borra");
        e.getUndoManager().beginNewTransaction();
        ver (Identify::change (e, todo[2], Role::narration, perfil).wasOk() && donde (*c) == u ("Locución") && ! c->isMuted(), "sesion: al cambiarlo se mueve y suena");
        e.getUndoManager().undo();
        ver (total() == 4 && loc->getClips().isEmpty(), "sesion: cambiarlo, un deshacer");
        e.getUndoManager().undo();
        ver (loc->getClips().size() == 3 && total() == 4, "sesion: y repartirlos, otro", juce::String (loc->getClips().size()));

        // --- Copiar una pieza entera
        Markers::addCycle (e, 0.0, 10.0, "x");
        Texts::add (e, 1.0, 2.0, "Hola", Texts::kinds (e)[0].id);
        auto* v = loc->getVolumePlugin();
        v->volParam->getCurve().addPoint (te::TimePosition::fromSeconds (2.0), 0.3f, 0.0f);
        v->volParam->getCurve().addPoint (te::TimePosition::fromSeconds (6.0), 0.7f, 0.0f);
        const int antes = total();
        e.getUndoManager().beginNewTransaction();
        const auto r = PieceCopy::copyTo (e, 0.0, 10.0, 20.0, "Copia");
        ver (r.wasOk() && PieceCopy::isUsed (e, 20.0, 30.0) && ! PieceCopy::isUsed (e, 11.5, 20.0), "pieza: se copia entera", r.getErrorMessage());
        ver (total() == antes * 2 && loc->getClips().size() == 6 && std::abs (loc->getClips().getLast()->getPosition().getEnd().inSeconds() - 30.0) < 1.0e-3, "pieza: con sus clips, recortados en el borde", juce::String (total()));
        const auto textos = Texts::items (e);
        ver (textos.size() == 2 && std::abs (textos[1].start() - 21.0) < 0.05 && textos[1].text() == "Hola", "pieza: y sus textos");
        const auto en = [&] (double t) { return v->volParam->getCurve().getValueAt (te::TimePosition::fromSeconds (t)); };
        ver (std::abs (en (22.0) - en (2.0)) < 0.01f && std::abs (en (26.0) - en (6.0)) < 0.01f && std::abs (en (24.0) - en (4.0)) < 0.01f, "pieza: y su automatizacion", juce::String (en (22.0)) + " " + juce::String (en (26.0)));
        ver (Markers::getCycles (e).size() == 2 && Markers::getCycles (e)[1]->getName() == "Copia", "pieza: con su marcador de ciclo");
        ver (PieceCopy::copyTo (e, 0.0, 10.0, 5.0, "No").failed(), "pieza: encima de si misma, no");
        e.getUndoManager().undo();
        ver (total() == antes && Texts::items (e).size() == 1 && Markers::getCycles (e).size() == 1, "pieza: en un solo deshacer");
    }

    dir.deleteRecursively();
    return fallos;
}
