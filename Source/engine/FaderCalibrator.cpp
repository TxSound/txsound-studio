#include "FaderCalibrator.h"

namespace txs
{

const std::vector<float>& FaderCalibrator::marks()
{
    static const std::vector<float> m { 12.0f, 10.0f, 6.0f, 5.0f, 0.0f, -5.0f, -10.0f, -20.0f, -30.0f, -40.0f, -60.0f, StudioMackie::bottomDb };
    return m;
}

int FaderCalibrator::capturedMarks() const
{
    int n = 0;

    for (auto& t : taken)
        if (marks()[(size_t) t.first - 1] > StudioMackie::bottomDb)
            ++n;

    return n;
}

FaderCalibrator::Result FaderCalibrator::capture (float q)
{
    if (q < 0.0f)
        return Result::noPosition;

    if (step == 0)
    {
        top = q;
        ++step;
        return Result::ok;
    }

    if (! taken.empty() && q >= taken.back().second)
        return Result::notLower;

    if (isLastStep() && capturedMarks() < minMarks)
        return Result::tooFew;

    taken.push_back ({ step, q });
    top = juce::jmax (top, q);     // si el fader ha subido mas que en el paso 0, ese es el maximo real
    return advance();
}

FaderCalibrator::Result FaderCalibrator::skip()
{
    if (step == 0)
        return Result::noPosition;

    return advance();
}

FaderCalibrator::Result FaderCalibrator::advance()
{
    if (isLastStep())
        return capturedMarks() >= minMarks ? Result::finished : Result::tooFew;

    ++step;
    return Result::ok;
}

void FaderCalibrator::back()
{
    if (step > 0)
        --step;

    while (! taken.empty() && taken.back().first >= juce::jmax (1, step))
        taken.pop_back();
}

std::vector<StudioMackie::CurvePoint> FaderCalibrator::curve() const
{
    std::vector<StudioMackie::CurvePoint> c;

    for (auto& t : taken)
        c.push_back ({ marks()[(size_t) t.first - 1], t.second });

    return StudioMackie::completeCurve (std::move (c), top);
}

} // namespace txs
