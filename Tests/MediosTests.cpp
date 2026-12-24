// «TxStudioUiTests medios [carpeta]» (0.54): el navegador de medios, su escucha y lo que llega a la linea de tiempo.
#include "Tarjeta.h"
#include "engine/TrackHelpers.h"
#include "ui/MainComponent.h"
#include "ui/MediaBrowser.h"

using namespace txs;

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

float tono (double t)       { return 0.5f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 500.0 * t); }
bool casi (double a, double b, double margen = 0.002)   { return std::abs (a - b) < margen; }
} // namespace

int pruebasMedios (const juce::File& capturas)
{
    const char* app = "TxSound Studio Pruebas Medios";
    ajustesSinTarjeta (app);
    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile (juce::String ("txstudio-medios-") + juce::Uuid().toString());
    auto efectos = dir.getChildFile ("Efectos"), puertas = efectos.getChildFile ("Puertas"), musica = dir.getChildFile (juce::String::fromUTF8 ("Músicas"));
    for (auto& d : { puertas, musica }) d.createDirectory();
    escribir (puertas.getChildFile ("Puerta metal cierra.wav"), 2.0, tono);
    escribir (puertas.getChildFile ("Chirrido largo.wav"), 1.0, tono);
    escribir (efectos.getChildFile (juce::String::fromUTF8 ("Explosión lejana.wav")), 3.0, tono);
    escribir (musica.getChildFile ("Tema_puerta-01.wav"), 4.0, tono);
    puertas.getChildFile ("Notas.txt").replaceWithText ("nada");
    puertas.getChildFile ("Rota.wav").replaceWithText ("esto no es audio");

    // --- El indice
    {
        const auto idx = dir.getChildFile ("medios.idx");
        {
            MediaIndex m (idx);
            m.addFolder (efectos);
            m.addFolder (puertas);          // ya esta dentro
            m.addFolder (musica);
            ver (m.getFolders().size() == 2, "medios: una carpeta de dentro de otra no se repite", m.getFolders().joinIntoString (" "));
            ver (hasta ([&] { return ! m.isScanning(); }) && m.size() == 4, "medios: lee las subcarpetas y deja fuera lo que no es audio", juce::String (m.size()));
            const auto r = m.find ("puerta");
            ver (r.size() == 3 && r.back().name == "Chirrido largo", "medios: busca en el nombre y en la carpeta, primero el nombre", juce::String ((int) r.size()) + (r.empty() ? juce::String() : " " + r.back().name));
            ver (m.find ("explosion LEJANA").size() == 1 && m.find ("metal puerta").size() == 1 && m.find ("puerta violin").empty(), "medios: sin tildes y en cualquier orden");
            ver (m.find ({}, musica.getFullPathName()).size() == 1, "medios: solo una carpeta");
            const auto uno = m.find ("metal");
            ver (uno.size() == 1 && casi (uno[0].seconds, 2.0) && uno[0].channels == 1 && uno[0].folder == "Efectos/Puertas", "medios: con su duracion, canales y carpeta", uno.empty() ? juce::String() : uno[0].folder);
        }
        // Al volver a abrirlo, sin esperar; y se entera de lo que cambia
        escribir (efectos.getChildFile ("Nuevo.wav"), 1.0, tono);
        puertas.getChildFile ("Chirrido largo.wav").deleteFile();
        MediaIndex m (idx);
        ver (m.getFolders().size() == 2 && m.size() == 4, "medios: el indice se guarda");
        ver (hasta ([&] { return ! m.isScanning(); }) && m.find ("nuevo").size() == 1 && m.find ("chirrido").empty(), "medios: al abrir se pone al dia");
        m.removeFolder (musica.getFullPathName());
        ver (hasta ([&] { return ! m.isScanning(); }) && m.find ("tema").empty() && musica.getChildFile ("Tema_puerta-01.wav").existsAsFile(), "medios: quitar una carpeta no borra nada");
    }

    {
        StudioEngine studio (app);
        auto& engine = studio.getEngine();
        juce::ApplicationCommandManager commands;
        MainComponent main (studio, commands);
        main.setBounds (0, 0, 1400, 800);
        HelpCatalog ayuda;
        AppContext ctx { studio, commands, ayuda, main.getLookAndFeel() };

        // --- La escucha: recorte, fundidos y final
        {
            MediaPreview p (engine);
            const MediaPiece trozo { puertas.getChildFile ("Puerta metal cierra.wav"), 0.5, 1.0, 0.1, 0.0 };
            p.setPiece (trozo);
            esperar (400);                  // que lea del disco
            p.play();
            juce::AudioBuffer<float> b (2, 4800);
            juce::Array<float> picos;
            for (int i = 0; i < 7; ++i) { b.clear(); p.renderForTests (b, 48000.0); picos.add (b.getMagnitude (0, 4800)); esperar (30); }
            ver (picos[2] > 0.45f && picos[2] < 0.55f && picos[6] == 0.0f && ! p.isPlaying(), "medios: suena el trozo y se para al final", juce::String (picos[2], 3) + " " + juce::String (picos[6], 3));
            p.play();
            b.clear();
            p.renderForTests (b, 48000.0);
            ver (b.getMagnitude (0, 480) < 0.1f && b.getMagnitude (4300, 400) > 0.4f, "medios: con su fundido de entrada");
            {
                // Repetir y dar vueltas, sin esperar al disco: ni un hueco
                MediaPreview q (engine);
                q.setPiece ({ puertas.getChildFile ("Puerta metal cierra.wav"), 0.3, 0.7, 0.0, 0.0 });
                q.setLoop (true);
                float menor = 9.0f;
                q.play();
                for (int i = 0; i < 30; ++i)
                {
                    b.clear();
                    q.renderForTests (b, 48000.0);
                    for (int k = i == 0 ? 480 : 0; k < 4800; k += 480) menor = juce::jmin (menor, b.getMagnitude (0, k, 480));
                }
                ver (menor > 0.4f, "medios: el bucle no deja huecos y el ataque suena desde el principio", juce::String (menor, 3));
            }
            p.setLoop (true);
            p.play (0.95);
            for (int i = 0; i < 3; ++i) { p.renderForTests (b, 48000.0); esperar (20); }
            ver (p.isPlaying() && p.getPosition() < 0.95, "medios: en bucle vuelve al principio", juce::String (p.getPosition(), 3));
            ver (casi (MediaPreview::fadeAt (trozo, 0.55), 0.5) && MediaPreview::fadeAt (trozo, 1.2) == 0.0f, "medios: la curva del fundido");
        }

        // --- A la linea de tiempo
        studio.setSessionsFolder (dir);
        ver (studio.createSession ("Con medios", "voz", "25", 0).wasOk(), "medios: sesion");
        main.resized();
        esperar (300);
        auto& e = *studio.getEdit();
        auto* vista = buscar<EditView> (main);
        auto* pista = TrackHelpers::getAudioTracks (e).getFirst();
        ver (vista != nullptr && pista != nullptr, "medios: vista de edicion");

        if (vista != nullptr && pista != nullptr)
        {
            const MediaPiece trozo { efectos.getChildFile (juce::String::fromUTF8 ("Explosión lejana.wav")), 1.0, 2.5, 0.2, 0.3 };
            const auto otra = MediaPiece::from (trozo.toDrag());
            ver (otra && otra->file == trozo.file && casi (otra->in, 1.0) && casi (otra->fadeOut, 0.3) && ! MediaPiece::from ("txplugin:x"), "medios: lo arrastrado se reconoce");
            const int pistas = TrackHelpers::getAudioTracks (e).size();
            ver (vista->placeMedia (trozo, pista, 5.0).isEmpty() && pista->getClips().size() == 1, "medios: se pone en la pista");

            if (pista->getClips().size() == 1)
            {
                auto* c = dynamic_cast<te::AudioClipBase*> (pista->getClips().getFirst());
                ver (c != nullptr && casi (c->getPosition().getStart().inSeconds(), 5.0) && casi (c->getPosition().getLength().inSeconds(), 1.5) && casi (c->getPosition().getOffset().inSeconds(), 1.0), "medios: en su sitio y recortado");
                ver (c != nullptr && casi (c->getFadeIn().inSeconds(), 0.2) && casi (c->getFadeOut().inSeconds(), 0.3), "medios: con sus fundidos");
                ver (c != nullptr && c->getAudioFile().getFile().getParentDirectory().getFileName() == "Audio" && trozo.file.existsAsFile(), "medios: el archivo se copia a la sesion", c != nullptr ? c->getAudioFile().getFile().getFullPathName() : juce::String());
            }

            e.getUndoManager().undo();
            ver (pista->getClips().isEmpty(), "medios: se deshace");
            ver (vista->placeMedia (trozo, nullptr, 0.0).isEmpty() && TrackHelpers::getAudioTracks (e).size() == pistas + 1, "medios: sin pista, en una nueva");
            e.getUndoManager().undo();
            ver (vista->placeMedia ({ dir.getChildFile ("no.wav"), 0.0, 1.0 }, pista, 0.0).isNotEmpty(), "medios: si el archivo ya no esta, lo dice");

            // Dos archivos distintos que se llaman igual no se pisan
            escribir (musica.getChildFile ("Nuevo.wav"), 2.0, tono);
            vista->placeMedia ({ efectos.getChildFile ("Nuevo.wav"), 0.0, 1.0 }, pista, 0.0);
            vista->placeMedia ({ musica.getChildFile ("Nuevo.wav"), 0.0, 2.0 }, pista, 10.0);
            auto cs = pista->getClips();
            ver (cs.size() == 2 && dynamic_cast<te::AudioClipBase*> (cs[0])->getAudioFile().getFile() != dynamic_cast<te::AudioClipBase*> (cs[1])->getAudioFile().getFile(), "medios: dos con el mismo nombre no se pisan");
        }

        // --- La ventana
        {
            MediaIndex m (dir.getChildFile ("ventana.idx"));
            m.addFolder (efectos);
            m.addFolder (musica);
            hasta ([&] { return ! m.isScanning(); });
            int puestos = 0;
            MediaPiece ultimo;
            MediaBrowser nav (ctx, m, [&] (const MediaPiece& p) { ++puestos; ultimo = p; return juce::String(); });
            nav.setLookAndFeel (&main.getLookAndFeel());
            nav.setBounds (0, 0, 860, 600);
            hasta ([&] { return ! m.isScanning(); });
            esperar (200);
            nav.setSearch ("explosion");
            ver (nav.numShown() == 1, "medios: la ventana busca", juce::String (nav.numShown()));
            nav.choose (0, false);
            ver (casi (nav.getPiece().length(), 3.0), "medios: al elegir uno, entero");
            auto p = nav.getPiece();
            p.in = 0.5; p.out = 2.5; p.fadeIn = 0.4; p.fadeOut = 0.8;
            nav.setPiece (p);
            nav.setSearch ({});
            nav.setSearch ("explosion");
            nav.choose (0, false);
            ver (casi (nav.getPiece().in, 0.5) && casi (nav.getPiece().fadeOut, 0.8), "medios: recuerda el recorte de cada uno");
            nav.placeAtCursor();
            ver (puestos == 1 && casi (ultimo.length(), 2.0), "medios: poner en el cursor");
            nav.setSearch ({});
            esperar (600);

            if (capturas != juce::File())
            {
                auto f = capturas.getChildFile ("98-navegador-medios.png");
                f.deleteFile();
                juce::FileOutputStream s (f);
                juce::PNGImageFormat().writeImageToStream (nav.createComponentSnapshot (nav.getLocalBounds()), s);
            }
            nav.setLookAndFeel (nullptr);
        }

        studio.closeSession();
        engine.getPropertyStorage().getPropertiesFile().clear();
    }

    dir.deleteRecursively();
    std::printf (fallos ? "\n%d fallos\n" : "\nTodo bien\n", fallos);
    return fallos;
}
