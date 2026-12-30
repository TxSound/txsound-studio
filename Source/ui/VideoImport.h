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
        int fpsNum = 0, fpsDen = 1;             // convertir a estos fps (0: a los suyos)
        bool sessionAtOrigin = false;           // al principio, y la sesion pasa a empezar en el TC del video
    };

    /** dropped: donde se ha soltado, si se ha soltado en la pista de video. */
    VideoImportPanel (AppContext&, const juce::File&, const Video::Info&, std::optional<double> dropped = {});

    void resized() override;

    Options getOptions() const;
    std::function<void (Options)> onImport;

    /** «1920 x 1080 · 25 fps · H.264 · 1:23 · 2 canales de audio · TC 10:00:00:00». */
    static juce::String describe (const Video::Info&);

private:
    AppContext& ctx;
    Video::Info info;
    std::optional<double> origin, dropped;
    juce::Label name, details, positionLabel, convertHelp, warning;
    juce::ToggleButton convert, audio, rate;
    juce::ComboBox position;
    juce::TextButton import, cancel;
};

namespace VideoImport
{
    /** Elige el archivo y lo importa. onDone: al terminar bien (para ensenar la ventana de video). */
    void choose (AppContext&, std::function<void()> onDone);
    void show (AppContext&, const juce::File&, std::function<void()> onDone, std::optional<double> dropped = {});

    /** Convierte el archivo de ese clip y lo cambia por la copia en todos los clips que lo usan. */
    void convert (AppContext&, const Video::Clip&, std::function<void()> onDone);

    /** Trabajo largo, fuera del hilo de la interfaz: convierte y saca el audio en las carpetas de la sesion. */
    /** Que se hace con su audio: una pista normal, una en Mute (es el del montaje, que ya viene en el AAF) o una en «Solo escucha» (0.69). */
    enum class Sound { normal, muted, listen };
    struct Prepared { juce::File video; juce::Array<juce::File> audio; Video::Info info; Sound sound = Sound::normal; };     // info vacia: se mira al ponerlo
    juce::Result prepare (const juce::File& video, const juce::File& sessionFolder, bool convert, bool audio, Prepared&,
                          const std::function<bool (double, const juce::String&)>& progress, int fpsNum = 0, int fpsDen = 1);

    /** Pone el video y su audio en la sesion, en un solo paso de deshacer. Con newSessionStart, la sesion pasa a empezar en
        ese TC (los clips que hubiera no se mueven del sitio). El audio va a la pista del audio de los videos anteriores, si
        es de su formato y tiene libre ese tramo; si no, a una nueva. */
    void apply (te::Edit&, const Prepared&, double start, const juce::String& newSessionStart = {});
}

} // namespace txs
