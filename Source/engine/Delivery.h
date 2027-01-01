#pragma once

#include "Exporter.h"
#include "WorkProfile.h"

/**
    Entrega completa (0.73): un boton y sale todo lo de una promo, cada cosa en su carpeta. Por duracion, las mezclas de todas las
    versiones; de la primera, los stems y las pistas; y la pista de versiones, con los cierres de las demas, solo en la mas larga.

    Los stems llevan la ganancia que se ha dado a la mezcla de su version (normalizacion y master), para que sumados sean lo entregado.
    Las plantillas son archivos Entregas/<nombre>.json del perfil de trabajo. Studio no envia nada: deja un zip y un borrador de correo.
*/
namespace txs::Delivery
{
struct Template
{
    juce::String name, profile;                         // profile vacio: de fabrica
    juce::File file;

    bool stems = true, tracks = true;
    bool versionsOnlyInLongest = true;                  // la pista de versiones: los cierres son los mismos en todas las duraciones

    // Fichas: {fecha} {promo} {duracion} {version} {canal} {sesion} {pieza}
    juce::String mixFolder { "{duracion}/MIXES" }, stemFolder { "{duracion}/STEMS" }, trackFolder { "{duracion}/TRACKS" };
    juce::String mixName { "{fecha} {promo} {duracion} {version}" }, channelName { "{fecha} {promo} {duracion} {canal}" };
    juce::String zipName { "{promo}" };                 // vacio: sin zip

    std::vector<Exporter::Format> mixFormats { {} };    // cada mezcla, en todos ellos
    Exporter::Format channelFormat;

    bool sessionLevel = true;                           // el objetivo de la sesion; si no, los tres de abajo
    Exporter::Level level = Exporter::Level::loudness;
    float lufs = -23.0f, truePeak = -1.0f;

    std::map<juce::String, juce::String> names;         // pista o stem -> como se llama al entregarlo. "-": no se entrega

    juce::String mailSubject, mailText;                 // ademas, {enlace} y {archivos}

    juce::String label() const;
    /** Con que nombre sale: el de la tabla y, si no esta, el suyo sin «Stem». */
    juce::String nameOf (const juce::String& track) const;
};

/** Las de fabrica («Entrega completa» y «Cuña») y las de cada perfil. */
std::vector<Template> templates();
juce::Result save (Template&, const juce::String& profile, const juce::String& name);
juce::var toVar (const Template&);
Template fromVar (const juce::var&);

//==============================================================================
enum class Kind { mix, stem, track, versions };

struct Row
{
    Kind kind = Kind::mix;
    juce::String piece, channel;                        // channel: la pista de la sesion
    juce::File file;
    te::EditItemID marker, track;
    double seconds = 0.0;
    Exporter::Format format;
    juce::String note;                                  // lo que hay que mirar. Vacio: bien
};

struct Plan
{
    std::vector<Row> rows;
    juce::StringArray warnings;                         // de toda la sesion
    juce::String error;                                 // no se puede entregar
    juce::File folder;
    int notes() const;
};

/** folder: donde se crea la carpeta de la entrega. replace: sobre la que haya; si no, otra al lado, «(2)». No escribe nada. */
Plan plan (te::Edit&, const Template&, const juce::File& folder, bool replace, const juce::File& sessionFile);

/** Los stems ya escritos, sumados y comparados con su mezcla (0.73.2). Lo que no llega a -60 dBFS (el dither, el redondeo) no cuenta. */
struct StemSum
{
    bool checked = false;
    float worstDb = 0.0f;                               // en el tramo de 50 ms que mas se aparta: nivel de la suma menos el de la mezcla
    float residueDb = -200.0f;                          // pico de la resta
    double at = 0.0;                                    // donde, desde el principio del archivo
    bool same() const                                   { return residueDb <= -60.0f; }
};
StemSum compareStems (const juce::File& mix, const juce::Array<juce::File>& stems, const std::function<bool (double)>& progress = {});

struct Result
{
    bool ok = false, cancelled = false;
    juce::StringArray stemSums;                         // que ha salido al sumar los stems: una linea por duracion. Sin stems, nada
    bool stemsDiffer = false;
    juce::String error;
    std::vector<Exporter::FileResult> files;
    juce::StringArray warnings;
    juce::File folder, zip;
};

/** Lo exporta y hace el zip, que se vuelve a leer entero antes de darlo por bueno. Si se cancela, lo ya hecho se queda y no hay zip. */
Result run (te::Edit&, const Template&, const Plan&, const juce::File& sessionFile);

/** Las palabras de las fichas que no dependen de la pieza. */
juce::String fill (const juce::String& pattern, te::Edit&, const juce::File& sessionFile, int seconds = 0, const juce::String& version = {}, const juce::String& channel = {});

/** «mailto:» con el asunto y el texto: lo abre el programa de correo, sin destinatario. */
juce::URL mail (const Template&, te::Edit&, const juce::File& sessionFile, const Result&, const juce::String& link);
juce::String mailText (const Template&, te::Edit&, const juce::File& sessionFile, const Result&, const juce::String& link);

/** Con esos archivos dentro, con sus carpetas desde root. Se comprueba uno a uno al cerrarlo. */
juce::Result makeZip (te::Engine&, const juce::File& zip, const juce::File& root, const juce::Array<juce::File>& files);
} // namespace txs::Delivery
