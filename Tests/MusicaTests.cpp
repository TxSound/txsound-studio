// «TxStudioEngineTests musica [cuantas]» (0.71): ajustar una musica a una duracion, con musicas inventadas de las que se sabe donde esta cada compas.
#include "Comun.h"
#include "MusicaInventada.h"
#include <atomic>
#include <map>
#include <mutex>
#include <thread>

using namespace txs;

int pruebasMusica (int cuantas)
{
    using namespace MusicFit;
    std::vector<Pinta> pintas;
    const double tempos[] { 72, 84, 92, 100, 108, 116, 122, 128, 138, 150, 168, 96.7 };
    for (int i = 0; i < cuantas; ++i)
    {
        const double bpm = tempos[i % 12];
        const int metre = i % 3 == 2 ? 3 : 4;
        const double largo = i % 4 == 3 ? 58.0 : 31.0;
        const int compases = std::max (12, (int) std::lround (largo * bpm / 60.0 / metre / 4.0) * 4 + 1);
        pintas.push_back ({ bpm, metre, compases, i % 5 == 4, i % 7 != 5, i % 2 == 0, i % 11 == 7, false, i % 3 == 1 ? 0.35 : 0.0 });
    }

    struct Cuenta { int casos = 0, uniones = 0, compas = 0, tono = 0, sinSalida = 0, forzadas = 0, forzadasBien = 0, altas = 0, altasMal = 0; };
    std::map<juce::String, Cuenta> tabla;
    std::mutex cerrojo;
    std::atomic<int> siguiente { 0 };
    juce::StringArray fallidas;
    int pulsoMal = 0, metreMal = 0, faseMal = 0, inexactas = 0, estiradas = 0, primeras = 0, primerasBien = 0;
    double lento = 0.0;

    auto trabajo = [&]
    {
        for (int i; (i = siguiente++) < (int) pintas.size();)
        {
            const auto m = inventar (pintas[(size_t) i], i);
            const auto t0 = juce::Time::getMillisecondCounterHiRes();
            const auto mapa = analyse (m.audio);
            const double seg = (juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0;
            const double razon = mapa.bpm / (60.0 / m.pulso);
            double fase = mapa.beats.empty() ? 9.0 : std::fmod (mapa.beats[(size_t) std::min ((int) mapa.beats.size() - 1, mapa.first + 4 * mapa.metre)] - m.inicio + 100.0 * m.pulso * m.metre, m.pulso * m.metre);
            fase = std::min (fase, m.pulso * m.metre - fase);
            for (double destino : { 20.0, 15.0, 30.0, 23.5 })
            {
                if (std::abs (destino - m.audio.seconds()) < 1.0 || destino > m.audio.seconds() * 1.6) continue;
                const auto r = propose (mapa, m.audio, destino);
                const std::lock_guard<std::mutex> l (cerrojo);
                lento = std::max (lento, seg);
                for (auto que : { juce::String ("todas"), juce::String (m.metre) + "/4", juce::String (m.cambio > 0.0 ? "con cambio de tonalidad" : "sin cambio"), "a " + juce::String (destino, 1) + " s" })
                {
                    auto& c = tabla[que];
                    ++c.casos;
                    if (r.plans.empty()) { ++c.sinSalida; continue; }
                    for (auto& p : r.plans)
                    {
                        bool bien = true, tono = true;
                        for (auto& j : p.joins)
                        {
                            ++c.uniones;
                            const bool en = desvio (m, j) < 0.03;
                            if (p.why.contains ("compases enteros")) { --c.uniones; ++c.forzadas; c.forzadasBien += en ? 1 : 0; bien = bien && en; continue; }
                            const bool mismo = m.cambio < 0.0 || (j.out <= m.cambio + 0.1) == (j.in < m.cambio - 0.1) || std::abs (j.in - m.cambio) < 0.1;
                            c.compas += en ? 1 : 0;
                            c.tono += mismo ? 1 : 0;
                            bien = bien && en;
                            tono = tono && mismo;
                        }
                        if (p.trust == Trust::high) { ++c.altas; c.altasMal += bien && tono ? 0 : 1; }
                        if (que != "todas") continue;
                        if (&p == &r.plans.front()) { ++primeras; primerasBien += bien && tono ? 1 : 0; }
                        estiradas += p.stretch != 1.0 ? 1 : 0;
                        if (std::abs (p.stretch - 1.0) > mostStretch + 1.0e-6 || p.sounding() > destino + 0.002 || p.sounding() < destino - 0.45) ++inexactas;
                        if (! bien || ! tono) fallidas.add (m.nombre + " a " + juce::String (destino, 1) + ": " + (bien ? "tonalidad" : "compas (" + juce::String (desvio (m, p.joins.front()) / m.pulso, 2) + " pulsos)") + ", seguridad " + (p.trust == Trust::high ? "alta" : p.trust == Trust::medium ? "media" : "baja"));
                    }
                }
            }
            const std::lock_guard<std::mutex> l (cerrojo);
            const bool tempoBien = std::abs (razon - 1.0) < 0.02;
            pulsoMal += tempoBien ? 0 : 1;
            metreMal += mapa.metre == m.metre ? 0 : 1;
            faseMal += fase < 0.05 ? 0 : 1;
            if (! tempoBien || mapa.metre != m.metre || fase >= 0.05 || (mapa.changesKeyAt >= 0.0) != (m.cambio > 0.0))
                std::printf ("  %s: %.1f bpm, %d/4, uno a %.2f, pulso %.2f, compas %.2f, cambio %.1f (era %.1f)\n", m.nombre.toRawUTF8(), mapa.bpm, mapa.metre, fase, mapa.pulse, mapa.bar, mapa.changesKeyAt, m.cambio);
        }
    };
    std::vector<std::thread> hilos;
    for (int i = 0; i < 6; ++i) hilos.emplace_back (trabajo);
    for (auto& h : hilos) h.join();

    std::printf ("\nMusicas: %d. Tempo mal: %d. Compas mal (3 o 4): %d. El uno mal: %d. Analisis mas lento: %.1f s\n", (int) pintas.size(), pulsoMal, metreMal, faseMal, lento);
    for (auto& [que, c] : tabla)
        std::printf ("%-26s %3d casos, %3d sin propuesta; %4d uniones: %5.1f %% en su compas, %5.1f %% en su tonalidad; seguridad alta %3d, mal %d; %d uniones fuera de compas a proposito (no cabia otra)\n", que.toRawUTF8(), c.casos, c.sinSalida, c.uniones,
                     100.0 * c.compas / std::max (1, c.uniones), 100.0 * c.tono / std::max (1, c.uniones), c.altas, c.altasMal, c.forzadas);
    std::printf ("La primera propuesta: bien %d de %d. Con estiramiento: %d\n", primerasBien, primeras, estiradas);
    for (int i = 0; i < std::min (25, fallidas.size()); ++i) std::printf ("  mal: %s\n", fallidas[i].toRawUTF8());

    auto& t = tabla["todas"];
    ver (t.uniones > 0 && t.compas >= t.uniones * 98 / 100, "musica: las uniones caen en su compas", juce::String (100.0 * t.compas / std::max (1, t.uniones), 1) + " %");
    ver (t.altasMal * 50 <= t.altas, "musica: con seguridad alta, bien", juce::String (t.altasMal) + " de " + juce::String (t.altas));
    ver (inexactas == 0, "musica: nunca mas de un 2 % ni fuera de duracion", juce::String (inexactas));

    // El principio y el final son los de verdad, el tono no cambia y la duracion es exacta
    {
        const auto m = inventar ({ 120.0, 4, 17, false, true, true, false, false, 0.0 }, 3);
        const auto mapa = analyse (m.audio);
        auto r = propose (mapa, m.audio, 20.0);
        bool uno = false;
        for (auto& q : r.plans) uno = uno || q.joins.size() == 1;
        ver (! r.plans.empty() && r.plans[0].joins.size() <= 2 && r.plans[0].trust != Trust::low && uno, "musica: de 36 a 20 s, con uno o dos cortes", juce::String ((int) r.plans.size()));
        if (r.plans.empty()) return fallos;
        auto p = r.plans[0];
        const auto sale = mount (m.audio, p);
        ver (sale.getNumSamples() == (int) (20.0 * m.audio.rate), "musica: exacta a la muestra", juce::String (sale.getNumSamples()));
        float d = 0.0f;
        for (int i = 0; i < (int) m.audio.rate; ++i) d = std::max (d, std::abs (sale.getSample (0, i) - m.audio.samples.getSample (0, i)));
        ver (d < 1.0e-4f || p.stretch != 1.0, "musica: empieza igual", juce::String (d, 5));
        ver (sale.getMagnitude (0, sale.getNumSamples()) < 1.35f * m.audio.samples.getMagnitude (0, m.audio.samples.getNumSamples()), "musica: la union no pega un golpe");

        const auto antes = p;
        ver (moveJoin (mapa, m.audio, p, 0, 1) && std::abs (p.joins[0].out - antes.joins[0].out - 2.0) < 0.06 && std::abs (p.sounding() - 20.0) < 0.45 && desvio (m, p.joins[0]) < 0.03, "musica: la union, un compas despues", juce::String (p.joins[0].out - antes.joins[0].out, 3));
        ver (! moveJoin (mapa, m.audio, p, 0, -100), "musica: fuera de la musica, no");

        // Un tono puro, estirado: misma nota y largo exacto, sin saltos
        Audio tono;
        tono.rate = 48000.0;
        tono.samples.setSize (1, 48000 * 10);
        for (int i = 0; i < 480000; ++i) tono.samples.setSample (0, i, 0.5f * std::sin ((float) (juce::MathConstants<double>::twoPi * 441.7 * i / 48000.0)));
        for (double s : { 1.02, 0.98, 1.0037 })
        {
            Plan q;
            q.stretch = s;
            q.end = 10.0;
            q.target = 10.0 * s;
            Join j;
            j.out = 4.0; j.in = 6.0;
            q.joins.push_back (j);
            const auto e = stretched (tono, q);
            int cruces = 0;
            float salto = 0.0f;
            for (int i = 1; i < e.getNumSamples(); ++i) { cruces += e.getSample (0, i - 1) < 0.0f && e.getSample (0, i) >= 0.0f ? 1 : 0; salto = std::max (salto, std::abs (e.getSample (0, i) - e.getSample (0, i - 1))); }
            const double hz = cruces / (e.getNumSamples() / 48000.0);
            float en = 0.0f;
            const int punto = (int) std::llround (4.0 * 48000.0 * s);
            for (int i = -500; i < 500; ++i) en = std::max (en, std::abs (e.getSample (0, punto + i) - tono.samples.getSample (0, 192000 + i)));
            ver (e.getNumSamples() == (int) std::llround (480000 * s) && std::abs (hz - 441.7) < 0.5 && salto < 0.04f, "estirar: el largo cambia y el tono no", juce::String (s, 4) + ": " + juce::String (hz, 2) + " Hz, salto " + juce::String (salto, 3));
            ver (en < 1.0e-5f, "estirar: en las uniones cae exacto a la muestra", juce::String (en, 6));
        }
    }

    // Lo que no se deja: lo dice
    {
        const auto m = inventar ({ 70.0, 4, 10, false, false, false, false, true, 0.0 }, 5);
        const auto mapa = analyse (m.audio);
        const auto r = propose (mapa, m.audio, 20.0);
        bool dudosas = true;
        for (auto& p : r.plans) dudosas = dudosas && p.trust == Trust::low;
        ver (mapa.pulse < 0.22f && ! r.warnings.isEmpty() && dudosas, "sin pulso claro: lo dice y todo es dudoso", juce::String (mapa.pulse, 2));

        const auto k = inventar ({ 120.0, 4, 17, false, true, true, true, false, 0.0 }, 9);
        std::vector<Sung> letra;
        for (double t = 4.0; t < 30.0; t += 0.5) letra.push_back ({ t + 0.02, t + 0.44 });
        const auto con = propose (analyse (k.audio, letra), k.audio, 20.0);
        bool alta = false;
        for (auto& p : con.plans) alta = alta || p.trust == Trust::high;
        ver (con.warnings.joinIntoString (" ").contains ("voz") && ! alta, "voz cantada: lo dice y nunca es seguro");
    }
    return fallos;
}
