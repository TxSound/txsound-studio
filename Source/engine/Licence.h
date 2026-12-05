#pragma once

#include "licensing/License.h"

namespace txs
{

/**
    Licencia TxSound del producto "studio" (sistema unico de licencias de la suite).
    Archivo: %APPDATA%\TxSound\Studio\licencia.txlic

    Edicion Edu: la licencia es un registro de cortesia (nombre del alumno en la ventana);
    la aplicacion funciona igual sin ella. Al ser GPLv3, no es una proteccion.
    Edicion Pro: la licencia sera obligatoria.
*/
struct StudioLicence : tx::lic::Manager
{
    StudioLicence() : Manager ("studio", "Studio") {}
};

} // namespace txs
