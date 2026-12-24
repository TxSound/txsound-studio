// «TxStudioUiTests textos [carpeta]» (0.55): pista de textos, guion, alineado y transcripcion.
// Con TXSTUDIO_WHISPER (carpeta del complemento) y TXSTUDIO_VOZ (un WAV con voz en espanol) tambien transcribe de verdad; con
// TXSTUDIO_PDF, lee ese guion y escribe lo que ha sacado.
#include "Tarjeta.h"
#include "engine/TrackHelpers.h"
#include "engine/SessionTimecode.h"
#include "ui/MainComponent.h"
#include "ui/TextPanel.h"

using namespace txs;
using juce::CharPointer_UTF8;

namespace
{
void esperar (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }

template <class F> bool hasta (F f, int ms = 15000)
{
    for (int t = 0; t < ms; t += 40) { if (f()) return true; esperar (40); }
    return f();
}

template <class C> C* buscar (juce::Component& c)
{
    if (auto t = dynamic_cast<C*> (&c)) return t;
    for (auto* h : c.getChildren()) if (auto t = buscar<C> (*h)) return t;
    return nullptr;
}

bool casi (double a, double b, double margen = 0.002)   { return std::abs (a - b) < margen; }
juce::String u (const char* s)                           { return juce::String::fromUTF8 (s); }

void guardar (const juce::Image& i, const juce::File& carpeta, const char* nombre)
{
    if (carpeta == juce::File()) return;
    auto f = carpeta.getChildFile (nombre);
    f.deleteFile();
    juce::FileOutputStream s (f);
    juce::PNGImageFormat().writeImageToStream (i, s);
}

/** Palabras seguidas, una cada 0,3 s, desde ese segundo. */
void decir (std::vector<ScriptText::Word>& w, double t, const char* frase)
{
    for (auto& p : juce::StringArray::fromTokens (u (frase), " ", {})) { w.push_back ({ p, t, t + 0.28 }); t += 0.3; }
}

int distintos (const juce::Image& a, const juce::Image& b)
{
    int n = 0;
    for (int y = 0; y < a.getHeight(); y += 2) for (int x = 0; x < a.getWidth(); x += 2) n += a.getPixelAt (x, y) != b.getPixelAt (x, y) ? 1 : 0;
    return n;
}
} // namespace

int pruebasTextos (const juce::File& capturas)
{
    // --- PDF: letras de Windows, saltos de renglon, huecos con TJ y una letra de dos bytes con su tabla
    {
        const juce::String pagina = "BT /F1 12 Tf 50 700 Td (LOCUCI\\323N:) Tj 0 -30 Td [(Esta) -300 (noche, vuel) 10 (ve el concurso m\\341s divertido de la)] TJ 0 -14 Td (televisi\\363n.) Tj "
                                    "0 -40 Td /F2 12 Tf <00010002> Tj ET";
        const juce::String cmap = "1 begincodespacerange <0000> <ffff> endcodespacerange 2 beginbfchar <0001> <00D1> <0002> <0061> endbfchar";
        juce::String pdf ("%PDF-1.4\n1 0 obj <</Type/Catalog/Pages 2 0 R>> endobj\n2 0 obj <</Type/Pages/Kids[3 0 R]/Count 1/Resources<</Font<</F1 5 0 R/F2 6 0 R>>>>>> endobj\n"
                          "3 0 obj <</Type/Page/Parent 2 0 R/Contents 4 0 R>> endobj\n");
        pdf << "4 0 obj <</Length " << pagina.length() << ">> stream\n" << pagina << "\nendstream endobj\n"
            << "5 0 obj <</Type/Font/Subtype/Type1/BaseFont/Helvetica/Encoding/WinAnsiEncoding>> endobj\n6 0 obj <</Type/Font/Subtype/Type0/Encoding/Identity-H/ToUnicode 7 0 R>> endobj\n"
            << "7 0 obj <</Length " << cmap.length() << ">> stream\n" << cmap << "\nendstream endobj\ntrailer <</Root 1 0 R>>\n%%EOF";
        juce::StringArray l;
        const auto r = ScriptText::readPdf (pdf.toRawUTF8(), pdf.getNumBytesAsUTF8(), l);
        ver (r.wasOk() && l.size() == 3 && l[0] == u ("LOCUCIÓN:") && l[1] == u ("Esta noche, vuelve el concurso más divertido de la televisión.") && l[2] == u ("Ña"), "guion: lee un PDF", l.joinIntoString (" / ") + r.getErrorMessage());
        ver (ScriptText::readPdf ("hola que tal", 12, l).failed(), "guion: lo que no es un PDF, lo dice");
        const juce::String vacio ("%PDF-1.4\n1 0 obj <</Type/Catalog/Pages 2 0 R>> endobj\n2 0 obj <</Type/Pages/Kids[3 0 R]>> endobj\n3 0 obj <</Type/Page>> endobj\n");
        ver (ScriptText::readPdf (vacio.toRawUTF8(), vacio.getNumBytesAsUTF8(), l).getErrorMessage().contains ("escaneado"), "guion: un PDF escaneado, lo dice");
        for (int n = 0; n < (int) pdf.getNumBytesAsUTF8(); n += 7) ScriptText::readPdf (pdf.toRawUTF8(), (size_t) n, l);
        ver (true, "guion: un PDF cortado no hace nada raro");
    }

    if (const auto real = juce::SystemStats::getEnvironmentVariable ("TXSTUDIO_PDF", {}); real.isNotEmpty())
    {
        juce::StringArray l;
        const auto r = ScriptText::read (juce::File (real), l);
        std::printf ("%s\n%s\n", r.getErrorMessage().toRawUTF8(), l.joinIntoString ("\n").toRawUTF8());
        ver (r.wasOk() && l.joinIntoString (" ").contains (u ("Mañana lo entenderás todo.")), "guion: un PDF de verdad");
    }

    // --- Frases y alineado
    {
        std::vector<ScriptText::Word> w;
        decir (w, 3.0, "Esta noche, a las 10 y media, vuelve el concurso");
        decir (w, 8.0, "Quatro equipos, una sola oportunidad.");
        decir (w, 9.6, u ("Mañana lo entenderás todo.").toRawUTF8());
        decir (w, 15.0, "Bueno pues otra toma");
        const auto f = ScriptText::phrases (w);
        ver (f.size() == 4 && casi (f[0].start, 3.0) && casi (f[1].start, 8.0) && f[1].text.endsWithChar ('.'), "textos: corta en las pausas y en los puntos", juce::String ((int) f.size()));

        const juce::StringArray guion { u ("PROMO CONCURSO. Duración: 20 segundos"), u ("LOC: ¡Esta noche, a las diez y media, vuelve el concurso!"), u ("Cuatro equipos, una sola oportunidad."), u ("Mañana lo entenderás todo.") };
        const auto a = ScriptText::align (w, guion);
        ver (a.size() == 4 && a[0].text == u ("¡Esta noche, a las diez y media, vuelve el concurso!") && a[0].fromScript && casi (a[0].start, 3.0), "guion: el texto es el del guion y el tiempo, el del audio", a.empty() ? juce::String() : a[0].text);
        ver (a.size() == 4 && a[1].text == "Cuatro equipos, una sola oportunidad." && a[2].text == u ("Mañana lo entenderás todo."), "guion: corrige lo mal oido", a.size() > 1 ? a[1].text : juce::String());
        ver (a.size() == 4 && ! a[3].fromScript && a[3].text == "Bueno pues otra toma", "guion: lo que no esta en el guion se queda como se oyo");

        const auto s = ScriptText::spoken ({ "10:00:05:00", "Primera frase", u ("00:12 – Segunda frase"), "Tercera" });
        ver (s.size() == 3 && s[0].timecode == "10:00:05:00" && s[1].timecode == "00:12" && s[1].text == "Segunda frase" && s[2].timecode.isEmpty(), "guion: reconoce los TC");

        const auto j = Transcriber::readJson (u (R"({"transcription":[{"offsets":{"from":100,"to":300},"text":" Ma\u00f1ana"},{"offsets":{"from":300,"to":310},"text":"."},{"offsets":{"from":400,"to":900},"text":" [Música]"},{"offsets":{"from":900,"to":1200},"text":" lo"}]})"));
        ver (j.size() == 2 && j[0].text == u ("Mañana.") && casi (j[1].start, 0.9), "transcripcion: lee el resultado");
    }

    const char* app = "TxSound Studio Pruebas Textos";
    ajustesSinTarjeta (app);
    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile (juce::String ("txstudio-textos-") + juce::Uuid().toString());
    dir.createDirectory();
    {
        StudioEngine studio (app);
        auto& engine = studio.getEngine();
        juce::ApplicationCommandManager commands;
        MainComponent main (studio, commands);
        main.setBounds (0, 0, 1400, 800);
        HelpCatalog ayuda;
        AppContext ctx { studio, commands, ayuda, main.getLookAndFeel() };
        studio.setSessionsFolder (dir);
        ver (studio.createSession ("Con textos", "voz", "25", 0).wasOk(), "textos: sesion");
        main.resized();
        esperar (200);
        auto& e = *studio.getEdit();
        auto& um = e.getUndoManager();
        auto* vista = buscar<EditView> (main);

        // --- La pista
        ver (! Texts::isTrackShown (e) && Texts::kinds (e).size() == 2 && Texts::kinds (e)[1].name == u ("Locución"), "textos: dos tipos de fabrica y sin pista hasta que hace falta");
        um.beginNewTransaction();
        auto a = Texts::add (e, 1.013, 2.0, "Hola a todos", "locucion");
        ver (Texts::isTrackShown (e) && casi (a.start(), 1.0) && casi (a.length(), 2.0), "textos: entra en un cuadro", juce::String (a.start(), 4));
        esperar (200);
        ver (vista->getTextLane().getHeight() > 0, "textos: se ve la pista");
        um.beginNewTransaction();
        auto b = Texts::split (e, a, 2.0);
        ver (b.isValid() && (a.text() + " " + b.text()) == "Hola a todos" && casi (a.end(), 2.0) && casi (b.end(), 3.0) && a.text().isNotEmpty() && b.text().isNotEmpty(), "textos: dividir reparte las palabras", a.text() + "|" + b.text());
        um.beginNewTransaction();
        ver (Texts::joinNext (e, a) && a.text() == "Hola a todos" && casi (a.end(), 3.0) && Texts::items (e).size() == 1, "textos: unir");
        um.undo();
        ver (Texts::items (e).size() == 2, "textos: se deshace");
        um.undo();

        um.beginNewTransaction();
        const auto k = Texts::addKind (e, "Testimonio", juce::Colours::hotpink);
        Texts::setKind (e, a, k.id);
        ver (Texts::kinds (e).size() == 3 && Texts::kindOf (e, a.kind()).name == "Testimonio", "textos: tipos propios");
        ver (Texts::removeKind (e, k.id) && a.kind() == "totales", "textos: al quitar un tipo, los suyos pasan al primero");

        // --- Lo que se ve
        Texts::Style s;
        s.cue = Texts::Style::Cue::none;
        ver (Texts::lookAt (e, 0.5, s).isEmpty() && Texts::lookAt (e, 1.5, s).isNotEmpty() && Texts::lookAt (e, 3.5, s).isEmpty(), "textos: solo en su momento");
        s.cue = Texts::Style::Cue::both;
        ver (Texts::lookAt (e, 0.2, s).isNotEmpty() && Texts::lookAt (e, 0.2, s) != Texts::lookAt (e, 0.3, s), "textos: el aviso avanza");
        juce::Image fondo (juce::Image::RGB, 640, 360, true);
        { juce::Graphics g (fondo); g.fillAll (juce::Colours::darkslateblue); }
        const auto puesto = Texts::burn (fondo, e, 1.5, s);
        ver (distintos (fondo, puesto) > 200 && fondo.getPixelAt (320, 340) == juce::Colours::darkslateblue, "textos: se ven sobre la imagen y la original no cambia", juce::String (distintos (fondo, puesto)));
        s.on = false;
        ver (Texts::lookAt (e, 1.5, s).isEmpty() && distintos (fondo, Texts::burn (fondo, e, 1.5, s)) == 0, "textos: apagados");
        s.on = true;
        guardar (Texts::burn (fondo, e, 0.4, s), capturas, "99-texto-aviso.png");
        s.box = false;
        guardar (Texts::burn (fondo, e, 1.5, s), capturas, "99-texto-imagen.png");

        // Lo que se envia por Connect lleva los textos
        {
            Video::Deck deck ([] (const juce::File&, juce::String&) { return std::unique_ptr<Video::Source>(); });
            VideoView v (ctx, deck);
            v.setBounds (0, 0, 640, 360);
            juce::Image enviada;
            int veces = 0;
            v.onFrame = [&] (const juce::Image& i, const juce::String&) { enviada = i; ++veces; };
            e.getTransport().setPosition (seg (1.5));
            v.update();
            ver (veces == 1 && enviada.isValid(), "textos: la imagen que se envia los lleva, aunque no haya video");
            v.update();
            ver (veces == 1, "textos: si no cambia nada, no se vuelve a enviar");
            e.getTransport().setPosition (seg (5.0));
            v.update();
            ver (veces == 2 && ! enviada.isValid(), "textos: al acabar, se quitan");
        }

        // --- Suprimir y escribir en la pista
        auto& pista = vista->getTextLane();
        pista.select (a, false);
        vista->deleteSelection();
        ver (Texts::items (e).isEmpty(), "textos: Suprimir");
        um.undo();
        ver (Texts::items (e).size() == 1, "textos: y se deshace");
        const auto nuevo = pista.addAt (6.0);
        ver (nuevo.isValid() && casi (nuevo.start(), 6.0) && pista.hasSelection(), "textos: uno nuevo en la pista");

        // --- El guion en la linea de tiempo
        const int antes = Texts::items (e).size();
        ver (TextPanel::placeScript (e, { "00:20 Primera", "Segunda frase algo mas larga", "00:30 Tercera" }, "locucion", 0.0) == 3 && Texts::items (e).size() == antes + 3, "guion: coloca las frases");
        const auto puestas = Texts::items (e);
        ver (casi (puestas[antes].start(), 20.0) && puestas[antes + 1].start() > 20.5 && casi (puestas[antes + 2].start(), 30.0), "guion: cada una en su TC, y las demas detras");
        um.undo();
        ver (Texts::items (e).size() == antes, "guion: se deshace de una vez");

        // --- La ventana
        {
            TextPanel p (ctx);
            p.setLookAndFeel (&main.getLookAndFeel());
            p.setBounds (0, 0, 780, 600);
            auto f = dir.getChildFile ("guion.txt");
            f.replaceWithText (u ("Esta noche, a las diez y media, vuelve el concurso más divertido de la televisión.\nCuatro equipos, una sola oportunidad.\nMañana lo entenderás todo. ¿Te lo vas a perder?"));
            ver (p.loadScript (f).wasOk() && Texts::script (e).size() == 3, "guion: se queda en la sesion");
            p.refresh();
            ver (p.numRows() == antes, "textos: la lista");
            p.selectItem (nuevo.id());
            esperar (60);
            ver (p.current() == nuevo, "textos: elegir en la lista");

            // Colocar lo transcrito
            std::vector<ScriptText::Word> w;
            decir (w, 40.0, "Quatro equipos, una sola oportunidad.");
            um.beginNewTransaction();
            ver (Transcriber::place (e, { { { {}, "Voz", "locucion" }, w } }, Texts::script (e), true) == 1 && Texts::itemsAt (e, 40.5).size() == 1 && Texts::itemsAt (e, 40.5)[0].text() == "Cuatro equipos, una sola oportunidad.", "transcripcion: coloca con el texto del guion");
            um.beginNewTransaction();
            Transcriber::place (e, { { { {}, "Voz", "locucion" }, w } }, {}, true);
            ver (Texts::itemsAt (e, 40.5).size() == 1 && Texts::itemsAt (e, 40.5)[0].text().startsWith ("Quatro"), "transcripcion: al repetir, sustituye");

            // De verdad, si esta el complemento
            const auto carpeta = juce::SystemStats::getEnvironmentVariable ("TXSTUDIO_WHISPER", {}), voz = juce::SystemStats::getEnvironmentVariable ("TXSTUDIO_VOZ", {});
            if (carpeta.isNotEmpty() && voz.isNotEmpty())
            {
                engine.getPropertyStorage().getPropertiesFile().setValue ("txTranscriptionFolder", carpeta);
                ver (Transcriber::Tools::find (engine).isValid(), "transcripcion: encuentra el complemento");
                auto* pistaVoz = TrackHelpers::getAudioTracks (e).getFirst();
                te::AudioFile af (engine, juce::File (voz));
                auto clip = pistaVoz->insertWaveClip ("voz", juce::File (voz), { zona (60.0, 60.0 + af.getLength()), {} }, false);
                p.transcribe ({ { pistaVoz->itemID, pistaVoz->getName(), "locucion" } }, "es", true, true);
                ver (p.isTranscribing(), "transcripcion: empieza", p.statusText());
                ver (hasta ([&] { return ! p.isTranscribing(); }, 100000), "transcripcion: termina");
                esperar (200);
                juce::StringArray oido;
                for (auto& i : Texts::items (e)) if (i.start() > 59.0) oido.add (juce::String (i.start(), 2) + " " + i.text());
                std::printf ("%s\n%s\n", p.statusText().toRawUTF8(), oido.joinIntoString ("\n").toRawUTF8());
                ver (oido.size() >= 3 && oido[0].contains (u ("Esta noche, a las diez y media")) && oido.joinIntoString (" ").contains (u ("¿Te lo vas a perder?")), "transcripcion: con el texto del guion");
                double primera = 0.0;
                for (auto& i : Texts::items (e)) if (i.start() > 59.0) { primera = i.start(); break; }
                ver (casi (primera, 63.1, 0.12), "transcripcion: a su tiempo", juce::String (primera, 3));

                // Cancelar con el programa ya abierto (cargando el modelo no escribe nada): tiene que parar al momento
                const int antes = Texts::items (e).size();
                p.transcribe ({ { pistaVoz->itemID, pistaVoz->getName(), "locucion" } }, "es", true, true);
                esperar (1200);
                juce::TextButton* boton = nullptr;
                for (auto* h : p.getChildren()) if (auto* b = dynamic_cast<juce::TextButton*> (h); b != nullptr && HelpCatalog::findTag (b) == "text.transcribe") boton = b;
                const bool enMarcha = p.isTranscribing();
                const auto t0 = juce::Time::getMillisecondCounter();
                if (boton != nullptr) boton->onClick();
                const bool parado = hasta ([&] { return ! p.isTranscribing(); }, 5000);
                ver (boton != nullptr && enMarcha && parado && juce::Time::getMillisecondCounter() - t0 < 1500, "transcripcion: cancelar para al momento", juce::String (juce::Time::getMillisecondCounter() - t0) + " ms");
                ver (Texts::items (e).size() == antes, "transcripcion: cancelada no cambia los textos");
                esperar (200);
                ver (p.statusText() == u ("Transcripción cancelada.") && juce::ModalComponentManager::getInstance()->getNumModalComponents() == 0, "transcripcion: cancelar no abre ningun aviso", p.statusText());
                clip->removeFromParent();
                clip = nullptr;
            }

           #if JUCE_WINDOWS
            // Un programa que falla (otro cualquiera con su nombre): el aviso, en espanol, y sin bloquear
            {
                const auto falsa = dir.getChildFile ("falsa");
                falsa.createDirectory();
                juce::File::getSpecialLocation (juce::File::windowsSystemDirectory).getChildFile ("where.exe").copyFileTo (falsa.getChildFile ("whisper-cli.exe"));
                falsa.getChildFile ("ggml-mala.bin").replaceWithText ("no es un modelo");
                engine.getPropertyStorage().getPropertiesFile().setValue ("txTranscriptionFolder", falsa.getFullPathName());
                auto* pista = TrackHelpers::getAudioTracks (e).getFirst();
                pista->insertWaveClip ("seno", escribirSeno (dir.getChildFile ("seno.wav")), { zona (80.0, 81.0), {} }, false);
                const int antes = Texts::items (e).size();
                p.transcribe ({ { pista->itemID, pista->getName(), "locucion" } }, "es", false, true);
                ver (p.isTranscribing() && hasta ([&] { return ! p.isTranscribing(); }, 15000), "transcripcion: un programa que falla no la deja colgada", p.statusText());
                esperar (300);
                auto* aviso = dynamic_cast<juce::AlertWindow*> (juce::ModalComponentManager::getInstance()->getModalComponent (0));
                ver (aviso != nullptr && aviso->getName() == "Transcribir", "transcripcion: si falla, avisa");
                ver (p.statusText().startsWith (u ("La transcripción no ha terminado bien.")) && ! p.statusText().contains ("Unknown"), "transcripcion: y dice que ha pasado, en espanol", p.statusText());
                ver (Texts::items (e).size() == antes, "transcripcion: y no toca los textos");
                if (aviso != nullptr) aviso->exitModalState (0);
                esperar (100);
            }
           #endif

            p.refresh();
            p.selectItem (Texts::items (e).getLast().id());
            esperar (300);
            guardar (p.createComponentSnapshot (p.getLocalBounds()), capturas, "99-textos-ventana.png");
            guardar (main.createComponentSnapshot (main.getLocalBounds()), capturas, "99-textos-pista.png");
            p.setLookAndFeel (nullptr);
        }

        studio.closeSession();
        engine.getPropertyStorage().getPropertiesFile().clear();
    }

    dir.deleteRecursively();
    std::printf (fallos ? "\n%d fallos\n" : "\nTodo bien\n", fallos);
    return fallos;
}
