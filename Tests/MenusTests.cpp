// «TxStudioUiTests menus» (0.76): el reparto de los menus. Que no se pierda ni se repita ninguna orden, que ninguno pase de doce lineas, que
// el menu Promo se pueda ocultar, que los del boton derecho sigan a la barra y que las rutas escritas en la ayuda y el manual existan.
#include "Tarjeta.h"
#include "ui/MainComponent.h"
#include "ui/Menus.h"
#include "Vigilante.h"

using namespace txs;

namespace
{
juce::String u (const char* s)      { return juce::String::fromUTF8 (s); }
void esperar (int ms)               { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }

int aLaVista (const juce::PopupMenu& m)
{
    int n = 0;
    for (juce::PopupMenu::MenuItemIterator i (m); i.next();) n += i.getItem().isSeparator || i.getItem().isSectionHeader ? 0 : 1;
    return n;
}

/** Todas las rutas «Menu > Linea > Linea» de un menu. */
void rutas (const juce::PopupMenu& m, const juce::String& antes, juce::StringArray& r)
{
    for (juce::PopupMenu::MenuItemIterator i (m); i.next();)
    {
        auto& k = i.getItem();
        if (k.isSeparator || k.isSectionHeader) continue;
        r.add (antes + " > " + k.text);
        if (k.subMenu != nullptr) rutas (*k.subMenu, antes + " > " + k.text, r);
    }
}
juce::String limpia (juce::String s) { return s.removeCharacters (u ("…*«»")).toLowerCase().trim(); }
}

int pruebasMenus()
{
    const char* app = "TxSound Studio Pruebas Menus";
    ajustesSinTarjeta (app);
    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("txstudio-menus-" + juce::Uuid().toString());
    dir.createDirectory();
    {
        StudioEngine studio (app);
        studio.setSessionsFolder (dir);
        juce::ApplicationCommandManager commands;
        MainComponent main (studio, commands);
        main.setBounds (-6000, 9000, 1400, 860);
        studio.createSession ("Uno", "voz", "25", 0);
        esperar (400);
        auto& props = studio.getEngine().getPropertyStorage().getPropertiesFile();

        const auto nombres = main.getMenuBarNames();
        ver (nombres.joinIntoString (" ") == u ("Archivo Edición Audio Pista Mezcla Transporte Promo Vídeo Ver Ayuda"), "menus: los diez, en su orden", nombres.joinIntoString (" "));

        // --- Cada orden, una vez
        std::map<int, int> veces;
        juce::StringArray largos, todas, vacios;
        for (int i = 0; i < nombres.size(); ++i)
        {
            const auto m = main.getMenuForIndex (i, {});
            if (aLaVista (m) > Menus::most) largos.add (nombres[i] + " " + juce::String (aLaVista (m)));
            std::printf ("      %s: %d\n", nombres[i].toRawUTF8(), aLaVista (m));
            for (juce::PopupMenu::MenuItemIterator k (m, true); k.next();)
            {
                auto& item = k.getItem();
                if (item.subMenu != nullptr && aLaVista (*item.subMenu) > Menus::most) largos.add (item.text);
                if (item.subMenu != nullptr && aLaVista (*item.subMenu) < 2) vacios.add (item.text);
                if (item.commandManager != nullptr) ++veces[item.itemID];
            }
            rutas (m, nombres[i], todas);
        }
        juce::Array<juce::CommandID> ordenes;
        main.getAllCommands (ordenes);
        juce::StringArray faltan, repetidas;
        for (auto c : ordenes) if (const int n = veces[c]; n != 1) (n == 0 ? faltan : repetidas).add (commands.getNameOfCommand (c));
        ver (ordenes.size() > 120 && faltan.isEmpty(), "menus: no falta ninguna orden", faltan.joinIntoString (", ") + " de " + juce::String (ordenes.size()));
        ver (repetidas.isEmpty() && (int) veces.size() == ordenes.size(), "menus: ni sale dos veces", repetidas.joinIntoString (", "));
        ver (largos.isEmpty(), "menus: doce lineas como mucho", largos.joinIntoString (", "));
        ver (vacios.isEmpty(), "menus: ningun submenu de una sola linea", vacios.joinIntoString (", "));
        {
            juce::StringArray iguales, vistas;
            for (auto& t : todas) { const auto n = t.fromLastOccurrenceOf (" > ", false, false); if (vistas.contains (n) && ! n.containsChar ('%')) iguales.add (n); vistas.add (n); }
            ver (! iguales.contains ("Exportar") && ! iguales.contains ("Importar"), "menus: nombres distintos", iguales.joinIntoString (", "));
        }

        // --- Los del boton derecho: el nombre y el orden de la barra
        {
            std::vector<int> barra, aqui;
            for (auto& m : Menus::all()) for (auto& i : m.items) if (i.kind == Menus::Item::Kind::command) barra.push_back ((int) i.id);
            juce::PopupMenu m;
            Menus::addTo (m, commands, { Cmd::splitVoice, Cmd::deleteSelection, Cmd::normalize, Cmd::clipToEnd, Cmd::copy, Cmd::spotClip, Cmd::fadeIn, Cmd::split, Cmd::trimStart, Cmd::loopToSelection });
            bool igual = true;
            for (juce::PopupMenu::MenuItemIterator k (m, true); k.next();) if (k.getItem().commandManager != nullptr) { aqui.push_back (k.getItem().itemID); igual = igual && k.getItem().text == commands.getNameOfCommand (k.getItem().itemID); }
            size_t en = 0;
            for (int c : aqui) { while (en < barra.size() && barra[en] != c) ++en; igual = igual && en < barra.size(); }
            ver (igual && aqui.size() == 10, "boton derecho: nombres y orden de la barra", juce::String ((int) aqui.size()));
        }

        // --- Promo
        auto enBarra = [&] (juce::CommandID c) { for (int i = 0; i < main.getMenuBarNames().size(); ++i) { const auto m = main.getMenuForIndex (i, {}); for (juce::PopupMenu::MenuItemIterator k (m, true); k.next();) if (k.getItem().itemID == (int) c) return true; } return false; };
        ver (Menus::isPromoShown() && enBarra (Cmd::deliverAll), "promo: a la vista de entrada");
        Menus::setPromoShown (false, props);
        ver (main.getMenuBarNames().size() == 9 && ! enBarra (Cmd::deliverAll) && enBarra (Cmd::videoWindow) && enBarra (Cmd::guide), "promo: se oculta, y los demas siguen en su sitio");
        juce::ApplicationCommandInfo info (Cmd::deliverAll);
        main.getCommandInfo (Cmd::deliverAll, info);
        ver ((info.flags & juce::ApplicationCommandInfo::isDisabled) == 0, "promo: oculto, sus ordenes siguen");
        Menus::load (props);
        ver (! Menus::isPromoShown(), "promo: se recuerda");
        Menus::setPromoShown (true, props);

        // --- Lo que dicen la ayuda y el manual
        {
            const auto raiz = juce::File (TXS_TEST_DATA).getParentDirectory().getParentDirectory();
            juce::StringArray claras, malas;
            for (auto& t : todas) claras.add (limpia (t));
            claras.add (limpia (u ("Archivo > Ajustes")));
            int miradas = 0;
            for (auto* f : { "Resources/help/es.json", "Resources/help/rutas.json", "docs/LEEME.txt", "docs/MANUAL-STUDIO.md", "docs/PERFILES.md" })
            {
                const auto texto = raiz.getChildFile (f).loadFileAsString().replaceCharacters ("\r\n", "  ").replace ("  ", " ");
                // Preferencias de Nuendo y otros programas no son menus nuestros
                for (auto& menu : juce::StringArray { "Archivo", u ("Edición"), "Audio", "Pista", "Mezcla", "Transporte", "Promo", u ("Vídeo"), "Ver", "Ayuda", "Ventana", u ("Automatización") })
                    for (int at = texto.indexOf (menu + " > "); at >= 0; at = texto.indexOf (at + 3, menu + " > "))
                    {
                        if (at > 1 && texto.substring (at - 2, at) == "> ") continue;
                        if (at > 0 && juce::CharacterFunctions::isLetter (texto[at - 1])) continue;
                        const auto trozo = limpia (texto.substring (at, at + 110));
                        ++miradas;
                        bool vale = trozo.startsWith ("archivo > ajustes");
                        for (auto& c : claras)
                        {
                            // Vale el principio del nombre: «Nueva pista de efectos» por «Nueva pista de efectos (FX)»
                            const auto corto = c.upToFirstOccurrenceOf (" (", false, false).upToFirstOccurrenceOf (":", false, false);
                            vale = vale || trozo.startsWith (corto);
                        }
                        if (! vale) malas.add (juce::String (f) + ": " + trozo.substring (0, 60));
                    }
            }
            ver (miradas > 40 && malas.isEmpty(), "rutas: las de la ayuda, las guias y el manual existen", juce::String (miradas) + " miradas. " + malas.joinIntoString (" | "));
        }
        studio.closeSession();
    }
    dir.deleteRecursively();
    std::printf ("%d fallos\n", fallos);
    return fallos == 0 ? 0 : 1;
}
