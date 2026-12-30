// Dentro de PlantillasTests.cpp: que suman los stems, que llevan los que no van al master, y que el master suena como antes (0.70).

juce::AudioBuffer<float> leerDos (const juce::File& f)
{
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    juce::AudioBuffer<float> b;
    if (std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f)); r != nullptr)
    {
        b.setSize (2, (int) r->lengthInSamples);
        r->read (&b, 0, b.getNumSamples(), 0, true, true);
    }
    return b;
}

/** Lo que calla cada pista se calcula por mensajes, como en el programa. */
inline void respira()       { juce::MessageManager::getInstance()->runDispatchLoopUntil (150); }

using Audios = std::map<juce::String, juce::AudioBuffer<float>>;       // la mezcla, con el nombre vacio

Audios sacar (te::Edit& e, const juce::File& a, double fin, const juce::Array<te::AudioTrack*>& pistas)
{
    Exporter::Job j;
    j.what = Exporter::What::range;
    j.start = 0.0;
    j.end = fin;
    j.format.bits = 32;
    j.folder = a;
    j.replace = true;
    for (auto* t : pistas) j.tracks.add (t->itemID);
    Audios r;
    const auto hecho = Exporter::run (e, j);
    ver (hecho.ok, "plantillas: exporta", hecho.error);
    for (auto& f : hecho.files) r[f.channel] = leerDos (f.file);
    return r;
}

float diferencia (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b, int desde = 0)
{
    if (a.getNumSamples() == 0 || a.getNumSamples() != b.getNumSamples()) return 99.0f;
    float d = 0.0f;
    for (int c = 0; c < 2; ++c) for (int i = desde; i < a.getNumSamples(); ++i) d = juce::jmax (d, std::abs (a.getSample (c, i) - b.getSample (c, i)));
    return d;
}

float pico (const juce::AudioBuffer<float>& b, double a, double z)
{
    const int i = (int) (a * 48000.0), n = (int) ((z - a) * 48000.0);
    return i + n <= b.getNumSamples() ? b.getMagnitude (i, n) : -1.0f;
}

template <typename Nueva> void sumas (te::Engine& engine, const juce::File& dir, Nueva&& nueva)
{
    auto T8 = [] (const char* s) { return juce::String::fromUTF8 (s); };
    auto pista = [&] (te::Edit& e, const juce::String& n) -> te::AudioTrack* { for (auto* t : te::getAudioTracks (e)) if (t->getName() == n) return t; return nullptr; };
    auto esVoz = [] (const juce::String& n) { return n.startsWith ("Tot") || n.startsWith ("Loc") || n.startsWith ("Voz") || n.startsWith ("Narr") || n.startsWith ("Entr") || n.startsWith (juce::String::fromUTF8 ("Diá")) || n.startsWith ("Sonido"); };
    auto db = [] (float x) { return juce::Decibels::gainToDecibels (x, -160.0f); };

    // La voz habla de 2 a 3 s; lo demas suena siempre. Cada pista, un tono distinto con un poco de ruido, para que cuadre a la muestra
    auto llenar = [&] (te::Edit& e, const juce::String& cual)
    {
        int n = 0;
        for (auto* t : te::getAudioTracks (e))
        {
            if (! Routing::isSourceTrack (*t)) continue;
            ++n;
            juce::Random azar (n * 77);
            const double f = 110.0 * std::pow (1.13, n);
            const bool voz = esVoz (t->getName());
            const auto w = escribir (dir.getChildFile (cual + juce::String (n) + ".wav"), voz ? 1.0 : 5.0, [&] (double s) { return 0.06f * (float) std::sin (juce::MathConstants<double>::twoPi * f * s) + 0.02f * (azar.nextFloat() - 0.5f); });
            t->insertWaveClip (t->getName(), w, { { seg (voz ? 2.0 : 0.0), seg (voz ? 3.0 : 5.0) }, {} }, false);
        }
    };

    for (auto& t : Templates::getAll())
    {
        if (t.tracks.size() < 2) continue;
        juce::String aviso;
        auto e = nueva (t.id.toRawUTF8(), aviso);
        Solo::Watcher solos (*e);
        respira();
        llenar (*e, t.id);
        const auto todos = Exporter::stems (*e);
        const auto r = sacar (*e, dir.getChildFile ("sumas-" + t.id), 5.0, todos);
        const auto& master = r.at ({});
        juce::AudioBuffer<float> suma (2, master.getNumSamples());
        suma.clear();
        int van = 0;
        for (auto* s : todos)
            if (! Routing::isNoOutput (*s) && r.count (s->getName()) && r.at (s->getName()).getNumSamples() == suma.getNumSamples())
            {
                ++van;
                for (int c = 0; c < 2; ++c) suma.addFrom (c, 0, r.at (s->getName()), c, 0, suma.getNumSamples());
            }
        const float d = diferencia (master, suma);
        ver (van > 1 && pico (master, 0.5, 1.5) > 0.02f && db (d) < -110.0f, "la suma de los stems es el master", t.id + ": " + juce::String (van) + " stems, " + juce::String (db (d), 1) + " dB");

        // Lo que no va al master no se oye: con esos faders arriba o abajo, el master es el mismo
        bool hay = false;
        for (auto* s : te::getAudioTracks (*e)) if (Routing::isNoOutput (*s) || Listen::is (*s)) { hay = true; s->getVolumePlugin()->setVolumeDb (-100.0f); }
        if (hay) ver (db (diferencia (master, sacar (*e, dir.getChildFile ("callados-" + t.id), 5.0, {}).at ({}))) < -110.0f, "lo que no va al master no se oye en el", t.id);

        auto* bus = pista (*e, T8 ("Stem Música"));
        auto* seca = pista (*e, T8 ("Stem Música sin ducking"));
        if (bus == nullptr || seca == nullptr) continue;
        seca->getVolumePlugin()->setVolumeDb (0.0f);

        // Alineadas a la muestra, tambien con un plugin que retrasa 700 en el bus de la musica. Fuera de la voz son lo mismo
        if (auto* me = pista (*e, "Stem M+E")) me->getVolumePlugin()->setVolumeDb (0.0f);
        TrackHelpers::insertPluginAt (bus->pluginList, e->getPluginCache().createNewPlugin (RetrasoPlugin::xmlTypeName, {}), 2, false);
        juce::Array<te::AudioTrack*> dos { bus, seca };
        const auto x = sacar (*e, dir.getChildFile ("retraso-" + t.id), 1.9, dos);
        ver (pico (x.at (seca->getName()), 0.5, 1.5) > 0.02f && db (diferencia (x.at (bus->getName()), x.at (seca->getName()), 24000)) < -90.0f, "la musica sin ducking, alineada a la muestra",
             t.id + " " + juce::String (db (diferencia (x.at (bus->getName()), x.at (seca->getName()), 24000)), 1) + " dB");
        ver (db (diferencia (master, sacar (*e, dir.getChildFile ("maestro-" + t.id), 5.0, {}).at ({}), 0)) < -100.0f, "y el master, igual con ese retraso", t.id);

        const auto y = sacar (*e, dir.getChildFile ("ducking-" + t.id), 5.0, dos);
        const float baja = db (pico (y.at (bus->getName()), 2.4, 2.9)) - db (pico (y.at (bus->getName()), 0.5, 1.5)), quieta = db (pico (y.at (seca->getName()), 2.4, 2.9)) - db (pico (y.at (seca->getName()), 0.5, 1.5));
        ver (baja < -6.0f && std::abs (quieta) < 0.5f, "la de siempre baja con la voz y la otra no", t.id + " " + juce::String (baja, 1) + " " + juce::String (quieta, 1));

        auto* me = pista (*e, "Stem M+E");
        if (me == nullptr) continue;
        ver (Stems::isMe (*me) && Stems::dipOf (*me) == Stems::Dip::none, "M+E: sin ducking de entrada", t.id);
        std::map<int, juce::AudioBuffer<float>> modos;
        auto& um = e->getUndoManager();
        for (auto d : { Stems::Dip::none, Stems::Dip::music, Stems::Dip::everything })
        {
            um.beginNewTransaction();
            const auto res = Stems::setDip (*me, d);
            ver (res.wasOk() && Stems::dipOf (*me) == d, "M+E: se elige", Stems::nameOf (d) + " " + res.getErrorMessage());
            juce::Array<te::AudioTrack*> todo { me, bus, seca, pista (*e, "Stem Efectos") };
            auto z = sacar (*e, dir.getChildFile ("me-" + t.id + juce::String ((int) d)), 5.0, todo);
            auto& mm = z.at (me->getName());
            modos[(int) d] = mm;

            // Lleva justo la musica (sin o con ducking) y los efectos con los ambientes: ninguna voz
            juce::AudioBuffer<float> debe (z.at ("Stem Efectos"));
            const auto& musica = z.at (d == Stems::Dip::music ? bus->getName() : seca->getName());
            for (int c = 0; c < 2; ++c) debe.addFrom (c, 0, musica, c, 0, debe.getNumSamples());
            if (d != Stems::Dip::everything)
                ver (db (diferencia (mm, debe)) < -90.0f, "M+E: musica, efectos y ambientes, y nada mas", t.id + " " + Stems::nameOf (d) + " " + juce::String (db (diferencia (mm, debe)), 1) + " dB");
            else
            {
                const float dentro = db (pico (mm, 2.4, 2.9)) - db (pico (debe, 2.4, 2.9)), fuera = db (pico (mm, 0.5, 1.5)) - db (pico (debe, 0.5, 1.5));
                ver (dentro < -6.0f && std::abs (fuera) < 0.1f, "M+E: con ducking en todo, baja entero con la voz", t.id + " " + juce::String (dentro, 1) + " " + juce::String (fuera, 1));
            }
            ver (db (diferencia (master, sacar (*e, dir.getChildFile ("me-master"), 5.0, {}).at ({}))) < -100.0f, "M+E: elegirlo no cambia el master", t.id + " " + Stems::nameOf (d));
        }
        um.undo();
        juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
        ver (Stems::dipOf (*me) == Stems::Dip::music, "M+E: se deshace");
        Stems::setDip (*me, Stems::Dip::everything);
        te::EditFileOperations (*e).save (true, true, false);
        auto otra = te::loadEditFromFile (engine, e->editFileRetriever());
        ver (Stems::dipOf (*pista (*otra, "Stem M+E")) == Stems::Dip::everything, "M+E: y se guarda");
        Stems::setDip (*me, Stems::Dip::none);
        ver (Stems::dipOf (*me) == Stems::Dip::none && TrackHelpers::getInserts (me->pluginList).isEmpty() && Routing::getSends (*bus).size() == 2, "M+E: y vuelve a quedarse sin ducking");
    }

    // El master, como en la 0.69: el Ducker iba en la pista de la musica y la llave salia de las pistas de voz
    {
        juce::String aviso;
        auto ahora = nueva ("spot", aviso), antes = nueva ("vacia", aviso);
        for (auto* n : { "Totales", "Locución", "Efectos", "Música" }) TrackHelpers::addAudioTrack (*antes, T8 (n) != T8 ("Locución"), T8 (n));
        auto* llave = Routing::addKeyBus (*antes);
        for (auto* n : { "Totales", "Locución" }) Routing::addSend (*pista (*antes, T8 (n)), *llave);
        auto* mus = pista (*antes, T8 ("Música"));
        auto d = antes->getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, *Templates::findDucker (engine));
        TrackHelpers::insertPluginAt (mus->pluginList, d, 0, false);
        Sidechain::setSource (*d, llave);
        Audios r[2];
        int k = 0;
        for (auto* e : { ahora.get(), antes.get() })
        {
            Solo::Watcher solos (*e);
            respira();
            int n = 0;
            for (auto* x : { "Totales", "Locución", "Efectos", "Música" })
            {
                ++n;
                juce::Random azar (n);
                const bool voz = n < 3;
                const auto w = escribir (dir.getChildFile ("igual" + juce::String (k) + juce::String (n) + ".wav"), voz ? 1.0 : 6.0, [&] (double s) { return 0.1f * (float) std::sin (900.0 * n * s) + 0.02f * azar.nextFloat(); });
                pista (*e, T8 (x))->insertWaveClip (x, w, { { seg (voz ? n * 1.5 : 0.0), seg (voz ? n * 1.5 + 1.0 : 6.0) }, {} }, false);
            }
            r[k] = sacar (*e, dir.getChildFile ("igual-" + juce::String (k)), 6.0, {});
            ++k;
        }
        const float dif = db (diferencia (r[0].at ({}), r[1].at ({})));
        ver (pico (r[0].at ({}), 0.2, 1.0) > 0.05f && dif < -100.0f, "spot: el master suena igual que en la 0.69", juce::String (dif, 1) + " dB");
    }
}
