#pragma once

#include <tracktion_engine/tracktion_engine.h>
#include <vector>

namespace te = tracktion;

/**
    Grupos de pistas enlazadas (0.67), como los Edit/Mix Groups de Pro Tools y el Enlace de canales de Nuendo: lo que se hace en una
    pista pasa a las demas del grupo. No tienen nada que ver con las pistas de grupo (Routing), que son buses.

    Los grupos se guardan en la sesion (TXGROUPS) y cada pista dice en cuales esta: al duplicarla o guardarla en una plantilla los
    conserva. Todo se puede deshacer, menos activar y desactivar. Con Alt pulsado, el cambio es solo para esa pista.
*/
namespace txs::TrackGroups
{
enum Link { volume = 1, mute = 2, solo = 4, arm = 8, select = 16, edit = 32, everything = 63 };
struct Choice { Link link; const char* name; const char* help; };
const std::vector<Choice>& choices();

struct Group
{
    int id = 0;
    juce::String name;
    int links = everything;
    bool on = true;

    juce::String letter() const;            // «a», «b»...
};

using Tracks = juce::Array<te::AudioTrack*>;

std::vector<Group> list (te::Edit&);
std::vector<Group> of (const te::AudioTrack&);      // en los que esta, activos o no
Tracks members (te::Edit&, int id);

/** Los que cambian la sesion no abren paso de deshacer: lo abre quien llama. */
int create (te::Edit&, const Tracks&, const juce::String& name, int links = everything);
void update (te::Edit&, const Group&);
void remove (te::Edit&, int id);
void add (te::AudioTrack&, int id);
void takeOut (te::AudioTrack&, int id);

void setOn (te::Edit&, int id, bool);               // sin deshacer
bool anyOn (te::Edit&);
void setAllOn (te::Edit&, bool);

/** La pista y las que van con ella para eso, por sus grupos activos. Las de referencia, nunca. */
Tracks linked (te::AudioTrack&, Link);

/** Alt: solo esta pista. Lo mira quien atiende al raton. */
inline bool isAlone()       { return juce::ModifierKeys::currentModifiers.isAltDown(); }

/** Un cambio hecho a mano en un parametro: si es el volumen de una pista enlazada, las demas se mueven los mismos dB. Lo llama
    Automation, asi que vale para el raton y para las controladoras, y se escribe la automatizacion de todas. */
void parameterEvent (te::AutomatableParameter&, te::TxsParameterEvent, float before);

/** La M y la R de una pista, con las que van con ella (con Alt, solo esa). Las llaman Mezcla y las controladoras. */
void pressMute (te::AudioTrack&);
void pressArm (te::AudioTrack&);

/** Al cerrar la sesion: nada de ella se queda a medias. */
void forget (te::Edit&);
} // namespace txs::TrackGroups
