#include "Repeats.h"
#include "Grid.h"
#include "SessionTimecode.h"

namespace txs::Repeats
{
std::vector<double> starts (te::Edit& e, double start, double length, int times, const Spacing& s)
{
    std::vector<double> r;
    if (s.amount < 0.0 || (s.from == From::start && s.amount <= 0.0)) return r;

    auto on = [&] (double t, double amount)
    {
        if (s.unit == Unit::seconds) return t + amount;
        if (s.unit == Unit::frames)  return t + amount * (double) SessionTc::rate (e).den / (double) SessionTc::rate (e).num;
        return Grid::step (e, t, Grid::Unit::bars, juce::roundToInt (amount));
    };

    // Segundos y cuadros, siempre desde el primero: asi no se acumula el redondeo
    for (int i = 1; i <= times; ++i)
    {
        const double base = s.from == From::end ? length : 0.0;
        const double t = s.unit == Unit::bars ? on ((r.empty() ? start : r.back()) + base, s.amount) : on (start + base * i, s.amount * i);
        if (t <= (r.empty() ? start : r.back()) + 0.0005) return {};
        r.push_back (t);
    }
    return r;
}
} // namespace txs::Repeats
