// Solfa Studio — comparaison avant / après des moteurs d'harmonie (affichage texte)
// SPDX-License-Identifier: AGPL-3.0-or-later
#include "HarmonyExamples.h"
#include <cstdio>

using namespace solfa;
using namespace solfa::harmonytest;

int main()
{
    const char* styleName[3] = { "Classique (avant)", "Pop", "Choral" };
    for (const auto& ex : examples())
    {
        std::printf ("\n=== %s — %s ===\n", ex.name.c_str(), keyName (ex.key).c_str());
        std::printf ("%-20s", "Mélodie");
        for (auto& n : ex.notes) std::printf ("%-6s", noteName (n.pitch).c_str());
        std::printf ("\n");
        const auto chords = inferChords (ex.notes, ex.key, HarmonyWeights::forStyle (HarmonyStyle::pop));
        static const char* romanMaj[7] = { "I", "ii", "iii", "IV", "V", "vi", "vii°" };
        static const char* romanMin[7] = { "i", "ii°", "III", "iv", "V", "VI", "VII" };
        const char* const* roman = ex.key.minor ? romanMin : romanMaj;
        std::printf ("%-20s", "Accords déduits");
        for (int c : chords) std::printf ("%-6s", c >= 0 ? roman[c] : "-");
        std::printf ("\n");
        for (int s = 0; s < 3; ++s)
        {
            const auto lines = harmonizeChoir (ex.notes, ex.key, 0b0101, (HarmonyStyle) s); // tierce ↑ + tierce ↓
            for (int v = 0; v < 2; ++v)
            {
                std::printf ("%-20s", (std::string (styleName[s]).substr (0, 12) + (v == 0 ? " haut" : " bas")).c_str());
                for (int p : lines[(size_t) v]) std::printf ("%-6s", noteName (p).c_str());
                const auto m = measure (ex.notes, lines[(size_t) v], v == 0);
                std::printf ("  | copie %d/%d · tenues %d · contraire %d · 5te/8ve // %d · dissonances longues %d · saut max %d\n",
                             m.exactParallel, m.notes - 1, m.held, m.contrary, m.parallelPerfect, m.longDissonances, m.maxLeap);
            }
        }
    }
    return 0;
}
