// Solfa Studio — mélodies d'exemple et mesures pour comparer les moteurs d'harmonie
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "Harmonizer.h"
#include <cmath>
#include <cstdlib>
#include <string>
#include <vector>

namespace solfa::harmonytest
{

struct Example
{
    std::string name;
    Key key;
    std::vector<LeadNote> notes;
};

/** Construit une mélodie : hauteurs MIDI et durées en temps (1 = noire à 100 BPM). */
inline std::vector<LeadNote> melody (const std::vector<int>& pitches, const std::vector<double>& beats, double gapAfter = -1, int gapIndex = -1)
{
    std::vector<LeadNote> v;
    double t = 0.0;
    for (size_t i = 0; i < pitches.size(); ++i)
    {
        const double d = (i < beats.size() ? beats[i] : 1.0) * 0.6;
        v.push_back ({ pitches[i], t, t + d * 0.92, 0.6f });
        t += d;
        if ((int) i == gapIndex) t += gapAfter;
    }
    return v;
}

inline std::vector<Example> examples()
{
    Key doMaj; doMaj.tonic = 0;
    Key solMaj; solMaj.tonic = 7;
    Key laMin; laMin.tonic = 9; laMin.minor = true;
    Key reMin; reMin.tonic = 2; reMin.minor = true;
    return {
        { "Au clair de la lune (Do majeur)", doMaj,
          melody ({ 60, 60, 60, 62, 64, 62, 60, 64, 62, 62, 60 }, { 1, 1, 1, 1, 2, 2, 1, 1, 1, 1, 4 }) },
        { "Gamme montante puis descendante (Sol majeur)", solMaj,
          melody ({ 55, 57, 59, 60, 62, 64, 66, 67, 66, 64, 62, 60, 59, 57, 55 }, { 1, 1, 1, 1, 1, 1, 1, 2, 1, 1, 1, 1, 1, 1, 3 }) },
        { "Phrase pop avec sensible (La mineur)", laMin,
          melody ({ 69, 72, 76, 74, 72, 71, 68, 69, 64, 65, 64, 62, 64 }, { 1, 1, 2, 1, 1, 1, 1, 3, 1, 1, 1, 1, 3 }, 1.0, 7) },
        { "Mélodie à sauts (Ré mineur)", reMin,
          melody ({ 62, 69, 67, 65, 64, 65, 62, 70, 69, 67, 65, 64, 62 }, { 2, 2, 1, 1, 1, 1, 2, 2, 1, 1, 1, 1, 4 }) },
    };
}

struct Metrics
{
    int notes = 0;
    int exactParallel = 0;   // la voix copie exactement le mouvement de la mélodie
    int held = 0;            // la voix tient sa note pendant que la mélodie bouge
    int contrary = 0;        // mouvements contraires
    int parallelPerfect = 0; // quintes / octaves parallèles
    int bigLeaps = 0;        // sauts de plus d'une quarte
    int maxLeap = 0;
    int longDissonances = 0; // seconde/septième/triton sur une note longue (≥ 0,4 s)
    int crossings = 0;       // franchit la mélodie
    double meanMotion = 0.0; // taille moyenne des mouvements (demi-tons)
};

inline Metrics measure (const std::vector<LeadNote>& lead, const std::vector<int>& h, bool above)
{
    Metrics m;
    m.notes = (int) lead.size();
    double sum = 0.0; int moves = 0;
    for (size_t i = 0; i < lead.size(); ++i)
    {
        const int d = h[i] - lead[i].pitch;
        if ((above && d <= 0) || (! above && d >= 0)) ++m.crossings;
        const int ic = std::abs (d) % 12;
        if ((ic == 1 || ic == 2 || ic == 6 || ic == 10 || ic == 11) && lead[i].end - lead[i].start >= 0.4) ++m.longDissonances;
        if (i == 0) continue;
        const int lm = lead[i].pitch - lead[i - 1].pitch, hm = h[i] - h[i - 1];
        if (lm != 0 && hm == lm) ++m.exactParallel;
        if (lm != 0 && hm == 0) ++m.held;
        if (lm * hm < 0) ++m.contrary;
        const int icp = std::abs (h[i - 1] - lead[i - 1].pitch) % 12;
        if (lm != 0 && hm != 0 && (lm > 0) == (hm > 0) && icp == ic && (ic == 0 || ic == 7)) ++m.parallelPerfect;
        if (std::abs (hm) > 5) ++m.bigLeaps;
        m.maxLeap = std::max (m.maxLeap, std::abs (hm));
        sum += std::abs (hm); ++moves;
    }
    m.meanMotion = moves > 0 ? sum / moves : 0.0;
    return m;
}

inline std::string noteName (int midi)
{
    static const char* n[12] = { "Do", "Do#", "Ré", "Mib", "Mi", "Fa", "Fa#", "Sol", "Sol#", "La", "Sib", "Si" };
    return std::string (n[((midi % 12) + 12) % 12]) + std::to_string (midi / 12 - 1);
}

} // namespace solfa::harmonytest
