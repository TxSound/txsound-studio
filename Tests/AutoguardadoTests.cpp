// Pruebas del autoguardado y la recuperacion (0.18.0).
#include "Tarjeta.h"
#include "engine/Autosave.h"
#include "engine/SessionTimecode.h"
#include "engine/TrackHelpers.h"

using namespace txs;

namespace
{
/** Cuenta las veces que se le pide su estado. */
struct EstadoPlugin : te::Plugin
{
    explicit EstadoPlugin (te::PluginCreationInfo i) : te::Plugin (i) {}
    ~EstadoPlugin() override                            { notifyListenersOfDeletion(); }
    static constexpr const char* xmlTypeName = "txpruebaestado";
    static inline int pedido = 0, ajuste = 1;           // ajuste: algo cambiado dentro del plugin, que la sesion no sabe hasta que pregunta
    juce::String getName() const override               { return "Estado"; }
    juce::String getPluginType() override               { return xmlTypeName; }
    juce::String getSelectableDescription() override    { return "Estado"; }
    void initialise (const te::PluginInitialisationInfo&) override {}
    void deinitialise() override {}
    void applyToBuffer (const te::PluginRenderContext&) override {}
    void flushPluginStateToValueTree() override         { ++pedido; state.setProperty ("ajuste", ajuste, nullptr); te::Plugin::flushPluginStateToValueTree(); }
};

void esperar (int ms)                                   { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }

/** Un cambio de los de verdad: se puede deshacer y la sesion lo da por pendiente de guardar. */
void renombrar (te::AudioTrack& t, const juce::String& nombre)
{
    t.edit.getUndoManager().beginNewTransaction();
    t.setName (nombre);
    esperar (30);
}
}

int pruebasAutoguardado()
{
    te::Engine engine ("TxSound Studio Pruebas Autoguardado", std::make_unique<UiPruebas>(), std::make_unique<MotorPruebas>());
    engine.getPluginManager().createBuiltInType<EstadoPlugin>();
    Autosave::setMinutes (engine, 0.0);
    auto raiz = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile (juce::String ("txstudio-pruebas-autoguardado") + "-" + juce::Uuid().toString());
    auto dir = raiz.getChildFile (juce::String::fromUTF8 ("Cuña 1"));
    dir.getChildFile ("Audio").createDirectory();
    const auto sesion = dir.getChildFile (juce::String::fromUTF8 ("Cuña 1.txstudio"));

    auto edit = te::createEmptyEdit (engine, sesion);
    auto& e = *edit;
    e.playInStopEnabled = true;
    te::EditFileOperations (e).save (true, true, false);
    e.ensureNumberOfAudioTracks (1);
    auto pista = te::getAudioTracks (e).getFirst();
    pista->setName ("Guardada");
    escribirSeno (dir.getChildFile ("Audio").getChildFile ("voz.wav"));
    pista->insertWaveClip ("voz", dir.getChildFile ("Audio").getChildFile ("voz.wav"), { { te::TimePosition(), seg (1.0) }, {} }, false);
    pista->pluginList.insertPlugin (e.getPluginCache().createNewPlugin (EstadoPlugin::xmlTypeName, {}), 0, nullptr);
    te::EditFileOperations (e).save (true, true, false);
    esperar (300);
    te::EditFileOperations (e).save (true, true, false);

    Autosave copia (e);
    int avisos = 0;
    copia.onError = [&] (const juce::String&) { ++avisos; };
    copia.saved();
    ver (! copia.copyNow() && Autosave::copies (sesion).empty(), "sin cambios no hace copia");

    renombrar (*pista, "Cambio 1");
    const auto antes = sesion.loadFileAsString();
    const double t0 = juce::Time::getMillisecondCounterHiRes();
    const bool hecha = copia.copyNow();
    const double ms = juce::Time::getMillisecondCounterHiRes() - t0;
    auto lista = Autosave::copies (sesion);
    ver (hecha && lista.size() == 1 && Autosave::isReadable (lista[0].file), "con cambios, una copia que se puede leer", juce::String (ms, 1) + " ms");
    ver (sesion.loadFileAsString() == antes, "la sesion guardada no se toca");
    ver (std::abs ((lista[0].time - juce::Time::getCurrentTime()).inSeconds()) < 5.0, "la fecha sale del nombre");
    ver (Autosave::pending (sesion).has_value(), "queda marcada como pendiente");
    ver (! copia.copyNow(), "sin nada nuevo no la repite");
    e.getTransport().setPosition (seg (0.5));
    e.markAsChanged();
    esperar (30);
    ver (! copia.copyNow() && Autosave::copies (sesion).size() == 1, "mover el cursor no cuenta como cambio");

    // Cierre inesperado: lo que habria en el disco en este momento
    const auto caida = raiz.getChildFile ("Caida"), otra = raiz.getChildFile ("Rota");
    dir.copyDirectoryTo (caida);
    dir.copyDirectoryTo (otra);

    te::EditFileOperations (e).save (true, true, false);
    copia.saved();
    ver (! Autosave::pending (sesion) && Autosave::copies (sesion).size() == 1, "al guardar ya no hay nada pendiente, y la copia se conserva");

    {
        const auto s = caida.getChildFile (sesion.getFileName());
        const auto r = Autosave::recover (s);
        auto rec = te::loadEditFromFile (engine, s);
        auto p = te::getAudioTracks (*rec).getFirst();
        ver (r.wasOk() && p != nullptr && p->getName() == "Cambio 1", "tras un cierre inesperado se recupera el cambio", p != nullptr ? p->getName() : r.getErrorMessage());
        auto c = p != nullptr ? dynamic_cast<te::WaveAudioClip*> (p->getClips().getFirst()) : nullptr;
        ver (c != nullptr && c->getOriginalFile() == caida.getChildFile ("Audio").getChildFile ("voz.wav") && c->getOriginalFile().existsAsFile(), "con sus audios");
        const auto l = Autosave::copies (s);
        bool guardada = false;
        for (auto& k : l) guardada = guardada || k.file.loadFileAsString() == antes;
        ver (l.size() == 2 && guardada, "lo que habia guardado queda como una copia mas");
        ver (! Autosave::pending (s) && Autosave::recover (s).failed(), "y no vuelve a preguntar");
    }
    {
        // Corte de luz al guardar: la sesion, vacia
        const auto s = otra.getChildFile (sesion.getFileName());
        Autosave::discardPending (s);
        ver (! Autosave::pending (s), "descartada: abre la guardada sin preguntar");
        s.replaceWithText ({});
        ver (! Autosave::isReadable (s) && Autosave::pending (s).has_value(), "sesion danada: ofrece la ultima copia");
        s.deleteFile();
        ver (Autosave::pending (s).has_value() && Autosave::recover (s).wasOk() && Autosave::isReadable (s), "sesion borrada: tambien");

        // La copia senalada, a medias: la anterior
        const auto buena = Autosave::copies (s)[0].file;
        const auto mala = Autosave::folderFor (s).getChildFile (juce::String::fromUTF8 ("Cuña 1 2090-01-01 10.00.00.txstudio"));
        mala.replaceWithText (buena.loadFileAsString().substring (0, 200));
        Autosave::folderFor (s).getChildFile (juce::String::fromUTF8 ("Cuña 1.pendiente")).replaceWithText (mala.getFileName());
        const auto p = Autosave::pending (s);
        ver (p && p->file == buena, "si la ultima copia esta a medias, usa la anterior");
    }
    {
        // Abrir una copia suelta
        const auto c = Autosave::copies (sesion)[0].file;
        ver (Autosave::isCopy (c) && ! Autosave::isCopy (sesion) && Autosave::sessionOf (c) == sesion, "reconoce sus copias y su sesion");
        const auto f = Autosave::bringOut (c);
        ver (f.getParentDirectory() == dir && f != sesion && Autosave::isReadable (f), "una copia se abre junto a la sesion, sin pisarla", f.getFileName());
        ver (! Autosave::pending (f), "y sin preguntar por nada");
        f.deleteFile();
    }

    // Limite de copias, y sesiones con nombres parecidos
    const auto carpeta = Autosave::folderFor (sesion);
    for (int i = 0; i < 25; ++i)
        carpeta.getChildFile (juce::String::fromUTF8 ("Cuña 1 2020-01-01 10.00.") + juce::String (i).paddedLeft ('0', 2) + ".txstudio").replaceWithText ("x");
    const auto ajena = carpeta.getChildFile (juce::String::fromUTF8 ("Cuña 1 bis 2019-01-01 10.00.00.txstudio"));
    ajena.replaceWithText ("x");
    renombrar (*pista, "Cambio 2");
    ver (copia.copyNow() && (int) Autosave::copies (sesion).size() == Autosave::maxCopies && ajena.existsAsFile(),
         "guarda las 20 ultimas y no toca las de otra sesion", juce::String ((int) Autosave::copies (sesion).size()));

    // Exportando, no
    renombrar (*pista, "Cambio 3");
    {
        e.getTransport().stop (false, true);
        const te::Edit::ScopedRenderStatus exportando (e, true);
        ver (! copia.copyNow(), "mientras se exporta no hace copia");
    }
    ver (copia.copyNow(), "y al terminar, si");

    // Reproduciendo: sin preguntar a los plugins
    {
        Tarjeta tarjeta (engine);
        auto& tr = e.getTransport();
        tr.ensureContextAllocated (true);
        esperar (300);
        tarjeta.conectar (tr.getCurrentPlaybackContext());
        tr.setPosition (te::TimePosition());
        tr.play (false);
        tarjeta.hasta (0.2);
        renombrar (*pista, "Cambio 4");
        const int n = EstadoPlugin::pedido;
        const bool ok = tr.isPlaying() && copia.copyNow();
        ver (ok && EstadoPlugin::pedido == n && Autosave::pending (sesion)->file.loadFileAsString().contains ("Cambio 4"), "reproduciendo hace la copia sin molestar a los plugins");
        ver (! copia.copyNow() && EstadoPlugin::pedido == n, "y no la repite mientras suena");
        EstadoPlugin::ajuste = 2;
        tr.stop (false, false);
        ver (copia.copyNow() && EstadoPlugin::pedido > n && Autosave::pending (sesion)->file.loadFileAsString().contains ("ajuste=\"2\""), "al parar la completa");
        tarjeta.stopThread (2000);
    }

    // El reloj: 0,02 minutos
    renombrar (*pista, "Cambio 5");
    Autosave::setMinutes (engine, 0.02);
    for (int i = 0; i < 70 && ! Autosave::pending (sesion)->file.loadFileAsString().contains ("Cambio 5"); ++i) esperar (100);
    ver (Autosave::pending (sesion)->file.loadFileAsString().contains ("Cambio 5"), "la hace sola cuando toca");
    Autosave::setMinutes (engine, 0.0);
    renombrar (*pista, "Cambio 6");
    esperar (5500);
    ver (! Autosave::pending (sesion)->file.loadFileAsString().contains ("Cambio 6"), "desactivada, no la hace");

    // Sin poder escribir: avisa una vez
    carpeta.deleteRecursively();
    carpeta.replaceWithText ("ocupado");
    ver (! copia.copyNow() && avisos == 1, "si no se puede escribir, avisa");
    renombrar (*pista, "Cambio 7");
    ver (! copia.copyNow() && avisos == 1, "pero una sola vez");
    carpeta.deleteFile();
    ver (copia.copyNow() && copia.isSafe() && Autosave::pending (sesion)->file.loadFileAsString().contains ("Cambio 7"), "en cuanto se puede, la hace, aunque no haya mas cambios");
    renombrar (*pista, "Cambio 8");
    ver (copia.copyNow(), "y sigue intentandolo");

    engine.getTemporaryFileManager().getTempDirectory().deleteRecursively();
    e.getTransport().stop (false, true);
    raiz.deleteRecursively();
    return fallos;
}
