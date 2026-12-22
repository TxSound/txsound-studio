#pragma once

#include "AppContext.h"
#include "engine/Video.h"

namespace txs
{

/** Importar un video a la sesion: convertirlo a un formato comodo, su audio a pistas y donde colocarlo. */
class VideoImportPanel : public juce::Component
{
public:
    struct Options
    {
        bool convert = false, audio = false;
        double start = 0;                       // instante de la linea de tiempo
        bool sessionAtOrigin = false;           // al principio, y la sesion pasa a empezar en el TC del video
    };

    VideoImportPanel (AppContext&, const juce::File&, const Video::Info&);

    void resized() override;

    Options getOptions() const;
    std::function<void (Options)> onImport;

    /** «1920 x 1080 · 25 fps · H.264 · 1:23 · 2 canales de audio · TC 10:00:00:00». */
    static juce::String describe (const Video::Info&);

private:
    AppContext& ctx;
    Video::Info info;
    std::optional<double> origin;
    juce::Label name, details, positionLabel, convertHelp, warning;
    juce::ToggleButton convert, audio;
    juce::ComboBox position;
    juce::TextButton import, cancel;
};

namespace VideoImport
{
    /** Elige el archivo y lo importa. onDone: al terminar bien (para ensenar la ventana de video). */
    void choose (AppContext&, std::function<void()> onDone);
    void show (AppContext&, const juce::File&, std::function<void()> onDone);

    /** Convierte el video que ya esta en la sesion y lo cambia por la copia. */
    void convertCurrent (AppContext&, std::function<void()> onDone);

    /** Trabajo largo, fuera del hilo de la interfaz: convierte y saca el audio en las carpetas de la sesion. */
    struct Prepared { juce::File video; juce::Array<juce::File> audio; };
    juce::Result prepare (const juce::File& video, const juce::File& sessionFolder, bool convert, bool audio, Prepared&,
                          const std::function<bool (double, const juce::String&)>& progress);

    /** Pone el video y su audio en la sesion, en un solo paso de deshacer. Con newSessionStart, la sesion pasa a empezar en
        ese TC (los clips que hubiera no se mueven del sitio). */
    void apply (te::Edit&, const Prepared&, double start, const juce::String& newSessionStart = {});
}

} // namespace txs
