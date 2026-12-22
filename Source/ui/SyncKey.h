#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

/**
    Tecla para arrastrar un clip a otra pista en sincronia: sin que se mueva en el tiempo.
      - Perfil de Cubase / Nuendo: Ctrl.
      - Con cualquier perfil, y con el de Pro Tools en particular: la tecla Windows (Control en macOS).
    Se puede pulsar antes de arrastrar o a mitad.
*/
namespace txs::SyncKey
{
/** El Ctrl de Nuendo solo vale con su perfil; en los demas, Ctrl es para saltarse la rejilla. */
void setProfile (const juce::String& profileId, const juce::String& basedOn = {});
bool usesCtrl();

/** Si esta pulsada. Mientras se arrastra, evita que al soltar la tecla Windows se abra el menu Inicio. */
bool isDown (const juce::ModifierKeys&);

/** «Ctrl» o «Windows». */
juce::String name();

/** Para las pruebas: hace de tecla Windows. */
extern bool fakeWindowsKey;
} // namespace txs::SyncKey
