// «TxStudioUiTests offline [carpeta]» (0.51): procesado offline directo, su ventana y los favoritos.
#include "Tarjeta.h"
#include "engine/Basics.h"
#include "engine/OfflineFavourites.h"
#include "engine/TrackHelpers.h"
#include "ui/MainComponent.h"
#include "ui/OfflinePanel.h"

using namespace txs;
namespace OC = OfflineChain;

namespace
{
void esperar (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }

template <class F> bool hasta (F f, int ms = 20000)
{
    for (int t = 0; t < ms; t += 40) { if (f()) return true; esperar (40); }
    return f();
}

float seno (double t)       { return 0.1f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 1000.0 * t); }

/** Pico de un trozo del archivo del clip. */
float pico (const te::Clip& c, double a, double b)
{
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (ClipFormat::ownFile (c)));
    if (r == nullptr) return -1.0f;
    juce::AudioBuffer<float> x ((int) r->numChannels, (int) ((b - a) * r->sampleRate));
    r->read (&x, 0, x.getNumSamples(), (juce::int64) (a * r->sampleRate), true, true);
    return x.getMagnitude (0, x.getNumSamples());
}

juce::String huellaDe (const juce::File& f) { juce::MemoryBlock m; f.loadFileAsData (m); return juce::String ((juce::int64) m.getSize()) + ":" + juce::String::toHexString (juce::String::fromUTF8 (m.toBase64Encoding().toRawUTF8()).hashCode64()); }
bool casi (double a, double b, double margen = 0.003)   { return std::abs (a - b) < margen; }

/** Un plugin que solo retrasa 100 muestras, y lo dice. */
struct Retardo : te::Plugin
{
    using te::Plugin::Plugin;
    ~Retardo() override                                                     { notifyListenersOfDeletion(); }
    juce::String getName() const override                                   { return "Retardo"; }
    juce::String getPluginType() override                                   { return "retardo"; }
    juce::String getSelectableDescription() override                        { return "Retardo"; }
    void initialise (const te::PluginInitialisationInfo& i) override        { rate = i.sampleRate; }
    void deinitialise() override                                            {}
    double getLatencySeconds() override                                     { return 100.0 / rate; }
    void applyToBuffer (const te::PluginRenderContext&) override            {}
    double rate = 48000.0;
};
} // namespace

int pruebasOffline (const juce::File& capturas)
{
    const char* app = "TxSound Studio Pruebas Offline";
    ajustesSinTarjeta (app);
    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile (juce::String ("txstudio-offline-") + juce::Uuid().toString());
    dir.createDirectory();
    OfflineFavourites::setFileForTests (dir.getChildFile ("favoritos.json"));

    {
        StudioEngine studio (app);
        studio.setSessionsFolder (dir);
        juce::ApplicationCommandManager commands;
        MainComponent main (studio, commands);
        main.setBounds (-6000, 6000, 1400, 860);
        main.addToDesktop (juce::ComponentPeer::windowIsTemporary | juce::ComponentPeer::windowIgnoresKeyPresses);
        main.setVisible (true);
        HelpCatalog ayuda;
        AppContext ctx { studio, commands, ayuda, main.getLookAndFeel() };
        ver (studio.createSession ("Offline", "voz", "25", 0).wasOk(), "offline: sesion");
        auto& e = *studio.getEdit();
        auto& um = e.getUndoManager();
        auto& pista = *te::getAudioTracks (e)[0];
        const auto audio = escribir (ClipFormat::audioFolderOf (e).getChildFile ("tono.wav"), 10.0, seno);
        te::WaveAudioClip::Ptr clip = pista.insertWaveClip ("Tono", audio, { zona (2.0, 5.0), te::TimeDuration::fromSeconds (3.0) }, false);
        auto servicio = OC::Service::active();
        ver (clip != nullptr && servicio != nullptr, "offline: el servicio va con la sesion");
        auto listo = [&] { return ! servicio->isPending (*clip) && servicio->numPending() == 0; };

        {
            juce::AudioBuffer<float> b (1, 4800);
            b.clear();
            std::map<juce::String, OC::Live> ninguno;
            OC::Analysis a;
            const auto r = OC::process (b, 48000.0, 0.0, { 0.0, 0.1 }, { OC::make ("gain", { { "db", 6.0f } }) }, ninguno, a, [] { return true; });
            ver (r.failed() && r.getErrorMessage() == "Cancelado.", "offline: interrumpido lo dice, en espanol", r.getErrorMessage());
        }

        // --- Un proceso: solo cambia su trozo, con los margenes, y el original no se toca
        const auto huella = huellaDe (audio);
        OC::Chain k;
        k.steps = { OC::make ("gain", { { "db", 6.0f } }) };
        um.beginNewTransaction();
        ver (OC::set (*clip, k).wasOk() && servicio->isPending (*clip), "offline: la cadena queda en el clip");
        ver (hasta (listo) && ClipFormat::ownFile (*clip) != audio, "offline: el archivo se hace solo");
        ver (casi (pico (*clip, 3.5, 5.5), 0.1995) && casi (pico (*clip, 0.0, 2.4), 0.1) && casi (pico (*clip, 6.6, 10.0), 0.1), "offline: +6 dB solo donde esta el clip",
             juce::String (pico (*clip, 3.5, 5.5), 4) + " " + juce::String (pico (*clip, 0.0, 2.4), 4));
        ver (casi (pico (*clip, 2.6, 2.9), 0.1995), "offline: y en el margen");
        ver (huellaDe (audio) == huella, "offline: el original no cambia");

        // --- Normalizar mide lo que sale de lo de antes
        k.steps.push_back (OC::make ("normalise", { { "mode", 1.0f }, { "target", -3.0f } }));
        um.beginNewTransaction();
        OC::set (*clip, k);
        ver (hasta (listo) && casi (pico (*clip, 3.5, 5.5), 0.708), "offline: normalizar a -3 dBFS", juce::String (pico (*clip, 3.5, 5.5), 4));
        const auto conDos = ClipFormat::ownFile (*clip);

        // --- Deshacer y rehacer: el audio sigue a la cadena
        um.undo();
        ver (OC::get (*clip).steps.size() == 1 && hasta (listo) && casi (pico (*clip, 3.5, 5.5), 0.1995), "offline: deshacer vuelve a la cadena de antes, con su audio");
        um.undo();
        ver (OC::get (*clip).steps.empty() && hasta ([&] { return ClipFormat::ownFile (*clip) == audio; }), "offline: deshacer todo vuelve al original");
        um.redo();
        um.redo();
        ver (OC::get (*clip).steps.size() == 2 && hasta (listo) && ClipFormat::ownFile (*clip) == conDos, "offline: y rehacer, a lo ultimo");

        // --- Si falta el archivo, se vuelve a hacer
        clip->edit.getTransport().stop (false, true);
        ver (conDos.deleteFile() && hasta ([&] { return conDos.existsAsFile() && listo(); }), "offline: si se borra el archivo, se rehace");

        // --- Estirar el clip mas alla de los margenes
        clip->setEnd (seg (7.5), true);
        ver (hasta ([&] { servicio->check(); return listo() && casi (pico (*clip, 8.0, 8.4), 0.708); }), "offline: al estirarlo se procesa tambien lo nuevo", juce::String (pico (*clip, 8.0, 8.4), 4));

        // --- Dividir: cada trozo conserva la cadena
        um.beginNewTransaction();
        auto otro = te::split (*clip, seg (4.0));
        ver (otro != nullptr && OC::get (*otro).steps.size() == 2 && OC::isActive (*otro) && hasta (listo), "offline: al dividir, los dos trozos llevan la cadena");

        // --- Fijar
        um.beginNewTransaction();
        ver (OC::fix (*clip).wasOk() && ! OC::isActive (*clip) && casi (pico (*clip, 3.0, 3.8), 0.708) && ClipFormat::ownFile (*clip).getFileName().contains (".procesado"), "offline: fijar deja el audio y quita la cadena");
        um.undo();
        ver (OC::get (*clip).steps.size() == 2 && hasta (listo), "offline: fijar se puede deshacer");

        // --- Un plugin de Studio, y que el directo suene igual que el archivo
        auto eq = Basics::create (e, "txeq");
        dynamic_cast<BasicPlugin&> (*eq).set ("output", -6.0f);
        esperar (50);
        auto pasoEq = OC::makePlugin (*eq);
        ver (pasoEq.plugin.contains ("output") && ! pasoEq.plugin.contains (" id="), "offline: el plugin guarda su estado");
        OC::Chain p;
        p.steps = { pasoEq };
        um.beginNewTransaction();
        OC::set (*clip, p);
        ver (hasta (listo) && casi (pico (*clip, 3.0, 3.8), 0.0501), "offline: con un plugin de Studio", juce::String (pico (*clip, 3.0, 3.8), 4) + " " + servicio->errorOf (*clip));

        eq = nullptr;                       // sin soltarlo, sobreviviria a la sesion
        const auto delArchivo = mezcla (e, dir.getChildFile ("archivo.wav"), 2.5, 3.5);

        // --- Comparar con un plugin con latencia: lo de antes sale con el mismo retraso
        {
            juce::ValueTree v (te::IDs::PLUGIN);
            v.setProperty (te::IDs::type, "retardo", nullptr);
            OC::LiveChain cadena;
            cadena.stages.push_back (std::make_unique<OC::LiveChain::Stage>());
            cadena.stages[0]->plugin = new Retardo ({ e, v, true });
            cadena.prepare ({ te::TimePosition(), 48000.0, 512 });
            cadena.bypass = true;
            juce::AudioBuffer<float> b (2, 512);
            b.clear();
            b.setSample (1, 450, 1.0f);
            const auto pasa = [&] { cadena.process (te::PluginRenderContext (&b, juce::AudioChannelSet::stereo(), 0, 512, nullptr, 0.0, zona (0.0, 512.0 / 48000.0), true, false, true, false), 0.0, 1.0 / 48000.0); };
            pasa();
            const bool callado = b.getMagnitude (0, 512) == 0.0f;
            b.clear();
            pasa();
            ver (callado && b.getSample (1, 38) == 1.0f && std::abs (cadena.latency() - 100.0 / 48000.0) < 1.0e-9, "offline: al comparar, el original sale con el mismo retraso que el plugin");
        }

        // --- La ventana, con la sesion sonando de mentira
        Tarjeta tarjeta (studio.getEngine());
        studio.getSelectionManager().selectOnly (clip.get());
        OfflinePanel::show (ctx, { clip.get() });
        auto panel = OfflinePanel::active();
        ver (panel != nullptr && panel->chain().steps.size() == 1 && panel->pluginOf (panel->chain().steps[0].uid) != nullptr, "offline: la ventana ensena la cadena del clip");
        ver (hasta ([&] { return panel->isLive(); }) && ClipFormat::ownFile (*clip) == audio, "offline: con la ventana abierta suena en directo desde el original");
        const auto directo = mezcla (e, dir.getChildFile ("directo.wav"), 2.5, 3.5);
        const float nivel = delArchivo.getMagnitude (4800, 38400);
        ver (nivel > 0.03f && casi (directo.getMagnitude (4800, 38400), nivel, 0.0005), "offline: en directo suena igual que el archivo hecho", juce::String (directo.getMagnitude (4800, 38400), 4) + " " + juce::String (nivel, 4));

        // Mover un control: se oye sin esperar, y al rato queda guardado en la cadena
        auto& abierto = dynamic_cast<BasicPlugin&> (*panel->pluginOf (panel->chain().steps[0].uid));
        abierto.set ("output", 6.0f);
        const auto movido = mezcla (e, dir.getChildFile ("movido.wav"), 2.5, 3.5);
        ver (casi (movido.getMagnitude (9600, 28800), nivel * 3.981, 0.004), "offline: lo que se mueve en el plugin se oye al momento", juce::String (movido.getMagnitude (9600, 28800), 4));
        ver (hasta ([&] { return OC::get (*clip).steps[0].plugin.contains ("output=\"6"); }), "offline: y al soltar queda en la cadena");
        ver (hasta (listo), "offline: y el archivo se rehace por detras");

        panel->compare (true);
        const auto como = mezcla (e, dir.getChildFile ("como.wav"), 2.5, 3.5);
        ver (casi (como.getMagnitude (9600, 28800), nivel * 1.995, 0.002), "offline: oir como estaba", juce::String (como.getMagnitude (9600, 28800), 4));
        panel->compare (false);

        // Deshacer con la ventana abierta: el plugin vuelve a su sitio
        um.undo();
        ver (hasta ([&] { return std::abs (dynamic_cast<BasicPlugin&> (*panel->pluginOf (panel->chain().steps[0].uid)).get ("output") + 6.0f) < 0.05f; }), "offline: deshacer mueve tambien el control del plugin");

        // Anadir, ordenar y apagar
        panel->add (OC::make ("normalise", { { "mode", 1.0f }, { "target", -1.0f } }));
        ver (OC::get (*clip).steps.size() == 2 && hasta ([&] { return servicio->hasAnalysis (*clip, panel->chain()); }), "offline: anadir desde la ventana");
        esperar (200);
        const auto norma = mezcla (e, dir.getChildFile ("norma.wav"), 2.5, 3.5);
        ver (casi (norma.getMagnitude (9600, 28800), nivel * 0.891 / 0.0501, 0.01), "offline: normalizar tambien suena en directo", juce::String (norma.getMagnitude (9600, 28800), 4));
        const auto normal = panel->chain().steps[1].uid;
        panel->move (normal, 0);
        ver (OC::get (*clip).steps[0].uid == normal, "offline: cambiar el orden");
        panel->setOn (normal, false);
        ver (! OC::get (*clip).steps[0].on && hasta (listo), "offline: apagar un paso");
        panel->setValue (normal, "mode", 0.0f);
        ver (OC::get (*clip).steps[0].get ("target") == -23.0f, "offline: al cambiar la medida, su objetivo habitual");
        panel->setOn (normal, true);
        panel->select (normal);

        if (capturas != juce::File())
        {
            hasta (listo);
            esperar (300);
            auto f = capturas.getChildFile ("96-offline.png");
            f.deleteFile();
            juce::FileOutputStream s (f);
            juce::PNGImageFormat().writeImageToStream (panel->createComponentSnapshot (panel->getLocalBounds()), s);
        }

        // Sin «Auto aplicar» no se escribe hasta pulsar Aplicar
        panel->setAutoApply (false);
        panel->setValue (normal, "target", -30.0f);
        ver (panel->hasChanges() && OC::get (*clip).steps[0].get ("target") == -23.0f, "offline: sin auto aplicar, espera");
        panel->apply();
        ver (! panel->hasChanges() && OC::get (*clip).steps[0].get ("target") == -30.0f, "offline: hasta pulsar Aplicar");
        panel->setAutoApply (true);

        // --- Favoritos
        ver (OfflineFavourites::get (0, 3).name == "Norm -23" && OfflineFavourites::get (0, 6).clear && OfflineFavourites::get (0, 7).steps.size() == 3, "offline: el primer banco viene hecho");
        panel->favourite (0, 6);
        ver (OC::get (*clip).steps.empty() && hasta ([&] { return ClipFormat::ownFile (*clip) == audio; }), "offline: Clear lo quita todo");
        panel->favourite (0, 3);
        panel->favourite (0, 1);
        ver (OC::get (*clip).steps.size() == 1 && OC::get (*clip).steps[0].get ("target") == -14.0f, "offline: un Norm detras de otro lo cambia, no se suma");
        panel->favourite (0, 7);
        ver (OC::get (*clip).steps.size() == 4 && hasta (listo) && servicio->errorOf (*clip).isEmpty(), "offline: la limpieza de voz se anade y se calcula", servicio->errorOf (*clip));
        panel->saveFavourite (2, 4, "Mi cadena");
        OfflineFavourites::reload();
        ver (OfflineFavourites::get (2, 4).name == "Mi cadena" && OfflineFavourites::get (2, 4).steps.size() == 4 && OfflineFavourites::get (2, 4).steps[3].plugin.contains ("lowCut"), "offline: guardar un favorito con todos sus ajustes");

        // Dos clips con cadenas distintas: el favorito va a los dos, detras de lo suyo
        auto otroClip = dynamic_cast<te::AudioClipBase*> (otro);
        panel->setClips ({ clip.get(), otroClip });
        ver (panel->isMixed(), "offline: dos clips con cadenas distintas");
        studio.getSelectionManager().deselectAll();
        panel->favourite (0, 0);
        ver (OC::get (*clip).steps.size() == 5 && OC::get (*otro).steps.back().get ("target") == -10.0f, "offline: un favorito en varios clips a la vez");

        // --- Cerrar la ventana: nada en directo
        studio.getSelectionManager().selectOnly (clip.get());
        panel->setClips ({ clip.get() });
        hasta ([&] { return panel->isLive(); });
        panel->finish();
        esperar (100);
        ver (OfflinePanel::active() == nullptr && ClipGain::find (*clip)->getInsert() == nullptr && hasta (listo) && ClipFormat::ownFile (*clip) != audio, "offline: al cerrar la ventana suena el archivo, sin nada en directo");

        // --- Un plugin que no esta: se dice, y el clip no se queda mudo
        auto malo = pasoEq;
        malo.name = "No existe";
        malo.plugin = "<PLUGIN type=\"vst\" name=\"No existe\" filename=\"C:/no/existe.vst3\" uid=\"1\"/>";
        p.steps = { malo };
        um.beginNewTransaction();
        OC::set (*otro, p);
        ver (hasta ([&] { return servicio->errorOf (*otro).contains ("No existe"); }) && ClipFormat::ownFile (*otro).existsAsFile(), "offline: si falta un plugin, lo dice y sigue sonando lo que habia");

        // --- Guardar con la ventana abierta y volver a abrir
        OfflinePanel::show (ctx, { clip.get() });
        hasta ([&] { return OfflinePanel::active()->isLive(); });
        const auto sesion = studio.getSessionFile();
        tarjeta.stopThread (2000);
        clip = nullptr;
        otro = nullptr;
        studio.closeSession();
        esperar (150);
        ver (OfflinePanel::active() == nullptr, "offline: la ventana se cierra con la sesion");
        ver (studio.openSession (sesion).wasOk(), "offline: se vuelve a abrir");
        auto t2 = te::getAudioTracks (*studio.getEdit())[0];
        auto de = t2->getClips().getFirst();
        ver (OC::get (*de).steps.size() == 5 && OC::isActive (*de) && ClipFormat::ownFile (*de).getFileName().contains (".proc-") && OC::sourceOf (*de) == audio, "offline: y ahi sigue la cadena, para cambiarla",
             juce::String ((int) OC::get (*de).steps.size()) + " " + ClipFormat::ownFile (*de).getFileName());
        studio.closeSession();
        main.removeFromDesktop();
        studio.getEngine().getPropertyStorage().getPropertiesFile().clear();
    }

    OfflineFavourites::setFileForTests ({});
    dir.deleteRecursively();
    std::printf (fallos ? "\n%d fallos\n" : "\nTodo bien\n", fallos);
    return fallos;
}
