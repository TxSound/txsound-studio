// Pruebas de grabacion muestra a muestra (0.67.2): lo que suena vuelve por la entrada, como con un cable, y lo grabado tiene que
// caer siempre igual, se entre como se entre. Y que pasa si el disco falla a media toma.
#include "Tarjeta.h"
#if JUCE_WINDOWS
 #include <windows.h>
#endif
#include "engine/ClipGain.h"
#include "engine/Recorder.h"
#include "engine/SessionTimecode.h"
#include "engine/Solo.h"
#include "engine/Takes.h"
#include "engine/TrackHelpers.h"

using namespace txs;

namespace
{
/** Retrasa y lo declara: la compensacion del motor cambia de sitio lo que suena y lo que se graba. */
struct RetrasoSincro : te::Plugin
{
    explicit RetrasoSincro (te::PluginCreationInfo i) : te::Plugin (i) {}
    ~RetrasoSincro() override                           { notifyListenersOfDeletion(); }
    static constexpr const char* xmlTypeName = "txpruebasincro";
    static constexpr int muestras = 1337;
    juce::String getName() const override               { return "Retraso"; }
    juce::String getPluginType() override               { return xmlTypeName; }
    juce::String getSelectableDescription() override    { return "Retraso"; }
    double getLatencySeconds() override                 { return muestras / sampleRate; }
    void initialise (const te::PluginInitialisationInfo&) override {}
    void deinitialise() override {}
    void applyToBuffer (const te::PluginRenderContext& rc) override { rc.destBuffer->clear(); }
};

struct UiSincro : UiPruebas
{
    juce::StringArray avisos;
    void showWarningMessage (const juce::String& m) override                        { avisos.add (m); }
    void showWarningAlert (const juce::String&, const juce::String& m) override     { avisos.add (m); }
};

/** Ruido fijo, distinto en cada muestra: un desfase de una sola muestra se nota. */
float ruido (juce::int64 i)
{
    auto x = (juce::uint64) (i + 1) * 0x9e3779b97f4a7c15ull;
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ull;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebull;
    return ((float) ((x >> 40) & 0xffff) / 65536.0f - 0.5f) * 0.5f;
}
}

int pruebasSincro()
{
    auto uiPropia = std::make_unique<UiSincro>();
    auto& ui = *uiPropia;
    struct Motor : MotorPruebas { bool muteTrackContentsWhilstRecording() override { return Recorder::shouldMuteWhileRecording(); } };
    te::Engine engine ("TxSound Studio Pruebas Sincro", std::move (uiPropia), std::make_unique<Motor>());
    engine.getPluginManager().createBuiltInType<ClipGainPlugin>();
    engine.getPluginManager().createBuiltInType<RetrasoSincro>();
    auto esperar = [] (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); };
    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile (juce::String ("txstudio-pruebas-sincro") + "-" + juce::Uuid().toString());
    dir.createDirectory();

    {
        auto edit = te::createEmptyEdit (engine, dir.getChildFile ("Sincro.txstudio"));
        auto& e = *edit;
        for (auto x : te::getAudioTracks (e)) e.deleteTrack (x);
        SessionTc::setup (e, tc::defaultRate(), 0);
        e.playInStopEnabled = true;
        e.getMasterVolumePlugin()->setVolumeDb (0.0f);
        te::EditFileOperations (e).save (true, true, false);
        Tarjeta tarjeta (engine);
        auto& tr = e.getTransport();
        auto fuente = TrackHelpers::addAudioTrack (e, true, "Fuente"), rec = TrackHelpers::addAudioTrack (e, false, "Rec"), otra = TrackHelpers::addAudioTrack (e, true, "Otra");
        fuente->insertWaveClip ("fuente", escribir (dir.getChildFile ("fuente.wav"), 12.0, [] (double t) { return ruido ((juce::int64) std::llround (t * 48000.0)); }), { { seg (0), seg (12) }, {} }, false);
        otra->insertWaveClip ("otra", escribirSeno (dir.getChildFile ("otra.wav")), { { seg (0), seg (1) }, {} }, false);
        tr.ensureContextAllocated();
        esperar (200);
        te::WaveInputDevice* entrada = nullptr;
        for (auto in : e.getAllInputDevices())
            if (auto w = dynamic_cast<te::WaveInputDevice*> (&in->owner); w != nullptr && w->getDeviceType() == te::InputDevice::waveDevice && entrada == nullptr) entrada = w;
        ver (entrada != nullptr, "sincro: hay entrada");
        if (entrada == nullptr) return fallos;
        auto grabarEn = [&] (const juce::File& f) { entrada->setFilenameMask (f.getFullPathName() + juce::File::getSeparatorString() + "%track%_%take%"); };
        grabarEn (dir);
        entrada->setMonitorMode (te::InputDevice::MonitorMode::off);
        TrackHelpers::assignInput (*rec, entrada);
        TrackHelpers::setArmed (*rec, true);
        esperar (200);

        // El cable: lo que ha salido en un bloque entra en el siguiente
        std::vector<float> cable ((size_t) Tarjeta::bloque, 0.0f);
        tarjeta.alBloque = [&] (const juce::AudioBuffer<float>& b) { std::copy_n (b.getReadPointer (0), Tarjeta::bloque, cable.begin()); };
        tarjeta.ponerMuestra ([&] (juce::int64 n) { return cable[(size_t) (n % Tarjeta::bloque)]; });
        tarjeta.conectar (tr.getCurrentPlaybackContext());
        Recorder r (e);
        juce::Random azar (20261230);

        auto grabados = [&]
        {
            juce::Array<te::Clip*> g;
            for (auto c : rec->getClips()) g.add (c);
            std::sort (g.begin(), g.end(), [] (te::Clip* a, te::Clip* b) { return inicioDe (a) < inicioDe (b); });
            return g;
        };
        auto limpiar = [&] (double t)
        {
            tr.stop (false, false);
            for (auto c : grabados()) c->removeFromParent();
            Recorder::setPunch (e, false);
            Recorder::setLoop (e, false);
            Recorder::setPreRollOn (e, false);
            Recorder::setPostRollOn (e, false);
            tr.setPosition (seg (t));
            e.dispatchPendingUpdatesSynchronously();
            esperar (60);
            tarjeta.ctx = tr.getCurrentPlaybackContext();
            ui.avisos.clear();
        };

        std::map<int, int> desfases;
        // Cada muestra del clip frente a la que sonaba en ese instante: el desfase tiene que ser el mismo de principio a fin
        auto mirar = [&] (te::Clip& clip, const juce::String& caso, juce::File archivo = {})
        {
            auto& w = dynamic_cast<te::WaveAudioClip&> (clip);
            if (archivo == juce::File()) archivo = w.getAudioFile().getFile();
            std::unique_ptr<juce::AudioFormatReader> l (te::AudioFileUtils::createReaderFor (engine, archivo));
            const auto ini = (juce::int64) std::llround (w.getPosition().getStart().inSeconds() * 48000.0), off = (juce::int64) std::llround (w.getPosition().getOffset().inSeconds() * 48000.0);
            const int n = l == nullptr ? 0 : (int) juce::jmin (l->lengthInSamples - off, (juce::int64) std::llround (w.getPosition().getLength().inSeconds() * 48000.0));
            if (n < 6000) { ver (false, "sincro: hay grabacion", caso + ": " + juce::String (n)); return; }
            juce::AudioBuffer<float> x (1, n);
            l->read (&x, 0, n, off, true, false);
            auto igual = [&] (int i, int d) { return ini + i - d >= 0 && std::abs (x.getSample (0, i) - ruido (ini + i - d)) < 1.0e-4f; };
            int d = 99999;
            for (int c = -6000; c <= 6000 && d == 99999; ++c)
            {
                int bien = 0;
                for (int i = n / 2; i < n / 2 + 40; ++i) bien += igual (i, c);
                if (bien == 40) d = c;
            }
            int mal = 0, primera = -1, ultima = -1;
            for (int i = 0; i < n; ++i) if (! igual (i, d)) { ++mal; if (primera < 0) primera = i; ultima = i; }
            ++desfases[d];
            // Al principio puede faltar lo que aun no habia sonado cuando se empezo desde parado (el cable, un bloque) y lo del retraso
            const int margen = 2400;
            const bool ok = d != 99999 && (mal == 0 || (ultima < margen));
            ver (ok, "sincro: ni falta ni sobra una muestra", caso + ": desfase " + juce::String (d) + ", " + juce::String (mal) + " distintas de " + juce::String (n) + " (de " + juce::String (primera) + " a " + juce::String (ultima) + ")");
        };

        for (int vuelta = 0; vuelta < 2; ++vuelta)
        {
            const juce::String con (vuelta == 0 ? "" : " (con 1337 muestras de retraso en otra pista)");
            if (vuelta == 1)
            {
                limpiar (0.0);
                TrackHelpers::insertPluginAt (otra->pluginList, e.getPluginCache().createNewPlugin (RetrasoSincro::xmlTypeName, {}), 0, false);
                e.restartPlayback();
                esperar (300);
            }
            desfases.clear();

            for (int i = 0; i < 4; ++i)     // desde parado
            {
                const double t = 1.0 + azar.nextDouble();
                limpiar (t);
                r.press();
                tarjeta.ctx = tr.getCurrentPlaybackContext();
                tarjeta.hasta (t + 0.9);
                tr.stop (false, false);
                auto g = grabados();
                ver (g.size() == 1 && std::abs (inicioDe (g[0]) - t) < 0.0001, "sincro: desde parado, un clip en el cursor", juce::String (t, 4) + con);
                if (! g.isEmpty()) mirar (*g[0], "desde parado" + con);
            }

            for (int i = 0; i < 3; ++i)     // al vuelo, dos veces
            {
                limpiar (0.5);
                tr.play (false);
                tarjeta.ctx = tr.getCurrentPlaybackContext();
                for (int k = 0; k < 2; ++k)
                {
                    tarjeta.hasta (1.0 + k * 1.5 + azar.nextDouble() * 0.3);
                    r.press();
                    tarjeta.hasta (2.0 + k * 1.5);
                    r.press();
                }
                tr.stop (false, false);
                auto g = grabados();
                ver (g.size() == 2, "sincro: al vuelo, dos clips", juce::String (g.size()) + con);
                for (auto c : g) mirar (*c, "al vuelo" + con);
            }

            {                               // pinchazo in/out
                limpiar (0.0);
                tr.setLoopRange (zona (2.123, 3.377));
                Recorder::setPunch (e, true);
                Recorder::setPreRoll (e, 1.0);
                r.press();
                tarjeta.ctx = tr.getCurrentPlaybackContext();
                tarjeta.hasta (4.8);
                tr.stop (false, false);
                auto g = grabados();
                ver (g.size() == 1 && cerca (inicioDe (g[0]), 2.123) && cerca (g[0]->getPosition().getEnd().inSeconds(), 3.377), "sincro: pinchazo in/out justo de in a out", con);
                if (! g.isEmpty()) mirar (*g[0], "pinchazo in/out" + con);
            }

            {                               // pre-roll
                limpiar (3.21);
                Recorder::setPreRoll (e, 1.0);
                r.press();
                tarjeta.ctx = tr.getCurrentPlaybackContext();
                tarjeta.hasta (4.3);
                tr.stop (false, false);
                auto g = grabados();
                ver (g.size() == 1, "sincro: con pre-roll, un clip", con);
                if (! g.isEmpty()) mirar (*g[0], "pre-roll" + con);
            }

            {                               // ciclo
                limpiar (2.0);
                tr.setLoopRange (zona (2.0, 4.1));
                Recorder::setLoop (e, true);
                r.press();
                tarjeta.ctx = tr.getCurrentPlaybackContext();
                tarjeta.hasta (8.9);
                tr.stop (false, false);
                auto g = grabados();
                ver (g.size() == 1 && Takes::count (*g[0]) == 4, "sincro: ciclo, cuatro vueltas", con);
                if (! g.isEmpty())
                {
                    const auto tomas = Takes::list (*g[0]);
                    for (size_t k = 1; k + 1 < tomas.size(); ++k) mirar (*g[0], "ciclo, vuelta " + juce::String ((int) k + 1) + con, tomas[k].file);
                }
            }

            {                               // retrospectiva
                limpiar (1.0);
                tr.play (false);
                tarjeta.ctx = tr.getCurrentPlaybackContext();
                tarjeta.hasta (3.5);
                const auto msg = r.recoverLast();
                tr.stop (false, false);
                auto g = grabados();
                ver (g.size() == 1, "sincro: retrospectiva", msg + con);
                if (! g.isEmpty())          // lo de antes de reproducir no cuenta
                {
                    if (inicioDe (g[0]) < 1.2) g[0]->setStart (seg (1.2), true, false);
                    mirar (*g[0], "retrospectiva" + con);
                }
            }

            juce::String lista;
            for (auto& [d, n] : desfases) lista << d << " x" << n << "  ";
            ver (desfases.size() == 1, "sincro: el mismo desfase en todos los casos", lista + con);
        }

       #if JUCE_WINDOWS
        // --- El disco deja de admitir datos a media toma: para, avisa y conserva lo grabado
        {
            limpiar (1.0);
            r.press();
            tarjeta.ctx = tr.getCurrentPlaybackContext();
            tarjeta.hasta (2.0);
            juce::File f;
            for (auto in : e.getAllInputDevices()) if (in->isRecording()) f = in->getRecordingFile (rec->itemID);
            auto h = CreateFileW (f.getFullPathName().toWideCharPointer(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
            OVERLAPPED o {};
            o.Offset = 400000;                              // de ahi en adelante no se puede escribir
            const bool cerrado = h != INVALID_HANDLE_VALUE && LockFileEx (h, LOCKFILE_FAIL_IMMEDIATELY, 0, 0x7fffffff, 0, &o);
            ver (cerrado, "disco: preparado", f.getFileName() + " " + juce::String ((int) GetLastError()));
            for (int i = 0; i < 100 && tr.isRecording(); ++i) esperar (50);
            const bool parado = ! tr.isRecording();
            if (cerrado) UnlockFileEx (h, 0, 0x7fffffff, 0, &o);
            if (h != INVALID_HANDLE_VALUE) CloseHandle (h);
            esperar (100);
            tr.stop (false, false);
            auto g = grabados();
            ver (parado, "disco: si no se puede escribir, la grabacion se para sola");
            ver (ui.avisos.joinIntoString (" ").contains ("write to disk"), "disco: y se avisa", ui.avisos.joinIntoString (" / "));
            ver (g.size() == 1 && g[0]->getPosition().getLength().inSeconds() > 1.5, "disco: lo grabado hasta ahi esta en la pista", g.isEmpty() ? juce::String() : juce::String (g[0]->getPosition().getLength().inSeconds(), 2) + " s");
            if (! g.isEmpty())
            {
                mirar (*g[0], "toma cortada por el disco");
                std::unique_ptr<juce::AudioFormatReader> l (te::AudioFileUtils::createReaderFor (engine, f));
                ver (l != nullptr && l->sampleRate == 48000.0 && l->bitsPerSample == 24 && l->numChannels == 1, "disco: y el archivo se abre con su formato");
            }
        }

        // --- Las vueltas del ciclo no se pueden separar (aqui, una ruta demasiado larga para Windows): el clip se pone igual
        {
            limpiar (2.0);
            auto hondo = dir;
            while (hondo.getFullPathName().length() < 235) hondo = hondo.getChildFile (juce::String::repeatedString ("x", juce::jlimit (1, 40, 246 - hondo.getFullPathName().length() - 1)));
            grabarEn (hondo);
            tr.setLoopRange (zona (2.0, 4.1));
            Recorder::setLoop (e, true);
            const auto msg = r.press();
            tarjeta.ctx = tr.getCurrentPlaybackContext();
            tarjeta.hasta (6.9);
            tr.stop (false, false);
            auto g = grabados();
            auto w = g.isEmpty() ? nullptr : dynamic_cast<te::WaveAudioClip*> (g[0]);
            ver (w != nullptr && w->getAudioFile().getLength() > 4.5 && Takes::count (*w) <= 1, "disco: si no se separan las vueltas, el clip lleva la grabacion entera",
                 msg + juce::String (hondo.getFullPathName().length()) + ": " + juce::String (w != nullptr ? w->getAudioFile().getLength() : 0.0, 2) + " s, tomas " + juce::String (w != nullptr ? Takes::count (*w) : 0));
            ver (ui.avisos.joinIntoString (" ").contains ("multiple takes"), "disco: y se avisa", ui.avisos.joinIntoString (" / "));
            ver (hondo.getNumberOfChildFiles (juce::File::findFiles) == 1, "disco: sin trozos sueltos en la carpeta", juce::String (hondo.getNumberOfChildFiles (juce::File::findFiles)));
        }
       #endif

        tr.stop (false, false);
        tarjeta.stopThread (2000);
        engine.getTemporaryFileManager().getTempDirectory().deleteRecursively();
    }

    dir.deleteRecursively();
    return fallos;
}
