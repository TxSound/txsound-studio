#pragma once

#include <tracktion_engine/tracktion_engine.h>

namespace te = tracktion;

namespace txs::TrackHelpers
{
    //==============================================================================
    // Formato de pista: mono o estereo (como al crear pistas en Pro Tools / Nuendo)

    bool isStereo (const te::AudioTrack&);
    void setStereo (te::AudioTrack&, bool stereo);

    /** Crea una pista de audio al final de la sesion y le asigna la primera entrada libre
        del formato adecuado. */
    /** Color por defecto de la pista numero n (paleta alternada). */
    juce::Colour defaultColour (int n);

    te::AudioTrack* addAudioTrack (te::Edit&, bool stereo, const juce::String& name,
                                   juce::Colour colour = {});

    /** Pista de instrumento: aloja un plugin instrumento (VST3i, p. ej. TxSound Connect) en su primera
        ranura y no tiene entrada fisica. Es una pista de audio estereo con el instrumento delante de los inserts. */
    te::AudioTrack* addInstrumentTrack (te::Edit&, const juce::String& name = {});
    bool isInstrumentTrack (const te::AudioTrack&);

    /** Instrumento de la pista (nullptr si no hay). */
    te::Plugin* getInstrument (te::AudioTrack&);

    /** Coloca (o sustituye) el instrumento de la pista; siempre va el primero de la cadena. */
    void setInstrument (te::AudioTrack&, te::Plugin::Ptr);

    /** Pistas de audio de la sesion (sin master ni pistas internas). */
    juce::Array<te::AudioTrack*> getAudioTracks (te::Edit&);

    //==============================================================================
    // Entradas

    /** Primer arranque: entradas fisicas en mono (cada una por separado). */
    void applyDefaultInputLayout (te::Engine&);

    /** Dispositivos de entrada disponibles para una pista mono o estereo. */
    juce::Array<te::WaveInputDevice*> getInputsFor (te::Engine&, bool stereo);

    /** Entrada asignada a la pista (nullptr si ninguna). */
    te::WaveInputDevice* getAssignedInput (te::AudioTrack&);

    /** Asigna una entrada (nullptr = sin entrada). */
    void assignInput (te::AudioTrack&, te::WaveInputDevice*);

    /** Tras abrir una sesion: las pistas sin entrada valida reciben una por defecto. */
    void restoreInputs (te::Edit&);

    //==============================================================================
    // Grabacion

    bool isArmed (te::AudioTrack&);
    void setArmed (te::AudioTrack&, bool);
    bool anyTrackArmed (te::Edit&);

    //==============================================================================
    // Inserts (plugins visibles para el alumno: sin volumen, medidor ni toma interna)

    juce::Array<te::Plugin*> getInserts (te::PluginList&);
    bool isUserInsert (te::Plugin&);

    /** Quita todos los inserts de esas pistas; el instrumento, los envios y el fader se quedan. Devuelve cuantos eran. El paso de
        deshacer lo abre quien llama. */
    int removeInserts (const juce::Array<te::AudioTrack*>&);
    constexpr int maxInserts = 5;   // como Pro Tools: 5 inserts por bloque (A-E)

    /** Ranuras fijas (0.63): cada insert guarda la suya y puede haber huecos entre ellos. En la cadena van en ese mismo orden. Los de una
        sesion antigua, que no la llevan, ocupan las primeras. */
    int slotOf (te::Plugin&);                                   // -1 si no es un insert
    te::Plugin* insertAt (te::PluginList&, int slot);           // nullptr: vacia
    std::array<te::Plugin*, maxInserts> insertSlots (te::PluginList&);     // todas de una pasada: para lo que se mira a menudo
    int freeSlot (te::PluginList&);                             // detras del ultimo; si no cabe, el primer hueco; -1: llena
    void removeInsert (te::Plugin&);                            // los demas se quedan en su ranura

    /** Antes de abrir el paso de deshacer que lo quita: apunta sus ajustes en la sesion. Tracktion suelta un plugin quitado al cabo de
        un segundo, y deshacer lo volveria a crear como estaba la ultima vez que se guardo. */
    void keepSettings (te::Plugin&);
    void keepSettings (te::AudioTrack&);                        // los de toda la pista, antes de borrarla

    /** La primera entrada de ese formato que no usa otra pista (nullptr si no hay). */
    te::WaveInputDevice* freeInput (te::AudioTrack&, bool stereo);

    /** Inserta un plugin en esa ranura. Si esta ocupada, empuja a los de abajo. */
    void insertPluginAt (te::PluginList&, te::Plugin::Ptr, int slot, bool isMaster);
}
