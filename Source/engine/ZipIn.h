#pragma once

#include <juce_core/juce_core.h>
#include <functional>
#include <vector>

/**
    Leer un zip de fuera (0.71.1). El de JUCE toma todos los nombres por UTF-8, y los que escribe Windows con tildes no lo son:
    no se podian crear los archivos. Aqui se mira la marca de cada entrada y, si no la lleva, se prueba UTF-8, CP850 y CP437.
    Tambien entiende los zips de mas de 4 GB, comprueba que cada archivo sale entero (CRC) y sigue si alguno falla.
*/
namespace txs::ZipIn
{
struct Item
{
    juce::String path;                  // con «/», ya limpio para Windows y sin repetir. Vacio: no se puede sacar (o es una carpeta)
    juce::String original;              // como viene en el zip
    juce::int64 size = 0, packed = 0, offset = 0;
    juce::uint32 crc = 0;
    int method = 0;
    bool locked = false, folder = false;
};

/** Las entradas, en su orden. Vacio si no es un zip o esta danado. */
std::vector<Item> read (const juce::File&);

/** Saca una. progress recibe los bytes ya escritos; si devuelve false se deja y no queda nada a medias. */
juce::Result extract (const juce::File& zip, const Item&, const juce::File& destination, const std::function<bool (juce::int64)>& progress);

/** El nombre de una entrada, de sus bytes. utf8: lleva la marca. */
juce::String nameFrom (const juce::MemoryBlock& bytes, bool utf8);

/** Una ruta que Windows admite y que no sale de la carpeta. */
juce::String cleanPath (const juce::String&);

juce::uint32 crc32 (const void* data, size_t bytes, juce::uint32 soFar = 0);
} // namespace txs::ZipIn
