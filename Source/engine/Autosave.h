#pragma once

#include <tracktion_engine/tracktion_engine.h>

namespace te = tracktion;

namespace txs
{

/**
    Copia automatica de la sesion abierta y recuperacion tras un cierre inesperado.

    Cada pocos minutos, si hay cambios sin guardar, se escribe una copia con fecha en

        <sesion>/Copias de seguridad/<nombre> 2026-12-22 12.30.05.txstudio

    (como los «Session File Backups» de Pro Tools). La sesion no se toca: solo se guarda cuando lo pide el usuario, al
    terminar de grabar o al cerrar. Junto a las copias, «<nombre>.pendiente» dice cual tiene cambios que aun no estan en
    la sesion; se borra al guardar. Si sigue ahi al abrir, es que Studio se cerro mal: no depende de fechas ni relojes.

    Reproduciendo o grabando, la copia no pregunta su estado a los plugins (podria oirse): se completa al parar.
*/
class Autosave : private juce::Timer
{
public:
    explicit Autosave (te::Edit&);

    /** Hace una copia ahora. false si no hacia falta (nada nuevo, o se esta exportando) o no se ha podido (ver onError). */
    bool copyNow();

    /** La sesion se acaba de guardar: no queda nada pendiente. */
    void saved();

    /** Lo hecho hasta ahora esta guardado en la sesion o en una copia. */
    bool isSafe() const;

    /** Ultimo recurso, si no se puede escribir en la carpeta de la sesion: la escribe entera en la primera de estas carpetas
        que se pueda, con las rutas completas de sus audios. Devuelve el archivo, o uno nulo si no ha sido posible. */
    juce::File rescue (const juce::Array<juce::File>& folders);

    /** No se ha podido escribir la copia (disco lleno, sin permiso...). Se avisa una sola vez por sesion. */
    std::function<void (const juce::String&)> onError;

    //==============================================================================
    static constexpr double defaultMinutes = 3.0;
    static constexpr int maxCopies = 20;            // por sesion; las mas antiguas se borran

    static double minutes (te::Engine&);            // 0: sin copias automaticas
    static void setMinutes (te::Engine&, double);

    //==============================================================================
    struct Copy { juce::File file; juce::Time time; };

    static juce::File folderFor (const juce::File& session);
    static std::vector<Copy> copies (const juce::File& session);       // la mas reciente, primero

    /** La copia con cambios que no llegaron a guardarse, o ninguna. Si la sesion no se puede leer (un corte de luz al
        guardar), la copia mas reciente que se pueda leer. */
    static std::optional<Copy> pending (const juce::File& session);
    static void discardPending (const juce::File& session);             // la copia se queda en la carpeta

    /** Pone la copia pendiente en el sitio de la sesion. Lo que habia guardado pasa a ser una copia mas. */
    static juce::Result recover (const juce::File& session);

    /** Las copias, abiertas desde su carpeta, no encontrarian sus audios: se llevan al lado de la sesion con otro nombre. */
    static bool isCopy (const juce::File&);
    static juce::File sessionOf (const juce::File& copy);
    static juce::File bringOut (const juce::File& copy);                // archivo nulo si no se ha podido

    /** Se puede leer entera y es una sesion. */
    static bool isReadable (const juce::File& session);

private:
    void timerCallback() override;

    te::Edit& edit;
    juce::Time lastChangeCopied, lastRescued;
    juce::File rescued;
    juce::uint64 lastContent = 0;
    double lastTime = 0.0;                          // de la ultima copia o guardado (ms)
    bool pluginsPending = false, errorShown = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Autosave)
};

} // namespace txs
