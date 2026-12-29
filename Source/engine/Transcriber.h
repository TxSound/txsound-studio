#pragma once

#include "Texts.h"
#include "ScriptText.h"
#include <atomic>

/**
    Transcripcion en este equipo, sin internet (0.55). La hace whisper.cpp, un programa aparte que viene en su propio instalador
    («Transcripcion para TxSound Studio»): con la tarjeta grafica si es NVIDIA y, si no, con el procesador. Si falla, Studio sigue.
*/
namespace txs
{
class Transcriber : private juce::Thread, private juce::AsyncUpdater
{
public:
    struct Tools
    {
        juce::File program, model, vad;
        bool isValid() const                { return program.existsAsFile() && model.existsAsFile(); }
        static Tools find (te::Engine&);    // al lado de Studio; si no, donde lo deja su instalador; si no, la carpeta elegida
    };

    /** kind: el tipo con el que entran sus textos. clip: solo ese clip, contando desde su principio (0.62). */
    struct Source { te::EditItemID track; juce::String name, kind; te::EditItemID clip; };
    struct Done { Source source; std::vector<ScriptText::Word> words; juce::String language; };

    Transcriber() : Thread ("Transcripcion") {}
    ~Transcriber() override;

    /** Escucha cada pista por separado. Lo que hay que leer se apunta aqui (hilo de la interfaz); lo demas, por detras. */
    juce::Result start (te::Edit&, const Tools&, const juce::Array<Source>&, const juce::String& language, const juce::String& hint = {});
    void cancel();
    bool wasCancelled() const               { return cancelled; }       // la ultima: no es un fallo, no hay que avisar
    bool isRunning() const                  { return isThreadRunning(); }
    double getProgress() const              { return progress; }
    juce::String getStage() const;

    std::function<void (juce::Result, std::vector<Done>)> onFinish;      // hilo de la interfaz

    static std::vector<ScriptText::Word> readJson (const juce::String&);
    static juce::String languageIn (const juce::String& json);          // el que ha detectado: es, en...

    /** Coloca lo transcrito en la pista de textos, con el texto del guion si lo hay. El paso de deshacer lo abre quien llama.
        replace: antes quita los textos de esos tipos que caen donde se ha escuchado. */
    static int place (te::Edit&, const std::vector<Done>&, const juce::StringArray& script, bool replace);

private:
    struct Piece { juce::File file; double start, length, offset, speed; float gain; };
    struct Job { Source source; std::vector<Piece> pieces; double end = 0.0; juce::File wav; };

    void run() override;
    void handleAsyncUpdate() override;
    juce::Result mix (Job&);
    juce::Result listen (bool gpu);
    void setStage (const juce::String&);

    Tools tools;
    juce::String language, hint, stage;
    std::vector<Job> jobs;
    juce::File folder;
    std::atomic<double> progress { 0.0 };
    std::atomic<bool> cancelled { false };
    juce::CriticalSection lock, processLock;
    juce::ChildProcess process;             // en marcha solo mientras se escucha; con processLock para abrirlo y cerrarlo
    juce::Result result = juce::Result::ok();
    std::vector<Done> done;
};
} // namespace txs
