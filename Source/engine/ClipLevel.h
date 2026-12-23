#pragma once

#include "ClipGain.h"
#include "Normalize.h"

/** Nivel de un clip tal como suena antes de la pista: con su ganancia, su linea de ganancia y sus bordes. */
namespace txs::ClipLevel
{
/** Lo que hace falta para medir un trozo de clip fuera del hilo de mensajes. */
struct Piece
{
    juce::File file;
    double start = 0.0, end = 0.0;          // segundos del archivo
    float gainDb = 0.0f;
    std::vector<ClipGain::Range> ranges;
    bool monoAsInMix = Normalize::monoAsInMix;      // la opcion que habia al pedirlo

    bool operator== (const Piece&) const;
};

/** Trozo del clip entre a y b (linea de tiempo). */
Piece pieceOf (const te::AudioClipBase&, double a, double b);

std::optional<Normalize::Measure> measure (const Piece&, std::function<bool()> shouldStop = {});
} // namespace txs::ClipLevel
