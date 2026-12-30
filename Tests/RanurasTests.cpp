// «TxStudioEngineTests ranuras» (0.63): ranuras fijas de los inserts, moverlos y copiarlos, duplicar pistas, «Sin salida»,
// ocultar en una sola vista y convertir de mono a estereo.
#include "Tarjeta.h"
#include "engine/Automation.h"
#include "engine/Basics.h"
#include "engine/ClipFormat.h"
#include "engine/Exporter.h"
#include "engine/Folders.h"
#include "engine/Reference.h"
#include "engine/Sidechain.h"
#include "engine/Solo.h"
#include "engine/TrackTools.h"

using namespace txs;

int pruebasRanuras()
{
    te::Engine engine ("TxSound Studio Pruebas Ranuras", std::make_unique<UiPruebas>(), std::make_unique<MotorPruebas>());
    engine.getPluginManager().createBuiltInType<AutoMutePlugin>();
    Basics::install (engine.getPluginManager());
    Solo::install();
    const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("txstudio-ranuras-" + juce::Uuid().toString());
    dir.createDirectory();
    auto edit = te::createEmptyEdit (engine, dir.getChildFile ("Sesion.txstudio"));
    auto& e = *edit;
    auto& um = e.getUndoManager();
    for (auto t : te::getAudioTracks (e)) e.deleteTrack (t);
    e.getMasterVolumePlugin()->setVolumeDb (0.0f);
    auto nuevo = [&] { return e.getPluginCache().createNewPlugin (te::VolumeAndPanPlugin::xmlTypeName, {}); };
    auto filtro = [&] { return e.getPluginCache().createNewPlugin (te::LowPassPlugin::xmlTypeName, {}); };
    juce::ignoreUnused (nuevo);
    auto* a = TrackHelpers::addAudioTrack (e, true, "A");
    auto* b = TrackHelpers::addAudioTrack (e, false, "B");
    /** «0 1 . . 4»: que hay en cada ranura, por su frecuencia */
    auto dice = [] (te::PluginList& l)
    {
        juce::StringArray s;
        for (int i = 0; i < TrackHelpers::maxInserts; ++i)
        {
            auto* p = dynamic_cast<te::LowPassPlugin*> (TrackHelpers::insertAt (l, i));
            s.add (p != nullptr ? juce::String ((int) p->frequencyValue.get()) : juce::String ("."));
        }
        return s.joinIntoString (" ");
    };
    auto pon = [&] (te::AudioTrack& t, int ranura, float hz) { auto p = filtro(); dynamic_cast<te::LowPassPlugin&> (*p).frequency->setParameter (hz, juce::dontSendNotification); TrackHelpers::insertPluginAt (t.pluginList, p, ranura, false); return p; };
    auto igual = [&] (te::AudioTrack& t, const char* debe, const char* que) { const auto hay = dice (t.pluginList); ver (hay == debe, que, hay); };

    // --- Ranuras
    auto p1 = pon (*a, 1, 100), p4 = pon (*a, 4, 400);
    igual (*a, ". 100 . . 400", "ranuras: cualquiera, dejando huecos");
    ver (a->pluginList.indexOf (p4.get()) < a->pluginList.indexOf (a->getVolumePlugin()) && TrackHelpers::freeSlot (a->pluginList) == 0, "ranuras: siguen antes del fader, y la libre es el primer hueco");
    auto p2 = pon (*a, 2, 200);
    igual (*a, ". 100 200 . 400", "ranuras: en medio");
    auto p1b = pon (*a, 1, 150);
    igual (*a, ". 150 100 200 400", "ranuras: en una ocupada, empuja a los de abajo");
    um.beginNewTransaction();
    TrackHelpers::removeInsert (*p1);
    igual (*a, ". 150 . 200 400", "ranuras: al quitar uno, los demas no se mueven");
    um.undo();
    igual (*a, ". 150 100 200 400", "ranuras: y se deshace");
    TrackHelpers::removeInsert (*p1b);
    {
        // Una sesion antigua: sin ranura apuntada
        for (auto* p : TrackHelpers::getInserts (a->pluginList)) p->state.removeProperty ("txSlot", nullptr);
        igual (*a, "100 200 400 . .", "ranuras: los de una sesion antigua, seguidos");
        TrackHelpers::removeInsert (*p1);
        igual (*a, ". 200 400 . .", "ranuras: y al quitar uno ya no se mueven");
    }

    // --- Mover y copiar
    p2->state.setProperty ("txPrueba", 7, nullptr);
    auto param = dynamic_cast<te::LowPassPlugin&> (*p2).frequency;
    param->getCurve().addPoint (seg (1.0), 500.0f, 0.0f);
    param->getCurve().addPoint (seg (3.0), 900.0f, 0.0f);
    um.beginNewTransaction();
    ver (TrackTools::moveInsert (*p2, a->pluginList, 4, false, false).plugin == p2 && TrackHelpers::slotOf (*p2) == 4 && TrackHelpers::slotOf (*p4) == 2, "mover: a otra ranura", dice (a->pluginList));
    TrackTools::moveInsert (*p2, a->pluginList, 2, false, false);
    ver (TrackHelpers::slotOf (*p2) == 2 && TrackHelpers::slotOf (*p4) == 4, "mover: a una ocupada, se cambian el sitio", dice (a->pluginList));
    um.undo();
    ver (TrackHelpers::slotOf (*TrackHelpers::getInserts (a->pluginList)[0]) == 1, "mover: un deshacer", dice (a->pluginList));
    Automation::setLanes (*a, { Automation::key (*param) });
    um.beginNewTransaction();
    auto m = TrackTools::moveInsert (*p2, b->pluginList, 3, false, false);
    ver (m.plugin != nullptr && m.plugin->getOwnerTrack() == b && (int) m.plugin->state["txPrueba"] == 7 && TrackHelpers::slotOf (*m.plugin) == 3
          && dynamic_cast<te::LowPassPlugin&> (*m.plugin).frequency->getCurve().getNumPoints() == 2, "mover: a otra pista, con sus ajustes y su automatizacion");
    ver (Automation::lanes (*a).isEmpty() && Automation::lanes (*b).size() == 1, "mover: y su carril a la vista");
    um.undo();
    ver (TrackHelpers::getInserts (b->pluginList).isEmpty() && TrackHelpers::getInserts (a->pluginList).size() == 2, "mover: de pista, un deshacer");
    um.beginNewTransaction();
    auto* original = TrackHelpers::insertAt (a->pluginList, 1);
    auto c = TrackTools::moveInsert (*original, b->pluginList, 0, false, true);
    ver (c.plugin != nullptr && c.plugin.get() != original && c.plugin->itemID != original->itemID && TrackHelpers::getInserts (a->pluginList).size() == 2
          && dynamic_cast<te::LowPassPlugin&> (*c.plugin).frequency->getCurve().getNumPoints() == 2, "copiar: otro igual, y el original se queda");
    for (int i = 0; i < 4; ++i) pon (*b, 4, 1000);
    ver (TrackTools::moveInsert (*original, b->pluginList, 0, false, false).problem.isNotEmpty() && original->getOwnerTrack() == a, "mover: a una pista llena no, y no se pierde");
    um.undo();

    // --- La llave
    {
        auto ducker = Basics::create (e, BasicDucker::xmlTypeName);
        auto* mus = TrackHelpers::addAudioTrack (e, true, "Mus");
        TrackHelpers::insertPluginAt (mus->pluginList, ducker, 0, false);
        ver (Sidechain::setSource (*ducker, a), "llave: puesta");
        auto k = TrackTools::moveInsert (*ducker, b->pluginList, 1, false, true);
        ver (k.plugin != nullptr && Sidechain::source (*k.plugin) == a && k.problem.isEmpty(), "llave: la copia la conserva");
        auto j = TrackTools::moveInsert (*ducker, a->pluginList, 4, false, false);
        ver (j.plugin != nullptr && Sidechain::source (*j.plugin) == nullptr && j.problem.isNotEmpty(), "llave: en la pista que era su llave, se quita y lo dice");
        e.deleteTrack (mus);
        for (auto* t : { a, b }) TrackHelpers::removeInserts ({ t });
    }

    // --- Duplicar
    const auto onda = escribir (dir.getChildFile ("Audio/tono.wav"), 4.0, [] (double t) { return 0.25f * (float) std::sin (t * 2764.6); });
    a->insertWaveClip ("uno", onda, { { seg (0), seg (3) }, {} }, false);
    a->setColour (juce::Colours::orange);
    pon (*a, 3, 300);
    auto* eco = Routing::addFxTrack (e, "Eco");
    auto* grupo = Routing::addGroupTrack (e, "Grupo");
    Routing::addSend (*a, *eco);
    Routing::setOutput (*a, { Routing::Output::Type::group, grupo->itemID.toString(), {} });
    a->getVolumePlugin()->volParam->getCurve().addPoint (seg (1.0), 0.5f, 0.0f);
    a->setSolo (true);
    um.beginNewTransaction();
    auto* d = TrackTools::duplicate (*a, true);
    const auto todas = te::getAudioTracks (e);
    ver (d != nullptr && todas.indexOf (d) == todas.indexOf (a) + 1 && d->getName() == juce::String::fromUTF8 ("A (copia)"), "duplicar: justo detras, con su nombre");
    if (d != nullptr)
    {
        ver (d->getClips().size() == 1 && d->getClips()[0]->itemID != a->getClips()[0]->itemID && dice (d->pluginList) == ". . . 300 ." && d->getColour() == a->getColour() && TrackHelpers::isStereo (*d), "duplicar: clips, plugins y color");
        ver (Routing::getSends (*d).size() == 1 && Routing::sendDestination (*Routing::getSends (*d)[0]) == eco && d->getOutput().getDestinationTrack() == grupo && d->getVolumePlugin()->volParam->getCurve().getNumPoints() == 1,
             "duplicar: envios, salida y automatizacion");
        ver (! d->isSolo (false) && TrackHelpers::getAssignedInput (*d) == nullptr, "duplicar: sin solo ni entrada");
    }
    um.undo();
    ver (te::getAudioTracks (e).size() == todas.size() - 1, "duplicar: un deshacer");
    a->setSolo (false);
    d = TrackTools::duplicate (*a, false);
    ver (d != nullptr && d->getClips().isEmpty() && TrackHelpers::getInserts (d->pluginList).size() == 1, "duplicar: sin clips");
    if (d != nullptr) e.deleteTrack (d);
    auto* eco2 = TrackTools::duplicate (*eco, true);
    ver (eco2 != nullptr && Routing::fxBus (*eco2) >= 0 && Routing::fxBus (*eco2) != Routing::fxBus (*eco), "duplicar: una FX, con su propio bus");
    if (eco2 != nullptr) e.deleteTrack (eco2);
    ver (TrackTools::duplicate (*Folders::add (e, "Carpeta"), true) == nullptr, "duplicar: una carpeta, no");

    // --- Sin salida
    {
        for (auto* p : TrackHelpers::getInserts (a->pluginList)) p->removeFromParent();
        a->getVolumePlugin()->volParam->getCurve().clear();
        Routing::setOutput (*a, {});
        b->insertWaveClip ("dos", onda, { { seg (0), seg (1) }, {} }, false);
        const Solo::Watcher vigila (e);         // como con la sesion abierta: tambien al deshacer
        Routing::Output nada { Routing::Output::Type::none, {}, {} };
        const auto pico = [&] { return mezcla (e, dir.getChildFile ("m.wav"), 1.5, 2.5).getMagnitude (0, 40000); };
        const float antes = pico();
        um.beginNewTransaction();
        ver (Routing::setOutput (*a, nada) && Routing::currentOutput (*a).type == Routing::Output::Type::none, "sin salida: se elige");
        ver (antes > 0.1f && pico() == 0.0f, "sin salida: no suena, ni por sus envios", juce::String (antes, 3) + " " + juce::String (pico(), 5));
        a->setSolo (true);
        ver (pico() == 0.0f, "sin salida: tampoco en solo");
        a->setSolo (false);

        Exporter::Job j;
        j.folder = dir.getChildFile ("Entrega");
        j.mix = true;
        auto r = Exporter::run (e, j);
        ver (r.ok && r.files.size() == 1 && std::abs (Exporter::pieces (e, j)[0].end - 1.0) < 0.01, "sin salida: la mezcla no la lleva ni se alarga por ella", r.error);
        j.mix = false;
        j.tracks = { a->itemID };
        r = Exporter::run (e, j);
        ver (r.ok && r.files.size() == 1 && ! r.files[0].silent && r.files[0].truePeak > -20.0f, "sin salida: se exporta sola", r.error + " " + (r.files.empty() ? juce::String() : juce::String (r.files[0].truePeak, 1)));
        ver (! Exporter::stems (e).contains (a), "sin salida: no entra en los stems");
        um.undo();
        juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
        ver (Routing::currentOutput (*a).type == Routing::Output::Type::master && std::abs (pico() - antes) < 0.001f, "sin salida: se deshace y vuelve a sonar");
        ver (Routing::setOutput (*eco, nada) && Routing::isNoOutput (*eco), "sin salida: tambien una FX (stems que no van al master)");
        um.undo();
        Reference::set (*b, 0);
        auto* copia = TrackTools::duplicate (*b, true);
        ver (copia != nullptr && ! Reference::is (*copia) && Routing::isNoOutput (*copia), "duplicar: la de una referencia no se cuela en la mezcla");
        if (copia != nullptr) e.deleteTrack (copia);
        Reference::set (*b, -1);
    }

    // --- Ver en una sola vista
    {
        using V = Folders::View;
        Folders::setHidden (*a, V::mix, true);
        ver (! Folders::isHidden (*a) && Folders::isVisible (*a) && ! Folders::isVisible (*a, V::mix) && Folders::numHidden (e) == 0, "ocultar: solo en Mezcla");
        Folders::setHidden (*a, V::edit, true);
        ver (Folders::isHidden (*a) && (bool) a->state["txHidden"], "ocultar: en las dos, como lo guardaban las versiones anteriores");
        Folders::setHidden (*a, V::mix, false);
        ver (! Folders::isVisible (*a) && Folders::isVisible (*a, V::mix) && ! a->state.hasProperty ("txHidden"), "ocultar: solo en Edicion");
        Folders::setHidden (*a, false);
        ver (Folders::isVisible (*a) && Folders::isVisible (*a, V::mix), "ocultar: mostrarla del todo");
    }

    // --- Mono y estereo
    {
        auto* s = TrackHelpers::addAudioTrack (e, true, "Estereo");
        const auto seno = escribirSeno (dir.getChildFile ("Audio/seno.wav"));
        auto clip = s->insertWaveClip ("s", seno, { { seg (0), seg (1) }, {} }, false);
        um.beginNewTransaction();
        ver (TrackTools::convert (*s, false).wasOk() && ! TrackHelpers::isStereo (*s) && ClipFormat::channels (*clip) == 1, "formato: a mono, y sus clips tambien");
        ver (TrackTools::convert (*s, true).wasOk() && TrackHelpers::isStereo (*s) && ClipFormat::channels (*clip) == 2, "formato: de vuelta, el estereo de antes");
        TrackTools::convert (*s, false);
        um.undo();
        ver (TrackHelpers::isStereo (*s) && ClipFormat::channels (*clip) == 2, "formato: un deshacer");
        ver (TrackTools::convert (*eco, false).failed() && TrackTools::notFor (*s, false).isEmpty(), "formato: una FX, no");
    }

    // La sesion se destruye despues que las referencias a sus plugins
    dir.deleteRecursively();
    return fallos;
}
