#pragma once

#include "engine/Basics.h"

namespace txs
{

/** Ventana de los plugins basicos, con el aspecto TxSound: grafica de lo que hace, controles y la ayuda de cada uno. */
std::unique_ptr<te::Plugin::EditorComponent> createBasicEditor (BasicPlugin&);

} // namespace txs
