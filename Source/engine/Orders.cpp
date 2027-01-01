#include "Orders.h"
#include "Listen.h"
#include "Markers.h"
#include "Reference.h"
#include "Routing.h"
#include "Templates.h"
#include "TrackHelpers.h"
#include "Versions.h"
#include "WorkProfile.h"
#include "AafSort.h"
#include "ui/Text.h"

using tx::T;

namespace txs::Orders
{
//==============================================================================
//  Entender
//==============================================================================
juce::StringArray wordsOf (const juce::String& s)
{
    static const juce::String from = juce::String::fromUTF8 ("áàäâéèëêíìïîóòöôúùüûñç"), to = "aaaaeeeeiiiioooouuuunc";
    const auto low = s.toLowerCase();
    juce::String clean;
    for (auto p = low.getCharPointer(); ! p.isEmpty(); ++p)
    {
        const auto c = *p;
        const int k = from.indexOfChar (c);
        clean << juce::String::charToString (k >= 0 ? to[k] : juce::CharacterFunctions::isLetterOrDigit (c) ? c : (juce::juce_wchar) ' ');
    }
    return juce::StringArray::fromTokens (clean.trim(), " ", {}).joinIntoString (" ").isEmpty() ? juce::StringArray() : [&] { auto w = juce::StringArray::fromTokens (clean, " ", {}); w.removeEmptyStrings(); return w; }();
}

bool alike (const juce::String& a, const juce::String& b)
{
    if (a == b) return true;
    const int n = a.length(), m = b.length();
    if (juce::jmin (n, m) < 4 || std::abs (n - m) > 2 || a.containsAnyOf ("0123456789")) return false;
    const int most = m >= 9 ? 2 : 1;
    std::vector<std::vector<int>> d ((size_t) n + 1, std::vector<int> ((size_t) m + 1));
    for (int i = 0; i <= n; ++i) d[(size_t) i][0] = i;
    for (int k = 0; k <= m; ++k) d[0][(size_t) k] = k;
    for (int i = 1; i <= n; ++i)
        for (int k = 1; k <= m; ++k)
        {
            const auto I = (size_t) i, K = (size_t) k;
            d[I][K] = juce::jmin (d[I - 1][K] + 1, d[I][K - 1] + 1, d[I - 1][K - 1] + (a[i - 1] == b[k - 1] ? 0 : 1));
            if (i > 1 && k > 1 && a[i - 1] == b[k - 2] && a[i - 2] == b[k - 1]) d[I][K] = juce::jmin (d[I][K], d[I - 2][K - 2] + 1);
        }
    return d[(size_t) n][(size_t) m] <= most;
}

const std::vector<Example>& examples()
{
    static const std::vector<Example> e {
        { What::check,     T ("comprueba todo"),                              T ("Revisa la sesión antes de entregar. No cambia nada.") },
        { What::check,     T ("comprueba que todo está en niveles"),          {} },
        { What::clicks,    T ("limpia los clics de las voces"),               T ("Busca chasquidos y los repara. El archivo original no se toca.") },
        { What::clicks,    T ("quita los ruidos de boca de la locución"),     {} },
        { What::level,     T ("nivela la voz"),                               T ("Iguala frases y palabras con la línea de ganancia del clip.") },
        { What::level,     T ("iguala la locución a -23 LUFS"),               {} },
        { What::normalise, T ("normaliza la música a -23 LUFS"),              T ("Cambia la ganancia de cada clip hasta ese valor.") },
        { What::normalise, T ("normaliza lo elegido a -1 dB de pico"),        {} },
        { What::silences,  T ("detecta los silencios de la locución"),        T ("Abre Detectar silencio con esos clips.") },
        { What::find,      T ("busca la pista música"),                       T ("Va a una pista o a un marcador por su nombre.") },
        { What::find,      T ("ve al marcador estreno"),                      {} },
        { What::fitMusic,  T ("ajusta la música a 20 segundos"),              T ("Propone cortes a compás para que dure eso.") },
        { What::versions,  T ("monta las demás versiones"),                   T ("Copia la primera versión de cada duración en su sitio.") },
        { What::deliver,   T ("prepara la entrega"),                          T ("Abre Entrega completa. No exporta hasta que tú lo digas.") }
    };
    return e;
}

namespace
{
struct Grammar
{
    What what;
    juce::StringArray verbs, nouns;     // hacen falta de los dos
    juce::StringArray alone;            // estas bastan
};

juce::StringArray list (const char* s)      { return juce::StringArray::fromTokens (s, " ", {}); }

const std::vector<Grammar>& grammar()
{
    static const std::vector<Grammar> g {
        { What::check,     list ("comprueba comprobar revisa revisar verifica verificar repasa repasar chequea mira"), list ("todo todos niveles nivel sesion bien mezcla errores fallos problemas entregar versiones piezas"), {} },
        { What::clicks,    list ("limpia limpiar quita quitar elimina eliminar repara reparar arregla arreglar borra borrar saca sacar"), list ("clic clics click clicks chasquido chasquidos pop pops boca saliva labios chasquean"), list ("declick declic") },
        { What::level,     list ("nivela nivelar iguala igualar uniforma uniformar empareja emparejar"), list ("voz voces locucion locutor locutora palabras frases totales entrevista volumen niveles nivel"), {} },
        { What::normalise, list ("normaliza normalizar"), {}, list ("normaliza normalizar") },
        { What::normalise, list ("lleva llevar pon poner sube subir baja bajar deja dejar"), list ("lufs db dbfs dbtp decibelios"), {} },
        { What::silences,  list ("detecta detectar quita quitar busca buscar corta cortar elimina eliminar separa separar borra borrar encuentra"), list ("silencio silencios huecos hueco pausas"), {} },
        { What::find,      list ("busca buscar encuentra encontrar ve ir vete llevame muestra ensena mostrar"), list ("pista pistas marcador marcadores"), {} },
        { What::fitMusic,  list ("ajusta ajustar acorta acortar alarga alargar encaja encajar cuadra cuadrar adapta adaptar recorta"), list ("musica musicas cancion tema sintonia cama"), {} },
        { What::versions,  list ("monta montar copia copiar duplica crea haz prepara"), list ("versiones version"), {} },
        { What::deliver,   list ("prepara preparar haz hacer genera crea abre"), list ("entrega entregas zip"), list ("entrega entregar entregalo") }
    };
    return g;
}

const juce::StringArray& fillers()
{
    static const auto f = list ("a al ante con de del desde el la las lo los un una unos unas y e o u en por para que esta estan este esta estos estas ese esa mi mis me se su sus todo todos toda todas favor porfa quiero "
                                "puedes podrias necesito hay ahora antes despues bien muy mas menos solo cada demas otras segundos segundo seg s lufs db dbfs dbtp rms pico real decibelios ruido ruidos clip clips sesion "
                                "pista pistas marcador marcadores audio audios elegido elegidos elegida seleccion seleccionado seleccionados todavia dure duren duracion sobre llamada llamado");
    return f;
}

const std::vector<std::pair<Who, juce::StringArray>>& whos()
{
    static const std::vector<std::pair<Who, juce::StringArray>> w {
        { Who::selected, list ("elegido elegidos elegida elegidas seleccion seleccionado seleccionados seleccionada") },
        { Who::voices,   list ("voz voces locucion locuciones locutor locutora loc") },
        { Who::totales,  list ("totales total tot entrevista entrevistas") },
        { Who::music,    list ("musica musicas cancion tema sintonia mus") },
        { Who::effects,  list ("efecto efectos fx ambiente ambientes") } };
    return w;
}

bool has (const juce::StringArray& words, const juce::StringArray& known, juce::String* which = nullptr)
{
    for (auto& w : words) for (auto& k : known) if (alike (w, k)) { if (which != nullptr) *which = w; return true; }
    return false;
}

/** El numero que dice la frase. Los del nombre de la pista («Música 2») no cuentan. */
std::optional<double> numberIn (const juce::String& phrase, juce::StringArray ofName)
{
    const auto s = phrase.replaceCharacter (',', '.');
    for (int i = 0; i < s.length(); ++i)
        if (juce::CharacterFunctions::isDigit (s[i]) && (i == 0 || ! juce::CharacterFunctions::isLetterOrDigit (s[i - 1])))
        {
            int z = i;
            while (z < s.length() && (juce::CharacterFunctions::isDigit (s[z]) || (s[z] == '.' && juce::CharacterFunctions::isDigit (s[z + 1])))) ++z;
            const auto text = s.substring (i, z);
            i = z;
            if (const int k = ofName.indexOf (text); k >= 0) { ofName.remove (k); continue; }
            return text.getDoubleValue();
        }
    return {};
}
} // namespace

Reading read (const juce::String& phrase, const juce::StringArray& tracks)
{
    Reading r;
    const auto words = wordsOf (phrase);
    if (words.isEmpty()) return r;

    // Cuanto encaja cada clase: 2, verbo y nombre; 1, solo uno
    std::map<What, float> score;
    std::map<What, juce::StringArray> own;
    for (auto& g : grammar())
    {
        const bool verb = has (words, g.verbs), noun = has (words, g.nouns), alone = has (words, g.alone);
        const float s = alone ? 2.0f : (verb && noun) ? 2.0f : verb ? 1.0f : noun ? 0.5f : 0.0f;
        if (s > score[g.what]) score[g.what] = s;
        for (auto* l : { &g.verbs, &g.nouns, &g.alone }) own[g.what].addArray (*l);
    }

    // «busca los silencios» no es buscar una pista; «comprueba los clics», ninguna de las dos
    if (score[What::silences] >= 2.0f) score[What::find] = juce::jmin (score[What::find], 1.0f);
    if (score[What::find] >= 2.0f)     score[What::silences] = juce::jmin (score[What::silences], 1.0f);
    // «iguala la voz a -23»: nivelar, aunque diga un valor
    if (score[What::level] >= 2.0f && ! has (words, list ("normaliza normalizar"))) score[What::normalise] = juce::jmin (score[What::normalise], 1.0f);

    // «comprueba todo antes de entregar»: una sola orden
    if (score[What::check] >= 2.0f && words.contains ("antes")) score[What::deliver] = 0.5f;

    // De quien habla. Primero, una pista por su nombre entero
    Order o;
    juce::StringArray named;
    for (auto& t : tracks)
    {
        const auto tw = wordsOf (t);
        if (tw.isEmpty()) continue;
        for (int i = 0; i + tw.size() <= words.size(); ++i)
        {
            bool same = true;
            for (int k = 0; k < tw.size() && same; ++k) same = words[i + k] == tw[k];
            if (same && tw.size() > wordsOf (o.track).size()) { o.track = t; o.who = Who::track; named = tw; }
        }
    }
    // «la musica» es toda la musica; «música 2», esa pista
    juce::Array<Who> said;
    for (auto& [w, names] : whos()) if (has (words, names)) said.add (w);
    if (named.size() <= 1 && ! said.isEmpty()) { o.who = said[0]; o.track = {}; named.clear(); }
    if (o.who == Who::unsaid && has (words, list ("todo todos toda todas"))) o.who = Who::everything;

    What best = What::check;
    float top = 0.0f, second = 0.0f;
    for (auto& [w, s] : score) if (s > top) { second = top; top = s; best = w; } else second = juce::jmax (second, s);

    // Lo que no se ha entendido de la frase: con dos palabras sueltas o una negacion, no esta claro
    int strange = 0;
    for (auto& w : words)
    {
        if (w.containsOnly ("0123456789") || fillers().contains (w) || named.contains (w) || has ({ w }, own[best])) continue;
        bool who = false;
        for (auto& [k, names] : whos()) who = who || has ({ w }, names);
        if (! who) ++strange;
    }
    const bool denied = words.contains ("no") || words.contains ("sin") || words.contains ("nunca") || words.contains ("tampoco");
    const bool twoOrders = second >= 2.0f || (said.size() > 1 && best != What::check && best != What::find);
    const bool clear = top >= 2.0f && ! twoOrders && ! denied && (strange <= 1 || best == What::find);

    auto offer = [&]
    {
        std::vector<std::pair<float, What>> order;
        for (auto& [w, s] : score) if (s > 0.0f) order.push_back ({ s, w });
        std::stable_sort (order.begin(), order.end(), [] (auto& a, auto& b) { return a.first > b.first; });
        for (auto& [s, w] : order)
            if (r.similar.size() < 3)
                r.similar.push_back (*std::find_if (examples().begin(), examples().end(), [w = w] (auto& e) { return e.what == w; }));
    };
    if (! clear) { offer(); return r; }

    o.what = best;
    const auto number = numberIn (phrase, named);

    if (best == What::clicks) o.mouth = has (words, list ("boca saliva labios"));
    if (best == What::normalise || best == What::level)
    {
        if (has (words, list ("lufs")))      o.unit = Normalize::Mode::lufs;
        else if (words.contains ("rms"))     o.unit = Normalize::Mode::rms;
        else if (words.contains ("pico"))    o.unit = Normalize::Mode::peak;
        // «sube la musica 3 db» no es llevarla a un valor: no se adivina
        if (best == What::normalise && has (words, list ("sube subir baja bajar")) && ! has (words, list ("normaliza normalizar")) && ! words.contains ("a") && ! words.contains ("hasta")) { offer(); return r; }
        if (number)
        {
            o.value = (float) -std::abs (*number);          // siempre por debajo de 0: «a 23 LUFS» es a -23
            if (! o.unit) o.unit = *o.value <= -10.0f ? Normalize::Mode::lufs : Normalize::Mode::peak;
            if (*o.value < -60.0f) { r.missing = T ("Ese valor es demasiado bajo: tiene que estar entre −60 y 0."); return r; }
        }
        if (best == What::normalise && ! number) { r.missing = T ("¿A qué valor? Por ejemplo: «normaliza la música a -23 LUFS» o «a -1 dB de pico»."); return r; }
    }
    if (best == What::fitMusic)
    {
        if (! number || *number < 3.0) { r.missing = T ("¿A cuántos segundos? Por ejemplo: «ajusta la música a 20 segundos»."); return r; }
        o.seconds = *number;
    }
    if (best == What::find)
    {
        // Lo que queda tras el verbo y «pista» o «marcador»
        juce::StringArray rest;
        const auto drop = list ("busca buscar encuentra encontrar ve ir vete llevame muestra ensena mostrar a al el la los las de del pista pistas marcador marcadores donde esta llamada llamado que se llama");
        for (auto& w : words) if (! drop.contains (w)) rest.add (w);
        o.text = rest.joinIntoString (" ");
        if (o.text.isEmpty()) { r.missing = T ("¿Cómo se llama? Por ejemplo: «busca la pista música»."); return r; }
    }
    r.order = o;
    return r;
}

//==============================================================================
//  Buscar en la sesion
//==============================================================================
juce::Array<te::AudioClipBase*> clipsFor (te::Edit& e, const Order& o, const juce::Array<te::Clip*>& selected)
{
    juce::Array<te::AudioClipBase*> r;
    auto who = o.who;
    if (who == Who::unsaid) who = ! selected.isEmpty() ? Who::selected : (o.what == What::clicks || o.what == What::level || o.what == What::silences) ? Who::voices : Who::unsaid;
    if (who == Who::unsaid) return r;

    if (who == Who::selected)
    {
        for (auto* c : selected) if (auto* a = dynamic_cast<te::AudioClipBase*> (c)) r.add (a);
        return r;
    }

    const auto profile = WorkProfile::load (AafSort::profileOf (e));
    for (auto* t : te::getAudioTracks (e))
    {
        if (Reference::is (*t) || Listen::is (*t) || WorkProfile::isGuide (t->getName())) continue;
        const auto role = Identify::roleOfTrack (t->getName(), profile);
        const bool wanted = who == Who::everything || (who == Who::track && t->getName() == o.track)
                             || (who == Who::voices && (role == Identify::Role::narration || Versions::isTrackName (t->getName()) || (o.what == What::clicks && role == Identify::Role::totales)))
                             || (who == Who::totales && role == Identify::Role::totales) || (who == Who::music && role == Identify::Role::music) || (who == Who::effects && role == Identify::Role::effects);
        if (wanted) for (auto* c : t->getClips()) if (auto* a = dynamic_cast<te::AudioClipBase*> (c)) r.add (a);
    }
    return r;
}

std::vector<Place> find (te::Edit& e, const juce::String& text)
{
    const auto wanted = wordsOf (text);
    std::vector<std::pair<int, Place>> all;
    auto look = [&] (const juce::String& name, Place p)
    {
        const auto words = wordsOf (name);
        int hits = 0, exact = 0;
        for (auto& w : wanted)
        {
            if (words.contains (w)) { ++hits; ++exact; continue; }
            for (auto& x : words) if (alike (w, x) || (w.length() >= 3 && x.startsWith (w))) { ++hits; break; }
        }
        if (wanted.isEmpty() || hits < wanted.size()) return;
        p.name = name;
        all.push_back ({ exact * 4 - std::abs (words.size() - wanted.size()) + (words == wanted ? 100 : 0), p });
    };
    for (auto* t : te::getAudioTracks (e)) look (t->getName(), { {}, t->itemID, 0.0, false });
    for (auto* m : Markers::getAll (e)) look (m->getName(), { {}, m->itemID, Markers::timeOf (*m), true });
    std::stable_sort (all.begin(), all.end(), [] (auto& a, auto& b) { return a.first > b.first; });
    std::vector<Place> r;
    for (auto& [s, p] : all) r.push_back (p);
    return r;
}

//==============================================================================
//  Preparar y hacer
//==============================================================================
Proposal::Proposal (te::Edit& e, Order o, const juce::Array<te::AudioClipBase*>& clips, const juce::File& audioFolder) : edit (e), engine (e.engine), order (std::move (o)), folder (audioFolder)
{
    for (auto* c : clips)
    {
        const auto p = c->getPosition();
        Item i;
        i.clip = c;
        // Clics y ganancias, sobre lo que el clip suena ahora
        i.file = order.what == What::clicks ? ClipFormat::ownFile (*c) : c->getOriginalFile();
        i.a = ClipGain::toSource (*c, p.getStart().inSeconds());
        i.b = ClipGain::toSource (*c, p.getEnd().inSeconds());
        i.start = p.getStart().inSeconds();
        i.length = p.getLength().inSeconds();
        i.gain = c->getGainDB();
        i.track = c->getTrack() != nullptr ? c->getTrack()->getName() : juce::String();
        if (i.length < 0.05 || ! i.file.existsAsFile()) continue;
        if (std::find (files.begin(), files.end(), i.file) == files.end()) files.push_back (i.file);
        items.push_back (std::move (i));
    }
    repair = ClipRepair::presets (order.mouth ? ClipRepair::Kind::mouth : ClipRepair::Kind::click).front().settings;
    levelling = VoiceLevel::presets().front().settings;
    levelling.target = order.value.value_or (Templates::hasLoudnessTarget (e) ? Templates::getLoudnessTarget (e) : -23.0f);
    target.mode = order.unit.value_or (Normalize::Mode::peak);
    target.target = order.value.value_or (-1.0f);
}

Proposal::~Proposal()
{
    *alive = false;
    state->stop = true;
    pool.removeAllJobs (true, 20000);
}

void Proposal::start()
{
    struct Look { juce::File file; double a, b; };
    std::vector<Look> looks;
    for (auto& i : items) looks.push_back ({ i.file, i.a, i.b });
    const auto mono = Normalize::monoAsInMix.load();

    pool.addJob ([s = state, looks, files = files, what = order.what, kind = repair, &eng = engine, mono]
    {
        const auto stop = [&s = *s] { return s.stop.load(); };
        if (what == What::clicks)
            for (size_t f = 0; f < files.size() && ! stop(); ++f)
            {
                std::vector<std::pair<double, double>> parts;
                for (auto& l : looks) if (l.file == files[f]) parts.push_back ({ l.a, l.b });
                auto settings = kind;
                if (settings.automatic) if (const auto v = ClipRepair::suggest (eng, files[f], parts, settings.kind, settings.strength, stop)) settings.sensitivity = *v;
                std::optional<std::vector<ClipRepair::Mark>> all (std::vector<ClipRepair::Mark> {});
                for (auto& [a, b] : parts)
                {
                    auto found = ClipRepair::scan (eng, files[f], a, b, settings, stop);
                    if (! found) { all.reset(); break; }
                    all->insert (all->end(), found->begin(), found->end());
                }
                if (all) ClipRepair::tidy (*all);
                s->marks.push_back (std::move (all));
                s->progress = (float) (f + 1) / (float) files.size();
            }
        else
        {
            juce::AudioFormatManager fm;
            fm.registerBasicFormats();
            for (size_t i = 0; i < looks.size() && ! stop(); ++i)
            {
                const auto& l = looks[i];
                if (what == What::level) s->audio.push_back (VoiceLevel::analyse (l.file, l.a, l.b, stop));
                else
                {
                    std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (l.file));
                    s->measures.push_back (r != nullptr ? Normalize::measure (*r, (juce::int64) (l.a * r->sampleRate), (juce::int64) ((l.b - l.a) * r->sampleRate), mono) : std::nullopt);
                }
                s->progress = (float) (i + 1) / (float) looks.size();
            }
        }
        s->done = true;
    });
}

static juce::String num (float v)       { return juce::String (v, 1).replaceCharacter ('.', ',').replaceCharacter ('-', (juce::juce_wchar) 0x2212); }
static juce::String count (int n, const char* one, const char* many)       { return juce::String (n) + " " + T (n == 1 ? one : many); }

void Proposal::explain()
{
    std::map<juce::String, int> perTrack;
    for (auto& i : items) ++perTrack[i.track];
    juce::StringArray where;
    for (auto& [t, n] : perTrack) where.add (T ("«") + t + "» (" + count (n, "clip", "clips") + ")");
    const auto places = where.joinIntoString (", ");

    if (order.what == What::clicks)
    {
        title = order.mouth ? T ("Quitar ruidos de boca") : T ("Quitar clics");
        int clicks = 0, unread = 0, dirty = 0;
        for (auto& m : state->marks) if (! m) ++unread; else { clicks += (int) m->size(); dirty += m->empty() ? 0 : 1; }
        if (clicks == 0) { problem = unread > 0 ? T ("No se han podido leer los archivos.") : T ("No se han encontrado clics en ") + places + T (". No hay nada que cambiar.") + (order.mouth ? juce::String() : T (" Si lo que oyes es saliva o labios, prueba con «quita los ruidos de boca».")); return; }
        touches = places + ". " + count (clicks, "clic", "clics") + T (" en ") + count (dirty, "archivo", "archivos") + ".";
        settings = T ("Sensibilidad automática: la elige escuchando cada grabación.");
        if (unread > 0) settings << " " << count (unread, "archivo no se ha podido leer y se queda", "archivos no se han podido leer y se quedan") << T (" como está.");
        why = T ("Un clic es un salto de menos de 2 ms. Se rehace solo ese trozo con lo que suena antes y después, en una copia: el original sigue en la carpeta Audio.");
        byHand = order.mouth ? T ("A mano: elige los clips y Edición > De-mouth click…") : T ("A mano: elige los clips y Edición > De-click…, donde puedes ver y oír cada clic.");
    }
    else if (order.what == What::level)
    {
        title = T ("Nivelar voz");
        // Cada pista es una voz: se mide y se iguala entera
        juce::StringArray lines;
        int words = 0;
        bool limited = false;
        for (auto& [track, n] : perTrack)
        {
            std::vector<VoiceLevel::Item> list;
            for (size_t i = 0; i < items.size() && i < state->audio.size(); ++i)
                if (items[i].track == track && state->audio[i])
                    list.push_back ({ *state->audio[i], items[i].gain, ClipGain::ranges (*items[i].clip), true });
            if (list.empty()) continue;
            if (auto r = VoiceLevel::compute (list, VoiceLevel::suggest (list, levelling)))
            {
                lines.add (T ("«") + track + "»: de " + num (r->before) + " a " + num (r->after) + " LUFS");
                words += r->words;
                limited = limited || r->limited;
                levels[track] = std::move (*r);
            }
        }
        if (levels.empty()) { problem = T ("No se ha encontrado voz en ") + places + T (". No hay nada que cambiar."); return; }
        touches = places + ". " + lines.joinIntoString ("; ") + ".";
        settings = T ("Objetivo: ") + num (levelling.target) + T (" LUFS. ") + count (words, "palabra", "palabras") + T (". Las respiraciones se bajan un poco y el pico no pasa de −1 dBFS.")
                     + (limited ? T (" No llega al objetivo en todas: el pico no deja.") : juce::String());
        why = T ("Una voz pareja se entiende siempre sobre la música sin tener que subirla. Son puntos en la línea de ganancia: no comprime y se pueden mover después.");
        byHand = T ("A mano: elige los clips y Edición > Nivelar voz…");
    }
    else
    {
        title = T ("Normalizar");
        int n = 0, over = 0, silent = 0;
        float least = 1000.0f, most = -1000.0f;
        for (size_t i = 0; i < items.size() && i < state->measures.size(); ++i)
        {
            const auto g = state->measures[i] ? Normalize::gainFor (*state->measures[i], target) : std::nullopt;
            if (! g) { ++silent; continue; }
            ++n;
            least = juce::jmin (least, *g);
            most = juce::jmax (most, *g);
            over += state->measures[i]->peakDb + *g > 0.0f ? 1 : 0;
        }
        if (n == 0) { problem = T ("En ") + places + T (" solo hay silencio, o clips demasiado cortos para medirlos."); return; }
        touches = places + T (". La ganancia de cada clip pasa a estar entre ") + num (least) + T (" y ") + num (most) + " dB.";
        settings = T ("Objetivo: ") + num (target.target) + " " + Normalize::unitOf (target.mode) + " (" + Normalize::nameOf (target.mode).toLowerCase() + ").";
        if (over > 0) settings << " " << T ("Ojo: ") << count (over, "clip pasaría", "clips pasarían") << T (" de 0 dBFS y puede saturar.");
        if (silent > 0) settings << " " << count (silent, "clip en silencio se queda", "clips en silencio se quedan") << T (" como está.");
        why = target.mode == Normalize::Mode::lufs ? T ("Los LUFS miden lo fuerte que se oye, no el pico: sirven para que clips distintos suenen igual de altos.")
                                                   : T ("El pico dice cuánto sitio queda antes de saturar, no lo fuerte que se oye. Para igualar volúmenes, mejor LUFS.");
        byHand = T ("A mano: elige los clips y Edición > Normalizar…");
    }
}

bool Proposal::unchanged() const
{
    for (auto& i : items)
    {
        auto* now = te::findClipForID (edit, i.clip->itemID);
        auto* a = dynamic_cast<te::AudioClipBase*> (now);
        if (a == nullptr || now != i.clip.get()) return false;
        const auto p = a->getPosition();
        const auto file = order.what == What::clicks ? ClipFormat::ownFile (*a) : a->getOriginalFile();
        if (file != i.file || std::abs (p.getStart().inSeconds() - i.start) > 0.0005 || std::abs (p.getLength().inSeconds() - i.length) > 0.0005 || std::abs (a->getGainDB() - i.gain) > 0.001f) return false;
    }
    return true;
}

void Proposal::apply (std::function<void (bool, juce::String)> then)
{
    if (applying || problem.isNotEmpty()) return;
    applying = true;
    const auto changed = T ("La sesión ha cambiado desde que se preparó. No se ha tocado nada: vuelve a pedirlo.");
    if (! unchanged()) { applying = false; return then (false, changed); }
    auto& um = edit.getUndoManager();

    if (order.what == What::level)
    {
        um.beginNewTransaction (title);
        std::map<juce::String, size_t> at;
        for (size_t i = 0; i < items.size() && i < state->audio.size(); ++i)
        {
            const auto l = levels.find (items[i].track);
            if (! state->audio[i] || l == levels.end()) continue;
            const auto& c = l->second.clips[at[items[i].track]++];
            auto* clip = dynamic_cast<te::AudioClipBase*> (items[i].clip.get());
            ClipGain::setRanges (*clip, c.line);
            if (clip->getGainDB() != c.clipGain) clip->setGainDB (c.clipGain);
        }
        um.beginNewTransaction();
        applying = false;
        return then (true, T ("Hecho: ") + touches + " " + why + " " + byHand);
    }
    if (order.what == What::normalise)
    {
        um.beginNewTransaction (title);
        for (size_t i = 0; i < items.size() && i < state->measures.size(); ++i)
            if (const auto g = state->measures[i] ? Normalize::gainFor (*state->measures[i], target) : std::nullopt)
                dynamic_cast<te::AudioClipBase*> (items[i].clip.get())->setGainDB (*g);
        um.beginNewTransaction();
        applying = false;
        return then (true, T ("Hecho: ") + touches + " " + why + " " + byHand);
    }

    // Clics: las copias reparadas se escriben por detras y se ponen todas a la vez
    state->done = false;
    state->progress = 0.0f;
    pool.addJob ([this, s = state, sources = files, folder = folder, kind = repair.kind, &eng = engine, alive = alive, then, changed]
    {
        const auto stop = [&s = *s] { return s.stop.load(); };
        std::vector<juce::File> made (sources.size());
        juce::String error;
        for (size_t f = 0; f < sources.size() && error.isEmpty() && ! stop(); ++f)
        {
            if (s->marks[f] && ! s->marks[f]->empty())
                if (const auto r = ClipRepair::write (eng, sources[f], folder, *s->marks[f], kind, false, made[f], stop); r.failed()) error = r.getErrorMessage();
            s->progress = (float) (f + 1) / (float) sources.size();
        }
        auto erase = [made] { for (auto& f : made) if (f != juce::File()) f.deleteFile(); };
        if (stop() || error.isNotEmpty())
        {
            erase();
            juce::MessageManager::callAsync ([this, alive, then, error] { if (! *alive) return; applying = false; then (false, error.isNotEmpty() ? error : T ("Cancelado. No se ha tocado nada.")); });
            return;
        }
        juce::MessageManager::callAsync ([this, alive, then, made, erase, changed]
        {
            if (! *alive) return erase();
            applying = false;
            if (! unchanged()) { erase(); return then (false, changed); }
            edit.getUndoManager().beginNewTransaction (title);
            juce::String failed;
            for (auto& i : items)
            {
                const auto k = (size_t) (std::find (files.begin(), files.end(), i.file) - files.begin());
                if (made[k] == juce::File()) continue;
                if (const auto r = ClipRepair::apply (*i.clip, i.file, made[k]); r.failed()) failed = r.getErrorMessage();
            }
            edit.getUndoManager().beginNewTransaction();
            then (failed.isEmpty(), failed.isNotEmpty() ? failed : T ("Hecho: ") + touches + " " + why + " " + byHand);
        });
    });
}

//==============================================================================
juce::File notUnderstoodFile()      { return WorkProfile::root().getSiblingFile (T ("Órdenes no entendidas.txt")); }

void remember (const juce::String& phrase)
{
    const auto f = notUnderstoodFile();
    f.getParentDirectory().createDirectory();
    juce::StringArray lines;
    f.readLines (lines);
    lines.removeEmptyStrings();
    const auto line = phrase.replaceCharacters ("\r\n", "  ").trim().substring (0, 200);
    if (line.isEmpty() || lines.contains (line)) return;
    lines.add (line);
    while (lines.size() > 500) lines.remove (0);
    f.replaceWithText (lines.joinIntoString ("\n") + "\n", false, false, "\r\n");
}
} // namespace txs::Orders
