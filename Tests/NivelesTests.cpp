// «TxStudioUiTests niveles [carpeta]» (0.59): unidad y objetivo de cada canal, ganancia de entrada y «Ajustar al objetivo».
#include "Tarjeta.h"
#include "Vigilante.h"
#include "engine/Basics.h"
#include "engine/Exporter.h"
#include "engine/Routing.h"
#include "engine/Templates.h"
#include "engine/TrackGain.h"
#include "engine/TrackHelpers.h"
#include "engine/UserTemplates.h"
#include "engine/WorkProfile.h"
#include "ui/LevelMeter.h"
#include "ui/MainComponent.h"
#include "ui/MeterStyle.h"

using namespace txs;

namespace
{
void esperar (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }
bool casi (double a, double b, double m) { return std::abs (a - b) <= m; }

template <typename T> T* dentro (juce::Component& c, std::function<bool (T&)> f = {})
{
    for (auto h : c.getChildren())
    {
        if (! h->isVisible()) continue;
        if (auto t = dynamic_cast<T*> (h)) if (! f || f (*t)) return t;
        if (auto t = dentro<T> (*h, f)) return t;
    }
    return nullptr;
}

/** No deja pasar de 0,1 (-20 dBFS), como un limitador al tope. */
struct Tope : te::Plugin
{
    explicit Tope (te::PluginCreationInfo i) : te::Plugin (i) {}
    ~Tope() override                                    { notifyListenersOfDeletion(); }
    static constexpr const char* xmlTypeName = "txpruebatope";
    static const char* getPluginName()                  { return "Tope"; }
    juce::String getName() const override               { return "Tope"; }
    juce::String getPluginType() override               { return xmlTypeName; }
    juce::String getSelectableDescription() override    { return "Tope"; }
    void initialise (const te::PluginInitialisationInfo&) override {}
    void deinitialise() override {}
    void applyToBuffer (const te::PluginRenderContext& rc) override
    {
        for (int c = 0; c < rc.destBuffer->getNumChannels(); ++c)
            for (int i = 0; i < rc.bufferNumSamples; ++i)
            {
                auto& v = rc.destBuffer->getWritePointer (c, rc.bufferStartSample)[i];
                v = juce::jlimit (-0.1f, 0.1f, v);
            }
    }
};
}

int pruebasNiveles (const juce::File& capturas)
{
    const char* app = "TxSound Studio Pruebas Niveles";
    const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("txstudio-pruebas-niveles-" + juce::Uuid().toString());
    dir.createDirectory();
    Vigilante::gracia = 40000;          // muchas medidas seguidas: su barra de progreso no es un aviso sin cerrar
    WorkProfile::setRootForTests (dir.getChildFile ("Perfiles"));        // las plantillas de la prueba, fuera de las del usuario
    ajustesSinTarjeta (app);
    {
        StudioEngine studio (app);
        auto& motor = studio.getEngine();
        motor.getPluginManager().createBuiltInType<Tope>();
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

        ver (studio.createSession ("Niveles", "vacia", "25", 0).wasOk(), "sesion nueva");
        if (studio.getEdit() == nullptr) return 1;
        auto& e = *studio.getEdit();
        auto& um = e.getUndoManager();
        while (te::getAudioTracks (e).size() > 0) e.deleteTrack (te::getAudioTracks (e).getFirst());

        // Tono de pico conocido; a trozos, para que haya silencios
        auto tono = [&] (const char* n, float pico, double hasta, bool trozos)
        {
            return escribir (dir.getChildFile (n), 6.0, [=] (double t)
            {
                return t < hasta && (! trozos || std::fmod (t, 2.0) < 1.0) ? pico * (float) std::sin (juce::MathConstants<double>::twoPi * 1000.0 * t) : 0.0f;
            });
        };
        auto pista = [&] (const char* n, const juce::File& f)
        {
            auto t = TrackHelpers::addAudioTrack (e, false, n);
            if (f != juce::File()) t->insertWaveClip (n, f, { { seg (0), seg (6) }, {} }, false);
            return t;
        };
        auto caja = pista ("Caja", tono ("caja.wav", 0.05f, 6.0, true)), bajo = pista ("Bajo", tono ("bajo.wav", 0.2f, 6.0, true)), muda = pista ("Muda", tono ("muda.wav", 0.0f, 0.0, false));
        auto grupo = Routing::addGroupTrack (e, "Grupo");
        using K = MeterDetector::Kind;

        auto medir = [&] (te::AudioTrack* t, K k)
        {
            LevelSurvey s (k, 48000.0);
            std::map<te::EditItemID, Exporter::Listener> m;
            Exporter::Listener f = [&] (const float* l, const float* r, int n) { s.add (l, r, n); };
            if (t != nullptr) m[t->itemID] = f;
            Exporter::listen (e, "Prueba", 48000.0, m, t == nullptr ? f : Exporter::Listener());
            return s.result();
        };

        // ------------------------------------------------------------ Lo de antes, igual
        MeterStyle::Channel cCaja { &e, caja }, cBajo { &e, bajo }, cMaster { &e, nullptr };
        ver (! MeterStyle::look (cCaja).own && ! MeterStyle::look (cMaster).own && MeterStyle::look (cCaja).unit == &MeterStyle::unit() && MeterStyle::look (cCaja).zone == MeterStyle::zones(),
             "sin elegir nada, un canal se ve como hasta ahora");
        ver (TrackGain::find (caja->pluginList) == nullptr && TrackGain::find (e.getMasterPluginList()) == nullptr, "y no lleva ninguna ganancia de entrada");

        // ------------------------------------------------------------ Unidad y objetivo
        const auto& pre = MeterStyle::presets();
        um.beginNewTransaction();
        MeterStyle::setLook (cCaja, pre[0].unit, pre[0].target);
        MeterStyle::setLook (cBajo, pre[1].unit, pre[1].target);
        MeterStyle::setLook (cMaster, pre[2].unit, pre[2].target);
        ver (juce::String (MeterStyle::look (cCaja).unit->id) == "dbfs" && *MeterStyle::look (cCaja).target == -10.0f, "percusion: pico, -10 dBFS", MeterStyle::targetText (MeterStyle::look (cCaja)));
        ver (MeterStyle::look (cBajo).unit->kind == K::rms && *MeterStyle::look (cBajo).target == -18.0f, "instrumentos: RMS, -18 dBFS", MeterStyle::targetText (MeterStyle::look (cBajo)));
        Templates::setLoudnessTarget (e, -23.0f, -1.0f, "Prueba");
        ver (MeterStyle::look (cMaster).unit->kind == K::shortTerm && *MeterStyle::look (cMaster).target == -23.0f, "master: LUFS, con el objetivo de la sesion");
        Templates::setLoudnessTarget (e, -14.0f, -1.0f, "Prueba");
        ver (*MeterStyle::look (cMaster).target == -14.0f, "y lo sigue si cambia");
        Templates::setNoLoudnessTarget (e, -1.0f);
        ver (! MeterStyle::look (cMaster).target, "sesion sin objetivo: el master tampoco");
        Templates::setLoudnessTarget (e, -14.0f, -1.0f, "Prueba");
        const auto z = MeterStyle::look (cCaja).zone;
        ver (z.getStart() > -11.0f && z.getStart() <= -10.0f && z.getEnd() > -10.0f, "la zona de color empieza al llegar al objetivo", juce::String (z.getStart(), 1) + " a " + juce::String (z.getEnd(), 1));
        ver (! MeterStyle::look ({ &e, muda }).own, "cada pista, lo suyo: la de al lado no cambia");
        um.undo();
        ver (! MeterStyle::look (cCaja).own && ! MeterStyle::look (cBajo).own && ! MeterStyle::look (cMaster).own, "un solo deshacer quita los tres");
        um.redo();

        // ------------------------------------------------------------ Ajustar
        auto fader = [&] (te::AudioTrack& t) { return t.getVolumePlugin()->getVolumeDb(); };
        bajo->getVolumePlugin()->setVolumeDb (-3.0f);
        const float f1 = fader (*caja), f2 = fader (*bajo), antesCaja = medir (caja, K::peak), antesBajo = medir (bajo, K::rms);
        const auto orden = [&] { juce::StringArray s; for (auto t : { caja, bajo, muda, grupo }) for (auto p : t->pluginList) s.add (p->itemID.toString()); return s.joinIntoString (" "); };
        const auto pluginsAntes = orden();
        auto r = TrackGain::fit (e, { { caja, K::peak, -10.0f }, { bajo, K::rms, -18.0f }, { muda, K::peak, -10.0f } });
        const float despuesCaja = medir (caja, K::peak), despuesBajo = medir (bajo, K::rms);
        ver (casi (despuesCaja, -10.0, 0.1), "ajustar: la caja llega a -10 de pico", juce::String (antesCaja, 2) + " -> " + juce::String (despuesCaja, 2));
        ver (casi (despuesBajo, -18.0, 0.2), "ajustar: el bajo llega a -18 RMS, sin contar los silencios", juce::String (antesBajo, 2) + " -> " + juce::String (despuesBajo, 2));
        ver (casi (fader (*caja), f1, 0.001) && casi (fader (*bajo), f2, 0.001), "ajustar: los faders no se mueven");
        ver (r.items.size() == 3 && r.items[2].silent && TrackGain::find (muda->pluginList) == nullptr, "ajustar: la que no suena, se dice y no se toca");
        ver (TrackHelpers::getInserts (caja->pluginList).isEmpty(), "la ganancia no aparece como insert");
        um.undo();
        ver (orden() == pluginsAntes && casi (medir (caja, K::peak), antesCaja, 0.01) && casi (medir (bajo, K::rms), antesBajo, 0.05), "ajustar: un solo deshacer, y todo como estaba");
        um.redo();
        ver (casi (medir (caja, K::peak), -10.0, 0.1), "y rehacer");
        um.undo();

        // ------------------------------------------------------------ Con un compresor de por medio
        {
            te::Plugin::Ptr comp;
            for (auto i : Basics::all()) if (juce::String::fromUTF8 (i->name) == "Compresor") comp = Basics::create (e, i->type);
            ver (comp != nullptr, "hay un compresor para probar");
            um.beginNewTransaction();
            if (comp != nullptr) TrackHelpers::insertPluginAt (bajo->pluginList, comp, 0, false);
            const auto antes = orden();
            r = TrackGain::fit (e, { { bajo, K::rms, -18.0f } });
            ver (casi (medir (bajo, K::rms), -18.0, 0.35), "con compresor: mide otra vez y corrige hasta llegar", juce::String (r.items[0].before, 2) + " -> " + juce::String (medir (bajo, K::rms), 2) + ", con " + juce::String (r.items[0].gain, 2) + " dB");
            const auto l = bajo->pluginList.getPlugins();
            ver (dynamic_cast<TrackGainPlugin*> (l.getFirst().get()) != nullptr && l.indexOf (comp) == 1, "la ganancia va delante de los plugins");
            um.undo();
            ver (orden() == antes, "con compresor: un solo deshacer, sin restos de las pruebas");

            auto tope = e.getPluginCache().createNewPlugin (Tope::xmlTypeName, {});
            um.beginNewTransaction();
            TrackHelpers::insertPluginAt (caja->pluginList, tope, 0, false);
            r = TrackGain::fit (e, { { caja, K::peak, -3.0f } });
            ver (r.items[0].stuck && casi (r.items[0].gain, 6.0, 1.0), "con un limitador al tope: lo dice y se queda donde empieza a tocarlo", juce::String (r.items[0].after, 2) + ", con " + juce::String (r.items[0].gain, 2) + " dB");
            um.undo();
            tope->removeFromParent();
        }

        // ------------------------------------------------------------ Grupo y master
        {
            Routing::setOutput (*caja, { Routing::Output::Type::group, grupo->itemID.toString(), {} });
            Routing::setOutput (*bajo, { Routing::Output::Type::group, grupo->itemID.toString(), {} });
            r = TrackGain::fit (e, { { caja, K::peak, -12.0f }, { grupo, K::rms, -16.0f }, { nullptr, K::shortTerm, -20.0f } });
            ver (casi (medir (caja, K::peak), -12.0, 0.2) && casi (medir (grupo, K::rms), -16.0, 0.3) && casi (medir (nullptr, K::shortTerm), -20.0, 0.3),
                 "una pista, su grupo y el master a la vez: los tres llegan",
                 juce::String (medir (caja, K::peak), 2) + " / " + juce::String (medir (grupo, K::rms), 2) + " / " + juce::String (medir (nullptr, K::shortTerm), 2));

            // Lo que se exporta es lo mismo que se ha medido
            Exporter::Job j;
            j.folder = dir.getChildFile ("Salida");
            j.format.bits = 24;
            const auto x = Exporter::run (e, j);
            ver (x.ok && ! x.files.empty() && casi (x.files[0].lufs, -20.0, 0.3), "y al exportar sale igual", x.files.empty() ? x.error : juce::String (x.files[0].lufs, 2));
        }

        // Instrumento y FX: detras de lo que da la senal
        {
            auto i = TrackHelpers::addInstrumentTrack (e, "Sinte");
            TrackHelpers::setInstrument (*i, e.getPluginCache().createNewPlugin ("4osc", {}));
            auto fx = Routing::addFxTrack (e, "Reverb");
            TrackGain::set (i->pluginList, 3.0f);
            TrackGain::set (fx->pluginList, 3.0f);
            ver (i->pluginList.getPlugins().getFirst().get() == TrackHelpers::getInstrument (*i) && dynamic_cast<te::AuxReturnPlugin*> (fx->pluginList.getPlugins().getFirst().get()) != nullptr
                  && dynamic_cast<TrackGainPlugin*> (i->pluginList.getPlugins()[1].get()) != nullptr && dynamic_cast<TrackGainPlugin*> (fx->pluginList.getPlugins()[1].get()) != nullptr, "en instrumento y FX, justo detras");
        }

        // ------------------------------------------------------------ La ventana
        {
            commands.invokeDirectly (Cmd::toggleMixer, false);
            esperar (700);
            auto mezclador = dentro<MixerView> (main);
            auto botones = [&] { int n = 0; std::function<void (juce::Component&)> f = [&] (juce::Component& c) { for (auto h : c.getChildren()) { if (! h->isVisible()) continue; if (HelpCatalog::findTag (h) == "mix.fit") ++n; f (*h); } }; f (*mezclador); return n; };
            ver (mezclador != nullptr && botones() == 3, "«Ajustar al objetivo» sale en los tres canales con objetivo, y en ningun otro", juce::String (botones()));
            foto ("1-mezclador.png");

            HelpCatalog ayuda;
            AppContext ctx { studio, commands, ayuda, main.getLookAndFeel() };
            juce::Array<te::AudioTrack*> elegidas { caja, bajo };
            ctx.selectedTracks = [&] { return elegidas; };
            ver (MeterStyle::channelsFor (ctx, cCaja).size() == 2 && MeterStyle::channelsFor (ctx, { &e, muda }).size() == 1 && MeterStyle::channelsFor (ctx, cMaster).size() == 1, "vale para todas las pistas elegidas, si se toca una de ellas");

            // Elegir en el mezclador
            auto editor = [&] { return dentro<EditView> (main); };
            auto tira = [&] (te::AudioTrack& t) { return dentro<juce::Component> (*mezclador, [&] (juce::Component& c) { return c.getProperties()["txTrack"].toString() == t.itemID.toString(); }); };
            auto clic = [&] (te::AudioTrack& t, int mods)
            {
                auto c = tira (t);
                if (c == nullptr) return;
                const juce::Point<float> p ((float) c->getWidth() * 0.5f, (float) c->getHeight() - 16.0f);
                auto fuente = juce::Desktop::getInstance().getMainMouseSource();
                c->mouseDown (juce::MouseEvent (fuente, p, juce::ModifierKeys (mods | juce::ModifierKeys::leftButtonModifier), 0, 0, 0, 0, 0, c, c, juce::Time::getCurrentTime(), p, juce::Time::getCurrentTime(), 1, false));
            };
            clic (*caja, 0);
            clic (*bajo, juce::ModifierKeys::ctrlModifier);
            commands.invokeDirectly (Cmd::toggleMixer, false);
            esperar (200);
            ver (editor() != nullptr && editor()->getSelectedTracks().size() == 2, "Ctrl + clic en el nombre, en el mezclador: elige varias", editor() != nullptr ? juce::String (editor()->getSelectedTracks().size()) : juce::String());
            commands.invokeDirectly (Cmd::toggleMixer, false);
            esperar (500);
            foto ("2-elegidas.png");

            um.beginNewTransaction();
            for (auto t : { caja, bajo, grupo }) TrackGain::set (t->pluginList, 0.0f);
            TrackGain::set (e.getMasterPluginList(), 0.0f);
            MeterStyle::fit (ctx, MeterStyle::channelsFor (ctx, cCaja));
            ver (casi (medir (caja, K::peak), -10.0, 0.1) && casi (medir (bajo, K::rms), -18.0, 0.2) && casi (TrackGain::get (grupo->pluginList), 0.0, 0.001), "el boton ajusta las dos elegidas, cada una a lo suyo");
            esperar (400);
            foto ("3-ajustadas.png");
        }

        // ------------------------------------------------------------ Guardar, plantilla y sesion de antes
        const float gCaja = TrackGain::get (caja->pluginList);
        studio.saveSession();
        ver (UserTemplates::saveSession (e, "Pruebas niveles", "Con objetivos").wasOk(), "se guarda como plantilla");
        const auto archivo = studio.getSessionFile();
        studio.closeSession();
        ver (studio.openSession (archivo).wasOk() && studio.getEdit() != nullptr, "se vuelve a abrir");
        if (auto otra = studio.getEdit())
        {
            auto t = te::getAudioTracks (*otra);
            ver (*MeterStyle::look ({ otra, t[0] }).target == -10.0f && MeterStyle::look ({ otra, t[1] }).unit->kind == K::rms && MeterStyle::look ({ otra, nullptr }).own && casi (TrackGain::get (t[0]->pluginList), gCaja, 0.001),
                 "unidades, objetivos y ganancia vuelven con la sesion");
        }
        studio.closeSession();
        for (auto& p : UserTemplates::sessions())
            if (p.name == "Con objetivos")
            {
                ver (studio.createSession ("De plantilla", p.id(), "25", 0).wasOk() && studio.getEdit() != nullptr, "sesion desde la plantilla");
                if (auto n = studio.getEdit())
                    ver (*MeterStyle::look ({ n, te::getAudioTracks (*n)[0] }).target == -10.0f && MeterStyle::look ({ n, nullptr }).own, "la plantilla trae las unidades y los objetivos");
                studio.closeSession();
                break;
            }
    }
    dir.deleteRecursively();
    std::printf ("%s\n", fallos == 0 ? "\nTodo bien" : ("\n" + juce::String (fallos) + " fallos").toRawUTF8());
    return fallos == 0 ? 0 : 1;
}
