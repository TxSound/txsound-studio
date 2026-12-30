#pragma once

#include <tracktion_engine/tracktion_engine.h>
#include <vector>

namespace te = tracktion;

/**
    Que archivo va a que pista, por el nombre (0.67): «Kick In.wav» a la pista «Bombo», «OH_L» y «OH_R» juntos a una estereo.
    No cuentan mayusculas, acentos, numeros ni separadores; el numero solo decide entre dos pistas igual de parecidas (Tom 1, Tom 2).
*/
namespace txs::TrackMatch
{
struct Name
{
    juce::StringArray words;            // sin lado ni numeros; los instrumentos, con su nombre comun («kick» y «bombo» son lo mismo)
    juce::StringArray instruments;      // las de «words» que son un instrumento
    juce::Array<int> numbers;
    char side = 0;                      // 'L', 'R' o nada
};
Name read (const juce::String&);

/** 0: no se parecen en nada que diga algo. */
float score (const Name& file, const Name& track);

struct Source { juce::File file; int channels = 1; double seconds = 0.0; };

struct Row
{
    std::vector<Source> files;          // uno, o dos si son el L y el R de lo mismo
    te::EditItemID track;               // sin valor: pista nueva
    bool skip = false;
    bool isStereo() const               { return files.size() == 2 || (! files.empty() && files[0].channels > 1); }
    juce::String name() const;          // para la pista nueva
};

std::vector<Row> propose (te::Edit&, const std::vector<Source>&);

/** Lo pone todo a partir de time. Devuelve lo que no ha podido entrar. El paso de deshacer lo abre quien llama; los archivos ya
    tienen que estar en la carpeta de la sesion. */
juce::StringArray apply (te::Edit&, const std::vector<Row>&, double time);
} // namespace txs::TrackMatch
