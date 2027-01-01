// Pruebas de la interfaz de S2c: la ventana completa, fuera de la pantalla, con el raton simulado dentro del programa.
// «TxStudioUiTests [carpeta]»: ademas guarda capturas en esa carpeta.
#include "engine/QuietErrors.h"
#include "Tarjeta.h"
#include "engine/Normalize.h"
#include "engine/Automation.h"
#include "engine/ClipGain.h"
#include "engine/ClipFormat.h"
#include "engine/ClipOps.h"
#include "engine/Exporter.h"
#include "engine/Folders.h"
#include "engine/Grid.h"
#include "engine/Markers.h"
#include "engine/Sidechain.h"
#include "engine/Solo.h"
#include "engine/Takes.h"
#include "engine/Templates.h"
#include "engine/TrackHelpers.h"
#include "ui/ExportDialog.h"
#include "ui/MainComponent.h"
#include "ui/VoiceLevelPanel.h"
#include "ui/ClipRepairPanel.h"
#include "VozSintetica.h"
#include "Pila.h"
#include "Vigilante.h"
#include "ui/LevelMeter.h"
#include "ui/MarkerWindow.h"
#include "ui/MeterStyle.h"
#include "ui/PluginWindow.h"
#include "ui/ChannelEditor.h"
#include "ui/Spectrum.h"
#include "ui/PluginPicker.h"
#include "ui/WindowOwner.h"
#include "ui/PluginHosting.h"
#include "edu/KeyboardLayout.h"
#include "engine/PluginTypes.h"
#include "engine/Basics.h"
#include "ui/TrackList.h"
#include "ui/KeyMenu.h"
#include "ui/ShortcutEditor.h"
#include "ui/UiScale.h"
#include "ui/HelpBar.h"
#include "ui/InfoBar.h"
#include "ui/SyncKey.h"
#include "ui/VideoWindow.h"
#include "ui/VideoImport.h"
#include "ui/AafImportPanel.h"
#include "ui/TalkbackPanel.h"
#include "engine/VideoFile.h"
#include "engine/Clipboard.h"
#include "engine/PreRecord.h"
#include "ui/Dialogs.h"
#include "ui/AggregatePanel.h"

using namespace txs;

void crearDemo (const juce::File&);
int pruebasPlugins (const juce::File& capturas);       // PluginsTests.cpp (desactivar y buscar plugins)
int pruebasCambio();                                   // CambioTests.cpp (cambiar de proyecto en mal momento)
int pruebasRevision();                                // RevisionTests.cpp (0.65.1: lo que ha salido al revisar)
int pruebasCombina();                                 // RevisionTests.cpp (cosas que se usan juntas)
int pruebasNotas (const juce::File&);                  // NotasTests.cpp (0.66 y 0.67)
int pruebasMusicaVentana (const juce::File&);          // MusicaUiTests.cpp (0.71)
int pruebasSincroniza (const juce::File&);             // SincronizaTests.cpp (0.68)
int pruebasGrande (const juce::File&);                 // GrandeTests.cpp (60 pistas y 500 clips: tiempos)
int pruebasTextos (const juce::File& capturas);        // TextosTests.cpp (pista de textos, guion y transcripcion)
int pruebasEscucha (const juce::File& carpeta);
int pruebasReal (const juce::File& capturas);         // RealTests.cpp (0.71.1)
int pruebasSalidas();
int pruebasVersiones (const juce::File& capturas);    // VersionesTests.cpp (0.72)
int pruebasEntrega (const juce::File& capturas);
int pruebasRepaso (const juce::File&);
int pruebaLarga (double, const juce::File&);
int pruebasPantallas (const juce::File&);
int pruebasOrdenes (const juce::File&);
int medirOrdenes (const juce::File&);
int pruebasArchivos();
int medirEntrega (const juce::File& sesion, const juce::File& destino, const juce::File& plantilla);
int medirQueEs (const juce::File& sesion, const juce::File& guion);
int medirVersiones (const juce::File& sesion, const juce::File& guion, const juce::File& voz);
int pruebasZip (const juce::File& capturas);          // ZipTests.cpp (0.69)
int pruebasPiezas (const juce::File& capturas);       // PiezasTests.cpp (zip con guion, 0.62)
int pruebasTeclas();                                  // TeclasTests.cpp (barra espaciadora, formato al importar, tarjeta)
int pruebasMedios (const juce::File& capturas);        // MediosTests.cpp (navegador de medios)
int pruebasOffline (const juce::File& capturas);       // OfflineTests.cpp (procesado offline directo)
bool procesoDePlugins (const juce::String& orden);
int pruebasMaterial (const juce::File& capturas);      // MaterialTests.cpp (plantillas propias, carpeta o zip)
int pruebasGuia (const juce::File& capturas);          // GuiaTests.cpp (Asistente guiado)
int pruebasInstrumento (const juce::String& nombre, bool conFoco);     // InstrumentosTests.cpp
int pruebasPistas (const juce::File& capturas);        // PistasTests.cpp (0.44)
int pruebasConexion (const juce::File& capturas);      // ConexionTests.cpp (0.46)
int pruebasMemoria();                                   // MemoriaTests.cpp (0.58)
int pruebasNiveles (const juce::File&);
int pruebasReferencias (const juce::File&);
int pruebasManual (const juce::File&, const juce::File&);                  // ManualTests.cpp: los pasos de docs/MANUAL-STUDIO.md
int conexionDeVerdad (const juce::File& plugin);        // y con el plugin de verdad (0.57)
void ignorarRatonReal();                                // RatonReal.cpp

namespace
{
struct Raton
{
    juce::Component& c;
    juce::Time ahora = juce::Time::getCurrentTime();

    static void esperar (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }

    void evento (float x, float y, juce::ModifierKeys m)
    {
        juce::ModifierKeys::currentModifiers = m;      // JUCE toma las teclas de aqui, y Tracktion, si hay un boton pulsado (mientras, no parte el deshacer)
        ahora = juce::jmax (juce::Time::getCurrentTime(), ahora + juce::RelativeTime::milliseconds (10));
        c.getPeer()->handleMouseEvent (juce::MouseInputSource::InputSourceType::mouse, { x, y }, m,
                                       juce::MouseInputSource::defaultPressure, juce::MouseInputSource::defaultOrientation, ahora.toMilliseconds());
    }

    void mover (float x, float y, int mods = 0)     { evento (x, y, mods); esperar (30); }

    void arrastrar (float x1, float y1, float x2, float y2, int mods = 0)
    {
        ahora += juce::RelativeTime::seconds (1.0);     // que no cuente como doble clic
        mover (x1, y1, mods);
        evento (x1, y1, (mods & ~juce::ModifierKeys::ctrlModifier) | juce::ModifierKeys::leftButtonModifier);    // Ctrl, ya arrastrando
        for (int i = 1; i <= 5; ++i)
            mover (x1 + (x2 - x1) * (float) i / 5.0f, y1 + (y2 - y1) * (float) i / 5.0f, mods | juce::ModifierKeys::leftButtonModifier);
        evento (x2, y2, mods);
        esperar (120);
    }

    void clic (float x, float y, int mods = 0, int veces = 1)
    {
        ahora += juce::RelativeTime::seconds (1.0);
        mover (x, y, mods);
        while (--veces >= 0) { evento (x, y, mods | juce::ModifierKeys::leftButtonModifier); evento (x, y, mods); }
        esperar (120);
    }
};

bool cercano (double a, double b) { return std::abs (a - b) < 1.0e-6; }

template <typename T> T* buscar (juce::Component& c, std::function<bool (T&)> f = {})
{
    for (auto h : c.getChildren())
    {
        if (! h->isVisible()) continue;
        if (auto t = dynamic_cast<T*> (h)) if (! f || f (*t)) return t;
        if (auto t = buscar<T> (*h, f)) return t;
    }
    return nullptr;
}
}

int main (int argc, char** argv)
{
    txs::QuietErrors::apply (true);          // ninguna prueba se queda esperando un clic
    // Si algo se cierra de golpe, que se sepa donde
    std::setvbuf (stdout, nullptr, _IONBF, 0);
    juce::SystemStats::setApplicationCrashHandler ([] (void* ep)
    {
        std::printf ("FALLO  cierre inesperado en el hilo %s\n%s\n", juce::MessageManager::existsAndIsCurrentThread() ? "principal" : "secundario",
                     juce::SystemStats::getStackBacktrace().toRawUTF8());
        imprimirPila (ep);
        std::fflush (stdout);
        std::_Exit (3);
    });
   #if JUCE_WINDOWS
    // La memoria danada no pasa por el manejador de arriba: se ve aqui
    AddVectoredExceptionHandler (1, [] (EXCEPTION_POINTERS* ep) -> LONG
    {
        if (ep->ExceptionRecord->ExceptionCode == 0xC0000374)
        {
            std::printf ("FALLO  memoria danada, en el hilo %s\n", juce::MessageManager::existsAndIsCurrentThread() ? "principal" : "secundario");
            imprimirPila (ep);
            std::fflush (stdout);
            std::_Exit (4);
        }
        return EXCEPTION_CONTINUE_SEARCH;
    });
   #endif
    juce::ScopedJuceInitialiser_GUI init;
    ignorarRatonReal();
    if (argc > 1 && procesoDePlugins (juce::String::fromUTF8 (argv[1])))
        return 0;
    const Vigilante vigilante (argc > 1 && (juce::String (argv[1]) == "repaso" || juce::String (argv[1]) == "pantallas") ? 900 : 300);
    if (argc > 1 && juce::String (argv[1]) == "vigilante")
        return pruebasVigilante (argc > 2);
    if (argc > 2 && juce::String (argv[1]) == "instrumento")
        return pruebasInstrumento (juce::String::fromUTF8 (argv[2]), argc > 3);
    if (argc > 1 && juce::String (argv[1]) == "pistas")
        return pruebasPistas (argc > 2 ? juce::File (juce::String::fromUTF8 (argv[2])) : juce::File());

    if (argc > 1 && juce::String (argv[1]) == "textos")
        return pruebasTextos (argc > 2 ? juce::File (juce::String::fromUTF8 (argv[2])) : juce::File());

    if (argc > 1 && juce::String (argv[1]) == "cambio")
        return pruebasCambio();

    if (argc > 1 && juce::String (argv[1]) == "revision")
        return pruebasRevision();

    if (argc > 1 && juce::String (argv[1]) == "combina")
        return pruebasCombina();

    if (argc > 1 && juce::String (argv[1]) == "grande")
        return pruebasGrande (argc > 2 ? juce::File (juce::String::fromUTF8 (argv[2])) : juce::File());

    if (argc > 1 && juce::String (argv[1]) == "notas")
        return pruebasNotas (argc > 2 ? juce::File (juce::String::fromUTF8 (argv[2])) : juce::File());

    if (argc > 1 && juce::String (argv[1]) == "sincroniza")
        return pruebasSincroniza (argc > 2 ? juce::File (juce::String::fromUTF8 (argv[2])) : juce::File());

    if (argc > 1 && juce::String (argv[1]) == "musica")
        return pruebasMusicaVentana (argc > 2 ? juce::File (juce::String::fromUTF8 (argv[2])) : juce::File());

    if (argc > 1 && juce::String (argv[1]) == "teclas")
        return pruebasTeclas();

    if (argc > 1 && juce::String (argv[1]) == "medios")
        return pruebasMedios (argc > 2 ? juce::File (juce::String::fromUTF8 (argv[2])) : juce::File());

    if (argc > 1 && juce::String (argv[1]) == "offline")
        return pruebasOffline (argc > 2 ? juce::File (juce::String::fromUTF8 (argv[2])) : juce::File());

    if (argc > 1 && juce::String (argv[1]) == "plugins")
        return pruebasPlugins (argc > 2 ? juce::File (juce::String::fromUTF8 (argv[2])) : juce::File());

    if (argc > 1 && juce::String (argv[1]) == "material")
        return pruebasMaterial (argc > 2 ? juce::File (juce::String::fromUTF8 (argv[2])) : juce::File());

    if (argc > 2 && juce::String (argv[1]) == "escucha")
        return pruebasEscucha (juce::File (juce::String::fromUTF8 (argv[2])));
    if (argc > 1 && juce::String (argv[1]) == "real")
        return pruebasReal (argc > 2 ? juce::File (juce::String::fromUTF8 (argv[2])) : juce::File());
    if (argc > 1 && juce::String (argv[1]) == "versiones")
        return pruebasVersiones (argc > 2 ? juce::File (juce::String::fromUTF8 (argv[2])) : juce::File());
    if (argc > 1 && juce::String (argv[1]) == "repaso")
        return pruebasRepaso (argc > 2 ? juce::File (juce::String::fromUTF8 (argv[2])) : juce::File());
    if (argc > 2 && juce::String (argv[1]) == "medirordenes")
        return medirOrdenes (juce::File (juce::String::fromUTF8 (argv[2])));
    if (argc > 1 && juce::String (argv[1]) == "ordenes")
        return pruebasOrdenes (argc > 2 ? juce::File (juce::String::fromUTF8 (argv[2])) : juce::File());
    if (argc > 1 && juce::String (argv[1]) == "archivos")
        return pruebasArchivos();
    if (argc > 1 && juce::String (argv[1]) == "pantallas")
        return pruebasPantallas (argc > 2 ? juce::File (juce::String::fromUTF8 (argv[2])) : juce::File());
    if (argc > 3 && juce::String (argv[1]) == "larga")
        return pruebaLarga (juce::String (argv[2]).getDoubleValue(), juce::File (juce::String::fromUTF8 (argv[3])));
    if (argc > 1 && juce::String (argv[1]) == "entrega")
        return pruebasEntrega (argc > 2 ? juce::File (juce::String::fromUTF8 (argv[2])) : juce::File());
    if (argc > 4 && juce::String (argv[1]) == "medirentrega")
        return medirEntrega (juce::File (juce::String::fromUTF8 (argv[2])), juce::File (juce::String::fromUTF8 (argv[3])), juce::File (juce::String::fromUTF8 (argv[4])));
    if (argc > 3 && juce::String (argv[1]) == "medirquees")
        return medirQueEs (juce::File (juce::String::fromUTF8 (argv[2])), juce::File (juce::String::fromUTF8 (argv[3])));
    if (argc > 3 && juce::String (argv[1]) == "medirversiones")
        return medirVersiones (juce::File (juce::String::fromUTF8 (argv[2])), juce::File (juce::String::fromUTF8 (argv[3])), argc > 4 ? juce::File (juce::String::fromUTF8 (argv[4])) : juce::File());
    if (argc > 1 && juce::String (argv[1]) == "salidas")
        return pruebasSalidas();
    if (argc > 1 && juce::String (argv[1]) == "zip")
        return pruebasZip (argc > 2 ? juce::File (juce::String::fromUTF8 (argv[2])) : juce::File());

    if (argc > 1 && juce::String (argv[1]) == "piezas")
        return pruebasPiezas (argc > 2 ? juce::File (juce::String::fromUTF8 (argv[2])) : juce::File());

    if (argc > 1 && juce::String (argv[1]) == "conexion")
        return pruebasConexion (argc > 2 ? juce::File (juce::String::fromUTF8 (argv[2])) : juce::File());
    if (argc > 1 && juce::String (argv[1]) == "memoria")
        return pruebasMemoria();
    if (argc > 1 && juce::String (argv[1]) == "referencias")
        return pruebasReferencias (argc > 2 ? juce::File (juce::String::fromUTF8 (argv[2])) : juce::File());
    if (argc > 1 && juce::String (argv[1]) == "niveles")
        return pruebasNiveles (argc > 2 ? juce::File (juce::String::fromUTF8 (argv[2])) : juce::File());
    if (argc > 1 && juce::String (argv[1]) == "manual")
        return pruebasManual (argc > 2 ? juce::File (juce::String::fromUTF8 (argv[2])) : juce::File(), argc > 3 ? juce::File (juce::String::fromUTF8 (argv[3])) : juce::File());
    if (argc > 2 && juce::String (argv[1]) == "conexionreal")
        return conexionDeVerdad (juce::File (juce::String::fromUTF8 (argv[2])));
    if (argc > 1 && juce::String (argv[1]) == "guia")
        return pruebasGuia (argc > 2 ? juce::File (juce::String::fromUTF8 (argv[2])) : juce::File());
    const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("txstudio-pruebas-interfaz-" + juce::Uuid().toString());
    crearDemo (dir);
    const juce::File capturas (argc > 1 ? juce::File (juce::String::fromUTF8 (argv[1])) : juce::File());
    {
        {
            // Sin tarjeta real: si otro programa la tiene cogida, Windows puede no contestar nunca al abrirla
            te::PropertyStorage ajustes ("TxSound Studio Pruebas Interfaz");
            ajustes.getPropertiesFile().clear();      // sin restos de una pasada que se cortara a medias
            juce::XmlElement x ("DEVICESETUP");
            x.setAttribute ("deviceType", "Windows Audio");
            x.setAttribute ("audioOutputDeviceName", "");
            x.setAttribute ("audioInputDeviceName", "");
            ajustes.setXmlProperty (te::SettingID::audio_device_setup, x);
            ajustes.getPropertiesFile().setValue ("txOpenSession", dir.getChildFile ("Demo S2c.txstudio").getFullPathName());    // como tras un cierre inesperado
            ajustes.flushSettingsToDisk();
        }
        StudioEngine studio ("TxSound Studio Pruebas Interfaz");
        ver (studio.takeLeftOpen() == dir.getChildFile ("Demo S2c.txstudio") && studio.takeLeftOpen() == juce::File(), "al arrancar sabe que sesion se quedo abierta, y lo dice una vez");
        juce::ApplicationCommandManager commands;
        MainComponent main (studio, commands);
        // Cada proceso en su sitio: Windows no entrega el raton a una ventana tapada por otra
        main.setBounds (-6000 - 1500 * (int) (juce::Time::getHighResolutionTicks() / 1000 % 16), 0, 1400, 860);
        main.addToDesktop (juce::ComponentPeer::windowIsTemporary | juce::ComponentPeer::windowIgnoresKeyPresses);
        main.setVisible (true);
        studio.openSession (dir.getChildFile ("Demo S2c.txstudio"));
        Raton r { main };
        r.esperar (1500);

        auto foto = [&] (const char* nombre)
        {
            if (capturas == juce::File()) return;
            auto f = capturas.getChildFile (nombre);
            f.deleteFile();
            juce::FileOutputStream o (f);
            juce::PNGImageFormat().writeImageToStream (main.createComponentSnapshot (main.getLocalBounds()), o);
        };

        auto& e = *studio.getEdit();
        auto pista = [&] (const char* n) { for (auto t : te::getAudioTracks (e)) if (t->getName() == juce::String::fromUTF8 (n)) return t; return (te::AudioTrack*) nullptr; };
        auto inicio = [&] (const te::Clip::Ptr& c) { return c->getPosition().getStart().inSeconds(); };
        auto loc = pista ("Locutor"), inv = pista ("Invitada"), mus = pista ("Música"), dia = pista ("Diálogos");
        te::Clip::Ptr cl = loc->getClips().getFirst(), ci = inv->getClips().getFirst(), cm = mus->getClips().getFirst();
        auto tool = buscar<EditToolbar> (main);
        ver (tool != nullptr && loc && inv && mus && dia, "la sesion se abre con su barra de edicion");

        // --- Ayuda: todo lo que se puede tocar la tiene, existe y cabe
        HelpCatalog catalogo;
        const auto ids = catalogo.ids();
        auto sinAyuda = [&] (juce::Component& raiz)
        {
            juce::StringArray faltan;
            std::function<void (juce::Component&)> mirar = [&] (juce::Component& c)
            {
                if (! c.isVisible()) return;
                const auto id = HelpCatalog::findTag (&c);
                const bool seToca = dynamic_cast<juce::Button*> (&c) || dynamic_cast<juce::ComboBox*> (&c) || dynamic_cast<juce::Slider*> (&c) || dynamic_cast<juce::TextEditor*> (&c);
                if (id.isNotEmpty() ? ! ids.contains (id) : seToca)
                    faltan.addIfNotAlreadyThere (id + " " + c.getName() + " " + juce::String (typeid (c).name()));
                for (auto h : c.getChildren()) mirar (*h);
            };
            mirar (raiz);
            return faltan;
        };
        {
            juce::StringArray largos, raros;
            for (auto& id : ids)
            {
                const auto a = catalogo.get (id);
                float usada = 0.0f;
                const auto l = HelpBar::fit (a, 15.0f, 1300, HelpBar::preferredHeight() - 10, usada);
                float usada2 = 0.0f;
                const auto l2 = HelpBar::fit (a, 15.0f, 900, HelpBar::preferredHeight() - 10, usada2);
                if (usada < 13.0f || l2.getHeight() > (float) HelpBar::preferredHeight() - 9.0f)
                    largos.add (id + " " + juce::String (usada, 0) + "/" + juce::String (usada2, 0));
                const auto todo = a.title + a.text + a.proTools + a.nuendo;
                if (a.title.isEmpty() || a.text.isEmpty() || a.proTools.isEmpty() || a.nuendo.isEmpty() || todo.contains ("  ") || todo.contains (" .") || todo.contains (" ,") || ! a.text.trimEnd().endsWithChar ('.'))
                    raros.add (id);
            }
            ver (ids.size() > 75 && raros.isEmpty(), "ayuda: textos completos y bien escritos", juce::String (ids.size()) + " " + raros.joinIntoString (", "));
            ver (largos.isEmpty(), "ayuda: los textos caben en la barra", largos.joinIntoString (", "));
            const auto f = sinAyuda (main);
            ver (f.isEmpty(), "ayuda: toda la ventana de edicion", f.joinIntoString ("; "));
        }

        // Coordenadas de la vista: x = cabecera + segundos * 40; las filas, a partir de la regla
        const float filas = (float) main.getLocalPoint (tool, juce::Point<int> (0, tool->getHeight() + EditView::rulerHeight)).y;
        auto x = [] (double s) { return (float) EditView::headerWidth + (float) s * 40.0f; };
        auto fila = [&] (int n) { const float alto[] { 0, 86, 172, 372, 458 }; return filas + alto[n]; };
        foto ("1-edicion.png");

        // La ayuda cambia segun donde este el raton
        {
            auto ayudaEn = [&] (float px, float py)
            {
                r.mover (px, py);
                return HelpCatalog::findTag (main.getComponentAt (juce::Point<float> (px, py)));
            };
            const auto enClip = ayudaEn (x (3), fila (1) + 10), vacio = ayudaEn (x (28), fila (1) + 40);
            ver (enClip == "edit.clip" && vacio == "edit.lane", "ayuda: sobre un clip explica el clip; en vacio, la linea de tiempo", enClip + " / " + vacio);
        }

        // Mover clip con rejilla de frames, y sin ella
        r.arrastrar (x (3), fila (1) + 10, x (3) + 47, fila (1) + 10);
        const double fr = inicio (cl) * 25.0;
        ver (std::abs (inicio (cl) - 2.175) < 0.05 && std::abs (fr - std::round (fr)) < 0.001, "arrastrar un clip: cae en un frame", juce::String (inicio (cl)));
        e.getUndoManager().undo();
        ver (std::abs (inicio (cl) - 1.0) < 1.0e-6, "un solo deshacer lo devuelve a su sitio");
        r.arrastrar (x (3), fila (1) + 10, x (3) + 47, fila (1) + 10, juce::ModifierKeys::ctrlModifier);
        ver (std::abs (inicio (cl) - 2.175) < 0.002, "pulsar Ctrl ya arrastrando ignora la rejilla", juce::String (inicio (cl)));
        e.getUndoManager().undo();

        // Tirar del borde izquierdo: hasta el principio del archivo, y si se grabo aqui, mas alla (lo que sono antes)
        if (auto w = dynamic_cast<te::WaveAudioClip*> (cl.get()))
        {
            const float y = fila (1) + 58;
            const auto archivo = w->state[te::IDs::source].toString();
            r.arrastrar (x (1) + 3, y, x (0.5) + 3, y);
            ver (std::abs (inicio (cl) - 1.0) < 1.0e-6, "borde izquierdo: sin nada antes, no pasa del principio", juce::String (inicio (cl)));
            e.getUndoManager().beginNewTransaction();
            std::unique_ptr<juce::AudioFormatReader> lee (te::AudioFileUtils::createReaderFor (e.engine, w->getAudioFile().getFile()));
            juce::AudioBuffer<float> antes ((int) lee->numChannels, (int) (0.7 * lee->sampleRate));
            for (int c = 0; c < antes.getNumChannels(); ++c)
                for (int i = 0; i < antes.getNumSamples(); ++i)
                    antes.setSample (c, i, 0.3f * std::sin ((float) i * 0.05f));
            ver (PreRecord::keep (*w, antes, 0, lee->sampleRate) && std::abs (PreRecord::seconds (*w) - 0.7) < 0.001, "borde izquierdo: hay 0,7 s de antes de grabar");
            const double fin = cl->getPosition().getEnd().inSeconds();
            r.arrastrar (x (1) + 3, y, x (0.5) + 3, y);
            ver (std::abs (inicio (cl) - 0.5) < 0.05 && std::abs (cl->getPosition().getEnd().inSeconds() - fin) < 1.0e-6 && std::abs (cl->getPosition().getOffset().inSeconds() - (inicio (cl) - 0.3)) < 0.001,
                 "borde izquierdo: tirando aparece lo que sono antes", juce::String (inicio (cl)) + " " + juce::String (cl->getPosition().getOffset().inSeconds()));
            r.esperar (400);
            foto ("1b-antes-de-grabar.png");
            r.arrastrar (x (inicio (cl)) + 3, y, x (0.1) + 3, y);
            ver (std::abs (inicio (cl) - 0.3) < 0.001, "borde izquierdo: y ahi se acaba", juce::String (inicio (cl)));
            e.getUndoManager().undo();
            e.getUndoManager().undo();
            ver (std::abs (inicio (cl) - 1.0) < 1.0e-6 && w->state[te::IDs::source].toString() == archivo && PreRecord::seconds (*w) > 0.6, "borde izquierdo: deshacer lo deja como estaba", juce::String (inicio (cl)));
            e.getUndoManager().undo();
        }

        // Varios a la vez
        studio.getSelectionManager().selectOnly (cl.get());
        studio.getSelectionManager().addToSelection (ci.get());
        r.arrastrar (x (3), fila (1) + 10, x (5), fila (1) + 10);
        ver (std::abs (inicio (cl) - 3.0) < 1.0e-6 && std::abs (inicio (ci) - 4.0) < 1.0e-6, "arrastrar uno de los seleccionados los mueve todos");
        commands.invokeDirectly (Cmd::nudgeLeft, false);
        ver (std::abs (inicio (cl) - 2.96) < 1.0e-6 && std::abs (inicio (ci) - 3.96) < 1.0e-6, "desplazar un frame");
        commands.invokeDirectly (Cmd::clipToStart, false);
        ver (std::abs (inicio (cl)) < 1.0e-6 && std::abs (inicio (ci) - 1.0) < 1.0e-6, "mover al inicio, en bloque");
        for (int i = 0; i < 3; ++i) e.getUndoManager().undo();
        ver (std::abs (inicio (cl) - 1.0) < 1.0e-6 && std::abs (inicio (ci) - 2.0) < 1.0e-6, "tres deshacer: todo en su sitio");
        r.clic (x (3), fila (1) + 10);
        ver (studio.getSelectionManager().getNumObjectsSelected() == 1, "un clic sin arrastrar deja seleccionado solo ese");

        // Linea de ganancia
        auto boton = buscar<juce::TextButton> (main, [] (juce::TextButton& b) { return b.getButtonText() == "Ganancia de clip"; });
        auto centro = main.getLocalPoint (boton, boton->getLocalBounds().getCentre()).toFloat();
        r.clic (centro.x, centro.y);
        ver (boton->getToggleState(), "el boton Ganancia de clip la activa");
        const auto antes = ClipGain::ranges (*cl);
        float px = 0;
        for (float t = 6.0f; t < 9.5f && px == 0; t += 0.05f)      // una silaba sin tocar todavia
        {
            r.mover (x (t), fila (1) + 45);
            if (t < 6.02f) r.esperar (1200);
            r.arrastrar (x (t), fila (1) + 45, x (t), fila (1) + 15);
            if (ClipGain::ranges (*cl).size() > antes.size()) px = x (t);
        }
        auto g = ClipGain::ranges (*cl);
        ver (px > 0 && g.size() == antes.size() + 1 && std::abs (g.back().db - 6.0f) < 0.3f, "arrastrar una palabra 30 px arriba: +6 dB", g.empty() ? "" : juce::String (g.back().db));
        ver (px > 0 && g.back().end - g.back().start > 0.1 && g.back().end - g.back().start < 3.0, "el tramo es una palabra, no todo el clip", juce::String (g.back().end - g.back().start));
        ver (std::abs (inicio (cl) - 1.0) < 1.0e-6, "la linea de ganancia no mueve el clip");
        r.mover (px, fila (1) + 45);
        foto ("2-ganancia.png");
        r.clic (px, fila (1) + 45, 0, 2);
        ver (ClipGain::ranges (*cl).size() == antes.size(), "doble clic la vuelve a 0 dB");
        r.arrastrar (x (2), fila (1) + 45, x (4), fila (1) + 45, juce::ModifierKeys::altModifier);
        r.arrastrar (x (3), fila (1) + 45, x (3), fila (1) + 65);
        g = ClipGain::ranges (*cl);
        ver (std::any_of (g.begin(), g.end(), [] (auto& t) { return std::abs (t.start - 1.0) < 0.05 && std::abs (t.end - 3.0) < 0.05; }), "Alt + arrastrar: tramo a mano");
        r.clic (centro.x, centro.y);

        // Tomas
        r.clic (x (5), fila (2) + 86 + 38 * 2 + 15);
        ver (Takes::current (*ci) == 2, "clic en el carril: suena la toma 3");

        // Solo
        auto solo = [&] (int n, int mods) { const float sx = n == 3 ? 82.0f : 91.0f; r.clic (sx, fila (n) + 59, mods); };
        solo (1, 0);
        solo (3, juce::ModifierKeys::shiftModifier);
        ver (loc->isSolo (false) && mus->isSolo (false), "Mayus + clic: los solos se suman");
        solo (2, 0);
        ver (! loc->isSolo (false) && ! mus->isSolo (false) && inv->isSolo (false), "clic: solo esa pista");
        foto ("3-tomas-solo.png");
        solo (3, juce::ModifierKeys::altModifier);
        ver (Solo::isSafe (*mus) && ! mus->isSolo (false), "Alt + clic: solo safe");
        solo (3, juce::ModifierKeys::ctrlModifier);
        ver (! Solo::isSafe (*mus), "Ctrl + clic: quita el solo safe");
        commands.invokeDirectly (Cmd::clearSolos, false);
        ver (Solo::count (e) == 0, "quitar todos los solos");

        // Carpetas y orden: Musica a la carpeta, y otra vez fuera arrastrandola al final
        r.arrastrar (150, fila (3) + 15, 150, fila (0) + 43);
        r.esperar (200);
        ver (Folders::parentOf (*mus) == dia, "soltar una cabecera sobre la carpeta la mete dentro");
        foto ("4-carpeta.png");
        e.getUndoManager().undo();
        r.esperar (200);
        ver (Folders::parentOf (*mus) == nullptr, "deshacer la saca");
        r.arrastrar (150, fila (3) + 15, 150, fila (0) + 5);
        r.esperar (200);
        ver (te::getAudioTracks (e).getFirst() == mus && Folders::parentOf (*mus) == nullptr, "arrastrar arriba del todo: primera pista");
        e.getUndoManager().undo();
        r.esperar (200);
        r.clic (24, fila (0) + 18);
        ver (Folders::isCollapsed (*dia) && Folders::visibleTracks (e).size() == 3, "el triangulo pliega la carpeta");
        foto ("5-plegada.png");
        r.clic (24, fila (0) + 18);
        ver (! Folders::isCollapsed (*dia), "y la despliega");

        // --- Varias pistas a la vez (0.24)
        {
            auto vista = buscar<EditView> (main);
            auto cab = [&] (int n, int mods = 0) { r.clic (150, fila (n) + 15, mods); };
            auto elegidas = [&] { juce::StringArray s; for (auto t : vista->getSelectedTracks()) s.add (t->getName()); return s.joinIntoString (", "); };
            auto nombres = [&] { juce::StringArray s; for (auto t : te::getAudioTracks (e)) s.add (t->getName()); return s.joinIntoString (", "); };
            cab (1);
            cab (3, juce::ModifierKeys::ctrlModifier);
            ver (vista->getSelectedTracks().size() == 2 && vista->isTrackSelected (*loc) && vista->isTrackSelected (*mus) && vista->getSelectedTrack() == mus, "Ctrl + clic en una cabecera la suma", elegidas());
            foto ("44-varias-pistas.png");
            r.clic (119, fila (1) + 59);
            ver (loc->isMuted (false) && mus->isMuted (false) && ! inv->isMuted (false), "M en una de las elegidas: todas");
            r.clic (119, fila (1) + 59, juce::ModifierKeys::altModifier);
            ver (! loc->isMuted (false) && mus->isMuted (false), "Alt + clic en M: solo esa");
            r.clic (119, fila (1) + 59);
            r.clic (119, fila (1) + 59);
            ver (! loc->isMuted (false) && ! mus->isMuted (false), "y otra vez: ninguna callada");
            r.clic (91, fila (1) + 59);
            ver (loc->isSolo (false) && mus->isSolo (false) && ! inv->isSolo (false), "S en una de las elegidas: solo las elegidas");
            r.clic (91, fila (1) + 59);
            ver (Solo::count (e) == 0, "y otra vez: ningun solo");

            const int alto = EditView::trackH (*loc);
            r.arrastrar (150, fila (1) + (float) alto - 3, 150, fila (1) + (float) alto + 37);
            ver (EditView::trackH (*loc) == alto + 40 && EditView::trackH (*mus) == alto + 40 && EditView::trackH (*inv) == alto, "arrastrar el borde: la altura de las elegidas",
                 juce::String (EditView::trackH (*loc)) + " " + juce::String (EditView::trackH (*mus)) + " " + juce::String (EditView::trackH (*inv)));
            ver (vista->getSelectedTracks().size() == 2, "y siguen elegidas", elegidas());
            for (auto t : { loc, mus }) EditView::setTrackH (*t, alto);
            vista->rebuildIfNeeded();
            r.esperar (100);

            const auto orden = nombres();
            r.arrastrar (150, fila (3) + 15, 150, fila (0) + 5);
            r.esperar (250);
            auto ts = te::getAudioTracks (e);
            ver (ts[0] == loc && ts[1] == mus && Folders::parentOf (*loc) == nullptr && vista->getSelectedTracks().size() == 2, "arrastrar una: van todas, juntas y en su orden", nombres());
            e.getUndoManager().undo();
            r.esperar (250);
            ver (nombres() == orden && Folders::parentOf (*loc) == dia, "un solo deshacer las devuelve", nombres());

            cab (1);
            ver (vista->getSelectedTracks().size() == 1 && vista->getSelectedTrack() == loc, "clic sin arrastrar: solo esa", elegidas());
            cab (3, juce::ModifierKeys::shiftModifier);
            ver (vista->getSelectedTracks().size() == 3 && vista->getSelectedTrack() == loc, "Mayus + clic: todas hasta esa", elegidas());
            cab (2, juce::ModifierKeys::shiftModifier);
            ver (vista->getSelectedTracks().size() == 2, "y otra vez, desde la misma", elegidas());
            cab (2, juce::ModifierKeys::ctrlModifier);
            ver (vista->getSelectedTracks().size() == 1 && vista->isTrackSelected (*loc), "Ctrl + clic en una elegida la quita", elegidas());

            const int antes = te::getAudioTracks (e).size();
            for (auto n : { "Sobra 1", "Sobra 2" }) TrackHelpers::addAudioTrack (e, false, n);
            vista->rebuildIfNeeded();
            ts = te::getAudioTracks (e);
            vista->selectTrack (ts[antes]);
            vista->toggleTrackSelection (*ts[antes + 1]);
            commands.invokeDirectly (Cmd::deleteTrack, false);
            r.esperar (200);
            ver (te::getAudioTracks (e).size() == antes, "eliminar: todas las elegidas", nombres());
            e.getUndoManager().undo();
            r.esperar (200);
            ver (te::getAudioTracks (e).size() == antes + 2, "un solo deshacer las recupera", nombres());
            ts = te::getAudioTracks (e);
            for (int i = ts.size(); --i >= antes;) e.deleteTrack (ts[i]);
            e.getUndoManager().clearUndoHistory();
            vista->rebuildIfNeeded();
            vista->selectTrack (loc);
            r.esperar (200);
        }

        // --- Clips a otra pista en sincronia (0.25)
        {
            auto clip = [&] { return te::Clip::Ptr (loc->getClips().getFirst()); };
            const auto id = clip()->itemID;
            const double sitio = inicio (clip());
            const float px = x (sitio + 1.0), y = fila (1) + 10;
            auto enInvitada = [&] { for (auto c : inv->getClips()) if (c->itemID == id) return te::Clip::Ptr (c); return te::Clip::Ptr(); };
            auto deshacer = [&] { e.getUndoManager().undo(); r.esperar (200); };
            auto caso = [&] (const char* que, int mods, bool quieto)
            {
                r.arrastrar (px, y, px + 60.0f, fila (2) + 10, mods);
                auto c = enInvitada();
                ver (c != nullptr && (std::abs (inicio (c) - sitio) < 1.0e-9) == quieto, que, c != nullptr ? juce::String (inicio (c), 4) : juce::String ("no ha cambiado de pista"));
                deshacer();
                ver (enInvitada() == nullptr && clip() != nullptr && std::abs (inicio (clip()) - sitio) < 1.0e-9, "  y deshacer lo devuelve");
            };
            r.clic (px, y);
            caso ("arrastrar en diagonal: cambia de pista y de sitio", 0, false);
            SyncKey::fakeWindowsKey = true;
            caso ("con la tecla Windows: solo cambia de pista", 0, true);
            SyncKey::fakeWindowsKey = false;
            ver (! SyncKey::usesCtrl(), "perfil de Pro Tools: Ctrl sigue siendo para saltarse la rejilla");
            Shortcuts::applyProfile (commands, "cubase");
            ver (SyncKey::usesCtrl(), "perfil de Nuendo: Ctrl es la tecla de sincronia");
            caso ("perfil de Nuendo, Ctrl: solo cambia de pista", juce::ModifierKeys::ctrlModifier, true);

            // Ctrl desde antes de pulsar, como en Nuendo
            auto& sel = studio.getSelectionManager();
            sel.deselectAll();
            r.ahora += juce::RelativeTime::seconds (1.0);
            const int ctrl = juce::ModifierKeys::ctrlModifier, boton = ctrl | juce::ModifierKeys::leftButtonModifier;
            r.mover (px, y, ctrl);
            r.evento (px, y, boton);
            for (int i = 1; i <= 5; ++i) r.mover (px + 12.0f * (float) i, y + (fila (2) - fila (1)) * (float) i / 5.0f, boton);
            foto ("45-en-sincronia.png");
            r.evento (px + 60.0f, y + fila (2) - fila (1), ctrl);
            r.esperar (150);
            ver (enInvitada() != nullptr && std::abs (inicio (enInvitada()) - sitio) < 1.0e-9, "y con Ctrl pulsado desde el principio");
            deshacer();
            sel.deselectAll();
            r.clic (px, y, ctrl);
            ver (sel.isSelected (clip().get()), "Ctrl + clic sin arrastrar lo suma a la seleccion");
            r.clic (px, y, ctrl);
            ver (! sel.isSelected (clip().get()), "y otra vez lo quita");
            Shortcuts::applyProfile (commands, "protools");
            cl = loc->getClips().getFirst();
            ci = inv->getClips().getFirst();

            // Equipo cargado: el temporizador que cierra el paso de deshacer salta entre mover el clip y ordenar la pista
            {
                te::Clip::Ptr c (loc->getClips().getFirst());
                const double antes = inicio (c.get());
                c->setName (c->getName() + " ");
                r.esperar (30);
                juce::Thread::sleep (700);
                e.getUndoManager().beginNewTransaction ("Mover");
                c->setStart (te::TimePosition::fromSeconds (juce::jmax (0.0, inicio (inv->getClips().getFirst()) - 0.5)), false, true);     // delante del que ya esta: hay que ordenar
                c->moveTo (*inv);
                r.esperar (150);
                ver (e.getUndoManager().getUndoDescription() == "Mover", "mover un clip con el equipo cargado: ordenar la pista no deja otro paso", e.getUndoManager().getUndoDescription());
                e.getUndoManager().undo();
                r.esperar (100);
                ver (loc->getClips().size() == 1 && inv->getClips().size() == 1 && std::abs (inicio (loc->getClips().getFirst()) - antes) < 1.0e-9, "y un solo deshacer lo devuelve");
                while (loc->getClips().size() != 1 && e.getUndoManager().undo()) {}
                e.getUndoManager().undo();
                r.esperar (100);
                cl = loc->getClips().getFirst();
                ci = inv->getClips().getFirst();
            }
        }

        // --- Copiar, cortar, pegar y recortar al cursor (0.36)
        {
            auto vista = buscar<EditView> (main);
            auto& sel = studio.getSelectionManager();
            auto& tr = e.getTransport();
            auto orden = [&] (juce::CommandID c) { commands.invokeDirectly (c, false); r.esperar (150); };
            auto cursor = [&] { return tr.getPosition().inSeconds(); };
            auto poner = [&] (double t) { tr.setPosition (te::TimePosition::fromSeconds (t)); r.esperar (30); };
            auto deshacer = [&] { e.getUndoManager().undo(); r.esperar (200); };
            auto primero = [&] { return te::Clip::Ptr (loc->getClips().getFirst()); };
            const double ini = inicio (primero()), fin = primero()->getPosition().getEnd().inSeconds();
            const int cuantos = loc->getClips().size();
            auto activa = [&] (juce::CommandID c) { juce::ApplicationCommandInfo i (c); main.getCommandInfo (c, i); return (i.flags & juce::ApplicationCommandInfo::isDisabled) == 0; };

            Clipboard::clear();
            ver (! activa (Cmd::paste), "pegar: apagado mientras no haya nada copiado");
            r.clic (x (ini + 1.0), fila (1) + 10);
            orden (Cmd::copy);
            ver (activa (Cmd::paste), "copiar el clip elegido");
            poner (fin + 5.0);
            orden (Cmd::paste);
            ver (loc->getClips().size() == cuantos + 1 && cercano (inicio (loc->getClips().getLast()), fin + 5.0) && sel.isSelected (loc->getClips().getLast())
                 && cercano (cursor(), fin + 5.0 + fin - ini), "pegar: en el cursor, queda elegido y el cursor pasa detras", juce::String (cursor(), 3));
            orden (Cmd::paste);
            ver (loc->getClips().size() == cuantos + 2 && cercano (inicio (loc->getClips().getLast()), fin + 5.0 + fin - ini), "pegar otra vez: a continuacion");
            deshacer();
            deshacer();
            ver (loc->getClips().size() == cuantos, "cada pegado, un paso de deshacer");

            sel.selectOnly (primero().get());
            orden (Cmd::cut);
            ver (loc->getClips().size() == cuantos - 1 && e.getUndoManager().getUndoDescription() == "Cortar", "cortar lo quita", e.getUndoManager().getUndoDescription());
            deshacer();
            ver (loc->getClips().size() == cuantos && cercano (inicio (primero()), ini), "y deshacer lo devuelve");

            // Un tramo arrastrado en vacio y copiado
            vista->selectTrack (loc);
            sel.deselectAll();
            vista->setTimeSelection (ini + 1.0, ini + 2.0);
            orden (Cmd::copy);
            ver (loc->getClips().size() == cuantos && vista->hasTimeSelection(), "copiar un tramo no toca el clip ni la seleccion");
            vista->clearTimeSelection();
            poner (fin + 3.0);
            orden (Cmd::paste);
            ver (loc->getClips().size() == cuantos + 1 && cercano (loc->getClips().getLast()->getPosition().getLength().inSeconds(), 1.0), "pegar el tramo");
            deshacer();
            vista->setTimeSelection (ini + 1.0, ini + 2.0);
            orden (Cmd::cut);
            ver (loc->getClips().size() == cuantos + 1 && cercano (primero()->getPosition().getEnd().inSeconds(), ini + 1.0), "cortar el tramo deja el hueco");
            deshacer();
            ver (loc->getClips().size() == cuantos && cercano (primero()->getPosition().getEnd().inSeconds(), fin), "y deshacer lo cierra");
            vista->clearTimeSelection();

            // Hasta el cursor: sin elegir nada, el de debajo
            sel.deselectAll();
            vista->selectTrack (loc);
            poner (ini + 1.5);
            orden (Cmd::trimStart);
            ver (cercano (inicio (primero()), ini + 1.5) && cercano (primero()->getPosition().getEnd().inSeconds(), fin), "cortar desde el inicio del clip hasta el cursor", juce::String (inicio (primero()), 3));
            deshacer();
            orden (Cmd::trimEnd);
            ver (cercano (inicio (primero()), ini) && cercano (primero()->getPosition().getEnd().inSeconds(), ini + 1.5), "cortar desde el cursor hasta el final del clip");
            deshacer();
            ver (cercano (inicio (primero()), ini) && cercano (primero()->getPosition().getEnd().inSeconds(), fin), "y deshacer los deja enteros");

            orden (Cmd::clipEnd);
            ver (cercano (cursor(), fin), "cursor al final del clip de debajo", juce::String (cursor(), 3));
            sel.selectOnly (primero().get());
            orden (Cmd::clipStart);
            ver (cercano (cursor(), ini), "y al inicio del elegido");
            sel.deselectAll();
            Clipboard::clear();

            // Borrar pistas con clips: pregunta
            auto aviso = [&]() -> juce::AlertWindow*
            {
                for (int i = juce::ModalComponentManager::getInstance()->getNumModalComponents(); --i >= 0;)
                    if (auto a = dynamic_cast<juce::AlertWindow*> (juce::ModalComponentManager::getInstance()->getModalComponent (i))) return a;
                return nullptr;
            };
            const int pistas = te::getAudioTracks (e).size();
            const auto suId = loc->itemID;
            vista->selectTrack (loc);
            orden (Cmd::deleteTrack);
            if (auto a = aviso(); a != nullptr && capturas != juce::File())
            {
                auto f = capturas.getChildFile ("52-eliminar-pista.png");
                f.deleteFile();
                juce::FileOutputStream o (f);
                juce::PNGImageFormat().writeImageToStream (a->createComponentSnapshot (a->getLocalBounds()), o);
            }
            ver (aviso() != nullptr && te::getAudioTracks (e).size() == pistas, "eliminar una pista con clips: pregunta antes");
            if (auto a = aviso()) a->triggerButtonClick ("Cancelar");
            r.esperar (300);
            ver (aviso() == nullptr && te::getAudioTracks (e).size() == pistas, "cancelar: no pasa nada");
            orden (Cmd::deleteTrack);
            if (auto a = aviso()) a->triggerButtonClick ("Eliminar");
            r.esperar (300);
            ver (te::getAudioTracks (e).size() == pistas - 1, "aceptar: la quita");
            deshacer();
            loc = dynamic_cast<te::AudioTrack*> (te::findTrackForID (e, suId));
            ver (loc != nullptr && loc->getClips().size() == cuantos && te::getAudioTracks (e).size() == pistas, "y deshacer la devuelve con sus clips");
            vista->rebuildIfNeeded();
            vista->selectTrack (loc);
            r.esperar (200);
            cl = loc->getClips().getFirst();
            ci = inv->getClips().getFirst();
        }

        // --- Escribir en el contador (0.38)
        {
            auto contador = buscar<juce::Label> (main, [] (juce::Label& l) { return HelpCatalog::findTag (&l) == "transport.counter" && l.isEditable(); });
            ver (contador != nullptr, "el contador se puede escribir");
            if (contador != nullptr)
            {
                auto donde = [&] { return e.getTransport().getPosition().inSeconds(); };
                const auto p = main.getLocalPoint (contador, contador->getLocalBounds().getCentre()).toFloat();
                auto escribir = [&] (const juce::String& s, bool intro)
                {
                    r.clic (p.x, p.y);
                    auto ed = contador->getCurrentTextEditor();
                    if (ed == nullptr) return false;
                    ed->setText (s, false);
                    ed->keyPressed (juce::KeyPress (intro ? juce::KeyPress::returnKey : juce::KeyPress::escapeKey));
                    r.esperar (80);
                    return true;
                };
                e.getTransport().setPosition ({});
                r.esperar (80);
                ver (escribir ("00:00:07:00", true) && cercano (donde(), 7.0), "un clic en el contador, escribir un TC e Intro", juce::String (donde()));
                ver (escribir ("0:05", true) && cercano (donde(), 5.0), "solo minutos y segundos", juce::String (donde()));
                ver (escribir ("0:09", false) && cercano (donde(), 5.0), "Esc: no se mueve");
                const auto antes = SessionTc::display (e);
                SessionTc::setDisplay (e, SessionTc::Display::minSec);
                r.esperar (80);
                ver (escribir ("0:03,5", true) && cercano (donde(), 3.5) && escribir ("8", true) && cercano (donde(), 8.0), "con el contador en minutos: 0:03,5 y 8", juce::String (donde()));
                SessionTc::setDisplay (e, antes);
                e.getTransport().setPosition ({});
                r.esperar (80);
            }
        }

        // --- Ver y ocultar pistas; la pista de marcadores (0.37)
        {
            auto vista = buscar<EditView> (main);
            auto& sel = studio.getSelectionManager();
            auto orden = [&] (juce::CommandID c) { commands.invokeDirectly (c, false); r.esperar (200); };
            const int antes = Folders::visibleTracks (e).size();
            auto cabecera = buscar<MarkerHeader> (main);
            ver (cabecera != nullptr && cabecera->isShowing() && cabecera->tracksButton().getButtonText() == "Pistas", "la pista de marcadores esta a la vista desde el principio");

            sel.selectOnly (inv->getClips().getFirst());
            vista->selectTrack (inv);
            orden (Cmd::hideTracks);
            ver (Folders::visibleTracks (e).size() == antes - 1 && ! sel.isSelected (inv->getClips().getFirst()) && ! vista->isTrackSelected (*inv), "ocultar la pista elegida: ni ella ni sus clips siguen elegidos");
            ver (cabecera->tracksButton().getButtonText() == "Pistas (1 oculta)", "el boton dice cuantas hay ocultas", cabecera->tracksButton().getButtonText());

            // La lista se cierra sola si otra aplicacion esta delante (JUCE lo mira cada 200 ms): se busca antes
            commands.invokeDirectly (Cmd::trackList, false);
            r.esperar (40);
            auto lista = [&]() -> TrackList* { for (int i = juce::Desktop::getInstance().getNumComponents(); --i >= 0;) if (auto t = buscar<TrackList> (*juce::Desktop::getInstance().getComponent (i))) return t; return nullptr; };
            juce::Component::SafePointer<TrackList> l (lista());
            ver (l != nullptr, "se abre la lista de pistas");
            if (l != nullptr)
            {
                ver (ids.contains (HelpCatalog::findTag (l.getComponent())), "la lista de pistas tiene su ayuda");
                if (capturas != juce::File())
                {
                    auto f = capturas.getChildFile ("53-lista-de-pistas.png");
                    f.deleteFile();
                    juce::FileOutputStream o (f);
                    juce::PNGImageFormat().writeImageToStream (l->createComponentSnapshot (l->getLocalBounds()), o);
                }
                foto ("54-pista-oculta.png");
                if (l != nullptr) if (auto box = l->findParentComponentOfClass<juce::CallOutBox>()) box->dismiss();
                r.esperar (300);
            }

            vista->revealTrack (*inv, false);
            r.esperar (150);
            ver (Folders::visibleTracks (e).size() == antes && vista->getSelectedTrack() == inv, "volver a verla desde la lista la elige");
            vista->selectTrack (loc);
            vista->showOnlySelectedTracks();
            r.esperar (150);
            ver (Folders::isVisible (*loc) && ! Folders::isVisible (*inv) && ! Folders::isVisible (*mus), "solo las elegidas");
            orden (Cmd::showAllTracks);
            ver (Folders::visibleTracks (e).size() == antes && Folders::numHidden (e) == 0, "mostrar todas");
            vista->selectTrack (loc);
            sel.deselectAll();

            // Doble clic en la franja de marcadores
            const int marcas = Markers::getAll (e).size();
            const float franja = filas - EditView::rulerHeight + 10;
            r.ahora += juce::RelativeTime::seconds (1.0);
            r.clic (x (17), franja, 0, 2);
            r.esperar (150);
            ver (Markers::getAll (e).size() == marcas + 1, "doble clic en la franja de marcadores: uno nuevo ahi", juce::String (Markers::getAll (e).size()));
            e.getUndoManager().undo();
            e.getTransport().setPosition ({});
            r.esperar (150);
            cl = loc->getClips().getFirst();
            ci = inv->getClips().getFirst();
        }

        // --- De-click y De-mouth click (0.31)
        {
            const auto sucio = escribirVoz (dir.getChildFile ("clics.wav"), 48000.0);
            {
                // Tres clics de una muestra en las pausas y dentro de una palabra
                juce::WavAudioFormat wav;
                std::unique_ptr<juce::AudioFormatReader> lee (wav.createReaderFor (sucio.createInputStream().release(), true));
                juce::AudioBuffer<float> b (1, (int) lee->lengthInSamples);
                lee->read (&b, 0, b.getNumSamples(), 0, true, false);
                lee = nullptr;
                for (double t : { 2.5, 5.2, 6.8 }) b.addSample (0, (int) (t * 48000.0), 0.25f);
                sucio.deleteFile();
                std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (sucio.createOutputStream().release(), 48000.0, 1, 24, {}, 0));
                w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
            }
            e.getUndoManager().beginNewTransaction ("Clics");
            te::AudioClipBase::Ptr v = loc->insertWaveClip ("clics", sucio, { { te::TimePosition::fromSeconds (20.0), te::TimePosition::fromSeconds (28.0) }, {} }, false).get();
            const auto esperarPanel = [&]
            {
                for (int i = 0; i < 160 && ! (ClipRepairPanel::active() != nullptr && ClipRepairPanel::active()->isReady()); ++i) r.esperar (50);
                return ClipRepairPanel::active();
            };
            for (int i = 0; i < 80 && ! v->getAutoCrossfade(); ++i) r.esperar (50);
            r.esperar (500);
            ver (v->getAutoCrossfade() && e.getUndoManager().getUndoDescription() == "Clics", "clip recien puesto: el fundido automatico no deja otro paso de deshacer", e.getUndoManager().getUndoDescription());
            auto abrir = [&] (juce::CommandID que)
            {
                studio.getSelectionManager().selectOnly (v.get());
                commands.invokeDirectly (que, false);
                return esperarPanel();
            };
            auto tiene = [&] (double t) { for (auto& m : ClipRepairPanel::active()->marksOf (*v)) if (t >= m.start && t <= m.end) return m.on ? 1 : 0; return -1; };
            foto ("50-declick-clip.png"); r.esperar (1000); foto ("50-declick-clip.png");      // con la onda ya puesta, para ver que cambia al archivo reparado
            auto panel = abrir (Cmd::declick);
            ver (panel != nullptr && panel->isReady() && tiene (2.5) == 1 && tiene (5.2) == 1 && tiene (6.8) == 1, "de-click: encuentra los tres clics",
                 panel != nullptr ? juce::String (panel->marksOf (*v).size()) : juce::String());

            if (panel != nullptr && panel->isReady())
            {
                ver (v->getOriginalFile() != sucio && v->getOriginalFile().existsAsFile(), "de-click: el clip ya suena reparado", v->getOriginalFile().getFileName());
                const auto f = sinAyuda (*panel);
                ver (f.isEmpty(), "de-click: con ayuda en todo", f.joinIntoString ("; "));
                foto ("50-declick-clip.png");         // la primera crea la miniatura (aqui solo se pinta al hacer la foto)
                r.esperar (1000);
                foto ("50-declick-clip.png");
                if (capturas != juce::File())
                {
                    auto png = capturas.getChildFile ("51-declick.png");
                    png.deleteFile();
                    juce::FileOutputStream o (png);
                    juce::PNGImageFormat().writeImageToStream (panel->createComponentSnapshot (panel->getLocalBounds()), o);
                }
                // La ventana nueva (0.46): automatico, preajustes, y el clic que se mira
                {
                    ver (panel->getSettings().automatic && panel->presetName() == T ("Automático"), "reparar: de entrada, automatico", panel->presetName() + " " + juce::String (panel->getSettings().sensitivity, 0));
                    ver (panel->selected() == 0, "reparar: ya se ve el primero de cerca", juce::String (panel->selected()));
                    panel->step (1);
                    ver (panel->selected() == 1 && std::abs (e.getTransport().getPosition().inSeconds() - 24.9) < 0.02, "reparar: Siguiente lleva alli el cursor", juce::String (e.getTransport().getPosition().inSeconds(), 3));
                    if (capturas != juce::File())
                    {
                        auto png = capturas.getChildFile ("51-declick.png");
                        png.deleteFile();
                        juce::FileOutputStream o (png);
                        juce::PNGImageFormat().writeImageToStream (panel->createComponentSnapshot (panel->getLocalBounds()), o);
                    }
                    panel->choosePreset (T ("Corte digital"));
                    r.esperar (60);
                    esperarPanel();
                    ver (! panel->getSettings().automatic && panel->getSettings().maxMs < 0.7f && panel->presetName() == T ("Corte digital") && tiene (5.2) == 1, "reparar: preajuste de fabrica", panel->presetName());
                    auto propio = panel->getSettings();
                    propio.sensitivity = 55.0f;
                    panel->setSettings (propio);
                    r.esperar (60);
                    esperarPanel();
                    ver (panel->presetName().isEmpty(), "reparar: al tocar algo ya no es ese preajuste", panel->presetName());
                    panel->savePreset ("Mi locutor");
                    ver (panel->presetName() == "Mi locutor", "reparar: se guarda uno propio");
                    panel->choosePreset (T ("Automático"));
                    r.esperar (60);
                    esperarPanel();
                    panel->choosePreset ("Mi locutor");
                    r.esperar (60);
                    esperarPanel();
                    ver (std::abs (panel->getSettings().sensitivity - 55.0f) < 0.01f, "reparar: y se recupera");
                    panel->deletePreset ("Mi locutor");
                    ver (panel->presetName().isEmpty(), "reparar: y se borra");
                    panel->setKind (ClipRepair::Kind::mouth);
                    r.esperar (60);
                    esperarPanel();
                    ver (panel->getKind() == ClipRepair::Kind::mouth && panel->isReady(), "reparar: la otra pestana busca ruidos de boca");
                    panel->setKind (ClipRepair::Kind::click);
                    r.esperar (60);
                    esperarPanel();
                    panel->choosePreset (T ("Automático"));
                    r.esperar (60);
                    esperarPanel();
                    ver (tiene (2.5) == 1 && tiene (5.2) == 1 && tiene (6.8) == 1, "reparar: y al volver, los clics de antes");
                }
                const int cuantos = (int) panel->marksOf (*v).size();
                r.clic (x (22.5), fila (1) + 45);
                ver (tiene (2.5) == 0, "de-click: un clic del raton lo deja como estaba");
                r.clic (x (22.5), fila (1) + 45);
                ver (tiene (2.5) == 1, "de-click: y otro lo vuelve a reparar");
                panel->add (*v, 7.5, 7.504);
                ver ((int) panel->marksOf (*v).size() == cuantos + 1, "de-click: se puede marcar uno a mano");
                esperarPanel();
                panel->setListen (ClipRepairPanel::Listen::original);
                ver (v->getOriginalFile() == sucio, "de-click: «Como estaba» suena el original");
                panel->setListen (ClipRepairPanel::Listen::removed);
                esperarPanel();
                ver (v->getOriginalFile().getFileName().contains (".quitado"), "de-click: tambien suena solo lo que se quita", v->getOriginalFile().getFileName());
                panel->finish (false);
                r.esperar (2500);
                ver (ClipRepairPanel::active() == nullptr && v->getOriginalFile() == sucio, "de-click: Cancelar lo deja como estaba");
                const auto quedan = [&] { return ClipFormat::audioFolderOf (e).findChildFiles (juce::File::findFiles, false, "clics.*").size(); };
                ver (quedan() == 0, "de-click: y no deja archivos sueltos", juce::String (quedan()));

                // Otra vez, y Aplicar sin esperar a que acabe
                studio.getSelectionManager().selectOnly (v.get());
                commands.invokeDirectly (Cmd::declick, false);
                esperarPanel();
                ClipRepairPanel::active()->toggle (*v, 5.2, 0.01);
                ClipRepairPanel::active()->finish (true);
                for (int i = 0; i < 100 && ClipRepairPanel::active() != nullptr; ++i) r.esperar (50);
                const auto limpio = v->getOriginalFile();
                ver (ClipRepairPanel::active() == nullptr && limpio != sucio && limpio.existsAsFile() && ClipRepair::originalOf (*v) == sucio, "de-click: Aplicar espera a tenerlo y deja el archivo nuevo", limpio.getFileName());
                r.esperar (2500);
                ver (quedan() == 1 && limpio.existsAsFile(), "de-click: solo queda el archivo que se usa", juce::String (quedan()));
                e.getUndoManager().undo();
                ver (v->getOriginalFile() == sucio, "de-click: un solo deshacer");
                e.getUndoManager().redo();
                ver (v->getOriginalFile() == limpio, "de-click: y rehacer");
                studio.getSelectionManager().selectOnly (v.get());
                commands.invokeDirectly (Cmd::unrepair, false);
                ver (v->getOriginalFile() == sucio && ClipRepair::originalOf (*v) == juce::File(), "de-click: volver al audio sin reparar");

                panel = abrir (Cmd::demouth);
                ver (panel != nullptr && panel->isReady(), "de-mouth click: se abre y busca");
                if (panel != nullptr) panel->finish (false);
                r.esperar (100);
            }

            v->removeFromParent();
            v = nullptr;
            r.esperar (50);
            e.getUndoManager().clearUndoHistory();      // que lo de despues no devuelva este clip al deshacer
        }

        // --- Nivelar voz (0.30)
        {
            const auto voz = escribirVoz (dir.getChildFile ("voz.wav"), 48000.0);
            e.getUndoManager().beginNewTransaction ("Voz");
            te::AudioClipBase::Ptr v = loc->insertWaveClip ("voz", voz, { { te::TimePosition::fromSeconds (20.0), te::TimePosition::fromSeconds (28.0) }, {} }, false).get();
            auto abrir = [&]
            {
                studio.getSelectionManager().selectOnly (v.get());
                commands.invokeDirectly (Cmd::levelVoice, false);
                for (int i = 0; i < 100 && ! (VoiceLevelPanel::active() != nullptr && VoiceLevelPanel::active()->isReady()); ++i) r.esperar (50);
                return VoiceLevelPanel::active();
            };
            auto panel = abrir();
            ver (panel != nullptr && panel->isReady() && panel->breathsOf (*v).size() == 2, "nivelar voz: la ventana encuentra las respiraciones", panel != nullptr ? juce::String (panel->breathsOf (*v).size()) : juce::String());

            if (panel != nullptr && panel->breathsOf (*v).size() == 2)
            {
                // Preajustes y automatico (0.46)
                panel->choosePreset (T ("Automático"));
                const auto solo = panel->getSettings();
                ver (solo.automatic && panel->presetName() == T ("Automático") && solo.uniformity >= 35.0f && std::abs (panel->result().after + 23.0f) < 0.3f, "nivelar voz: en automatico elige y llega al objetivo", juce::String (solo.uniformity) + " " + juce::String (panel->result().after, 2));
                if (capturas != juce::File())
                {
                    auto png = capturas.getChildFile ("49b-nivelar-automatico.png");
                    png.deleteFile();
                    juce::FileOutputStream o (png);
                    juce::PNGImageFormat().writeImageToStream (panel->createComponentSnapshot (panel->getLocalBounds()), o);
                }
                panel->choosePreset (T ("Narración natural"));
                ver (! panel->getSettings().automatic && panel->getSettings().uniformity == 50.0f && panel->presetName() == T ("Narración natural"), "nivelar voz: preajuste de fabrica");
                auto propio = panel->getSettings();
                propio.uniformity = 57.0f;
                panel->setSettings (propio);
                ver (panel->presetName().isEmpty(), "nivelar voz: al tocar algo ya no es ese preajuste");
                panel->savePreset ("Mi voz");
                panel->choosePreset (T ("Automático"));
                panel->choosePreset ("Mi voz");
                ver (panel->getSettings().uniformity == 57.0f && panel->presetName() == "Mi voz", "nivelar voz: uno propio se guarda y se recupera");
                panel->deletePreset ("Mi voz");
                ver (panel->presetName().isEmpty(), "nivelar voz: y se borra");
                VoiceLevel::Settings s;
                panel->setSettings (s);
                r.esperar (100);
                ver (ClipGain::hasAny (*v) && std::abs (panel->result().after + 23.0f) < 0.2f && ClipGain::at (ClipGain::ranges (*v), 3.1) <= -8.0f, "nivelar voz: el resultado ya esta en el clip", juce::String (panel->result().after, 2));
                const auto f = sinAyuda (*panel);
                ver (f.isEmpty(), "nivelar voz: con ayuda en todo", f.joinIntoString ("; "));
                foto ("48-nivelar-clip.png");         // la primera crea la miniatura (aqui solo se pinta al hacer la foto)
                r.esperar (1000);
                foto ("48-nivelar-clip.png");
                if (capturas != juce::File())
                {
                    auto png = capturas.getChildFile ("49-nivelar-voz.png");
                    png.deleteFile();
                    juce::FileOutputStream o (png);
                    juce::PNGImageFormat().writeImageToStream (panel->createComponentSnapshot (panel->getLocalBounds()), o);
                }

                r.clic (x (23.1), fila (1) + 45);
                ver (! panel->breathsOf (*v)[0].on && ClipGain::at (ClipGain::ranges (*v), 3.1) > -8.0f, "nivelar voz: un clic desmarca la respiracion");
                r.clic (x (23.1), fila (1) + 45);
                ver (panel->breathsOf (*v)[0].on && ClipGain::at (ClipGain::ranges (*v), 3.1) <= -8.0f, "nivelar voz: y otro la vuelve a marcar");
                r.arrastrar (x (27.3), fila (1) + 45, x (27.7), fila (1) + 45, juce::ModifierKeys::altModifier);
                ver (panel->breathsOf (*v).size() == 3 && ClipGain::at (ClipGain::ranges (*v), 7.5) <= -8.0f, "nivelar voz: Alt + arrastrar marca otra", juce::String (panel->breathsOf (*v).size()));
                r.esperar (500);        // Tracktion cierra el paso de deshacer a los 350 ms: una persona tarda mas entre un ajuste y otro
                s.uniformity = 60.0f;
                panel->setSettings (s);
                r.esperar (500);
                panel->finish (false);
                r.esperar (100);
                ver (VoiceLevelPanel::active() == nullptr && ! ClipGain::hasAny (*v) && v->getGainDB() == 0.0f, "nivelar voz: Cancelar lo deja como estaba");

                panel = abrir();
                if (panel != nullptr)
                {
                    for (float u : { 20.0f, 80.0f, 100.0f }) { s.uniformity = u; panel->setSettings (s); r.esperar (500); }
                    panel->finish (true);
                    r.esperar (100);
                    const auto linea = ClipGain::ranges (*v);
                    ver (! linea.empty() && std::abs (v->getGainDB()) > 0.1f, "nivelar voz: Aplicar deja la linea");

                    e.getUndoManager().undo();
                    ver (! ClipGain::hasAny (*v) && v->getGainDB() == 0.0f, "nivelar voz: por muchas pruebas que se hagan, un solo deshacer");
                }
            }

            // Normalizar: un mono, por defecto, como el archivo (Nuendo); en la mezcla, solo si se elige
            {
                auto& props = studio.getEngine().getPropertyStorage().getPropertiesFile();
                v->setGainDB (0.0f);
                auto normalizar = [&] (int mono)
                {
                    studio.getSelectionManager().selectOnly (v.get());
                    commands.invokeDirectly (Cmd::normalize, false);
                    r.esperar (150);
                    auto w = dynamic_cast<juce::AlertWindow*> (juce::Component::getCurrentlyModalComponent());
                    if (w == nullptr) return -100.0f;
                    auto caja = w->getComboBoxComponent ("mono");
                    w->getComboBoxComponent ("mode")->setSelectedItemIndex (2, juce::sendNotificationSync);
                    ver (caja != nullptr && caja->isEnabled() && caja->getSelectedItemIndex() == 0, "normalizar: por defecto, un mono como el archivo");
                    if (caja != nullptr) caja->setSelectedItemIndex (mono, juce::sendNotificationSync);
                    if (capturas != juce::File() && mono == 0)
                    {
                        auto png = capturas.getChildFile ("52-normalizar.png");
                        png.deleteFile();
                        juce::FileOutputStream o (png);
                        juce::PNGImageFormat().writeImageToStream (w->createComponentSnapshot (w->getLocalBounds()), o);
                    }
                    w->exitModalState (1);
                    r.esperar (400);
                    return v->getGainDB();
                };
                const float comoArchivo = normalizar (0), comoMezcla = normalizar (1);
                ver (std::abs (comoArchivo - comoMezcla - 3.01f) < 0.05f, "normalizar: como en la mezcla, 3 dB mas bajo", juce::String (comoArchivo, 2) + " y " + juce::String (comoMezcla, 2));
                Normalize::saveMono (props, false);
                v->setGainDB (0.0f);
                r.esperar (50);
            }

            // Mover un punto con el raton, y quitarlo con doble clic
            e.getUndoManager().beginNewTransaction ("Punto");
            ClipGain::setRange (*v, 2.0, 5.0, 0.6f);
            e.getUndoManager().beginNewTransaction ("Otro");
            float alto = 0.0f;
            for (float y = fila (1) + 20.0f; y < fila (1) + 84.0f && alto == 0.0f; y += 2.0f)
            {
                r.arrastrar (x (22), y, x (22) + 40, y);
                const auto ahora = ClipGain::ranges (*v);
                if (ahora.size() == 1 && std::abs (ahora[0].start - 3.0) < 0.06) alto = y;
                else if (ahora.size() != 1 || std::abs (ahora[0].start - 2.0) > 0.001 || ahora[0].db != 0.6f) { e.getUndoManager().undo(); e.getUndoManager().beginNewTransaction ("Otro"); }
            }
            ver (alto > 0.0f, "puntos de ganancia: arrastrar uno en horizontal mueve el paso", juce::String (alto - fila (1)));
            r.clic (x (23), alto, 0, 2);
            ver (! ClipGain::hasAny (*v), "puntos de ganancia: doble clic quita su tramo");
            v->removeFromParent();
            v = nullptr;
            if (boton->getToggleState()) r.clic (centro.x, centro.y);
            r.esperar (50);
            e.getUndoManager().clearUndoHistory();      // que lo de despues no devuelva este clip al deshacer
        }

        // --- Alto de la onda (0.27)
        {
            // Pixeles claros (la onda) en una franja del clip lejos de su centro
            auto claros = [&]
            {
                const auto r0 = juce::Rectangle<int> ((int) x (2), (int) fila (1) + 22, 240, 12);
                const auto img = main.createComponentSnapshot (r0);
                int n = 0;
                for (int b = 0; b < img.getHeight(); ++b) for (int a = 0; a < img.getWidth(); ++a) n += img.getPixelAt (a, b).getBrightness() > 0.7f;
                return n;
            };
            te::Clip::Ptr c = loc->getClips().getFirst();
            const float db = dynamic_cast<te::AudioClipBase*> (c.get())->getGainDB();
            int antes = claros();
            for (int i = 0, quieta = 0; i < 60 && quieta < 6; ++i)      // la onda se dibuja segun se lee el archivo
            {
                r.esperar (50);
                quieta = claros() == antes && antes > 0 ? quieta + 1 : 0;
                antes = claros();
            }
            for (int i = 0; i < 4; ++i) commands.invokeDirectly (Cmd::waveTaller, false);
            r.esperar (150);
            const int despues = claros();
            ver (EditView::waveZoom (e) == 4.0f && despues > antes + 50, "onda aumentada: se ve mas alta", juce::String (antes) + " y " + juce::String (despues));
            ver (dynamic_cast<te::AudioClipBase*> (c.get())->getGainDB() == db && ClipGain::ranges (*c).empty() == ClipGain::ranges (*cl).empty(), "y el nivel del clip no cambia");
            auto boton = buscar<juce::TextButton> (main, [] (juce::TextButton& b) { return b.getButtonText().startsWith (tx::T ("Onda ×")); });
            ver (boton != nullptr && boton->getToggleState() && boton->getButtonText().endsWith ("4"), "el boton lo dice", boton != nullptr ? boton->getButtonText() : juce::String());
            foto ("46-onda.png");
            commands.invokeDirectly (Cmd::waveReset, false);
            for (int i = 0; i < 40 && std::abs (claros() - antes) >= 20; ++i) r.esperar (50);
            ver (EditView::waveZoom (e) == 1.0f && std::abs (claros() - antes) < 20 && ! boton->getToggleState(), "y vuelve a su tamano");
        }

        // --- Edicion (0.8)
        for (auto& id : Shortcuts::getProfileIds())
        {
            juce::StringArray faltan;
            for (auto cmd : { Cmd::playStop, Cmd::record, Cmd::returnToStart, Cmd::toggleLoop, Cmd::toggleClick, Cmd::undo, Cmd::redo, Cmd::saveSession, Cmd::exportMix, Cmd::importAudio, Cmd::addTracks,
                              Cmd::split, Cmd::deleteSelection, Cmd::fadeIn, Cmd::fadeOut, Cmd::toggleMixer, Cmd::mixerWindow, Cmd::zoomIn, Cmd::zoomOut, Cmd::zoomToFit, Cmd::nudgeLeft, Cmd::nudgeRight,
                              Cmd::toggleGrid, Cmd::addMarker, Cmd::addCycleMarker, Cmd::clipToCursor, Cmd::clipEndToCursor, Cmd::nextEdge, Cmd::prevEdge, Cmd::recoverLast, Cmd::togglePunch,
                              Cmd::selectByTimecode, Cmd::toggleAutoLanes, Cmd::cycleScroll })
                if (! Shortcuts::hasKey (id, cmd)) faltan.add (commands.getNameOfCommand (cmd));
            const auto repes = Shortcuts::findClashes (id);
            ver (repes.isEmpty() && faltan.isEmpty(), ("atajos " + Shortcuts::getProfileName (id) + ": sin repetir y con lo esencial").toRawUTF8(), repes.joinIntoString (", ") + " | " + faltan.joinIntoString (", "));
        }
        {
            Shortcuts::applyProfile (commands, "logic");
            auto* km = commands.getKeyMappings();
            ver (km->findCommandForKeyPress (juce::KeyPress ('t', juce::ModifierKeys::commandModifier, 0)) == Cmd::split
                     && km->findCommandForKeyPress (juce::KeyPress (juce::KeyPress::rightKey, juce::ModifierKeys::commandModifier, 0)) == Cmd::zoomIn, "al elegir un perfil se aplican sus teclas");
            Shortcuts::applyProfile (commands, "protools");
        }
        {
            auto vista = buscar<EditView> (main);
            auto& tr = e.getTransport();
            auto cursor = [&] { return tr.getPosition().inSeconds(); };
            r.clic (x (0) + 1, fila (1) + 40);
            commands.invokeDirectly (Cmd::nextEdge, false);
            const double a = cursor();
            commands.invokeDirectly (Cmd::nextEdge, false);
            const double b = cursor();
            commands.invokeDirectly (Cmd::prevEdge, false);
            ver (std::abs (a - 1.0) < 1.0e-3 && std::abs (b - 10.0) < 1.0e-3 && std::abs (cursor() - 1.0) < 1.0e-3, "saltar de clip en clip", juce::String (a) + " " + juce::String (b));

            // Al cursor, por el final
            tr.setPosition (te::TimePosition::fromSeconds (15.0));
            studio.getSelectionManager().selectOnly (loc->getClips().getFirst());
            commands.invokeDirectly (Cmd::clipEndToCursor, false);
            ver (std::abs (inicio (loc->getClips().getFirst()) - 6.0) < 1.0e-6, "el final del clip, al cursor");
            commands.invokeDirectly (Cmd::clipToCursor, false);
            ver (std::abs (inicio (loc->getClips().getFirst()) - 15.0) < 1.0e-6, "y el inicio, al cursor");
            e.getUndoManager().undo(); e.getUndoManager().undo();
            r.esperar (100);

            // A otra pista: a medio camino se ve donde cae
            // Con Ptr: al deshacer un cambio de pista, Tracktion destruye el clip si nadie lo sujeta y crea otro
            te::Clip::Ptr a1 = loc->getClips().getFirst(), a2 = inv->getClips().getFirst();
            auto soltarEn = [&] (float x1, float y1, float x2, float y2, const char* nombre)
            {
                r.ahora += juce::RelativeTime::seconds (1.0);
                r.mover (x1, y1);
                r.evento (x1, y1, juce::ModifierKeys::leftButtonModifier);
                for (int i = 1; i <= 5; ++i) r.mover (x1 + (x2 - x1) * (float) i / 5.0f, y1 + (y2 - y1) * (float) i / 5.0f, juce::ModifierKeys::leftButtonModifier);
                if (nombre != nullptr) foto (nombre);
                r.evento (x2, y2, 0);
                r.esperar (120);
            };
            soltarEn (x (3), fila (1) + 10, x (14.013), fila (2) + 30, "12-otra-pista.png");
            ver (a1->getTrack() == inv && std::abs (inicio (a1) * 25.0 - std::round (inicio (a1) * 25.0)) < 1.0e-6 && std::abs (inicio (a1) - 12.0) < 0.05, "arrastrar a otra pista, en la rejilla", juce::String (inicio (a1), 4));
            e.getUndoManager().undo();
            r.esperar (100);
            ver (a1->getTrack() == loc && std::abs (inicio (a1) - 1.0) < 1.0e-6, "un solo deshacer");
            soltarEn (x (3), fila (1) + 10, x (3), fila (3) + 30, "13-otro-formato.png");
            ver (a1->getTrack() == mus && std::abs (inicio (a1) - 1.0) < 1.0e-6, "un clip mono, a una pista estereo");
            e.getUndoManager().undo();
            r.esperar (100);
            ver (a1->getTrack() == loc && mus->getClips().size() == 1, "deshacer lo devuelve a la suya");

            // En bloque: la musica no tiene pista debajo, asi que no cambia ninguno
            te::Clip::Ptr cama = mus->getClips().getFirst();
            studio.getSelectionManager().selectOnly (a1.get());
            studio.getSelectionManager().addToSelection (cama.get());
            soltarEn (x (3), fila (1) + 10, x (3), fila (2) + 30, "13b-no-caben.png");
            ver (a1->getTrack() == loc && cama->getTrack() == mus, "en bloque: o caben todos o no se mueve ninguno");
            e.getUndoManager().undo();
            r.esperar (100);

            // Dos mono solapados, juntos, a la estereo: un clip con L y R
            studio.getSelectionManager().selectOnly (a1.get());
            studio.getSelectionManager().addToSelection (a2.get());
            soltarEn (x (3), fila (1) + 10, x (3), fila (3) + 30, "13c-dos-a-L-y-R.png");
            foto ("13d-unidos.png");
            te::AudioClipBase* unido = nullptr;
            for (auto c : mus->getClips()) if (c != cama) unido = dynamic_cast<te::AudioClipBase*> (c);
            ver (unido != nullptr && loc->getClips().isEmpty() && inv->getClips().isEmpty() && ClipFormat::channels (*unido) == 2
                  && std::abs (inicio (unido) - 1.0) < 1.0e-6 && std::abs (unido->getPosition().getEnd().inSeconds() - 10.0) < 1.0e-6,
                 "arrastrar dos clips mono a una pista estereo los une como L y R");
            ver (studio.getSelectionManager().getNumObjectsSelected() == 1 && studio.getSelectionManager().isSelected (unido), "el clip unido queda seleccionado");

            // Y ese estereo, a una mono
            if (unido != nullptr)
            {
                e.getUndoManager().beginNewTransaction();
                cama->removeFromParent();
                r.esperar (100);
                soltarEn (x (3), fila (3) - 114 + 10, x (3), fila (1) + 30, "13e-estereo-a-mono.png");      // sin carriles de tomas, la pista sube
                ver (loc->getClips().size() == 1 && ClipFormat::channels (*loc->getClips().getFirst()) == 1, "un clip estereo a una pista mono pasa a mono");
                e.getUndoManager().undo();
                e.getUndoManager().undo();
            }
            e.getUndoManager().undo();
            r.esperar (100);
            ver (loc->getClips().size() == 1 && inv->getClips().size() == 1 && mus->getClips().size() == 1, "deshacer lo deja todo como estaba");
            a1 = loc->getClips().getFirst();
            a2 = inv->getClips().getFirst();

            // Archivos soltados: dos mono en una estereo, y un estereo en una mono
            {
                auto carpeta = dir.getChildFile ("Fuera");
                carpeta.createDirectory();
                auto f1 = escribir (carpeta.getChildFile ("amb_R.wav"), 1.0, [] (double) { return 0.1f; }), f2 = escribir (carpeta.getChildFile ("amb_L.wav"), 1.0, [] (double) { return 0.3f; });
                auto en = vista->getLocalPoint (&main, juce::Point<float> (x (12), fila (3) + 30)).toInt();
                vista->filesDropped ({ f1.getFullPathName(), f2.getFullPathName() }, en.x, en.y);
                te::AudioClipBase* c = nullptr;
                for (auto k : mus->getClips()) if (inicio (k) > 11.0) c = dynamic_cast<te::AudioClipBase*> (k);
                ver (c != nullptr && ClipFormat::channels (*c) == 2 && c->getName() == "amb.LR", "dos archivos mono soltados en una estereo: L y R", c != nullptr ? c->getName() : "nada");
                e.getUndoManager().undo();

                const int pistas = te::getAudioTracks (e).size();
                auto st = escribirSeno (carpeta.getChildFile ("seno.wav"));
                en = vista->getLocalPoint (&main, juce::Point<float> (x (12), fila (1) + 30)).toInt();
                vista->filesDropped ({ st.getFullPathName() }, en.x, en.y);
                ver (loc->getClips().size() == 2 && te::getAudioTracks (e).size() == pistas && ClipFormat::channels (*loc->getClips().getLast()) == 1, "un archivo estereo soltado en una mono: a esa pista, en mono");
                e.getUndoManager().undo();
                vista->importFiles ({ st.getFullPathName() }, loc, 12.0, EditView::Import::newTracks);
                ver (loc->getClips().size() == 1 && te::getAudioTracks (e).size() == pistas + 1 && TrackHelpers::isStereo (*te::getAudioTracks (e).getLast()), "importar en pistas nuevas: una de su formato");
                e.getUndoManager().undo();
                r.esperar (200);

                // Desde el menu, a la pista elegida
                auto& tr2 = e.getTransport();
                vista->selectTrack (loc);
                tr2.setPosition (te::TimePosition::fromSeconds (30.0));
                vista->importFrom ({ st.getFullPathName() }, false);
                r.esperar (150);
                ver (te::getAudioTracks (e).size() == pistas && loc->getClips().size() == 2 && cercano (inicio (loc->getClips().getLast()), 30.0) && ClipFormat::channels (*loc->getClips().getLast()) == 1,
                     "importar un estereo en la mono elegida: a esa pista, en el cursor");
                e.getUndoManager().undo();
                r.esperar (200);
                vista->importFrom ({ f1.getFullPathName(), f2.getFullPathName() }, false);
                r.esperar (200);
                auto pregunta = dynamic_cast<juce::AlertWindow*> (juce::ModalComponentManager::getInstance()->getModalComponent (0));
                ver (pregunta != nullptr && te::getAudioTracks (e).size() == pistas, "varios archivos: pregunta donde");
                if (pregunta != nullptr)
                {
                    std::function<void (juce::Component&)> pulsa = [&] (juce::Component& c)
                    {
                        for (auto* h : c.getChildren())
                            if (auto* b = dynamic_cast<juce::TextButton*> (h); b != nullptr && b->getButtonText() == T ("En «") + loc->getName() + T ("», uno detrás de otro")) return b->triggerClick();
                            else pulsa (*h);
                    };
                    pulsa (*pregunta);
                }
                r.esperar (300);
                ver (te::getAudioTracks (e).size() == pistas && loc->getClips().size() == 3 && cercano (inicio (loc->getClips().getLast()), 31.0), "en la elegida: uno detras de otro", juce::String (loc->getClips().size()));
                e.getUndoManager().undo();
                tr2.setPosition ({});
                r.esperar (200);
                ver (te::getAudioTracks (e).size() == pistas && loc->getClips().size() == 1 && mus->getClips().size() == 1, "y todo se deshace");

                // Deshacer ha creado otra vez estos clips
                cl = loc->getClips().getFirst();
                ci = inv->getClips().getFirst();
                cm = mus->getClips().getFirst();
            }

            // Zoom en la regla: el punto donde se pincha no se mueve
            const float regla = filas - 8;
            const double t0 = vista->xToTime (400.0f - (float) EditView::headerWidth);
            r.ahora += juce::RelativeTime::seconds (1.0);
            r.arrastrar (400, regla, 400, regla + 90);
            ver (std::abs (vista->timeToX (t0 + 1.0) - vista->timeToX (t0) - 160.0f) < 2.0f && std::abs (vista->timeToX (t0) - (400.0f - (float) EditView::headerWidth)) < 1.5f, "regla: arrastrar hacia abajo acerca", juce::String (vista->timeToX (t0 + 1.0) - vista->timeToX (t0)));
            foto ("14-zoom.png");
            r.arrastrar (400, regla, 400, regla - 90);
            ver (std::abs (vista->timeToX (1.0) - vista->timeToX (0.0) - 40.0f) < 0.5f && std::abs (vista->timeToX (0.0)) < 1.5f, "y hacia arriba aleja");
            r.arrastrar (x (4), regla, x (8), regla);
            ver (std::abs (tr.getLoopRange().getStart().inSeconds() - 4.0) < 0.05 && std::abs (tr.getLoopRange().getEnd().inSeconds() - 8.0) < 0.05, "en horizontal sigue marcando el ciclo");

            // Marcadores de ciclo: la franja bajo los marcadores
            {
                const float franja = filas - EditView::rulerHeight + 25;
                r.arrastrar (x (12), franja, x (15), franja);
                auto ciclos = Markers::getCycles (e);
                ver (ciclos.size() == 1 && std::abs (Markers::timeOf (*ciclos[0]) - 12.0) < 0.05 && std::abs (Markers::endOf (*ciclos[0]) - 15.0) < 0.05, "arrastrar en la franja crea un marcador de ciclo");
                if (ciclos.size() == 1)
                {
                    auto m = ciclos[0];
                    r.arrastrar (x (15) - 1, franja, x (17) - 1, franja);
                    ver (std::abs (Markers::timeOf (*m) - 12.0) < 0.05 && std::abs (Markers::endOf (*m) - 17.0) < 0.05, "por el borde se ajusta", juce::String (Markers::endOf (*m)));
                    r.arrastrar (x (14), franja, x (13), franja);
                    ver (std::abs (Markers::timeOf (*m) - 11.0) < 0.05 && std::abs (Markers::endOf (*m) - 16.0) < 0.05 && Markers::getCycles (e).size() == 1, "por el centro se mueve entero");
                    Markers::rename (*m, juce::String::fromUTF8 ("Cuña larga"));
                    Markers::setNote (*m, "Falta el logotipo");
                }
                studio.getSelectionManager().selectOnly (cl.get());
                commands.invokeDirectly (Cmd::addCycleMarker, false);
                ciclos = Markers::getCycles (e);
                ver (ciclos.size() == 2 && ciclos[0]->getName() == cl->getName() && std::abs (Markers::endOf (*ciclos[0]) - cl->getPosition().getEnd().inSeconds()) < 1.0e-6, "de un clip: su tramo y su nombre");
                Markers::setNote (*Markers::add (e, 7.0, "Entra la voz"), "Bajar la cama");
                Markers::setColour (*Markers::getAll (e)[1], juce::Colour (0xffd86fc0));
                if (ciclos.size() == 2) Markers::setColour (*ciclos[1], juce::Colour (0xff4caf6a));
                r.esperar (150);
                foto ("20-marcadores.png");

                auto guardar = [&] (juce::Component& c, const char* n)
                {
                    if (capturas == juce::File()) return;
                    auto f = capturas.getChildFile (n);
                    f.deleteFile();
                    juce::FileOutputStream o (f);
                    juce::PNGImageFormat().writeImageToStream (c.createComponentSnapshot (c.getLocalBounds()), o);
                };

                HelpCatalog ayuda;
                AppContext ctx { studio, commands, ayuda, main.getLookAndFeel() };
                {
                    using KP = juce::KeyPress;
                    auto& ajustes = studio.getEngine().getPropertyStorage().getPropertiesFile();
                    const auto antes = Dialogs::getShortcutProfile (studio.getEngine());
                    const int deFabrica = Shortcuts::getProfileIds().size();

                    // Todas las teclas de fabrica sobreviven a guardarlas y volver a leerlas
                    juce::StringArray rotas;
                    for (auto& base : Shortcuts::getProfileIds())
                    {
                        const auto id = Shortcuts::createOwn ("Copia", base);
                        Shortcuts::saveOwn (ajustes);
                        Shortcuts::loadOwn (ajustes);
                        for (juce::CommandID c = Cmd::newSession; c <= Cmd::lastCommand; ++c)
                        {
                            const auto a = Shortcuts::keysOf (base, c), b = Shortcuts::keysOf (id, c);
                            bool igual = a.size() == b.size();
                            for (int i = 0; igual && i < a.size(); ++i) igual = a[i] == b[i];
                            if (! igual) rotas.add (base + ":" + commands.getNameOfCommand (c));
                        }
                        Shortcuts::removeOwn (id);
                    }
                    ver (rotas.isEmpty(), "perfil propio: se guarda y se lee igual", rotas.joinIntoString (", "));

                    Dialogs::setShortcutProfile (studio.getEngine(), "protools");
                    int avisos = 0;
                    ShortcutEditor ed (ctx, [&] { ++avisos; });
                    ed.setLookAndFeel (&ctx.lnf);
                    ed.setSize (820, 600);
                    const auto original = Shortcuts::keysOf ("protools", Cmd::split);
                    ed.assign (Cmd::split, KP ('b', juce::ModifierKeys::commandModifier | juce::ModifierKeys::altModifier, 0));
                    const auto id = ed.profileId();
                    ver (Shortcuts::isOwn (id) && Dialogs::getShortcutProfile (studio.getEngine()) == id && avisos == 1, "cambiar un atajo de fabrica crea un perfil propio");
                    ver (Shortcuts::keysOf ("protools", Cmd::split) == original && Shortcuts::keysOf (id, Cmd::split).size() == original.size() + 1, "el de fabrica no cambia");
                    ver (Shortcuts::keysOf (id, Cmd::exportMix).isEmpty() && Shortcuts::findClashes (id).isEmpty(), "la tecla se le quita a quien la tenia");
                    ver (commands.getKeyMappings()->findCommandForKeyPress (KP ('b', juce::ModifierKeys::commandModifier | juce::ModifierKeys::altModifier, 0)) == Cmd::split, "y vale al momento");
                    ver (Shortcuts::keyText (KP (KP::returnKey, juce::ModifierKeys::commandModifier | juce::ModifierKeys::shiftModifier, 0)) == juce::String::fromUTF8 ("Ctrl + Mayús + Intro")
                          && Shortcuts::keyText (KP (KP::numberPadAdd)) == "Num +", "nombre de las teclas", Shortcuts::keyText (KP (KP::numberPadAdd)));
                    ed.assign (Cmd::showMarkers, KP (KP::F9Key));
                    Shortcuts::restoreKeys (id, Cmd::exportMix);
                    ver (Shortcuts::keysOf (id, Cmd::exportMix) == Shortcuts::keysOf ("protools", Cmd::exportMix), "volver a las del original");
                    Shortcuts::renameOwn (id, "Clase");
                    Shortcuts::saveOwn (ajustes);
                    Shortcuts::loadOwn (ajustes);
                    ver (Shortcuts::getProfileName (id) == "Clase" && Shortcuts::keysOf (id, Cmd::showMarkers).contains (KP (KP::F9Key)), "se recuerda al volver a abrir");
                    const auto archivo = juce::File::createTempFile (".txatajos");
                    ver (Shortcuts::exportOwn (id, archivo), "guardarlo en un archivo");
                    const auto traido = Shortcuts::importOwn (archivo);
                    ver (traido.isNotEmpty() && traido != id && Shortcuts::getProfileName (traido) == "Clase 2" && Shortcuts::keysOf (traido, Cmd::showMarkers).size() == Shortcuts::keysOf (id, Cmd::showMarkers).size(), "y traerlo");
                    archivo.replaceWithText ("nada");
                    ver (Shortcuts::importOwn (archivo).isEmpty(), "un archivo cualquiera no entra");
                    archivo.deleteFile();
                    {
                        // Como lo hace el usuario: elegir la fila, «Asignar tecla…», pulsar una ocupada y confirmar
                        auto tabla = buscar<juce::TableListBox> (ed);
                        auto texto = buscar<juce::TextEditor> (ed);
                        texto->setText ("Marcadores");
                        r.esperar (50);
                        tabla->selectRow (0);
                        const int filas = tabla->getTableListBoxModel()->getNumRows();
                        auto pulsar = [&] (KP k)
                        {
                            auto encima = ed.getChildComponent (ed.getNumChildComponents() - 1);
                            encima->keyPressed (k);
                        };
                        buscar<juce::TextButton> (ed, [] (auto& b) { return b.getButtonText().startsWith ("Asignar"); })->onClick();
                        const auto deQuien = Shortcuts::commandFor (id, KP (KP::F9Key));
                        const auto otra = Shortcuts::keysOf (id, Cmd::playStop)[0];
                        pulsar (otra);
                        r.esperar (50);
                        guardar (ed, "26-atajo-ocupado.png");
                        ver (Shortcuts::commandFor (id, otra) == Cmd::playStop, "una tecla ocupada no cambia hasta confirmar");
                        pulsar (KP (KP::returnKey));
                        r.esperar (100);
                        ver (filas == 1 && deQuien == Cmd::showMarkers && Shortcuts::commandFor (id, otra) == Cmd::showMarkers, "y al confirmar pasa a la nueva", juce::String (filas));
                        texto->setText ({});
                        r.esperar (50);
                    }
                    guardar (ed, "25-atajos.png");
                    ed.setLookAndFeel (nullptr);
                    Shortcuts::removeOwn (id);
                    Shortcuts::removeOwn (traido);
                    Shortcuts::saveOwn (ajustes);
                    ver (Dialogs::getShortcutProfile (studio.getEngine()) == "protools" && Shortcuts::getProfileIds().size() == deFabrica, "borrado el propio, vuelve a uno de fabrica");
                    Dialogs::setShortcutProfile (studio.getEngine(), antes);
                    Shortcuts::applyProfile (commands, antes);
                }
                {
                    MarkerList lista (ctx);
                    lista.setLookAndFeel (&ctx.lnf);
                    r.esperar (500);
                    guardar (lista, "21-lista.png");
                    auto tabla = buscar<juce::TableListBox> (lista);
                    ver (tabla != nullptr && tabla->getTableListBoxModel()->getNumRows() == 3, "la lista muestra los tres marcadores");
                    if (tabla != nullptr)
                    {
                        juce::SparseSet<int> todas;
                        todas.addRange ({ 0, 3 });
                        tabla->setSelectedRows (todas);
                        r.esperar (50);
                        Markers::setColour (*Markers::getAll (e)[0], juce::Colour (0xff9b6fd6));
                        r.esperar (400);
                        ver (tabla->getNumSelectedRows() == 3, "cambiar un color no pierde lo seleccionado", juce::String (tabla->getNumSelectedRows()));
                        Markers::setColour (*Markers::getAll (e)[0], {});
                    }
                    lista.setLookAndFeel (nullptr);
                }
                if (ciclos.size() == 2)
                {
                    ExportComponent ex (ctx, { 0.0, 0.0, false, ciclos[1]->itemID });
                    ex.setLookAndFeel (&ctx.lnf);
                    auto j = ex.job();
                    ver (j.what == Exporter::What::cycles && j.cycles.size() == 1 && j.cycles[0] == ciclos[1]->itemID && j.mix && j.tracks.isEmpty(), "exportar desde un marcador: esa pieza y la mezcla");
                    buscar<juce::TextButton> (ex, [] (auto& b) { return b.getButtonText() == "Stems"; })->onClick();
                    j = ex.job();
                    ver (j.mix && j.tracks.size() == Exporter::stems (e).size() && j.tracks.contains (mus->itemID) && ! j.tracks.contains (loc->itemID), "boton Stems", juce::String (j.tracks.size()));
                    ex.addToQueue();
                    ver (Exporter::queue (e).size() == 1 && Exporter::queue (e)[0].tracks.size() == j.tracks.size(), "anadir a la cola");
                    guardar (ex, "22-exportar.png");
                    {
                        // Los tres modos de nivel
                        auto nivel = buscar<juce::ComboBox> (ex, [] (auto& c) { return c.getText().contains ("techo de pico"); });
                        auto norma = buscar<juce::ComboBox> (ex, [] (auto& c) { return c.getText().contains ("dBTP)"); });
                        ver (nivel != nullptr && norma != nullptr && norma->isEnabled() && ex.job().level == Exporter::Level::loudness, "exportar: propone la sonoridad de la sesion");
                        if (nivel != nullptr && norma != nullptr)
                        {
                            nivel->setSelectedId (2, juce::sendNotificationSync);
                            ver (ex.job().level == Exporter::Level::peak && ! norma->isEnabled() && ex.job().truePeak == -1.0f, "exportar: en solo pico, la norma no cuenta y el techo si");
                            guardar (ex, "22b-exportar-pico.png");
                            nivel->setSelectedId (3, juce::sendNotificationSync);
                            ver (ex.job().level == Exporter::Level::none, "exportar: o sin normalizar");
                            nivel->setSelectedId (1, juce::sendNotificationSync);
                        }
                    }

                    // Con la ventana de progreso de verdad (se ve un momento en la pantalla): solo si se pide
                    if (argc > 2 && juce::String (argv[2]) == "exportar")
                    {
                        buscar<juce::TextButton> (ex, [] (auto& b) { return b.getButtonText() == "Exportar la cola"; })->onClick();
                        guardar (ex, "23-exportado.png");
                        ver (dir.getChildFile ("Exportaciones").getNumberOfChildFiles (juce::File::findFilesAndDirectories) == 1 + j.tracks.size(), "exportar la cola desde la ventana");
                    }
                    ex.setLookAndFeel (nullptr);
                }
                {
                    ExportComponent ex (ctx, { 1.0, 4.0, true, {} });
                    const auto j = ex.job();
                    ver (j.what == Exporter::What::range && cerca (j.end, 4.0) && ! j.tracks.isEmpty(), "con un tramo marcado se propone, y recuerda lo ultimo");
                }
            }

            // Alturas
            r.arrastrar (100, fila (1) + 83, 100, fila (1) + 83 + 60);
            ver (EditView::trackH (*loc) == 146 && EditView::trackH (*inv) == 86, "arrastrar el borde cambia la altura de esa pista", juce::String (EditView::trackH (*loc)));
            foto ("15-alturas.png");
            r.arrastrar (100, fila (1) + 143, 100, fila (1) + 143 - 92, juce::ModifierKeys::ctrlModifier);
            ver (EditView::trackH (*loc) == 54 && EditView::trackH (*mus) == 54, "con Ctrl, la de todas", juce::String (EditView::trackH (*mus)));
            foto ("16-bajas.png");
            vista->setAllTrackHeights (86);
            r.esperar (100);
            ver (std::abs (inicio (cl) - 1.0) < 1.0e-6, "nada se ha movido por el camino");
        }

        // --- Tramos (0.7)
        {
            auto info = buscar<InfoBar> (main);
            auto etiqueta = [&] (int n) { std::vector<juce::Label*> l; for (auto h : info->getChildren()) if (auto x = dynamic_cast<juce::Label*> (h); x != nullptr && x->isEditable()) l.push_back (x); return l[(size_t) n]; };
            const int clipsAntes = loc->getClips().size();
            r.clic (x (3), fila (1) + 10);
            r.esperar (900);
            ver (etiqueta (0)->getText() == "00:00:01:00" && etiqueta (1)->getText() == "00:00:10:00", "barra de informacion: TC del clip", etiqueta (0)->getText() + " " + etiqueta (1)->getText());
            etiqueta (0)->setText ("00:00:03:00", juce::sendNotificationSync);
            etiqueta (1)->setText ("00:00:05:00", juce::sendNotificationSync);
            r.esperar (900);
            ver (etiqueta (0)->getText() == "00:00:03:00" && etiqueta (1)->getText() == "00:00:05:00" && loc->getClips().size() == clipsAntes, "escribir inicio y final selecciona un tramo, sin dividir nada");
            foto ("9-tramo.png");
            commands.invokeDirectly (Cmd::invertPolarity, false);
            r.esperar (100);
            ver (loc->getClips().size() == clipsAntes + 2 && ClipGain::isInverted (*loc->getClips()[1]) && ! ClipGain::isInverted (*loc->getClips()[0]), "polaridad: solo el tramo");
            foto ("10-polaridad.png");      // pinta por primera vez los clips nuevos: pide su onda
            r.esperar (100);
            foto ("10-polaridad.png");
            e.getUndoManager().undo();
            r.esperar (100);
            ver (loc->getClips().size() == clipsAntes && ! ClipGain::isInverted (*loc->getClips()[0]), "un solo deshacer");
            r.arrastrar (x (12), fila (1) + 40, x (14), fila (2) + 40);
            ver (etiqueta (0)->getText().startsWith ("00:00:12") && etiqueta (1)->getText().startsWith ("00:00:14"), "arrastrar en vacio selecciona un tramo");
            r.arrastrar (x (4), fila (1) + 40, x (6), fila (1) + 40, juce::ModifierKeys::altModifier);
            commands.invokeDirectly (Cmd::deleteSelection, false);
            r.esperar (100);
            ver (loc->getClips().size() == clipsAntes + 1 && std::abs (loc->getClips()[0]->getPosition().getEnd().inSeconds() - 4.0) < 0.001, "Alt + arrastrar sobre un clip y Supr: borra ese trozo");
            e.getUndoManager().undo();
            r.esperar (100);
            r.clic (x (20), fila (1) + 40);
            cl = loc->getClips().getFirst();
        }

        // --- Automatizacion (S2d)
        {
            using A = Automation;
            auto& vol = *loc->getVolumePlugin()->volParam;
            auto& c = vol.getCurve();
            auto num = [&] { return c.getNumPoints(); };
            auto cuando = [&] (int i) { return c.getPointTime (i).inSeconds(); };
            auto en = [&] (te::AutomatableParameter& p, double t) { return p.getCurve().getValueAt (te::TimePosition::fromSeconds (t)); };
            for (auto k : { mus, inv, dia }) A::setLanes (*k, {});
            r.clic (x (20), fila (1) + 40);     // fuera del clip: elige la pista
            commands.invokeDirectly (Cmd::toggleAutoLanes, false);
            r.esperar (200);
            ver (A::lanes (*loc).size() == 1 && A::lanes (*loc)[0] == A::key (vol) && A::lanes (*mus).isEmpty(), "ver la automatizacion: carril de volumen en la pista elegida");
            const float carril = fila (1) + 86, abajo = carril + 58 - 6, arriba = carril + 6;

            r.clic (x (12), carril + 20);
            ver (num() == 1 && std::abs (cuando (0) - 12.0) < 0.03, "clic en el carril: punto nuevo", juce::String (num()));
            r.clic (x (16), carril + 20);
            r.arrastrar (x (16), carril + 20, x (18), abajo);
            ver (num() == 2 && std::abs (cuando (1) - 18.0) < 0.05 && c.getPointValue (1) < 0.01f, "arrastrar un punto", juce::String (cuando (1)));
            const float v0 = c.getPointValue (0);
            r.arrastrar (x (5), carril + 20, x (5), arriba + 2);
            ver (num() == 2 && c.getPointValue (0) > v0 + 0.1f, "arrastrar la linea la mueve entera", juce::String (c.getPointValue (0)));
            e.getUndoManager().undo();
            ver (num() == 2 && std::abs (c.getPointValue (0) - v0) < 1.0e-4f, "deshacer: un solo paso");

            r.arrastrar (x (13), carril + 40, x (14), carril + 40, juce::ModifierKeys::altModifier);
            const float dentro = en (vol, 13.5), fuera = en (vol, 12.5);
            r.arrastrar (x (13.5), carril + 40, x (13.5), carril + 30);
            ver (en (vol, 13.5) > dentro + 0.1f && std::abs (en (vol, 12.5) - fuera) < 1.0e-3f, "Alt + arrastrar marca un tramo y moverlo no toca lo de fuera");
            foto ("7-automatizacion.png");
            commands.invokeDirectly (Cmd::deleteSelection, false);
            ver (loc->getClips().size() > 0 && std::abs (en (vol, 12.5) - fuera) < 1.0e-3f, "Supr quita el tramo y no los clips");
            const int n = num();
            r.clic (x (12), carril + 20, 0, 2);
            ver (num() == n - 1, "doble clic quita el punto");

            // El mute: se pinta
            auto mu = A::ensureMute (*loc);
            A::setLanes (*loc, { A::key (*mu->param) });
            r.esperar (200);
            r.arrastrar (x (4), carril + 30, x (6), carril + 30);
            ver (en (*mu->param, 5.0) > 0.5f && en (*mu->param, 3.5) < 0.5f && en (*mu->param, 6.5) < 0.5f, "mute: arrastrar calla el tramo");
            r.arrastrar (x (6), carril + 30, x (8), carril + 30);
            ver (en (*mu->param, 7.0) > 0.5f && en (*mu->param, 8.5) < 0.5f, "mute: arrastrar el borde lo alarga");
            foto ("8-automute.png");

            // Un clip se la lleva
            r.arrastrar (x (3), fila (1) + 10, x (5), fila (1) + 10);
            ver (std::abs (inicio (cl) - 3.0) < 1.0e-6 && en (*mu->param, 9.0) > 0.5f && en (*mu->param, 4.5) < 0.5f, "arrastrar un clip lleva su automatizacion");
            e.getUndoManager().undo();
            r.esperar (60);
            ver (std::abs (inicio (cl) - 1.0) < 1.0e-6 && en (*mu->param, 5.0) > 0.5f, "un solo deshacer: vuelven el clip y su automatizacion");
            commands.invokeDirectly (Cmd::toggleAutoLanes, false);
            r.esperar (200);
            ver (A::lanes (*loc).isEmpty() && A::hasAny (e, loc), "ocultar los carriles no borra las curvas");
        }

        commands.invokeDirectly (Cmd::toggleMixer, false);
        r.esperar (600);
        foto ("6-mezcla.png");
        {
            auto mezclador = buscar<MixerView> (main);
            auto borde = [&] (int px) { return main.getLocalPoint (mezclador, juce::Point<int> (4 + px, 300)).toFloat(); };
            const int extra = MeterStyle::channelWidth() - 34;     // lo que anade el medidor ancho
            r.arrastrar (borde (200 + 2 * extra).x, borde (0).y, borde (300 + 2 * extra).x, borde (0).y);
            const int ancho = e.state.getProperty ("txMixerWidth", 100);
            ver (std::abs (ancho - 150) <= 1, "mezclador: arrastrar el borde ensancha los canales", juce::String (ancho));
            foto ("17-ancho.png");
            r.arrastrar (borde (2 * (ancho + extra)).x, borde (0).y, borde (0).x, borde (0).y);
            foto ("18-estrecho.png");
            ver ((int) e.state["txMixerWidth"] == 84, "y tiene un minimo", e.state["txMixerWidth"].toString());
            r.clic (borde (84 + extra).x, borde (0).y, 0, 2);
            ver ((int) e.state["txMixerWidth"] == 100, "doble clic: el de siempre", e.state["txMixerWidth"].toString());

            // Escucha
            commands.invokeDirectly (Cmd::monitorDim, false);
            r.esperar (300);
            auto esDim = [] (juce::TextButton& b) { return b.getButtonText() == "Dim"; };
            auto arriba = buscar<juce::TextButton> (*buscar<TransportBar> (main), esDim), abajo = buscar<juce::TextButton> (*mezclador, esDim);
            ver (arriba != nullptr && abajo != nullptr && arriba->getToggleState() && abajo->getToggleState() && Monitor::get().dim, "escucha: Dim se enciende en el transporte y en el mezclador");
            foto ("24-escucha.png");
            {
                auto& ajustes = studio.getEngine().getPropertyStorage().getPropertiesFile();
                const auto antes = MeterStyle::get();
                auto med = buscar<LevelMeter> (*mezclador);
                MeterStyle::set ({ 0, "dbfs" }, ajustes);
                r.esperar (50);
                const int estrecho = med->getWidth();
                MeterStyle::Settings s { 2, "ebu", juce::Colour (0xff4f8be0), juce::Colour (0xfff0e060), juce::Colour (0xffff8c1a), -20.0f, -9.0f, false };
                MeterStyle::set (s, ajustes);
                r.esperar (150);
                ver (estrecho == 34 && med->getWidth() == 76, "medidores mas anchos al momento", juce::String (med->getWidth()));
                MeterStyle::load (ajustes);
                ver (MeterStyle::get() == s, "ancho, unidades y colores se recuerdan");
                foto ("27-medidores.png");

                bool cabe = true, cero = true;
                for (auto& u : MeterStyle::units())
                    for (float alto : { 120.0f, 300.0f, 700.0f })
                    {
                        const auto m = LevelMeter::marks (u, alto);
                        cero = cero && ((float) -u.offset > u.top - 0.5f || std::find (m.begin(), m.end(), 0) != m.end());
                        for (size_t i = 1; i < m.size(); ++i)
                            cabe = cabe && alto * (u.toProportion ((float) (m[i - 1] - u.offset)) - u.toProportion ((float) (m[i] - u.offset))) > 12.0f;
                    }
                ver (cabe && cero, "la escala lleva su cero en todas las unidades y las cifras no se pisan");
                for (auto id : { "k14", "lufsm", "vu18", "ppm" })
                {
                    auto otro = antes;
                    otro.width = 2;
                    otro.unit = id;
                    MeterStyle::set (otro, ajustes);
                    r.esperar (100);
                    ver (juce::String (id) == MeterStyle::unit().id && MeterDetector::kind() == MeterStyle::unit().kind, "al elegir la unidad cambia lo que se mide", id);
                    foto (("47-medidor-" + juce::String (id) + ".png").toRawUTF8());
                }
                MeterStyle::set (antes, ajustes);
                r.esperar (100);

                HelpCatalog ayuda;
                AppContext ctx { studio, commands, ayuda, main.getLookAndFeel() };
                MeterSettings aj (ctx);
                aj.setLookAndFeel (&ctx.lnf);
                aj.setSize (760, 600);
                r.esperar (400);
                if (capturas != juce::File())
                {
                    auto f = capturas.getChildFile ("28-ajustes-medidores.png");
                    f.deleteFile();
                    juce::FileOutputStream o (f);
                    juce::PNGImageFormat().writeImageToStream (aj.createComponentSnapshot (aj.getLocalBounds()), o);
                }
                aj.setLookAndFeel (nullptr);
            }
            const auto pd = main.getLocalPoint (abajo, abajo->getLocalBounds().getCentre()).toFloat();
            r.clic (pd.x, pd.y);
            ver (! Monitor::get().dim, "y se apaga con un clic");

            // Dialogo de pistas
            commands.invokeDirectly (Cmd::addTracks, false);
            r.esperar (300);
            juce::Component* dialogo = nullptr;
            for (int i = juce::Desktop::getInstance().getNumComponents(); --i >= 0;)
                if (auto w = dynamic_cast<juce::DialogWindow*> (juce::Desktop::getInstance().getComponent (i))) dialogo = w->getContentComponent();
            const int antes = te::getAudioTracks (e).size();
            if (dialogo != nullptr)
            {
                std::vector<juce::Slider*> n;
                std::vector<juce::TextEditor*> nombres;
                juce::TextButton* crear = nullptr;
                for (auto h : dialogo->getChildren())
                {
                    if (auto s = dynamic_cast<juce::Slider*> (h)) n.push_back (s);
                    if (auto s = dynamic_cast<juce::TextEditor*> (h)) nombres.push_back (s);
                    if (auto s = dynamic_cast<juce::TextButton*> (h); s != nullptr && s->getButtonText().startsWith ("Crear")) crear = s;
                }
                n[0]->setValue (2, juce::sendNotificationSync);
                n[3]->setValue (1, juce::sendNotificationSync);
                nombres[0]->setText ("Doblaje");
                ver (crear->getButtonText() == "Crear 3 pistas", "nuevas pistas: el boton dice cuantas", crear->getButtonText());
                if (capturas != juce::File())
                {
                    auto f = capturas.getChildFile ("19-pistas.png");
                    f.deleteFile();
                    juce::FileOutputStream o (f);
                    juce::PNGImageFormat().writeImageToStream (dialogo->createComponentSnapshot (dialogo->getLocalBounds()), o);
                }
                crear->triggerClick();
                r.esperar (400);
            }
            ver (te::getAudioTracks (e).size() == antes + 3 && pista ("Doblaje 2") != nullptr, "nuevas pistas desde el dialogo");
            e.getUndoManager().undo();
            r.esperar (300);
            ver (te::getAudioTracks (e).size() == antes, "y un deshacer las quita");
        }

        // --- Lista de plugins: categorias, orden y buscador
        {
            juce::String elegido;
            using K = PluginPicker::Kind;
            const auto uno = [&] (const char* nombre, const char* casa, const char* categoria, K clase)
            { return PluginPicker::Item { T (nombre), T (casa), PluginTypes::of (categoria, T (nombre), clase == K::instrument), clase, [&elegido, nombre] { elegido = T (nombre); }, {} }; };
            const std::vector<PluginPicker::Item> todos { uno ("Compresor", "TxSound", "Fx|Dynamics", K::basic), uno ("Reverb", "TxSound", "Fx|Reverb", K::basic), uno ("Saturn 2", "FabFilter", "Fx|Distortion", K::vst3),
                uno ("TxSound Ducker", "TxSound", "Fx|Dynamics", K::txsound), uno ("Pro-C 2", "FabFilter", "Fx|Dynamics", K::vst3), uno ("TxSound DeNoise", "TxSound", "Fx|Restoration", K::txsound), uno ("Decapitator", "Soundtoys", "Fx|Distortion", K::vst3) };
            auto& ajustes = studio.getEngine().getPropertyStorage().getPropertiesFile();
            ajustes.removeValue ("txPluginKind");
            ajustes.removeValue ("txPluginOrder");
            PluginPicker lista ("Insert B", todos, [] {}, false, &ajustes);
            const auto son = [&] (std::initializer_list<const char*> s) { juce::StringArray a; for (auto x : s) a.add (T (x)); return lista.shown() == a; };
            const auto grupos = [&] (std::initializer_list<const char*> s) { juce::StringArray a; for (auto x : s) a.add (T (x)); return lista.groups() == a; };
            const auto que = [&] { return lista.shown().joinIntoString (", ") + " | " + lista.groups().joinIntoString (", "); };
            ver (son ({ "TxSound DeNoise", "TxSound Ducker", "Compresor", "Reverb", "Pro-C 2", "Saturn 2", "Decapitator" }) && grupos ({ "TxSound", "Básicos de Studio", "FabFilter", "Soundtoys" }), "plugins: todos, por fabricante", que());
            lista.setKind (K::basic);
            ver (son ({ "Compresor", "Reverb" }), "la categoria Basicos", que());
            lista.setKind (K::vst3);
            ver (son ({ "Pro-C 2", "Saturn 2", "Decapitator" }), "la categoria VST3", que());
            lista.setKind (K::txsound);
            ver (son ({ "TxSound DeNoise", "TxSound Ducker" }), "la categoria TxSound", que());
            lista.setKind ({});
            lista.setOrder (PluginPicker::Order::type);
            ver (son ({ "Compresor", "Pro-C 2", "TxSound Ducker", "Reverb", "Decapitator", "Saturn 2", "TxSound DeNoise" })
                  && grupos ({ "Dinámica", "Reverb", "Saturación y distorsión", "Restauración y ruido" }), "por tipo de efecto", que());
            if (capturas != juce::File()) { auto f = capturas.getChildFile ("50-plugins.png"); f.deleteFile(); juce::FileOutputStream o (f); juce::PNGImageFormat().writeImageToStream (lista.createComponentSnapshot (lista.getLocalBounds(), true, 1.5f), o); }
            lista.setOrder (PluginPicker::Order::name);
            ver (lista.shown()[0] == "Compresor" && lista.shown()[6] == "TxSound Ducker" && lista.groups().isEmpty(), "por nombre, sin titulos", que());
            lista.setKind (K::vst3);
            {
                PluginPicker otra ("Insert C", todos, [] {}, false, &ajustes);
                ver (otra.shown() == lista.shown() && otra.groups().isEmpty(), "recuerda la categoria y el orden", otra.shown().joinIntoString (", "));
                auto con = todos;
                con.push_back (uno ("Kontakt", "Native Instruments", "Instrument|Sampler", K::instrument));
                PluginPicker instr ("Elegir instrumento", con, [] {}, false, &ajustes);
                ver (instr.shown() == juce::StringArray ("Kontakt"), "en una pista de instrumento, primero los instrumentos", instr.shown().joinIntoString (", "));
            }
            lista.setKind ({});
            lista.setOrder (PluginPicker::Order::maker);
            lista.setFilter ("compr");
            ver (son ({ "Compresor" }), "buscador: por parte del nombre", que());
            lista.setFilter ("fabfil sat");
            ver (son ({ "Saturn 2" }), "buscador: fabricante y nombre a la vez", que());
            lista.setFilter ("dinamica");
            ver (lista.shown().size() == 3, "buscador: por tipo de efecto, sin tildes", que());
            lista.setFilter ("BASICOS");
            ver (lista.shown().size() == 2, "buscador: sin tildes ni mayusculas", que());
            lista.setFilter ("no existe");
            ver (lista.shown().isEmpty(), "buscador: si no hay nada, lista vacia");
            lista.setFilter ("duck");
            lista.chooseSelected();
            r.esperar (150);
            ver (elegido == "TxSound Ducker", "Intro pone el primero que coincide", elegido);
            ajustes.removeValue ("txPluginKind");
            ajustes.removeValue ("txPluginOrder");
            ver (PluginTypes::of ("Fx", "ValhallaVintageVerb", false) == "Reverb" && PluginTypes::of ("Fx|EQ|Dynamics", "SSL", false) == "Tira de canal" && PluginTypes::of ("Fx", "Gullfoss", false) == "Otros"
                  && PluginTypes::all().contains (PluginTypes::of ("Fx|Fx Pitch Shift", "TxSound Pitch", false)), "el tipo sale de la categoria o del nombre");
        }

        // --- Ventanas de plugins: al cerrar una, las demas siguen delante de Studio
        {
            juce::DocumentWindow estudio ("Studio", juce::Colours::black, juce::DocumentWindow::allButtons);
            estudio.setUsingNativeTitleBar (true);
            estudio.setBounds (-7000, 0, 900, 600);
            estudio.setVisible (true);
            PluginWindow::setMainWindow (&estudio);
            std::vector<te::Plugin::Ptr> puestos;
            std::vector<std::unique_ptr<PluginWindow>> v;
            for (auto info : Basics::all())
            {
                if (v.size() == 3) break;
                auto p = Basics::create (e, info->type);
                TrackHelpers::insertPluginAt (mus->pluginList, p, (int) puestos.size(), false);
                p->windowState->lastWindowBounds = juce::Rectangle<int> (-6900 + 100 * (int) v.size(), 50, 400, 300);
                puestos.push_back (p);
                v.push_back (std::make_unique<PluginWindow> (*p));
                v.back()->show();
            }
            r.esperar (100);
            ver (WindowOwner::get (*v[0]) == &estudio && WindowOwner::get (*v[2]) == &estudio, "las ventanas de plugins dependen de la de Studio");
            v.erase (v.begin() + 1);
            estudio.toFront (false);
            r.esperar (300);
            ver (WindowOwner::isAbove (*v[0], estudio) && WindowOwner::isAbove (*v[1], estudio) && v[0]->isVisible() && v[1]->isVisible(), "al cerrar una, las otras siguen a la vista, delante de Studio");
            v.clear();
            PluginWindow::setMainWindow (nullptr);
            for (auto& p : puestos) p->removeFromParent();
            r.esperar (100);
        }

        // --- Cargar un plugin lento: el aviso esta puesto mientras trabaja, y se va
        {
            bool hecho = false, avisaba = false;
            const int ventanas = juce::Desktop::getInstance().getNumComponents();
            int durante = 0;
            PluginHosting::load ("Kontakt", nullptr, [&] { hecho = true; avisaba = PluginHosting::isLoading(); durante = juce::Desktop::getInstance().getNumComponents(); });
            ver (PluginHosting::isLoading() && ! hecho, "cargar un instrumento: primero se pone el aviso");
            r.esperar (300);
            ver (hecho && avisaba && durante == ventanas + 1 && ! PluginHosting::isLoading() && juce::Desktop::getInstance().getNumComponents() == ventanas, "y al acabar desaparece");
        }

        // --- Teclado: el nombre de las teclas espanolas y las americanas de los perfiles
        {
            using KP = juce::KeyPress;
            const auto texto = [] (int codigo, int mods, juce::juce_wchar letra) { return Shortcuts::keyText (KP (codigo, mods, letra)); };
            const int ctrl = juce::ModifierKeys::commandModifier, mayus = juce::ModifierKeys::shiftModifier;
            ver (texto (0xf1, 0, 0xf1) == T ("Ñ") && texto (0xd1, ctrl, 0) == T ("Ctrl + Ñ") && texto (0xe7, mayus, 0xc7) == T ("Mayús + Ç") && texto (0xba, 0, 0xba) == T ("º") && texto (0xa1, 0, 0xa1) == T ("¡"),
                 "la ñ, la ç, º y ¡ salen con su nombre", texto (0xf1, 0, 0xf1));
            ver (texto ('7', mayus, '/') == T ("Mayús + 7"), "Mayus + 7 no se confunde con la barra", texto ('7', mayus, '/'));

            const auto id = Shortcuts::createOwn ("Teclado", "protools");
            Shortcuts::addKey (id, Cmd::split, KP (0xf1, 0, 0xf1));
            Shortcuts::addKey (id, Cmd::normalize, KP ('7', mayus, '/'));
            auto& ajustes = studio.getEngine().getPropertyStorage().getPropertiesFile();
            Shortcuts::saveOwn (ajustes);
            Shortcuts::loadOwn (ajustes);
            Shortcuts::applyProfile (commands, id);
            ver (commands.getKeyMappings()->findCommandForKeyPress (KP (0xf1, 0, 0xf1)) == Cmd::split && commands.getKeyMappings()->findCommandForKeyPress (KP ('7', mayus, '/')) == Cmd::normalize,
                 "guardadas y recuperadas, funcionan");
            juce::String enMenu;
            for (int i = 0; i < main.getMenuBarNames().size() && enMenu.isEmpty(); ++i)
            {
                const auto m = main.getMenuForIndex (i, {});
                for (juce::PopupMenu::MenuItemIterator x (m, true); x.next();) if (x.getItem().itemID == Cmd::split) enMenu = x.getItem().shortcutKeyDescription;
            }
            ver (enMenu.contains (T ("Ñ")) && ! enMenu.contains ("#"), "y el menu las ensena bien", enMenu);
            Shortcuts::removeOwn (id);
            Shortcuts::saveOwn (ajustes);
            Shortcuts::applyProfile (commands, "protools");

            if (KeyboardLayout::isSpanish())
            {
                juce::StringArray mal;
                for (auto& p : Shortcuts::getProfileIds())
                    for (int c = Cmd::newSession; c <= Cmd::lastCommand; ++c)
                        for (auto& k : Shortcuts::keysOf (p, c))
                            if (KeyboardLayout::adapt (k) != k || juce::String ("[];/=\\{}").containsChar ((juce::juce_wchar) k.getKeyCode())) mal.add (p + ": " + Shortcuts::keyText (k));
                ver (mal.isEmpty(), "en un teclado espanol, todas las teclas de los perfiles se pueden pulsar", mal.joinIntoString (", "));
                ver (Shortcuts::keysOf ("logic", Cmd::gotoTimecode).contains (KP ('7', mayus, 0)), "la barra de Logic es Mayus + 7");
                std::printf ("      Pro Tools, ampliar: %s;  mesa: %s;  Logic, seguir: %s\n", Shortcuts::keyText (Shortcuts::keysOf ("protools", Cmd::zoomIn)[0]).toRawUTF8(),
                             Shortcuts::keyText (Shortcuts::keysOf ("protools", Cmd::toggleMixer)[0]).toRawUTF8(), Shortcuts::keyText (Shortcuts::keysOf ("logic", Cmd::cycleScroll)[0]).toRawUTF8());
            }
        }

        // --- Donde se tapan dos sonidos
        {
            auto a = std::make_unique<BasicPlugin::Scope>(), b = std::make_unique<BasicPlugin::Scope>();
            SpectrumTrace ta, tb;
            ClashFinder choque;
            const auto llenar = [] (BasicPlugin::Scope& s, std::initializer_list<double> tonos)
            {
                juce::AudioBuffer<float> x (1, 4800);
                for (int i = 0; i < 4800; ++i) { float v = 0; for (auto f : tonos) v += 0.2f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * f * i / 48000.0); x.setSample (0, i, v); }
                s.push (x, 0, 4800, 1);
            };
            for (int i = 0; i < 40; ++i) { llenar (*a, { 200, 2000 }); llenar (*b, { 2000, 7000 }); ta.tick (*a); tb.tick (*b); choque.tick (ta, tb, 48000.0); }
            ver (std::abs (choque.worst() - 2000.0f) < 300.0f, "dos sonidos se tapan donde coinciden", juce::String (choque.worst(), 0) + " Hz");
            for (int i = 0; i < 200; ++i) { llenar (*a, { 200 }); llenar (*b, { 7000 }); ta.tick (*a); tb.tick (*b); choque.tick (ta, tb, 48000.0); }
            ver (choque.worst() == 0.0f, "y donde no coinciden, no", juce::String (choque.worst(), 0));
        }

        // --- Editor de canal
        {
            auto editorDe = []() -> ChannelEditor*
            {
                for (int i = 0; i < juce::TopLevelWindow::getNumTopLevelWindows(); ++i)
                    if (auto w = juce::TopLevelWindow::getTopLevelWindow (i); w != nullptr && w->isVisible())
                        if (auto c = buscar<ChannelEditor> (*w)) return c;
                return nullptr;
            };
            auto guardar = [&] (juce::Component& c, const char* nombre)
            {
                if (capturas == juce::File()) return;
                auto f = capturas.getChildFile (nombre);
                f.deleteFile();
                juce::FileOutputStream o (f);
                juce::PNGImageFormat().writeImageToStream (c.createComponentSnapshot (c.getLocalBounds()), o);
            };
            ver (editorDe() == nullptr, "el editor de canal empieza cerrado");
            for (auto h : main.getChildren()) if (auto v = dynamic_cast<EditView*> (h)) v->selectTrack (mus);       // debajo de la mesa, que es lo que se ve
            commands.invokeDirectly (Cmd::channelEditor, false);
            r.esperar (300);
            auto ed = editorDe();
            ver (ed != nullptr && ed->getTrack() == mus && ed->getPlugin() == nullptr, "se abre con la pista elegida; sin inserts, ofrece los basicos");

            if (ed != nullptr)
            {
                guardar (*ed, "60-canal-vacio.png");
                const auto f = sinAyuda (*ed);
                ver (f.isEmpty(), "ayuda: todo el editor de canal", f.joinIntoString ("; "));
                auto pulsar = [&] (const juce::String& nombre)
                {
                    auto b = buscar<juce::Button> (*ed, [&] (juce::Button& c) { return c.getName() == nombre; });
                    if (b != nullptr) b->triggerClick();
                    r.esperar (300);
                    return b != nullptr;
                };
                const int ventanas = PluginWindow::numOpen();
                ver (pulsar (T ("Ecualizador dinámico")) && dynamic_cast<BasicDynamicEq*> (ed->getPlugin()) != nullptr && TrackHelpers::getInserts (mus->pluginList).size() == 1 && PluginWindow::numOpen() == ventanas,
                     "un clic pone el basico y se edita ahi mismo, sin otra ventana");

                if (auto p = dynamic_cast<BasicDynamicEq*> (ed->getPlugin()))
                {
                    Sidechain::setSource (*p, loc);
                    p->apply (p->info().presets[1]);
                    juce::Random az (3);
                    float z1[3] {}, z2[3] {};
                    for (int k = 0; k < 30; ++k)
                    {
                        juce::AudioBuffer<float> x (3, 1600);       // musica: ruido que cae; voz: ruido centrado en 1,5 kHz
                        for (int i = 0; i < 1600; ++i)
                        {
                            const float n = az.nextFloat() - 0.5f, m = az.nextFloat() - 0.5f;
                            z1[0] += (n - z1[0]) * 0.12f; z2[0] += (m - z2[0]) * 0.25f; z2[1] += (z2[0] - z2[1]) * 0.12f;
                            x.setSample (0, i, z1[0] * 0.8f);
                            x.setSample (1, i, (z2[0] - z2[1]) * 0.9f);
                        }
                        p->after.push (x, 0, 1600, 1);
                        p->keyed.push (x, 0, 1600, 1, 1);
                        for (int b = 0; b < 3; ++b) { p->bandLevel[(size_t) b] = -34.0f + 4.0f * (float) b; p->bandGain[(size_t) b] = p->get (4 * b + 3) * 0.7f; }
                        r.esperar (33);
                    }
                    guardar (*ed, "61-canal-eq-dinamica.png");
                }

                if (auto mas = buscar<juce::TextButton> (*ed, [] (juce::TextButton& b) { return b.getButtonText() == "+"; })) { mas->triggerClick(); r.esperar (200); }
                ver (ed->getPlugin() == nullptr && pulsar ("Ducker") && dynamic_cast<BasicDucker*> (ed->getPlugin()) != nullptr && TrackHelpers::getInserts (mus->pluginList).size() == 2, "«+» anade otro detras");
                r.esperar (200);
                guardar (*ed, "62-canal-ducker.png");

                // Quitarlo por fuera y pasar de pista
                te::Plugin::Ptr quitado (ed->getPlugin());
                quitado->removeFromParent();
                r.esperar (300);
                ver (ed->getPlugin() == TrackHelpers::getInserts (mus->pluginList).getLast(), "si se quita el que se ve, ensena otro");
                const auto antes = ed->getTrack();
                if (auto sig = buscar<juce::TextButton> (*ed, [] (juce::TextButton& b) { return b.getButtonText() == T ("▶"); })) { sig->triggerClick(); r.esperar (250); }
                const auto orden = te::getAudioTracks (e);
                ver (orden.indexOf (antes) + 1 == orden.indexOf (ed->getTrack()) || antes == orden.getLast(), "la flecha pasa a la pista siguiente");

                // Comparar en el ecualizador con otra pista
                pulsar ("Ecualizador");
                auto lista = buscar<juce::ComboBox> (*ed, [] (juce::ComboBox& c) { return c.getNumItems() > 0 && c.getItemText (0) == T ("Comparar con…"); });
                ver (lista != nullptr && lista->getNumItems() == orden.size(), "el ecualizador se puede comparar con las demas pistas");
                if (lista != nullptr)
                {
                    lista->setSelectedItemIndex (1, juce::sendNotificationSync);
                    r.esperar (200);
                    ver (ed->getPlugin()->state["txCompare"].toString().isNotEmpty(), "y lo recuerda en la sesion");
                }
                if (te::Plugin::Ptr q = ed->getPlugin()) q->removeFromParent();
                r.esperar (200);
            }

            commands.invokeDirectly (Cmd::channelEditor, false);
            r.esperar (100);
            if (editorDe() != nullptr) { commands.invokeDirectly (Cmd::channelEditor, false); r.esperar (100); }
            ver (editorDe() == nullptr, "la misma orden lo cierra");
            for (auto p : TrackHelpers::getInserts (mus->pluginList)) p->removeFromParent();

            // Desde la mesa, con el boton «e»; y el pan ancho
            auto boton = buscar<juce::TextButton> (main, [] (juce::TextButton& b) { return b.getButtonText() == "e"; });
            auto pan = buscar<juce::Slider> (main, [] (juce::Slider& s) { return HelpCatalog::findTag (&s) == "mix.pan"; });
            ver (pan != nullptr && pan->getWidth() > 80 && pan->getHeight() >= 24, "el pan ocupa todo el ancho del canal", pan != nullptr ? pan->getBounds().toString() : juce::String());
            if (pan != nullptr)
            {
                const double era = pan->getValue();
                const auto p = main.getLocalPoint (pan, pan->getLocalBounds().getCentre()).toFloat();
                r.arrastrar (p.x, p.y, p.x - 25, p.y);
                ver (pan->getValue() < era - 0.3, "y se arrastra a los lados", juce::String (pan->getValue(), 2));
                foto ("63-mesa-pan.png");
                r.clic (p.x, p.y, 0, 2);
                ver (std::abs (pan->getValue()) < 0.001, "doble clic: centro", juce::String (pan->getValue(), 2));
            }
            if (boton != nullptr) boton->triggerClick();
            r.esperar (300);
            ver (boton != nullptr && editorDe() != nullptr, "el boton «e» de un canal lo abre");
            commands.invokeDirectly (Cmd::channelEditor, false);
            r.esperar (100);
            if (editorDe() != nullptr) { commands.invokeDirectly (Cmd::channelEditor, false); r.esperar (100); }
        }

        // --- Plugins basicos: ventanas propias, varias a la vez y sin taparse
        {
            std::vector<te::Plugin::Ptr> puestos;
            std::vector<std::unique_ptr<PluginWindow>> ventanas;
            juce::StringArray sinEditor, tapadas, fuera, sinCurva, vivas;
            const int abiertas = PluginWindow::numOpen();

            for (auto info : Basics::all())
            {
                auto p = Basics::create (e, info->type);
                if (p == nullptr) { sinEditor.add (info->name); continue; }
                TrackHelpers::insertPluginAt (mus->pluginList, p, (int) puestos.size(), false);
                puestos.push_back (p);
                r.esperar (100);
                ventanas.push_back (std::make_unique<PluginWindow> (*p));
                ventanas.back()->show();        // como al abrirla en la mesa
                r.esperar (250);
                auto ed = ventanas.back()->getEditor();
                if (ed == nullptr || ed->getWidth() < 300) sinEditor.add (T (info->name));

                // La grafica tiene que ensenar su curva: puntos de color vivo en la parte de arriba
                if (ed != nullptr)
                {
                    const auto foto = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
                    std::set<int> columnas;
                    for (int x = 14; x < foto.getWidth() - 14; ++x)
                        for (int y = 62; y < 256; ++y)
                            if (const auto c = foto.getPixelAt (x, y); c.getBrightness() > 0.45f && c.getSaturation() > 0.35f) { columnas.insert (x); break; }
                    vivas.add (T (info->name) + " " + juce::String ((int) columnas.size()));
                    if (columnas.size() < 12) sinCurva.add (T (info->name));
                }

                if (capturas != juce::File() && ed != nullptr)
                {
                    auto f = capturas.getChildFile (juce::String ("40-basico-") + info->type + ".png");
                    f.deleteFile();
                    juce::FileOutputStream o (f);
                    juce::PNGImageFormat().writeImageToStream (ed->createComponentSnapshot (ed->getLocalBounds()), o);
                }
            }

            const auto pantalla = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay()->userArea;
            for (size_t i = 0; i < ventanas.size(); ++i)
            {
                if (! pantalla.expanded (8).contains (ventanas[i]->getBounds().getPosition())) fuera.add (juce::String (i));
                for (size_t k = 0; k < i; ++k)
                    if (ventanas[i]->getPosition().getDistanceFrom (ventanas[k]->getPosition()) < 24) tapadas.add (juce::String (k) + "-" + juce::String (i));
            }
            ver (ventanas.size() == 8 && sinEditor.isEmpty(), "los ocho plugins basicos tienen ventana propia", sinEditor.joinIntoString (", "));
            ver (sinCurva.isEmpty(), "y cada uno ensena su curva", vivas.joinIntoString (", "));
            ver (PluginWindow::numOpen() == abiertas + 8, "ocho ventanas de plugins abiertas a la vez", juce::String (PluginWindow::numOpen()));
            ver (tapadas.isEmpty() && fuera.isEmpty(), "ninguna sale justo encima de otra ni fuera de la pantalla", tapadas.joinIntoString (" ") + " | " + fuera.joinIntoString (" "));
            PluginWindow::bringAllToFront();
            r.esperar (100);
            ventanas.clear();
            ver (PluginWindow::numOpen() == abiertas, "y al cerrarlas no queda ninguna");
            for (auto& p : puestos) p->removeFromParent();
            r.esperar (100);
        }

        // --- Sitio libre para una ventana
        {
            const juce::Rectangle<int> sitio (0, 0, 1920, 1040);
            const auto p = PluginWindow::freeSpot (sitio, { 100, 100 }, 500, 400, juce::Array<juce::Rectangle<int>> (juce::Rectangle<int> (90, 90, 600, 400)));
            ver (! juce::Rectangle<int> (p.x, p.y, 500, 400).intersects (juce::Rectangle<int> (90, 90, 600, 400)) && sitio.contains (juce::Rectangle<int> (p.x, p.y, 500, 400)), "una ventana nueva sale al lado de la que hay", p.toString());
            ver (PluginWindow::freeSpot (sitio, { 100, 100 }, 500, 400, {}) == juce::Point<int> (100, 100), "y si no hay otra, donde estaba");
        }

        // --- Ventana de un plugin con llave (Ducker, si esta instalado)
        {
            auto vst = juce::File ("C:\\Program Files\\Common Files\\VST3\\TxSound Ducker.vst3");
            juce::VST3PluginFormat f;
            juce::OwnedArray<juce::PluginDescription> d;
            if (vst.exists()) f.findAllTypesForFile (d, vst.getFullPathName());
            if (! d.isEmpty())
            {
                e.engine.getPluginManager().knownPluginList.addType (*d[0]);
                auto p = e.getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, *d[0]);
                TrackHelpers::insertPluginAt (mus->pluginList, p, 0, false);
                r.esperar (500);
                Sidechain::setSource (*p, loc);
                PluginWindow w (*p);
                r.esperar (300);
                auto ed = w.getEditor();
                auto marco = w.getContentComponent();
                ver (ed != nullptr && marco != nullptr && ed->getParentComponent() == marco && ed->getY() == 28 && marco->getHeight() == ed->getHeight() + 28, "ventana del Ducker: barra de la llave encima del editor");
                auto b = marco != nullptr ? buscar<juce::TextButton> (*marco) : nullptr;
                ver (b != nullptr && b->getButtonText().endsWith ("Locutor"), "y dice cual es", b != nullptr ? b->getButtonText() : juce::String());
                const int ancho = ed->getWidth(), alto = ed->getHeight();
                std::printf ("       (editor %d x %d, se puede cambiar: %d)\n", ancho, alto, ed->allowWindowResizing());
                if (ed->allowWindowResizing())
                {
                    w.setBoundsConstrained (w.getBounds().withSize (w.getWidth() + 120, w.getHeight() + 90));
                    r.esperar (200);
                    ver (ed->getWidth() > ancho && marco->getHeight() == ed->getHeight() + 28 && marco->getWidth() == ed->getWidth(), "cambiar el tamano de la ventana", juce::String (ed->getWidth()) + " x " + juce::String (ed->getHeight()));
                }

                // Nuevo bus de llave desde el menu de la llave: marcar el locutor y crear
                auto menu = keyMenu (*p);
                bool hayNuevo = false;
                for (juce::PopupMenu::MenuItemIterator it (menu); it.next();) hayNuevo = hayNuevo || it.getItem().text.startsWith (T ("Nuevo bus de llave"));
                ver (hayNuevo, "menu de la llave: nuevo bus de llave");
                const int pistasAntes = te::getAudioTracks (e).size(), enviosAntes = Routing::getSends (*loc).size();
                showNewKeyBus (*p);
                r.esperar (300);
                auto aw = dynamic_cast<juce::AlertWindow*> (juce::ModalComponentManager::getInstance()->getModalComponent (0));
                auto marca = aw != nullptr ? buscar<juce::ToggleButton> (*aw, [&] (juce::ToggleButton& t) { return t.getButtonText() == loc->getName(); }) : nullptr;
                auto crear = aw != nullptr ? buscar<juce::TextButton> (*aw, [] (juce::TextButton& t) { return t.getButtonText() == T ("Crear"); }) : nullptr;
                ver (marca != nullptr && crear != nullptr, "dialogo del bus de llave: la pista del locutor y Crear");
                if (marca != nullptr && crear != nullptr)
                {
                    marca->setToggleState (true, juce::sendNotification);
                    crear->triggerClick();
                    r.esperar (400);
                }
                auto llave = Sidechain::source (*p);
                ver (te::getAudioTracks (e).size() == pistasAntes + 1 && llave != nullptr && Routing::isKeyOnly (*llave) && Routing::getSends (*loc).size() == enviosAntes + 1,
                     "bus de llave creado desde el dialogo, con el envio del locutor",
                     juce::String (te::getAudioTracks (e).size() - pistasAntes) + " pistas, llave " + (llave != nullptr ? llave->getName() : juce::String ("-")) + ", envios " + juce::String (Routing::getSends (*loc).size()));
                e.getUndoManager().undo();
                r.esperar (300);
                ver (te::getAudioTracks (e).size() == pistasAntes && Routing::getSends (*loc).size() == enviosAntes, "y un deshacer lo quita");
            }
            if (auto p = mus->pluginList.getPluginsOfType<te::ExternalPlugin>().getFirst()) p->removeFromParent();
            r.esperar (100);
        }

        // --- Grabar con la tarjeta simulada: la onda se ve mientras entra
        {
            commands.invokeDirectly (Cmd::toggleMixer, false);
            auto& tr = e.getTransport();
            auto nueva = TrackHelpers::addAudioTrack (e, false, "Prueba");
            Tarjeta tarjeta (e.engine);
            tr.ensureContextAllocated (true);
            r.esperar (300);
            juce::String entrada;
            for (auto in : e.getAllInputDevices())
                if (auto w = dynamic_cast<te::WaveInputDevice*> (&in->owner); w != nullptr && entrada.isEmpty())
                {
                    entrada = w->getName();
                    w->setMonitorMode (te::InputDevice::MonitorMode::off);
                    TrackHelpers::assignInput (*nueva, w);
                }
            TrackHelpers::setArmed (*nueva, true);
            r.esperar (300);
            tarjeta.poner ([] (double u) { return 0.8f * (float) std::abs (std::sin (u * 4.0)); });
            tarjeta.conectar (tr.getCurrentPlaybackContext());
            tr.setPosition (te::TimePosition::fromSeconds (12.0));
            commands.invokeDirectly (Cmd::record, false);
            tarjeta.hasta (18.0);
            ver (tr.isRecording() && Recorder::live (*nueva), "grabando con la ventana abierta", entrada + " graba " + juce::String ((int) tr.isRecording()) + " onda " + juce::String (Recorder::live (*nueva) ? 1 : 0) + " en " + juce::String (tr.getPosition().inSeconds(), 2));
            r.esperar (60);
            foto ("11-grabando.png");
            tr.stop (true, false);
            tarjeta.stopThread (2000);
            r.esperar (100);
        }

        {
            // Escala de la interfaz y barra de ayuda
            auto& ajustes = studio.getEngine().getPropertyStorage().getPropertiesFile();
            auto ayudaAbajo = buscar<HelpBar> (main);
            ayudaAbajo->show ("edit.ruler");
            foto ("29-ayuda.png");
            const int altoAntes = ayudaAbajo->getHeight();
            UiScale::setHelpSize (22, ajustes);
            ver (ayudaAbajo->getHeight() > altoAntes && ayudaAbajo->getBottom() == main.getHeight(), "la barra de ayuda crece con su texto", juce::String (altoAntes) + " a " + juce::String (ayudaAbajo->getHeight()));
            ayudaAbajo->show ("edit.ruler");
            foto ("30-ayuda-grande.png");
            UiScale::setHelpSize (15, ajustes);

            juce::DocumentWindow w ("prueba", juce::Colours::black, 0);
            w.setBounds (100, 100, 1200, 700);
            w.addToDesktop();
            auto fisico = [&w] { return w.getScreenBounds().toFloat() * juce::Desktop::getInstance().getGlobalScaleFactor(); };
            const auto a = fisico();
            UiScale::set (150, ajustes);
            r.esperar (50);
            const auto b = fisico();
            ver (std::abs (juce::Desktop::getInstance().getGlobalScaleFactor() - 1.5f) < 0.001f && std::abs (a.getWidth() - b.getWidth()) < 4.0f && std::abs (a.getX() - b.getX()) < 4.0f,
                 "a 150 % todo crece y la ventana no se mueve ni cambia de tamano", b.toString());
            UiScale::set (999, ajustes);
            ver (UiScale::percent() == 200, "como mucho, 200 %");
            UiScale::load (ajustes);
            ver (UiScale::percent() == 200, "la escala se recuerda");
            UiScale::set (100, ajustes);
            w.removeFromDesktop();

            // Lo que queda en una pantalla de 1920 x 1080 al 200 %
            auto info = buscar<InfoBar> (main);
            main.setSize (960, 500);
            r.esperar (100);
            foto ("31-edicion-200.png");
            commands.invokeDirectly (Cmd::toggleMixer, false);
            r.esperar (500);
            foto ("32-mezcla-200.png");
            auto med = buscar<LevelMeter> (*buscar<MixerView> (main));
            ver (info != nullptr && med != nullptr && med->getHeight() >= 100, "a 200 % en un proyector, el fader sigue siendo util", juce::String (med->getHeight()));

            auto grande = std::make_unique<juce::Component>();
            grande->setSize (980, 720);
            auto marco = UiScale::fitted (std::move (grande), { 0, 0, 960, 520 });
            ver (marco->getWidth() <= 960 && marco->getHeight() <= 480 && buscar<juce::Viewport> (*marco) != nullptr, "un cuadro que no cabe lleva barras de desplazamiento");
        }

        // --- Cierre inesperado: lo que hay en el disco con cambios sin guardar, y Studio que vuelve a arrancar
        {
            auto& props = studio.getEngine().getPropertyStorage().getPropertiesFile();
            const auto archivo = studio.getSessionFile();
            studio.saveSession();
            ver (props.getValue ("txOpenSession") == archivo.getFullPathName(), "la sesion abierta queda anotada");
            auto t = te::getAudioTracks (e).getFirst();
            e.getUndoManager().beginNewTransaction();
            t->setName ("Sin guardar");
            r.esperar (50);
            {
                Autosave copia (e);
                e.getUndoManager().beginNewTransaction();
                t->setName ("Sin guardar 2");
                r.esperar (50);
                ver (copia.copyNow(), "copia automatica de una sesion con todo");
            }
            const auto caida = dir.getSiblingFile (dir.getFileName() + "-caida");
            dir.copyDirectoryTo (caida);
            const auto s = caida.getChildFile (archivo.getFileName());
            auto nombre = [&] { auto x = studio.getEdit(); return x != nullptr ? te::getAudioTracks (*x).getFirst()->getName() : juce::String ("(ninguna)"); };
            auto aviso = [&]() -> juce::AlertWindow*
            {
                for (int i = juce::ModalComponentManager::getInstance()->getNumModalComponents(); --i >= 0;)
                    if (auto a = dynamic_cast<juce::AlertWindow*> (juce::ModalComponentManager::getInstance()->getModalComponent (i))) return a;
                return nullptr;
            };
            auto pulsar = [&] (const char* boton)
            {
                r.esperar (200);
                auto a = aviso();
                if (a == nullptr) return false;
                a->triggerButtonClick (juce::String::fromUTF8 (boton));
                r.esperar (400);
                return true;
            };

            cl = ci = cm = nullptr;         // un clip no puede sobrevivir a su sesion
            {
                // La lista de marcadores puede seguir abierta: suelta los suyos antes de que la sesion se destruya
                HelpCatalog ayuda;
                juce::LookAndFeel_V4 aspecto;
                AppContext suelto { studio, commands, ayuda, aspecto };
                auto marca = te::makeSafeRef (*Markers::add (*studio.getEdit(), 1.0, "Uno"));
                MarkerList lista (suelto);
                r.esperar (700);
                auto tabla = buscar<juce::TableListBox> (lista);
                const bool antes = tabla != nullptr && tabla->getTableListBoxModel()->getNumRows() > 0;
                studio.closeSession();
                ver (antes && ! marca && tabla->getTableListBoxModel()->getNumRows() == 0, "la lista de marcadores no retiene los de una sesion cerrada");
            }
            ver (! props.containsKey ("txOpenSession"), "al cerrar bien, no");

            main.open (s);
            r.esperar (200);
            if (auto a = aviso(); a != nullptr && capturas != juce::File())
            {
                auto f = capturas.getChildFile ("33-recuperar.png");
                f.deleteFile();
                juce::FileOutputStream o (f);
                juce::PNGImageFormat().writeImageToStream (a->createComponentSnapshot (a->getLocalBounds()), o);
            }
            ver (studio.getEdit() == nullptr && pulsar ("Ahora no") && studio.getEdit() == nullptr, "«Ahora no»: no abre nada");
            main.open (s);
            ver (pulsar ("Recuperar los cambios") && nombre() == "Sin guardar 2", "recuperar: vuelve con los cambios", nombre());
            studio.closeSession();
            main.open (s);
            r.esperar (200);
            ver (aviso() == nullptr && nombre() == "Sin guardar 2", "la siguiente vez abre sin preguntar", nombre());
            const auto menu = main.getMenuForIndex (0, {});
            ver (menu.containsAnyActiveItems() && ! Autosave::copies (s).empty(), "la sesion tiene copias en el menu Archivo");
            main.open (Autosave::copies (s).back().file);
            r.esperar (300);
            ver (studio.getSessionFile().getParentDirectory() == caida && studio.getSessionFile() != s && studio.getSessionName().contains ("(copia"), "abrir una copia: sesion aparte", studio.getSessionName());
            studio.closeSession();
            s.replaceWithText ({});
            main.open (s);
            ver (pulsar ("Recuperar los cambios") && studio.getEdit() != nullptr, "sesion danada: se recupera de la copia");
            studio.closeSession();
            r.esperar (100);
            caida.deleteRecursively();
        }

        // --- Video (S3): la imagen que toca, con un video sintetico y sin abrir ventanas en los monitores
        {
            struct Gris : Video::Source
            {
                Video::Info i;
                Gris() { i.width = 160; i.height = 90; i.frames = 100; }
                const Video::Info& info() const override { return i; }
                juce::Image frame (std::int64_t n) override
                {
                    juce::Image m (juce::Image::RGB, 160, 90, true, juce::SoftwareImageType());
                    m.clear (m.getBounds(), juce::Colour::greyLevel ((float) (n + 100) / 255.0f));
                    return m;
                }
            };

            HelpCatalog ayuda;
            AppContext cv { studio, commands, ayuda, main.getLookAndFeel() };
            Video::Deck deck ([] (const juce::File&, juce::String&) { return std::make_unique<Gris>(); });
            const auto archivo = dir.getChildFile ("gris.mov");
            archivo.create();
            studio.openSession (dir.getChildFile ("Demo S2c.txstudio"));     // las pruebas de recuperacion la dejan cerrada
            ver (studio.getEdit() != nullptr, "video: hay sesion abierta");
            if (studio.getEdit() == nullptr) return 1;
            auto& e = *studio.getEdit();
            VideoView v (cv, deck);
            v.setSize (400, 400);
            juce::String tc;
            juce::Image enviada;
            v.onFrame = [&] (const juce::Image& m, const juce::String& t) { enviada = m; tc = t; };
            e.getUndoManager().beginNewTransaction();
            Video::add (e, archivo, Gris().info(), 2.0);

            auto ver1 = [&] (double t)
            {
                // A cada vuelta: sin tarjeta que lo mueva, Tracktion repone el cursor de antes a los 200 ms
                for (int i = 0; i < 20; ++i) { e.getTransport().setPosition (te::TimePosition::fromSeconds (t)); r.esperar (10); v.update(); }
                return v.createComponentSnapshot (v.getLocalBounds()).getPixelAt (200, 200).getRed();
            };

            const int c10 = ver1 (2.4), fuera = ver1 (1.0), c50 = ver1 (4.0);
            ver (c10 == 110 && c50 == 150, "video: se ve el cuadro del cursor", juce::String (c10) + " " + juce::String (c50));
            ver (fuera == 0, "video: antes de que empiece, negro");
            ver (enviada.isValid() && enviada.getWidth() == 160 && tc == SessionTc::format (e, 4.0), "video: la imagen sale limpia y con su TC (para Connect)", tc);
            ver (v.createComponentSnapshot (v.getLocalBounds()).getPixelAt (200, 20).getBrightness() == 0.0f, "video: sin deformar, con bandas negras");
            const auto sinTc = v.createComponentSnapshot (v.getLocalBounds());
            v.setTimecodeShown (true);
            const auto conTc = v.createComponentSnapshot (v.getLocalBounds());
            bool cambia = false;
            for (int px = 100; px < 300 && ! cambia; ++px) for (int py = 330; py < 390; ++py) cambia = cambia || sinTc.getPixelAt (px, py) != conTc.getPixelAt (px, py);
            ver (cambia && enviada.getPixelAt (80, 45).getRed() == 150, "video: TC sobre la imagen, solo en pantalla");
            ver (ids.contains (HelpCatalog::findTag (&v)), "video: tiene su ayuda");
            // El timecode: el de la sesion, desde cero en el clip o el del archivo
            {
                const auto k = Video::clips (e)[0];
                ver (VideoTc::text (e, 4.0, k, VideoTc::Kind::clip) == "00:00:02:00" && VideoTc::text (e, 4.0, k, VideoTc::Kind::session) == SessionTc::format (e, 4.0), "video: TC desde cero en cada clip");
                k.state.getParent().getChild (0).setProperty ("tc", "10:00:00:00", nullptr);
                ver (VideoTc::text (e, 4.0, k, VideoTc::Kind::file) == "10:00:02:00" && VideoTc::text (e, 4.0, {}, VideoTc::Kind::file).isEmpty(), "video: TC de origen del archivo");
                auto& p = studio.getEngine().getPropertyStorage().getPropertiesFile();
                VideoTc::save (p, { true, true, VideoTc::Kind::file, 2 });
                const auto s = VideoTc::load (p);
                ver (s.on && s.top && s.kind == VideoTc::Kind::file && s.size == 2, "video: el aspecto del TC se recuerda");
                VideoTc::save (p, {});
            }

            // --- La pista de video, con el raton
            {
                const bool enMezcla = buscar<EditView> (main) == nullptr;
                if (enMezcla) commands.invokeDirectly (Cmd::toggleMixer, false);      // se quedo en Mezcla
                auto vista = buscar<EditView> (main);
                ver (vista != nullptr, "pista de video: la edicion a la vista");
                if (vista == nullptr) return 1;
                r.esperar (200);
                auto& pv = vista->getVideoLane();
                ver (pv.isVisible() && pv.getHeight() == VideoLane::defaultHeight, "pista de video: aparece con el primer clip");
                const auto f = sinAyuda (pv);
                ver (f.isEmpty(), "pista de video: tiene su ayuda", f.joinIntoString ("; "));
                const float y = (float) main.getLocalPoint (&pv, juce::Point<int> (0, 9)).y;
                auto px = [&] (double s) { return (float) main.getLocalPoint (vista, juce::Point<float> ((float) EditView::headerWidth + vista->timeToX (s), 0.0f)).x; };
                auto k = Video::clips (e)[0];          // de 2 a 6 s
                auto dos = Video::add (e, archivo, Gris().info(), 10.0);
                r.esperar (200);
                r.arrastrar (px (3), y, px (3) + 33, y);
                const double cuadros = k.start() * 25.0;
                ver (std::abs (k.start() - 2.825) < 0.06 && std::abs (cuadros - std::round (cuadros)) < 1.0e-6, "pista de video: arrastrar un clip lo mueve, a cuadros", juce::String (k.start()));
                e.getUndoManager().undo();
                ver (cercano (k.start(), 2.0), "pista de video: deshacer lo devuelve");
                r.arrastrar (px (2) + 3, y, px (3) + 3, y);
                ver (cercano (k.start(), 3.0) && cercano (k.offset(), 1.0) && cercano (k.end(), 6.0), "pista de video: el borde izquierdo recorta", juce::String (k.start()) + " " + juce::String (k.offset()));
                r.arrastrar (px (6) - 3, y, px (5) - 3, y);
                ver (cercano (k.end(), 5.0), "pista de video: el derecho tambien", juce::String (k.end()));
                r.arrastrar (px (5) - 3, y, px (9), y);
                ver (cercano (k.end(), 6.0), "pista de video: y se recupera hasta el final del archivo", juce::String (k.end()));
                if (capturas != juce::File()) { VideoTc::save (studio.getEngine().getPropertyStorage().getPropertiesFile(), {}); foto ("50-pista-video.png"); }

                // Con un clip de audio elegido a la vez: juntos
                auto audio = te::getAudioTracks (e)[1]->getClips().getFirst();
                const double antes = audio->getPosition().getStart().inSeconds();
                pv.deselect();
                studio.getSelectionManager().selectOnly (audio);
                r.clic (px (4), y, juce::ModifierKeys::ctrlModifier);
                ver (pv.selected().size() == 1 && studio.getSelectionManager().isSelected (audio), "pista de video: Ctrl + clic suma el clip a los de audio");
                r.arrastrar (px (4), y, px (6), y);
                ver (cercano (k.start(), 5.0) && std::abs (audio->getPosition().getStart().inSeconds() - antes - 2.0) < 1.0e-6, "pista de video: audio y video se mueven juntos", juce::String (k.start()) + " " + juce::String (audio->getPosition().getStart().inSeconds()));
                e.getUndoManager().undo();
                ver (cercano (k.start(), 3.0) && std::abs (audio->getPosition().getStart().inSeconds() - antes) < 1.0e-6, "pista de video: un solo deshacer");
                commands.invokeDirectly (Cmd::nudgeRight, false);
                ver (cercano (k.start(), 3.04) && std::abs (audio->getPosition().getStart().inSeconds() - antes - 0.04) < 1.0e-6, "pista de video: desplazar un frame, juntos");
                e.getUndoManager().undo();

                // Dividir, mover al cursor y borrar
                r.clic (px (4), y);
                ver (pv.selected().size() == 1 && studio.getSelectionManager().getNumObjectsSelected() == 0, "pista de video: clic, solo ese");
                e.getTransport().setPosition (te::TimePosition::fromSeconds (4.0));
                commands.invokeDirectly (Cmd::split, false);
                ver (Video::clips (e).size() == 3 && cercano (k.end(), 4.0), "pista de video: dividir en el cursor");
                e.getUndoManager().undo();
                e.getTransport().setPosition (te::TimePosition::fromSeconds (8.0));
                commands.invokeDirectly (Cmd::clipToCursor, false);
                ver (cercano (k.start(), 8.0), "pista de video: mover al cursor", juce::String (k.start()));
                commands.invokeDirectly (Cmd::clipToEnd, false);
                ver (cercano (k.start(), dos.end()), "pista de video: detras del ultimo clip de video", juce::String (k.start()));
                const int pistasAntes = te::getAudioTracks (e).size();
                commands.invokeDirectly (Cmd::deleteSelection, false);
                ver (Video::clips (e).size() == 1 && te::getAudioTracks (e).size() == pistasAntes, "pista de video: Supr quita el clip elegido");

                VideoImportPanel detras (cv, archivo, Gris().info());
                ver (cercano (detras.getOptions().start, dos.end()), "importar video: otra version, detras de la que ya esta");
                VideoImportPanel soltado (cv, archivo, Gris().info(), 1.23);
                ver (std::abs (soltado.getOptions().start - 1.24) < 1.0e-6, "importar video: donde se ha soltado, a cuadros", juce::String (soltado.getOptions().start));

                commands.invokeDirectly (Cmd::videoTrack, false);
                r.esperar (100);
                ver (! pv.isVisible(), "pista de video: se puede ocultar");
                commands.invokeDirectly (Cmd::videoTrack, false);
                r.esperar (100);
                ver (pv.isVisible(), "y volver a ver");
                for (auto& q : Video::clips (e)) Video::remove (e, q);
                Video::showTrack (e, false);
                if (enMezcla) commands.invokeDirectly (Cmd::toggleMixer, false);
                r.esperar (100);
            }
        }

        // --- Talkback y video por Connect (simulado)
        {
            static int hablando, imagenes, ancho;
            hablando = imagenes = 0; ancho = -1;
            static const Connect::Api falso { 1, (int) sizeof (Connect::Api), [] { return 5; }, [] (std::int32_t si, float) { hablando = si; }, [] (const float*, std::int32_t, double) {},
                                              [] (const std::uint8_t*, std::int32_t w, std::int32_t, std::int32_t, const char*) { ++imagenes; ancho = w; } };
            auto hablar = [&] { return buscar<TalkButton> (main); };
            ver (hablar() == nullptr, "talkback: sin Connect en la sesion no hay boton");
            Connect::setTestApi (&falso);
            r.esperar (800);
            auto b = hablar();
            ver (b != nullptr && b->getWidth() >= TalkButton::width - 4, "talkback: con Connect aparece «Hablar» en el transporte");
            auto medidas = buscar<MonitorButtons> (main);
            ver (medidas != nullptr && b != nullptr && ! medidas->getBounds().intersects (b->getBounds()), "talkback: sin tapar los controles de la escucha");
            foto ("talkback.png");

            HelpCatalog ayuda;
            AppContext ct { studio, commands, ayuda, main.getLookAndFeel() };
            TalkbackPanel panel (ct);
            panel.setLookAndFeel (&main.getLookAndFeel());
            juce::StringArray textos;
            for (auto h : panel.getChildren()) if (auto l = dynamic_cast<juce::Label*> (h)) textos.add (l->getText());
            ver (textos.joinIntoString ("|").contains ("F6"), "talkback: los ajustes dicen la tecla", textos.joinIntoString (" | "));
            if (capturas != juce::File())
            {
                auto f = capturas.getChildFile ("talkback-ajustes.png");
                f.deleteFile();
                juce::FileOutputStream s (f);
                juce::PNGImageFormat().writeImageToStream (panel.createComponentSnapshot (panel.getLocalBounds()), s);
            }
            panel.setLookAndFeel (nullptr);
            for (auto& id : Shortcuts::getProfileIds()) ver (Shortcuts::hasKey (id, Cmd::talkback) && Shortcuts::findClashes (id).isEmpty(), "talkback: tiene tecla propia en cada perfil", id);
            {
                ConnectPanel conexion (ct);
                conexion.setLookAndFeel (&main.getLookAndFeel());
                const auto f = sinAyuda (conexion);
                ver (f.isEmpty(), "connect: todo el panel tiene ayuda", f.joinIntoString ("; "));
                ver (conexion.statusText().contains ("Cerrada"), "connect: cerrada, lo dice", conexion.statusText());
                if (capturas != juce::File())
                {
                    auto g = capturas.getChildFile ("connect.png");
                    g.deleteFile();
                    juce::FileOutputStream s (g);
                    juce::PNGImageFormat().writeImageToStream (conexion.createComponentSnapshot (conexion.getLocalBounds()), s);
                }
                conexion.setLookAndFeel (nullptr);
            }
            Connect::setTestApi (nullptr);
            r.esperar (800);
            ver (hablar() == nullptr && hablando == 0, "talkback: al quitar Connect, el boton se va");
        }

        // --- Importar AAF: que trae, que falta y donde va
        {
            HelpCatalog ayuda;
            AppContext ca { studio, commands, ayuda, main.getLookAndFeel() };
            auto doc = std::make_shared<Aaf::Document>();
            const auto leido = Aaf::read (juce::File (juce::String::fromUTF8 (TXS_TEST_DATA)).getChildFile ("aaf/PR_Fades.aaf"), {}, *doc);
            ver (leido.wasOk(), "importar AAF: se lee", leido.getErrorMessage());
            AafImportPanel panel (ca, doc);
            panel.setLookAndFeel (&main.getLookAndFeel());
            const auto o = panel.getOptions();
            ver (doc->numMissing() > 0 && o.copy && ! o.where.sessionAtStart && ! o.where.video && ! o.where.markers, "importar AAF: con clips en la sesion no propone cambiar su TC, ni lo que el AAF no trae");
            ver (AafImportPanel::describe (*doc).contains (T ("pistas")) && AafImportPanel::describe (*doc).contains ("29,97"), "importar AAF: resume lo que trae", AafImportPanel::describe (*doc));
            ver (ids.contains (HelpCatalog::findTag (&panel)), "importar AAF: tiene su ayuda");
            {
                // El TC de inicio se elige
                auto campo = buscar<juce::TextEditor> (panel, [] (juce::TextEditor& t) { return ! t.isMultiLine() && ! t.isReadOnly(); });
                auto sitio = buscar<juce::ComboBox> (panel);
                auto boton = buscar<juce::TextButton> (panel, [] (juce::TextButton& b) { return b.getButtonText() == "Importar"; });
                ver (campo != nullptr && sitio != nullptr && boton != nullptr, "importar AAF: tiene campo para el TC de inicio");
                if (campo != nullptr && sitio != nullptr && boton != nullptr)
                {
                    sitio->setSelectedId (1, juce::sendNotificationSync);
                    campo->setText ("0:20", true); r.esperar (60);
                    ver (cercano (panel.getOptions().where.start, 20.0) && boton->isEnabled(), "importar AAF: en otro TC, solo con minutos y segundos", juce::String (panel.getOptions().where.start));
                    campo->setText ("99:99", true); r.esperar (60);
                    ver (! boton->isEnabled(), "importar AAF: con un TC que no vale no deja importar");
                    campo->setText (doc->startTc, true); r.esperar (60);
                    sitio->setSelectedId (2, juce::sendNotificationSync);
                    ver (panel.getOptions().where.start == 0.0 && boton->isEnabled() && ! campo->isEnabled(), "importar AAF: al principio de la sesion no hace falta TC");
                    sitio->setSelectedId (1, juce::sendNotificationSync);
                    campo->setText ("0:20", true); r.esperar (60);
                }
            }
            {
                // De entrada, reparto automatico; a mano, a donde va cada pista
                auto reparto = buscar<juce::ComboBox> (panel, [] (juce::ComboBox& c) { return HelpCatalog::findTag (&c) == "aaf.sort"; });
                ver (reparto != nullptr && panel.getOptions().profile == "General" && panel.getOptions().where.destinations.empty(), "importar AAF: de entrada, reparto automatico", panel.getOptions().profile);
                if (capturas != juce::File())
                {
                    auto g = capturas.getChildFile ("importar-aaf-auto.png");
                    g.deleteFile();
                    juce::FileOutputStream s (g);
                    juce::PNGImageFormat().writeImageToStream (panel.createComponentSnapshot (panel.getLocalBounds()), s);
                }
                if (reparto != nullptr) { reparto->setSelectedId (1, juce::sendNotificationSync); r.esperar (60); }
                ver (panel.getOptions().profile.isEmpty(), "importar AAF: tambien a mano");
                const auto destinos = panel.getOptions().where.destinations;
                ver (destinos.size() == doc->tracks.size() && std::none_of (destinos.begin(), destinos.end(), [] (auto& d) { return d.skip || d.track.isValid(); }), "importar AAF: de entrada, todas a pistas nuevas", juce::String ((int) destinos.size()));
                auto combo = buscar<juce::ComboBox> (panel, [] (juce::ComboBox& c) { return HelpCatalog::findTag (&c) == "aaf.destination"; });
                ver (combo != nullptr && combo->getNumItems() >= 3, "importar AAF: cada pista tiene su destino");
                if (combo != nullptr)
                {
                    combo->setSelectedItemIndex (combo->getNumItems() - 1, juce::sendNotificationSync);
                    r.esperar (60);
                    const auto ahora = panel.getOptions().where.destinations;
                    ver (! ahora.empty() && (ahora[0].skip || ahora[0].track.isValid()), "importar AAF: y se puede cambiar", combo->getText());
                }
                const auto f = sinAyuda (panel);
                ver (f.isEmpty(), "importar AAF: con ayuda en todo", f.joinIntoString ("; "));
            }
            if (capturas != juce::File())
            {
                auto f = capturas.getChildFile ("importar-aaf.png");
                f.deleteFile();
                juce::FileOutputStream s (f);
                juce::PNGImageFormat().writeImageToStream (panel.createComponentSnapshot (panel.getLocalBounds()), s);
            }
            auto medios = dir.getChildFile ("medios aaf");
            medios.createDirectory();
            juce::File (juce::String::fromUTF8 (TXS_TEST_DATA)).getChildFile ("aaf/1000hz-18dbs16b44.1k.wav").copyFileTo (medios.getChildFile ("stereo-identif.wav"));
            panel.searchIn (medios);
            ver (doc->numMissing() == 0, "importar AAF: busca lo que falta en otra carpeta", juce::String (doc->numMissing()));
            panel.setLookAndFeel (nullptr);
        }

       #if TXS_FFMPEG
        // --- Importar video: opciones, colocacion y un solo paso de deshacer
        {
            auto cercaUi = [] (double a, double b) { return std::abs (a - b) < 1.0e-6; };
            auto guardarCaptura = [&] (juce::Component& c, const juce::String& n)
            {
                if (capturas == juce::File()) return;
                auto f = capturas.getChildFile (n + ".png");
                f.deleteFile();
                juce::FileOutputStream o (f);
                juce::PNGImageFormat().writeImageToStream (c.createComponentSnapshot (c.getLocalBounds()), o);
            };
            HelpCatalog ayuda;
            AppContext cv { studio, commands, ayuda, main.getLookAndFeel() };
            auto& e = *studio.getEdit();
            const auto original = dir.getChildFile ("spot numerado.mov");
            juce::File (juce::String::fromUTF8 (TXS_TEST_DATA)).getChildFile ("numerado.mov").copyFileTo (original);
            juce::String error;
            const auto s = VideoFile::open (original, error);
            ver (s != nullptr, "importar video: abre", error);
            if (s == nullptr) return 1;

            VideoImportPanel panel (cv, original, s->info());
            panel.setLookAndFeel (&main.getLookAndFeel());
            const auto o = panel.getOptions();
            ver (o.convert && o.audio, "importar video: propone convertirlo y llevar su audio");
            const auto origen = Video::originStart (e, s->info());
            ver (origen && *origen > 3600.0 && o.start == 0.0 && ! o.sessionAtOrigin, "importar video: con el TC a diez horas y clips en la sesion, propone el principio");
            ver (ids.contains (HelpCatalog::findTag (&panel)), "importar video: tiene su ayuda");
            guardarCaptura (panel, "importar-video");
            panel.setLookAndFeel (nullptr);

            const int antes = te::getAudioTracks (e).size();
            VideoImport::Prepared p;
            const auto r1 = VideoImport::prepare (original, dir.getChildFile ("Sesion video"), true, true, p, [] (double, const juce::String&) { return true; });
            ver (r1.wasOk() && p.audio.size() == 1 && p.video != original && original.existsAsFile(), "importar video: copia convertida y audio, sin tocar el original", r1.getErrorMessage());
            VideoImport::apply (e, p, 3.0);
            r.esperar (50);
            auto pistas = te::getAudioTracks (e);
            auto* clip = pistas.size() == antes + 1 && ! pistas.getLast()->getClips().isEmpty() ? pistas.getLast()->getClips().getFirst() : nullptr;
            auto puestos = Video::clips (e);
            ver (puestos.size() == 1 && Video::fileOf (e, puestos[0]) == p.video && cercaUi (puestos[0].start(), 3.0), "importar video: en la sesion y en su sitio");
            if (capturas != juce::File())       // con sus miniaturas
            {
                const bool enMezcla = buscar<EditView> (main) == nullptr;
                Video::showTrack (e, true);
                if (enMezcla) commands.invokeDirectly (Cmd::toggleMixer, false);
                commands.invokeDirectly (Cmd::zoomIn, false);
                commands.invokeDirectly (Cmd::zoomIn, false);
                foto ("51-pista-video-miniaturas.png");     // fuera de la pantalla no se pinta sola: al pintarla se piden
                r.esperar (1500);
                foto ("51-pista-video-miniaturas.png");
                {
                    auto& pv = buscar<EditView> (main)->getVideoLane();
                    const auto m = pv.createComponentSnapshot (pv.getLocalBounds());
                    int claros = 0;
                    for (int q = EditView::headerWidth; q < m.getWidth(); ++q) claros += m.getPixelAt (q, 40).getBrightness() > 0.8f ? 1 : 0;
                    ver (claros > 60, "pista de video: miniaturas del archivo", juce::String (claros));

                    auto& ap = studio.getEngine().getPropertyStorage().getPropertiesFile();
                    VideoThumbs::save (ap, VideoThumbs::Use::never);
                    const auto sin = pv.createComponentSnapshot (pv.getLocalBounds());
                    int quedan = 0;
                    for (int q = EditView::headerWidth; q < sin.getWidth(); ++q) quedan += sin.getPixelAt (q, 40).getBrightness() > 0.8f ? 1 : 0;
                    ver (quedan < claros / 2, "pista de video: las miniaturas se pueden quitar", juce::String (quedan));
                    VideoThumbs::save (ap, VideoThumbs::Use::automatic);
                    VideoThumbs lenta;
                    lenta.setAverageForTests (VideoThumbs::slowest + 1.0f);
                    ver (lenta.isTooSlow(), "pista de video: si cuestan demasiado, se dejan");
                }
                commands.invokeDirectly (Cmd::zoomOut, false);
                commands.invokeDirectly (Cmd::zoomOut, false);
                if (enMezcla) commands.invokeDirectly (Cmd::toggleMixer, false);
                Video::showTrack (e, false);
                r.esperar (100);
            }
            VideoImport::apply (e, p, 60.0);
            ver (Video::clips (e).size() == 2 && te::getAudioTracks (e).size() == antes + 1 && pistas.getLast()->getClips().size() == 2, "importar video: el audio de otra version va a la misma pista");
            e.getUndoManager().undo();
            VideoImport::apply (e, p, 4.0);
            ver (te::getAudioTracks (e).size() == antes + 2, "importar video: si se pisa con el que hay, a una nueva");
            e.getUndoManager().undo();
            r.esperar (50);
            ver (clip != nullptr && cercaUi (clip->getPosition().getStart().inSeconds(), 3.0), "importar video: el audio, en una pista nueva y a la vez que la imagen");
            e.getUndoManager().undo();
            r.esperar (50);
            ver (Video::clips (e).isEmpty() && te::getAudioTracks (e).size() == antes, "importar video: un solo deshacer quita imagen y audio");

            VideoImport::apply (e, p, -1.0);
            r.esperar (50);
            pistas = te::getAudioTracks (e);
            clip = pistas.size() == antes + 1 && ! pistas.getLast()->getClips().isEmpty() ? pistas.getLast()->getClips().getFirst() : nullptr;
            ver (clip != nullptr && cercaUi (clip->getPosition().getStart().inSeconds(), 0.0) && cercaUi (clip->getPosition().getOffset().inSeconds(), 1.0),
                 "importar video: si empieza antes que la sesion, el audio sigue en sincronia");
            e.getUndoManager().undo();
            r.esperar (50);

            // Sesion vacia: el video al principio, y la sesion empieza en su TC
            const auto antesTc = SessionTc::startText (e);
            VideoImport::apply (e, { original, {} }, 0.0, s->info().startTc);
            ver (SessionTc::startText (e) == "10:00:05:00" && Video::clips (e).size() == 1 && Video::clips (e)[0].start() == 0.0 && cercaUi (*Video::originStart (e, s->info()), 0.0), "importar video: la sesion puede empezar en el TC del video", SessionTc::startText (e));
            e.getUndoManager().undo();
            ver (SessionTc::startText (e) == antesTc && Video::clips (e).isEmpty(), "importar video: deshacer devuelve tambien el inicio de la sesion", SessionTc::startText (e));
        }
       #endif


        studio.closeSession();
        r.esperar (100);

        // --- Tarjetas agregadas: la ventana, sin abrir ninguna tarjeta de este equipo
        {
            HelpCatalog ayuda;
            AppContext c { studio, commands, ayuda, main.getLookAndFeel() };
            ver (studio.getAggregateType() != nullptr && studio.getAggregateDevice() == nullptr, "tarjetas agregadas: disponibles y sin usar");
            AggregatePanel p (c);
            p.setLookAndFeel (&main.getLookAndFeel());
            bool caben = true;
            for (auto* h : p.getChildren()) caben = caben && p.getLocalBounds().contains (h->getBounds());
            ver (caben, "tarjetas agregadas: todo cabe en la ventana");
            AggregateDevice::Status s;
            s.inputs = s.outputs = 2; s.state = AggregateDevice::State::shared; s.driftPpm = 12.3; s.locked = true; s.dropouts = 1;
            const auto t = AggregatePanel::describe (s, 48000);
            ver (t.contains ("COMPARTIDO") && t.contains ("+12 ppm") && t.contains ("1 corte") && t.contains ("sin medir"), "tarjetas agregadas: avisa del modo compartido", t);
            s.state = AggregateDevice::State::failed; s.problem = "desconectada";
            ver (AggregatePanel::describe (s, 48000).contains ("desconectada"), "tarjetas agregadas: avisa si falla una");
            DelayWizardPanel w (c);
            w.setLookAndFeel (&main.getLookAndFeel());
            if (capturas != juce::File())
                for (auto [comp, n] : { std::pair<juce::Component*, const char*> { &p, "40-tarjetas.png" }, { &w, "41-medir-retardo.png" } })
                {
                    auto f = capturas.getChildFile (n);
                    f.deleteFile();
                    juce::FileOutputStream o (f);
                    juce::PNGImageFormat().writeImageToStream (comp->createComponentSnapshot (comp->getLocalBounds()), o);
                }
            p.setLookAndFeel (nullptr);
            w.setLookAndFeel (nullptr);
        }

        // --- Pantalla de inicio: la descripcion de cada plantilla cabe, tambien en una ventana pequena
        if (auto inicio = buscar<StartScreen> (main))
        {
            auto barra = buscar<HelpBar> (main);
            // El raton de verdad puede estar encima de la pantalla de inicio: entonces la ayuda es la de lo que toca
            const auto toca = HelpCatalog::findTag (juce::Desktop::getInstance().getMainMouseSource().getComponentUnderMouse());
            ver (barra != nullptr && (barra->current() == "start.new" || (toca.isNotEmpty() && barra->current() == toca)), "ayuda: al volver al inicio no se queda la de la ventana anterior", barra != nullptr ? barra->current() : juce::String());
            const auto sin = sinAyuda (*inicio);
            ver (sin.isEmpty(), "ayuda: toda la pantalla de inicio", sin.joinIntoString ("; "));
            juce::StringArray noCaben;

            for (auto [ancho, alto] : { std::pair (1400, 860), { 1000, 640 } })
            {
                main.setSize (ancho, alto);
                auto caja = buscar<juce::ComboBox> (*inicio, [] (juce::ComboBox& b) { return b.getNumItems() == (int) Templates::getAll().size(); });

                for (int i = 0; caja != nullptr && i < caja->getNumItems(); ++i)
                {
                    caja->setSelectedItemIndex (i, juce::sendNotificationSync);
                    const auto& t = Templates::getAll()[(size_t) i];
                    auto info = buscar<juce::Label> (*inicio, [&] (juce::Label& l) { return l.getText().startsWith (t.description); });
                    juce::AttributedString s;
                    if (info != nullptr) s.append (info->getText(), info->getFont());
                    juce::TextLayout l;
                    l.createLayout (s, info != nullptr ? (float) info->getBorderSize().subtractedFrom (info->getLocalBounds()).getWidth() : 1.0f);
                    if (info == nullptr || l.getHeight() > (float) info->getHeight()) noCaben.add (t.name + " " + juce::String (alto) + ": " + juce::String (l.getHeight(), 0) + " en " + juce::String (info != nullptr ? info->getHeight() : 0));
                }

                foto (alto > 700 ? "34-inicio.png" : "35-inicio-pequena.png");
            }

            ver (noCaben.isEmpty(), "inicio: la descripcion de las plantillas cabe", noCaben.joinIntoString ("; "));

            // Crear un spot desde aqui, como el usuario
            const auto antes = StudioEngine::getSessionsFolder();
            studio.setSessionsFolder (dir);
            const auto res = studio.createSession ("Spot nuevo", "spot", "25", 0);
            r.esperar (500);
            main.setSize (1400, 860);
            ver (res.wasOk() && studio.getEdit() != nullptr && te::getAudioTracks (*studio.getEdit()).size() == 17, "crear un Spot de TV", res.getErrorMessage() + " " + juce::String (studio.getEdit() != nullptr ? te::getAudioTracks (*studio.getEdit()).size() : 0));
            for (int i = juce::ModalComponentManager::getInstance()->getNumModalComponents(); --i >= 0;)
                if (auto a = dynamic_cast<juce::AlertWindow*> (juce::ModalComponentManager::getInstance()->getModalComponent (i)))
                    a->exitModalState (0);
            r.esperar (300);
            foto ("36-spot-mezcla.png");
            for (auto* id : { "mix.masterOutput", "monitor.output" })
            {
                auto caja = buscar<juce::ComboBox> (main, [&] (juce::ComboBox& b) { return HelpCatalog::findTag (&b) == id; });
                ver (caja != nullptr && caja->getWidth() > 60 && caja->getHeight() >= 20, "mezclador: salida propia, visible y con sitio", id);
            }
            const auto sinMezcla = sinAyuda (main);
            ver (sinMezcla.isEmpty(), "ayuda: todo el mezclador", sinMezcla.joinIntoString ("; "));
            studio.closeSession();
            studio.setSessionsFolder (antes);
            r.esperar (100);
        }

        main.removeFromDesktop();
    }
    dir.deleteRecursively();
    std::printf (fallos ? "\n%d fallos\n" : "\nTodo bien\n", fallos);
    return fallos;
}
