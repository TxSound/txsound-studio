#pragma once
#include "SyncFinder.h"

/**
    Varios micros de la misma grabacion (0.75): caja arriba y abajo, bombo dentro y fuera, overheads. El reloj es el mismo, asi que no hay
    deriva ni saltos: un solo desfase, de muy pocos milisegundos, para toda la toma. La polaridad no se decide: se dice lo que parece, con lo
    que pasa al sumarlas de las dos maneras, y se elige de oido.
*/
namespace txs::SameTake
{
struct Result
{
    SyncFinder::Result found;               // driftPpm, siempre 0
    double plainDb = 0.0, turnedDb = 0.0;   // la suma ya colocada, tal cual y con la segunda invertida, respecto a las dos sin mirar la fase
};

/** reach: cuanto se busca a cada lado de donde esta ahora, en segundos. Cualquier hilo. */
Result find (const SyncFinder::Audio& master, const SyncFinder::Audio& other, double expected, double reach, const std::function<bool (double)>& progress = {});
}
