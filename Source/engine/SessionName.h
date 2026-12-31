#pragma once

#include <tracktion_engine/tracktion_engine.h>

namespace te = tracktion;

/**
    El nombre de la sesion y el de la promo son cosas distintas (0.72): la sesion puede llamarse «260115 LA CASA DEL FARO ENE 2026» y la
    promo, «LA CASA DEL FARO». El de la promo se guarda en la sesion y es el que llevan los archivos.
*/
namespace txs::SessionName
{
/** Sin la fecha de delante ni el mes y el ano del final. */
juce::String promoIn (const juce::String& sessionName);
/** La fecha de delante, si la hay: AAMMDD. */
juce::String dateIn (const juce::String& sessionName);
juce::String dateOf (juce::Time);                                   // AAMMDD
inline const char* const dateFirstKey = "txNameDateFirst";         // ajuste: la fecha delante en las sesiones nuevas
juce::String withDate (const juce::String& name, juce::Time);       // si ya lleva una, se queda como esta

/** La guardada; si no hay, la que se saca del nombre de la sesion. */
juce::String promo (te::Edit&, const juce::File& sessionFile);
void setPromo (te::Edit&, const juce::String&);

/** La del nombre de la sesion; si no lleva, el dia en que se creo. */
juce::String date (const juce::File& sessionFile);
} // namespace txs::SessionName
