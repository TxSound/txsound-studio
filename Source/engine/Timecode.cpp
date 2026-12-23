#include "Timecode.h"

#include <cmath>
#include <cstdio>

namespace txs::tc
{
const std::vector<Rate>& rates()
{
    static const std::vector<Rate> all {
        { "23976",  "23,976 fps",               24, 24000, 1001, false },
        { "24",     "24 fps",                   24,    24,    1, false },
        { "25",     "25 fps",                   25,    25,    1, false },
        { "2997nd", "29,97 fps non-drop",       30, 30000, 1001, false },
        { "2997df", "29,97 fps drop-frame",     30, 30000, 1001, true  },
        { "30",     "30 fps",                   30,    30,    1, false },
        { "50",     "50 fps",                   50,    50,    1, false },
    };
    return all;
}

const Rate& defaultRate() { return rates()[2]; }

const Rate* findRate (const std::string& id)
{
    for (auto& r : rates())
        if (id == r.id)
            return &r;
    return nullptr;
}

// Drop-frame a 29,97: se saltan 2 etiquetas por minuto salvo cada 10 minutos
static constexpr std::int64_t dfPer10Min = 10 * 60 * 30 - 9 * 2;   // 17982 cuadros
static constexpr std::int64_t dfPerMin   = 60 * 30 - 2;             // 1798 cuadros

std::int64_t framesPerDay (const Rate& r)
{
    return r.drop ? 24 * 6 * dfPer10Min : (std::int64_t) 24 * 3600 * r.nominal;
}

std::string toString (std::int64_t frame, const Rate& r)
{
    const auto day = framesPerDay (r);
    frame %= day;
    if (frame < 0) frame += day;

    std::int64_t n = frame;   // numero de etiqueta (cuenta nominal, con los saltos sumados)
    if (r.drop)
    {
        const auto d = frame / dfPer10Min, m = frame % dfPer10Min;
        n = frame + 18 * d + (m < 2 ? 0 : 2 * ((m - 2) / dfPerMin));
    }

    const int fps = r.nominal;
    const int ff = (int) (n % fps), ss = (int) ((n / fps) % 60), mm = (int) ((n / (fps * 60)) % 60),
              hh = (int) (n / ((std::int64_t) fps * 3600));
    char buf[24];
    std::snprintf (buf, sizeof (buf), "%02d:%02d:%02d%c%02d", hh, mm, ss, r.drop ? ';' : ':', ff);
    return buf;
}

std::int64_t fromFields (int hh, int mm, int ss, int ff, const Rate& r)
{
    if (r.drop && ss == 0 && ff < 2 && mm % 10 != 0)
        ff = 2;   // etiqueta que no existe: la primera que si existe en ese minuto

    const std::int64_t fps = r.nominal;
    std::int64_t frames = (((std::int64_t) hh * 60 + mm) * 60 + ss) * fps + ff;

    if (r.drop)
    {
        const std::int64_t minutes = (std::int64_t) hh * 60 + mm;
        frames -= 2 * (minutes - minutes / 10);
    }
    return frames;
}

std::optional<std::int64_t> parse (const std::string& text, const Rate& r, bool* withHours)
{
    std::vector<int> fields;   // de izquierda a derecha
    std::string digits;
    bool sawSeparator = false;

    auto flush = [&]() -> bool
    {
        if (digits.empty()) return true;
        if (digits.size() > 2 && sawSeparator) return false;
        fields.push_back (std::stoi (digits));
        digits.clear();
        return true;
    };

    for (char c : text)
    {
        if (c >= '0' && c <= '9')       digits += c;
        else if (c == ':' || c == ';' || c == '.' || c == ',' || c == ' ')
        {
            sawSeparator = true;
            if (! flush()) return std::nullopt;
        }
        else return std::nullopt;
    }

    if (! sawSeparator)
    {
        // Solo cifras: por parejas desde la derecha
        if (digits.empty() || digits.size() > 8) return std::nullopt;
        while (! digits.empty())
        {
            const auto take = digits.size() >= 2 ? 2 : 1;
            fields.insert (fields.begin(), std::stoi (digits.substr (digits.size() - take)));
            digits.erase (digits.size() - take);
        }
    }
    else if (! flush())
        return std::nullopt;

    if (fields.empty() || fields.size() > 4) return std::nullopt;
    if (withHours != nullptr) *withHours = fields.size() == 4;
    if (sawSeparator && fields.size() == 2) fields.push_back (0);      // minutos y segundos
    while (fields.size() < 4) fields.insert (fields.begin(), 0);

    const int hh = fields[0], mm = fields[1], ss = fields[2], ff = fields[3];
    if (hh > 23 || mm > 59 || ss > 59 || ff >= r.nominal) return std::nullopt;
    return fromFields (hh, mm, ss, ff, r);
}

double frameToSeconds (std::int64_t frame, const Rate& r)
{
    return (double) frame * (double) r.den / (double) r.num;
}

std::int64_t secondsToFrame (double seconds, const Rate& r)
{
    return (std::int64_t) std::floor (seconds * (double) r.num / (double) r.den + 1.0e-6);
}

std::int64_t nearestFrame (double seconds, const Rate& r)
{
    return (std::int64_t) std::llround (seconds * (double) r.num / (double) r.den);
}
} // namespace txs::tc
