#pragma once

#include "AppContext.h"
#include "engine/PieceCopy.h"
#include "engine/Transcriber.h"

namespace txs
{
/** Montar las demas versiones (0.72): si hay pista de cierres y transcripcion, primero los escucha para saber de que version es cada
    uno; sin ella, van por su orden. Al acabar dice lo que ha hecho. Se cancela con su boton. */
class MountPanel : public juce::Component, private juce::Timer
{
public:
    explicit MountPanel (AppContext&);
    ~MountPanel() override;

    /** false si no hace falta escuchar nada, o no se puede. */
    bool start();
    void resized() override;

private:
    void timerCallback() override;
    void finish (const PieceCopy::Heard&);

    AppContext& ctx;
    const juce::File session;
    Transcriber listener;
    juce::Label status;
    double progress = 0.0;
    juce::ProgressBar bar { progress };
    juce::TextButton cancel { "Cancelar" };
};

namespace VersionsUi
{
    void mount (AppContext&);
}
} // namespace txs
