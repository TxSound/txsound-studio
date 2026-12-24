#pragma once

#include "OfflineChain.h"

/**
    Favoritos del procesado offline (0.51): cuatro bancos de botones. Cada uno guarda una cadena entera, con los ajustes de sus
    plugins. Son del usuario, para todas sus sesiones: Documentos\TxSound Studio\Procesado\favoritos.json.
*/
namespace txs::OfflineFavourites
{
constexpr int banks = 4, slots = 10;

struct Favourite
{
    juce::String name;                  // vacio: boton libre
    OfflineChain::Steps steps;
    bool clear = false;                 // en vez de anadir, quita todo el procesado
};

const Favourite& get (int bank, int slot);
void set (int bank, int slot, Favourite);           // con el nombre vacio, lo libera
void swap (int bank, int a, int b);
juce::String bankName (int bank);
void renameBank (int bank, const juce::String&);
void restore (int bank);                            // como venia
void reload();                                      // lo vuelve a leer del disco

juce::File file();
void setFileForTests (const juce::File&);
} // namespace txs::OfflineFavourites
