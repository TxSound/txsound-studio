#pragma once

#include "AppContext.h"

/** Guardar la sesion con otro nombre: en la misma carpeta (comparte el audio) o en una nueva, con todo copiado. */
namespace txs::SaveAs
{
void ask (AppContext&, std::function<void()> onDone);
}
