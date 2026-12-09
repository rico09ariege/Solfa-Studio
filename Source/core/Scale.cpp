// SPDX-License-Identifier: AGPL-3.0-or-later
#include "Scale.h"

#include <array>
#include <cmath>

namespace solfa
{

static const std::array<double, 12> kMajor { 6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88 };
static const std::array<double, 12> kMinor { 6.33, 2.68, 3.52, 5.38, 2.60, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17 };

static double correlate (const std::array<double, 12>& hist, const std::array<double, 12>& prof, int tonic)
{
    double mh = 0, mp = 0;
    for (int i = 0; i < 12; ++i) { mh += hist[(size_t) i]; mp += prof[(size_t) i]; }
    mh /= 12.0; mp /= 12.0;
    double num = 0, dh = 0, dp = 0;
    for (int i = 0; i < 12; ++i)
    {
        const double h = hist[(size_t) ((i + tonic) % 12)] - mh;
        const double p = prof[(size_t) i] - mp;
        num += h * p; dh += h * h; dp += p * p;
    }
    return (dh > 0 && dp > 0) ? num / std::sqrt (dh * dp) : 0.0;
}

Key detectKey (const std::vector<Note>& notes)
{
    std::array<double, 12> hist {};
    double total = 0.0;
    for (const auto& n : notes)
    {
        const int pc = (((int) std::lround (n.pitchCenter)) % 12 + 12) % 12;
        const double w = (double) (n.end - n.start) * std::sqrt (std::max (0.0f, n.level));
        hist[(size_t) pc] += w;
        total += w;
    }
    Key best;
    if (total <= 0.0 || notes.size() < 3)
        return best; // pas assez d'informations : chromatique

    double bestR = -2.0, second = -2.0;
    for (int t = 0; t < 12; ++t)
        for (int m = 0; m < 2; ++m)
        {
            const double r = correlate (hist, m ? kMinor : kMajor, t);
            if (r > bestR) { second = bestR; bestR = r; best.tonic = t; best.minor = m == 1; }
            else if (r > second) second = r;
        }
    best.confidence = (float) std::max (0.0, bestR - second);
    return best;
}

bool inScale (int pc, const Key& key)
{
    if (key.isChromatic())
        return true;
    static const bool major[12] = { 1,0,1,0,1,1,0,1,0,1,0,1 };
    static const bool minor[12] = { 1,0,1,1,0,1,0,1,1,0,1,1 }; // naturelle + sensible
    const int d = ((pc - key.tonic) % 12 + 12) % 12;
    return key.minor ? minor[d] : major[d];
}

int nearestInScale (float p, const Key& key)
{
    const int base = (int) std::lround (p);
    int best = base;
    float bestDist = 1.0e9f;
    for (int c = base - 2; c <= base + 2; ++c)
    {
        if (! inScale (((c % 12) + 12) % 12, key)) continue;
        const float d = std::abs ((float) c - p);
        if (d < bestDist) { bestDist = d; best = c; }
    }
    return best;
}

std::string keyName (const Key& key)
{
    if (key.isChromatic())
        return "Chromatique";
    static const char* names[] = { "Do", "Do#", "Ré", "Mi♭", "Mi", "Fa", "Fa#", "Sol", "La♭", "La", "Si♭", "Si" };
    return std::string (names[key.tonic]) + (key.minor ? " mineur" : " majeur");
}

} // namespace solfa
