// «TxStudioUiTests referencias [carpeta]» (0.60): pistas de referencia A, B y C en el Control Room.
#include "Tarjeta.h"
#include "Vigilante.h"
#include "engine/ConnectStation.h"
#include "engine/Exporter.h"
#include "engine/Folders.h"
#include "engine/Monitor.h"
#include "engine/Reference.h"
#include "engine/Routing.h"
#include "engine/Solo.h"
#include "engine/TrackGain.h"
#include "engine/TrackHelpers.h"
#include "ui/MainComponent.h"
#include "ui/ReferenceSelector.h"

using namespace txs;

namespace
{
void esperar (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }
bool casi (double a, double b, double m) { return std::abs (a - b) <= m; }

template <typename T> T* dentro (juce::Component& c)
{
    for (auto h : c.getChildren())
        if (h->isVisible())
        {
            if (auto t = dynamic_cast<T*> (h)) return t;
            if (auto t = dentro<T> (*h)) return t;
        }
    return nullptr;
}

/** Lo que pasa por un punto de la escucha. */
struct Oido : te::Plugin
{
    explicit Oido (te::PluginCreationInfo i) : te::Plugin (i) {}
    ~Oido() override                                    { notifyListenersOfDeletion(); }
    static constexpr const char* xmlTypeName = "txpruebaoido";
    static const char* getPluginName()                  { return "Oido"; }
    juce::String getName() const override               { return "Oido"; }
    juce::String getPluginType() override               { return xmlTypeName; }
    juce::String getSelectableDescription() override    { return "Oido"; }
    void initialise (const te::PluginInitialisationInfo&) override {}
    void deinitialise() override {}
    static inline std::atomic<float> pico { 0.0f };
    void applyToBuffer (const te::PluginRenderContext& rc) override     { pico = juce::jmax (pico.load(), rc.destBuffer->getMagnitude (0, rc.bufferStartSample, rc.bufferNumSamples)); }
};

/** Lo que sale por los monitores. */
struct Grabadora
{
    juce::SpinLock cerrojo;
    std::vector<float> datos;
    bool graba = false;

    void entra (const juce::AudioBuffer<float>& b)
    {
        const juce::SpinLock::ScopedLockType l (cerrojo);
        if (graba) datos.insert (datos.end(), b.getReadPointer (0), b.getReadPointer (0) + b.getNumSamples());
    }
    void empieza()              { const juce::SpinLock::ScopedLockType l (cerrojo); datos.clear(); datos.reserve (48000 * 20); graba = true; }
    std::vector<float> acaba()  { const juce::SpinLock::ScopedLockType l (cerrojo); graba = false; return datos; }
};

float pico (const std::vector<float>& v)    { float m = 0.0f; for (auto x : v) m = juce::jmax (m, std::abs (x)); return m; }
float salto (const std::vector<float>& v)   { float m = 0.0f; for (size_t i = 1; i < v.size(); ++i) m = juce::jmax (m, std::abs (v[i] - v[i - 1])); return m; }
float lufs (const std::vector<float>& v)    { LevelSurvey s (MeterDetector::Kind::momentary, 48000.0); s.add (v.data(), v.data(), (int) v.size()); return s.result(); }
}

int pruebasReferencias (const juce::File& capturas)
{
    const char* app = "TxSound Studio Pruebas Referencias";
    const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("txstudio-pruebas-referencias-" + juce::Uuid().toString());
    dir.createDirectory();
    Vigilante::gracia = 40000;
    ajustesSinTarjeta (app);
    {
        StudioEngine studio (app);
        auto& motor = studio.getEngine();
        motor.getPluginManager().createBuiltInType<Oido>();
        studio.setSessionsFolder (dir);
        juce::ApplicationCommandManager commands;
        MainComponent main (studio, commands);
        main.setBounds (-6000 - 1500 * (int) (juce::Time::getHighResolutionTicks() / 1000 % 16), -3000, 1400, 860);
        main.addToDesktop (juce::ComponentPeer::windowIsTemporary | juce::ComponentPeer::windowIgnoresKeyPresses);
        main.setVisible (true);
        auto foto = [&] (const char* n)
        {
            if (capturas == juce::File()) return;
            auto f = capturas.getChildFile (n);
            f.deleteFile();
            juce::FileOutputStream o (f);
            juce::PNGImageFormat().writeImageToStream (main.createComponentSnapshot (main.getLocalBounds()), o);
        };

        ver (studio.createSession ("Referencias", "vacia", "25", 0).wasOk(), "sesion nueva");
        if (studio.getEdit() == nullptr) return 1;
        auto& e = *studio.getEdit();
        while (te::getAudioTracks (e).size() > 0) e.deleteTrack (te::getAudioTracks (e).getFirst());

        auto tono = [&] (const char* n, double hz, float amp, double dura) { return escribir (dir.getChildFile (n), dura, [=] (double t) { return amp * (float) std::sin (juce::MathConstants<double>::twoPi * hz * t); }); };
        const auto suave = tono ("mezcla.wav", 440.0, 0.1f, 20.0), fuerte = tono ("fuerte.wav", 1000.0, 0.5f, 30.0);
        // Floja y con un golpe a tope: no se puede subir
        const auto golpe = escribir (dir.getChildFile ("golpe.wav"), 20.0, [] (double t) { return (t > 1.0 && t < 1.001 ? 0.95f : 0.01f) * (float) std::sin (juce::MathConstants<double>::twoPi * 1000.0 * t); });
        auto voz = TrackHelpers::addAudioTrack (e, true, "Voz");
        voz->insertWaveClip ("voz", suave, { { seg (0), seg (20) }, {} }, false);
        auto fx = Routing::addFxTrack (e, "Reverb");

        auto exporta = [&] (const char* n)
        {
            Exporter::Job j;
            j.what = Exporter::What::session;
            j.folder = dir.getChildFile (n);
            j.folder.createDirectory();
            j.mix = true;
            j.format.type = Exporter::Type::wav;
            for (auto t : te::getAudioTracks (e)) j.tracks.add (t->itemID);
            Exporter::run (e, j);
            return j.folder.findChildFiles (juce::File::findFiles, false, "*.wav");
        };
        auto audio = [&] (const juce::File& f)
        {
            juce::AudioFormatManager fm;
            fm.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));
            juce::AudioBuffer<float> b (2, r != nullptr ? (int) r->lengthInSamples : 0);
            if (r != nullptr) r->read (&b, 0, b.getNumSamples(), 0, true, true);
            return b;
        };
        auto mezclaDe = [&] (const juce::Array<juce::File>& l) { for (auto& f : l) if (! f.getFileName().containsIgnoreCase ("Voz") && ! f.getFileName().containsIgnoreCase ("Reverb")) return audio (f); return juce::AudioBuffer<float>(); };
        const auto antes = exporta ("antes");
        auto escucha = Monitor::of (e);
        ver (escucha != nullptr && escucha->getPlugins().size() == 2, "sin referencias, la escucha es la de siempre");

        // ------------------------------------------------------------ Ponerlas
        ver (main.addReference (-1, fuerte).isEmpty() && main.addReference (1, suave).isEmpty() && main.addReference (-1, golpe).isEmpty(), "A, B y C desde un archivo");
        ver (main.addReference (-1, fuerte).isNotEmpty() && Reference::firstFree (e) == -1, "una cuarta no cabe, y lo dice");
        auto a = Reference::find (e, 0), b = Reference::find (e, 1), c = Reference::find (e, 2);
        if (a == nullptr || b == nullptr || c == nullptr) return 1;
        ver (a->getClips().size() == 1 && casi (a->getClips()[0]->getPosition().getStart().inSeconds(), 0.0, 1e-6) && casi (a->getLength().inSeconds(), 30.0, 0.01), "el archivo entero, al principio de la sesion");
        ver (Routing::currentOutput (*a).type == Routing::Output::Type::reference && Routing::currentOutput (*a).label == "Referencia A", "su salida: Referencia A");
        ver (Routing::addSend (*a, *fx) == nullptr && ! Routing::setOutput (*a, { Routing::Output::Type::group, Routing::addGroupTrack (e, "G")->itemID.toString(), {} }) && Reference::is (*a), "no puede llegar al master por un envio ni por un grupo");
        e.deleteTrack (Routing::getGroupTracks (e).getFirst());
        TrackHelpers::setArmed (*a, true);
        ver (! TrackHelpers::isArmed (*a), "no se arma para grabar");
        auto lista = [&]
        {
            juce::StringArray s;
            for (auto p : escucha->getPlugins()) s.add (p->getPluginType());
            return s.joinIntoString (" ");
        };
        ver (lista() == "txconnectsend txreference txreference txreference txmonitor", "en la escucha: detras de lo que va a Connect y antes del nivel", lista());

        // ------------------------------------------------------------ Lo que se exporta
        {
            const auto ahora = exporta ("ahora");
            const auto x = mezclaDe (antes), y = mezclaDe (ahora);
            double peor = x.getNumSamples() > 48000 && x.getNumSamples() == y.getNumSamples() ? 0.0 : 9.0;
            for (int i = 0; i < x.getNumSamples() && peor < 1.0; ++i) peor = juce::jmax (peor, (double) std::abs (x.getSample (0, i) - y.getSample (0, i)));
            ver (peor == 0.0, "la mezcla exportada es identica con las tres puestas, y no se alarga", juce::String (peor, 9) + ", " + juce::String (y.getNumSamples()));
            ver (ahora.size() == antes.size() && Exporter::stems (e).size() == 2, "y ni pidiendolas salen como pista", juce::String (antes.size()) + " / " + juce::String (ahora.size()));
        }

        // ------------------------------------------------------------ Escucharlas
        {
            juce::ValueTree v (te::IDs::PLUGIN);
            v.setProperty (te::IDs::type, Oido::xmlTypeName, nullptr);
            escucha->getPlugins().insertPlugin (v, 1);
            Reference::setMatched (e, false);
            Tarjeta tarjeta (motor);
            Grabadora g;
            tarjeta.alBloque = [&] (auto& buffer) { g.entra (buffer); };
            auto& tr = e.getTransport();
            tr.ensureContextAllocated (true);
            esperar (300);
            tarjeta.conectar (tr.getCurrentPlaybackContext());
            tr.play (false);
            tarjeta.hasta (0.5);
            auto oir = [&] (int ms = 700) { esperar (120); Oido::pico = 0.0f; g.empieza(); esperar (ms); return g.acaba(); };

            const auto mezcla = oir();
            ver (casi (pico (mezcla), 0.1, 0.002) && Reference::listening() == -1, "al empezar se oye la mezcla, sola", juce::String (pico (mezcla), 4));
            Reference::listen (e, 0);
            auto r = oir();
            ver (casi (pico (r), 0.5, 0.01), "A: se oye la referencia, sin la mezcla", juce::String (pico (r), 4));
            ver (casi (Oido::pico, 0.1, 0.002), "por Connect sigue yendo la mezcla", juce::String (Oido::pico.load(), 4));

            voz->setSolo (true);
            esperar (100);
            r = oir (300);
            ver (casi (pico (r), 0.5, 0.01), "con una pista en solo, la referencia se sigue oyendo");
            voz->setSolo (false);
            esperar (100);

            // Cambiar muchas veces: ningun salto mayor que el del propio tono
            Reference::listen (e, -1);
            esperar (100);
            g.empieza();
            for (int i = 0; i < 24; ++i) { Reference::listen (e, i % 3 == 2 ? -1 : 0); esperar (i % 2 ? 70 : 15); }
            esperar (100);
            r = g.acaba();
            const double tope = 0.5 * juce::MathConstants<double>::twoPi * 1000.0 / 48000.0 + 0.1 * juce::MathConstants<double>::twoPi * 440.0 / 48000.0;
            ver (r.size() > 24000 && salto (r) <= tope * 1.03 && casi (pico (r), 0.5, 0.06), "veinticuatro cambios seguidos, sin clics", juce::String (salto (r), 4) + " de " + juce::String (tope, 4));

            // B es el mismo audio que la mezcla: si va a la par, el cambio no se nota nada
            Reference::listen (e, -1);
            esperar (100);
            g.empieza();
            for (int i = 0; i < 6; ++i) { Reference::listen (e, i % 2 ? -1 : 1); esperar (90); }
            r = g.acaba();
            float menor = 1.0f;
            for (size_t i = 0; i + 240 < r.size(); i += 240) menor = juce::jmin (menor, pico (std::vector<float> (r.begin() + (long) i, r.begin() + (long) i + 240)));
            ver (casi (menor, 0.1, 0.001) && salto (r) <= 0.1 * juce::MathConstants<double>::twoPi * 440.0 / 48000.0 * 1.01, "la referencia va a la par de la mezcla, muestra a muestra", juce::String (menor, 5));

            // Igualar
            tr.stop (false, false);
            tarjeta.stopThread (2000);
            Reference::setMatched (e, true);
            ver (Reference::needsMeasure (e, 0) && Reference::measure (e, 0, false) && ! Reference::needsMeasure (e, 0), "se miden la mezcla y la referencia");
            const auto m = Reference::match (e, 0);
            ver (m.measured && casi (m.mix, lufs (mezcla), 0.3) && casi (m.gain, m.mix - m.reference, 0.01) && m.gain < -10.0f, "la referencia fuerte se baja", juce::String (m.mix, 2) + " / " + juce::String (m.reference, 2) + " / " + juce::String (m.gain, 2));
            ver (Reference::measure (e, 2, false) && Reference::match (e, 2).limited && Reference::match (e, 2).gain < 0.6f, "una floja con un golpe a tope no se sube mas alla de 0 dBFS, y lo dice", juce::String (Reference::match (e, 2).gain, 2));

            tr.ensureContextAllocated (true);
            esperar (200);
            tarjeta.conectar (tr.getCurrentPlaybackContext());
            tr.setPosition (seg (1.0));
            tr.play (false);
            esperar (300);
            Reference::listen (e, -1);
            const auto uno = oir (1200);
            Reference::listen (e, 0);
            const auto dos = oir (1200);
            ver (casi (lufs (uno), lufs (dos), 0.2), "igualadas: por los monitores, los mismos LUFS", juce::String (lufs (uno), 2) + " / " + juce::String (lufs (dos), 2));
            Reference::setMatched (e, false);
            r = oir (300);
            ver (casi (pico (r), 0.5, 0.01), "y se puede quitar: vuelve a su nivel");
            Reference::setMatched (e, true);

            // La correccion de sala tambien vale para la referencia
            auto sala = e.getPluginCache().createNewPlugin (te::VolumeAndPanPlugin::xmlTypeName, {});
            TrackHelpers::insertPluginAt (escucha->getPlugins(), sala, 1, true);
            Reference::setMatched (e, false);
            dynamic_cast<te::VolumeAndPanPlugin*> (sala.get())->setVolumeDb (-12.0f);
            esperar (200);
            r = oir (300);
            ver (casi (pico (r), 0.1256, 0.004), "los inserts de la escucha tambien le afectan", juce::String (pico (r), 4) + "  " + lista());
            sala->removeFromParent();
            bool caben = true;
            for (auto* l : { &escucha->getPlugins(), &e.getMasterPluginList() })
            {
                juce::Array<te::Plugin::Ptr> puestos;
                const int habia = TrackHelpers::getInserts (*l).size();
                for (int i = 0; i < TrackHelpers::maxInserts; ++i)
                {
                    puestos.add (e.getPluginCache().createNewPlugin (te::ReverbPlugin::xmlTypeName, {}));
                    TrackHelpers::insertPluginAt (*l, puestos.getLast(), i, true);
                }
                caben = caben && TrackHelpers::getInserts (*l).size() == habia + TrackHelpers::maxInserts;
                for (auto& p : puestos) p->removeFromParent();
            }
            ver (caben, "en la escucha y en el master caben los cinco inserts que se ven");
            Reference::setMatched (e, true);

            // --- Los botones
            commands.invokeDirectly (Cmd::toggleMixer, false);
            esperar (400);
            auto s = dentro<ReferenceSelector> (main);
            ver (s != nullptr, "el selector esta en el Control Room");
            if (s != nullptr)
            {
                s->choose (-1);
                foto ("1-mezcla.png");
                s->button (0).onClick();
                ver (Reference::listening() == 0 && s->button (0).getToggleState() && s->getInfo().contains ("dB") && tr.isPlaying(), "boton A: se oye A, sin parar", s->getInfo());
                esperar (300);
                foto ("2-referencia.png");
                s->button (0).onClick();
                ver (Reference::listening() == -1, "otro clic: vuelve a la mezcla");
                s->button (2).onClick();
                ver (s->getInfo().contains ("tope"), "el tope se ve", s->getInfo());
                s->matchButton().onClick();
                ver (! Reference::isMatched (e) && s->getInfo().isEmpty() && Reference::listening() == 2, "Igualar se quita con un clic");
                s->matchButton().onClick();
            }
            commands.invokeDirectly (Cmd::toggleMixer, false);
            esperar (300);
            foto ("3-edicion.png");

            // --- Borrar la que suena
            Reference::listen (e, 1);
            e.getUndoManager().beginNewTransaction();
            e.deleteTrack (b);
            esperar (300);
            ver (Reference::listening() == -1 && Reference::find (e, 1) == nullptr && ! lista().contains ("txreference txreference txreference"), "al borrar la que suena, vuelve la mezcla", lista());
            r = oir (300);
            ver (casi (pico (r), 0.1, 0.002), "y suena", juce::String (pico (r), 4));
            e.getUndoManager().undo();
            esperar (300);
            ver (Reference::find (e, 1) != nullptr && lista().contains ("txreference txreference txreference"), "deshacer la devuelve a su sitio");
            tr.stop (false, false);
            tarjeta.stopThread (2000);
        }

        // ------------------------------------------------------------ Otra vez normal, y guardar
        e.getUndoManager().beginNewTransaction();
        ver (Routing::setOutput (*c, {}) && ! Reference::is (*c) && c->shouldBePlayed(), "con la salida en Master vuelve a ser una pista normal");
        ver (Routing::setOutput (*c, { Routing::Output::Type::reference, "2", {} }) && Reference::slotOf (*c) == 2 && ! c->shouldBePlayed(), "y al reves");
        Reference::listen (e, 0);
        studio.saveSession();
        const auto archivo = studio.getSessionFile();
        const auto texto = archivo.loadFileAsString();
        ver (texto.contains ("txReference=\"A\"") && ! texto.contains ("type=\"txreference\""), "en la sesion van las pistas, no lo de la escucha");
        studio.closeSession();
        ver (studio.openSession (archivo).wasOk() && studio.getEdit() != nullptr, "se vuelve a abrir");
        if (auto o = studio.getEdit())
            ver (Reference::firstFree (*o) == -1 && Reference::listening() == -1 && Reference::match (*o, 0).measured && ! Reference::needsMeasure (*o, 0), "vuelven las tres con su medida, y se empieza oyendo la mezcla");
        studio.closeSession();
    }
    dir.deleteRecursively();
    std::printf ("%s\n", fallos == 0 ? "\nTodo bien" : ("\n" + juce::String (fallos) + " fallos").toRawUTF8());
    return fallos == 0 ? 0 : 1;
}
