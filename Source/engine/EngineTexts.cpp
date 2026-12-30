#include "EngineTexts.h"
#include "ui/Text.h"
#include <juce_core/juce_core.h>

namespace txs::EngineTexts
{
static const char* const texts[][2] =
{
    // Guardar
    { "Save edit",                                              "Guardar sesión" },
    { "Unable to save edit \"XEDTX\" to file: XFNX",            "No se ha podido guardar la sesión en:\nXFNX\n\nComprueba que hay sitio en el disco, que sigue conectado y que otro programa no tiene abierto el archivo." },
    { "File or directory is read-only",                         "El archivo o la carpeta es de solo lectura" },
    { "Carry on anyway",                                        "Seguir de todos modos" },

    // Grabar
    { "Recording",                                              "Grabar" },
    { "Recording error - disk space is getting dangerously low!", "Queda muy poco sitio en el disco. Para la grabación y libera espacio: si se llena, la toma puede quedar cortada." },
    { "The directory\nXZZX\ndoesn't exist",                     "No existe la carpeta\nXZZX" },
    { "The directory\nXZZX\n doesn't have write-access",        "No se puede escribir en la carpeta\nXZZX" },
    { "Can't overwrite the existing file:",                     "No se puede sustituir el archivo:" },
    { "Recording already in progress",                          "Ya se está grabando" },
    { "Couldn't record!",                                       "No se ha podido grabar." },
    { "Couldn't create the file: XZZX",                         "No se puede crear el archivo: XZZX" },
    { "Unable to start recording",                              "No se ha podido empezar a grabar" },
    { "The device \"XZZX\" \nnever reached the trigger threshold set for recording (THRX).", "La entrada «XZZX» no ha llegado al nivel puesto para empezar a grabar (THRX)." },
    { "The device \"XZZX\" \nnever got as far as the punch-in marker, so didn't start recording!", "La entrada «XZZX» no ha llegado al punto de entrada del pinchazo: no se ha grabado nada." },
    { "The device \"XZZX\" \nrecorded a zero-length file which won't be added to the edit", "La entrada «XZZX» no ha grabado nada: no se añade a la sesión." },
    { "Couldn't create audio files for multiple takes",         "No se han podido separar las vueltas de la grabación en tomas. No se ha perdido nada: el clip tiene la grabación entera; alárgalo por la derecha para ver las demás vueltas." },
    { "Audio recording failed to write to disk!",               "La grabación se ha parado: no se puede escribir en el disco. Lo grabado hasta ahí está en la pista. Comprueba que hay sitio y que el disco sigue conectado." },
    { "Couldn't add the new recording to the project!",         "No se ha podido añadir la grabación a la sesión." },
    { "Can't change tracks whilst recording is active",         "No se puede cambiar de pista mientras se graba" },
    { "Failed to start recording: No input devices",            "No se ha podido empezar a grabar: no hay ninguna entrada" },
    { "Recording is only possible  when at least one active input device is assigned to a track", "Para grabar hace falta una pista con una entrada activa." },
    { "To record in loop mode, the length of loop must be greater than 2 seconds.", "Para grabar en ciclo, la zona debe durar al menos 2 segundos." },
    { "Recording can be done in either loop mode or punch in/out mode, but not both at the same time!", "Se graba en ciclo o con pinchazo in/out, pero no las dos cosas a la vez." },
    { "Can only abort a recording when something's actually recording.", "No se está grabando." },
    { "Can't play in loop mode unless the in/out markers are further apart", "La zona del ciclo es demasiado corta para reproducirla." },
    { "Can't add any more clips to this track!",                "En esta pista no caben más clips." },

    // Exportar
    { "Rendering",                                              "Exportar" },
    { "Couldn't render",                                        "No se ha podido exportar" },
    { "The rendered section was completely silent - no file was produced", "En ese tramo no suena nada: no se ha creado ningún archivo." },
    { "Couldn't read intermediate file",                        "No se ha podido leer el archivo intermedio" },
    { "Couldn't write to target file",                          "No se ha podido escribir en el archivo de destino" },
    { "Couldn't render, as the selected region was empty",      "No se puede exportar: el tramo está vacío" },
    { "Couldn't write to this file - check that it's not read-only and that you have permission to access it", "No se puede escribir en ese archivo. Comprueba que no es de solo lectura y que tienes permiso." },
    { "Couldn't render - couldn't create the directory specified", "No se puede exportar: no se ha podido crear la carpeta" },
    { "Couldn't render - the file chosen didn't have write permission", "No se puede exportar: no se puede escribir en ese archivo" },

    // Ventanas de JUCE
    { "Cancel", "Cancelar" }, { "Yes", "Sí" }, { "No", "No" }, { "Overwrite", "Sustituir" },
    { "Cut", "Cortar" }, { "Copy", "Copiar" }, { "Paste", "Pegar" }, { "Delete", "Eliminar" }, { "Select All", "Seleccionar todo" }, { "Undo", "Deshacer" }, { "Redo", "Rehacer" },
    { "(no choices)", "(no hay nada)" },
};

void install()
{
    auto quoted = [] (const char* s) { return tx::T (s).replace ("\"", "\\\"").replace ("\n", "\\n").quoted(); };
    juce::String all ("language: Spanish\ncountries: es\n\n");

    for (auto& t : texts)
        all << quoted (t[0]) << " = " << quoted (t[1]) << "\n";

    juce::LocalisedStrings::setCurrentMappings (new juce::LocalisedStrings (all, false));
}
} // namespace txs::EngineTexts
