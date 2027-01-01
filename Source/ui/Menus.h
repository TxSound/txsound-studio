#pragma once
#include "AppContext.h"

/**
    El reparto de las ordenes en los menus (0.76), en una tabla: la barra, los menus del boton derecho, la ayuda, las guias y la lista de atajos
    salen de ella. Cada orden esta una sola vez y ningun menu ensena mas de doce lineas; lo demas, en submenus. docs/MENUS.md dice donde estaba.
*/
namespace txs::Menus
{
struct Item
{
    enum class Kind { command, separator, copies, trackMode, allModes, talkbackSettings, interfaceSize, helpSize };
    Kind kind = Kind::command;
    juce::CommandID id = 0;
    juce::String sub;               // en que submenu; vacio: en el menu mismo
};

struct Menu
{
    juce::String name;
    std::vector<Item> items;

    bool operator== (const char* n) const       { return name == juce::String::fromUTF8 (n); }
};

const std::vector<Menu>& all();
constexpr int most = 12;            // lineas a la vista en un menu, submenus incluidos y separadores no

/** El menu Promo se puede ocultar en Ajustes > Interfaz. Sus ordenes siguen con su tecla. */
bool isPromoShown();
void setPromoShown (bool, juce::PropertiesFile&);
void load (juce::PropertiesFile&);

/** Los que se ven ahora en la barra. */
std::vector<const Menu*> shown();

juce::String menuOf (juce::CommandID);          // «Edición»
juce::String subOf (juce::CommandID);           // «Mover»; vacio si esta en el menu mismo
juce::String routeOf (juce::CommandID);         // «Edición > Mover»

/** Pone esas ordenes en un menu del boton derecho, con el nombre, el estado y la tecla de la barra, y siempre en el orden de la barra. Las que
    en la barra van en un submenu, tambien aqui (si son dos o mas). Una raya entre menu y menu. */
void addTo (juce::PopupMenu&, juce::ApplicationCommandManager&, const std::vector<juce::CommandID>&);
}
