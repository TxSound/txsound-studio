#pragma once

#include "Transcriber.h"
#include "ScriptPlan.h"

/**
    Totales de otro trabajo (0.69): el guion pide unas frases y estan en los stems de una pieza anterior. Se escuchan los stems elegidos,
    se busca cada frase por lo que se dice y se trae solo ese trozo a la pista Totales, en el sitio de su texto.
*/
namespace txs::Fetch
{
struct Found
{
    juce::String line;              // la frase del guion
    juce::File file;                // el stem
    double start = 0.0, end = 0.0;  // dentro de el, ya con su margen
    double likeness = 0.0;          // 0 a 1
};

/** Los audios de una carpeta y de las que tenga dentro (sin los de Studio que no son material: ondas, copias). */
juce::Array<juce::File> audiosIn (const juce::File& folder, int most = 400);

/** Donde se dice esa frase: el tramo de palabras que mas se le parece. Nada si ninguno llega. */
std::optional<Found> find (const std::vector<ScriptText::Word>&, const juce::String& line);

/** Las frases, cada una en el stem donde mejor se oye. */
std::vector<Found> choose (const std::vector<Transcriber::Done>&, const std::vector<juce::File>& files, const juce::StringArray& lines);

/** Escucha esos archivos. onFinish, en el hilo de la interfaz. */
class Search
{
public:
    explicit Search (te::Engine&);
    ~Search();
    juce::Result start (const Transcriber::Tools&, const std::vector<juce::File>&, const juce::StringArray& lines);
    void cancel()                       { transcriber.cancel(); }
    bool isRunning() const              { return transcriber.isRunning(); }
    double getProgress() const          { return transcriber.getProgress(); }
    juce::String getStage() const       { return transcriber.getStage(); }
    std::function<void (juce::Result, std::vector<Found>)> onFinish;

private:
    te::Engine& engine;
    std::unique_ptr<te::Edit> desk;     // una sesion que no se ve, solo para escuchar
    std::vector<juce::File> files;
    juce::StringArray lines;
    Transcriber transcriber;
};

struct Put { int placed = 0, copies = 0; juce::StringArray missing, problems; };

/** Copia a Audio los stems que hacen falta y pone cada frase en la pista Totales, donde esta su texto (en todas las piezas que la
    piden). Donde ya hay algo, a «Totales 2». Un solo paso de deshacer. */
Put place (te::Edit&, const std::vector<Found>&, const juce::StringArray& lines);
} // namespace txs::Fetch
