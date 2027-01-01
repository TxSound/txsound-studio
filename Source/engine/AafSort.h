#pragma once

#include "AafImport.h"
#include "WorkProfile.h"

/**
    Reparto automatico de un AAF (0.47): cada clip a su pista (locucion, totales, efectos, musica...), por su nombre, por lo que se
    corrigio otras veces y por como suena. Los clips que no se solapan comparten pista, aunque en el AAF vayan escalonados.

    Va entre Aaf::prepare y Aaf::apply, y se deshace con el mismo paso que la importacion. Suena igual que sin repartir: el nivel,
    el panorama y el mute de las pistas del AAF pasan a sus clips.
*/
namespace txs::AafSort
{
/** El AAF ya repartido: lo que se da a Aaf::apply. */
struct Result
{
    Aaf::Document document;
    Aaf::Prepared prepared;             // sus lanes senalan a document
    Aaf::Placement where;
};

/** Dos clips mono que son los canales de un mismo archivo, uno a cada lado, pasan a ser uno estereo. Antes de prepare. */
void joinPairs (Aaf::Document&);

/** Como suena cada clip. Largo: en el hilo de prepare. */
using Kinds = std::map<const Aaf::Clip*, AudioKind>;
Kinds listen (const Aaf::Prepared&, const std::function<bool (double)>& progress);

/** Hilo de la interfaz. where: donde empieza y lo demas; sus destinos se rehacen. */
std::unique_ptr<Result> sort (te::Edit&, const Aaf::Document&, const Aaf::Prepared&, const Kinds&, const WorkProfile&, const Aaf::Placement& where);

/** La sesion tiene las pistas de una promo (Spot, Cuña, o una propia con Totales, Locución, Efectos y Música). Las de antes de la
    0.73, que no dicen su plantilla, cuentan como promo. */
bool isPromo (te::Edit&);

/** «Locución: 4 clips · Música: 2 clips...», para el informe. */
juce::String describe (const Result&);

/** Los clips que se han movido a mano desde la importacion. Se llama al guardar. Devuelve cuantos nombres ha aprendido. */
int learnFrom (te::Edit&, WorkProfile&);

/** El perfil con el que se repartio (vacio si ninguno). */
juce::String profileOf (const te::Edit&);
} // namespace txs::AafSort
