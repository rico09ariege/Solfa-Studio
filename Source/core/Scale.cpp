// SPDX-License-Identifier: AGPL-3.0-or-later
#include "Scale.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace solfa
{

static const std::array<double, 12> kMajor { 6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88 };
static const std::array<double, 12> kMinor { 6.33, 2.68, 3.52, 5.38, 2.60, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17 };

bool inScale (int pc, const Key& key);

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

std::vector<Key> rankKeys (const std::vector<Note>& notes)
{
    std::array<double, 12> hist {};
    double total = 0.0;
    int finalPc = -1;
    for (const auto& n : notes)
    {
        const int pc = (((int) std::lround (n.pitchCenter)) % 12 + 12) % 12;
        const double w = (double) (n.end - n.start) * std::sqrt (std::max (0.0f, n.level));
        if (! std::isfinite (w) || w <= 0.0) continue;
        hist[(size_t) pc] += w;
        total += w;
    }
    std::vector<Key> out;
    if (total <= 0.0 || notes.size() < 3)
        return out; // pas assez d'informations : chromatique

    // La note finale pèse plus : on finit souvent sur la tonique (ou la dominante)
    {
        const auto& last = notes.back();
        finalPc = (((int) std::lround (last.pitchCenter)) % 12 + 12) % 12;
        const double w = (double) (last.end - last.start) * std::sqrt (std::max (0.0f, last.level));
        if (std::isfinite (w) && w > 0.0) { hist[(size_t) finalPc] += w; total += w; }
    }
    int heldPc = 0;
    for (int i = 1; i < 12; ++i) if (hist[(size_t) i] > hist[(size_t) heldPc]) heldPc = i;

    struct Cand { Key key; double score; };
    std::vector<Cand> cands;
    for (int t = 0; t < 12; ++t)
        for (int m = 0; m < 2; ++m)
        {
            Key k; k.tonic = t; k.minor = m == 1;
            double score = correlate (hist, m ? kMinor : kMajor, t);
            // Part de la prise hors de la gamme : une gamme qui « oublie » des notes chantées est peu probable
            double outside = 0.0;
            int outsideCount = 0;
            for (int pc = 0; pc < 12; ++pc)
                if (! inScale (pc, k) && hist[(size_t) pc] > 0.0) { outside += hist[(size_t) pc]; ++outsideCount; }
            score -= 1.5 * outside / total + 0.04 * outsideCount;
            if (! inScale (heldPc, k)) score -= 0.15;       // la note la plus tenue doit être dans la gamme
            const int deg = ((finalPc - t) % 12 + 12) % 12;
            if (deg == 0) score += 0.12;                    // fin sur la tonique
            else if (deg == 7) score += 0.04;               // fin sur la dominante (cadence suspendue)
            cands.push_back ({ k, score });
        }
    std::stable_sort (cands.begin(), cands.end(), [] (const Cand& a, const Cand& b) { return a.score > b.score; });
    for (size_t i = 0; i < cands.size(); ++i)
    {
        Key k = cands[i].key;
        k.confidence = (float) std::max (0.0, cands[i].score - (i + 1 < cands.size() ? cands[i + 1].score : cands[i].score));
        out.push_back (k);
    }
    return out;
}

Key detectKey (const std::vector<Note>& notes)
{
    const auto ranked = rankKeys (notes);
    return ranked.empty() ? Key() : ranked.front();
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
