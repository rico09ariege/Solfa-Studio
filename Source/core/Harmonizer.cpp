// SPDX-License-Identifier: AGPL-3.0-or-later
#include "Harmonizer.h"
#include "Choir.h" // transposeInScale (style classique)

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <map>
#include <tuple>

namespace solfa
{

namespace
{
constexpr float kInf = std::numeric_limits<float>::infinity();
constexpr int kLowest = 36, kHighest = 84;   // limites d'une voix humaine (Do1 … Do5)
constexpr double kPhraseGap = 0.5;           // silence qui sépare deux phrases (s)

int pcOf (int m) { return ((m % 12) + 12) % 12; }
int sgn (int v) { return (v > 0) - (v < 0); }

// Gamme naturelle (majeure ou mineure naturelle)
void naturalScale (const Key& key, int out[7])
{
    static const int major[7] = { 0, 2, 4, 5, 7, 9, 11 };
    static const int minorN[7] = { 0, 2, 3, 5, 7, 8, 10 };
    for (int i = 0; i < 7; ++i)
        out[i] = (key.tonic + (key.minor ? minorN[i] : major[i])) % 12;
}

// En mineur, V et VII° prennent la sensible (mineur harmonique)
bool usesLeadingTone (int degree, const Key& key) { return key.minor && (degree == 4 || degree == 6); }

// Notes permises pour une voix sous l'accord `degree`
bool allowedPc (int pc, int degree, const Key& key)
{
    if (key.isChromatic() || degree < 0) return true;
    int s[7]; naturalScale (key, s);
    const int subtonic = (key.tonic + 10) % 12, leading = (key.tonic + 11) % 12;
    if (key.minor)
    {
        if (usesLeadingTone (degree, key)) { if (pc == subtonic) return false; if (pc == leading) return true; }
        else if (pc == leading) return false;
    }
    for (int p : s) if (p == pc) return true;
    return false;
}

float chordPrior (int degree, const Key& key)
{
    static const float major[7] = { 0.0f, 0.5f, 0.8f, 0.2f, 0.2f, 0.4f, 2.2f };
    static const float minor[7] = { 0.0f, 1.8f, 0.5f, 0.25f, 0.2f, 0.35f, 0.45f };
    return key.minor ? minor[degree] : major[degree];
}

// Enchaînements « naturels » (valeur négative = encouragé)
float functional (int a, int b)
{
    if (a == b) return 0.0f;
    if (b == 0 && a == 4) return -0.6f;  // V → I
    if (b == 0 && a == 6) return -0.4f;  // VII → I
    if (b == 4 && a == 3) return -0.3f;  // IV → V
    if (b == 4 && a == 1) return -0.4f;  // ii → V
    if (b == 0 && a == 3) return -0.2f;  // IV → I
    if (a == 5 && (b == 1 || b == 3)) return -0.2f; // vi → ii / IV
    if (a == 4 && b == 5) return -0.15f; // V → vi (cadence rompue)
    if (a == 0 && (b == 3 || b == 4)) return -0.1f;
    if (a == 4 && b == 3) return 0.3f;   // V → IV (rétrograde)
    return 0.0f;
}

// Poids d'une note : une note longue et forte « compte » plus qu'une broderie
float noteWeight (const LeadNote& n)
{
    const double dur = std::clamp (n.end - n.start, 0.04, 1.2);
    return (float) (dur / 0.6) * (0.6f + 0.8f * std::clamp (n.level, 0.0f, 1.0f));
}

std::vector<bool> phraseStarts (const std::vector<LeadNote>& lead)
{
    std::vector<bool> s (lead.size(), false);
    for (size_t i = 0; i < lead.size(); ++i)
        s[i] = i == 0 || lead[i].start - lead[i - 1].end > kPhraseGap;
    return s;
}
} // namespace

//==============================================================================
VoiceRole choirRole (int index)
{
    VoiceRole r;
    switch (index)
    {
        case 0:  r.target = 3.5f;  r.minInterval = 2;  r.maxInterval = 9;  r.degreesClassic = 2;  break; // tierce ↑
        case 1:  r.target = 7.0f;  r.minInterval = 4;  r.maxInterval = 12; r.degreesClassic = 4;  break; // quinte ↑
        case 2:  r.target = -3.5f; r.minInterval = -9; r.maxInterval = -2; r.degreesClassic = -2; break; // tierce ↓
        default: r.target = 12.0f; r.minInterval = 12; r.maxInterval = 12; r.degreesClassic = 7; r.fixedOctave = true; break;
    }
    return r;
}

HarmonyWeights HarmonyWeights::forStyle (HarmonyStyle s)
{
    HarmonyWeights w;
    if (s == HarmonyStyle::choral)
    {
        w.perfect = 0.35f;
        w.unisonOctave = 1.0f;
        w.parallelPerfect = 5.0f;
        w.parallelRun = 0.6f;
        w.contrary = 0.6f;
        w.oblique = 0.35f;
        w.bigLeap = 1.8f;
        w.hugeLeap = 4.0f;
        w.leapRecovery = 1.3f;
        w.target = 0.15f;
    }
    return w;
}

std::vector<int> chordPitchClasses (int degree, const Key& key)
{
    if (key.isChromatic() || degree < 0) return {};
    int s[7]; naturalScale (key, s);
    std::vector<int> pcs { s[degree % 7], s[(degree + 2) % 7], s[(degree + 4) % 7] };
    if (usesLeadingTone (degree, key))
        for (auto& p : pcs) if (p == (key.tonic + 10) % 12) p = (key.tonic + 11) % 12;
    return pcs;
}

//==============================================================================
std::vector<int> inferChords (const std::vector<LeadNote>& lead, const Key& key, const HarmonyWeights& w)
{
    const int n = (int) lead.size();
    if (key.isChromatic() || n == 0) return std::vector<int> ((size_t) n, -1);

    std::vector<std::vector<int>> tones (7);
    for (int c = 0; c < 7; ++c) tones[(size_t) c] = chordPitchClasses (c, key);
    const auto starts = phraseStarts (lead);

    auto emission = [&] (int i, int c)
    {
        const int pc = pcOf (lead[(size_t) i].pitch);
        const float wt = noteWeight (lead[(size_t) i]);
        float e = chordPrior (c, key);
        const auto& t = tones[(size_t) c];
        if (std::find (t.begin(), t.end(), pc) != t.end()) e += 0.0f;
        else if (allowedPc (pc, c, key)) e += w.leadNonChord * wt;
        else e += w.leadNonChord * 2.0f * wt + 0.5f; // la sensible sous iv, par exemple
        const bool phraseEnd = i == n - 1 || starts[(size_t) i + 1];
        if (phraseEnd && c != 0 && c != 4) e += w.cadence;
        if (starts[(size_t) i] && c != 0) e += 0.3f;
        return e;
    };

    // État = (accord, ancienneté de l'accord) : on peut changer d'accord souvent,
    // mais pas toutes les croches (rythme harmonique plausible).
    constexpr int kB = 4;
    auto bucket = [] (double held) { return held < 0.5 ? 0 : held < 1.0 ? 1 : held < 2.0 ? 2 : 3; };
    static const float changeAfter[kB] = { 1.0f, 0.4f, 0.1f, 0.0f };
    constexpr int S = 7 * kB;
    std::vector<std::array<float, S>> cost ((size_t) n);
    std::vector<std::array<int, S>> back ((size_t) n);
    std::vector<std::array<double, S>> since ((size_t) n);
    for (int s = 0; s < S; ++s) { cost[0][(size_t) s] = kInf; back[0][(size_t) s] = -1; since[0][(size_t) s] = 0.0; }
    for (int c = 0; c < 7; ++c) cost[0][(size_t) (c * kB)] = emission (0, c);

    for (int i = 1; i < n; ++i)
    {
        const double dur = lead[(size_t) i].end - lead[(size_t) i].start;
        const double step = lead[(size_t) i].start - lead[(size_t) i - 1].start;
        for (int s = 0; s < S; ++s) { cost[(size_t) i][(size_t) s] = kInf; back[(size_t) i][(size_t) s] = -1; since[(size_t) i][(size_t) s] = 0.0; }
        for (int ps = 0; ps < S; ++ps)
        {
            const float pc = cost[(size_t) i - 1][(size_t) ps];
            if (! std::isfinite (pc)) continue;
            const int p = ps / kB;
            const double held = since[(size_t) i - 1][(size_t) ps] + step;
            for (int c = 0; c < 7; ++c)
            {
                float t = pc;
                double nh;
                if (c == p) nh = held;
                else
                {
                    nh = 0.0;
                    if (! starts[(size_t) i])
                    {
                        t += w.chordChange + functional (p, c) + w.fastHarmony * changeAfter[bucket (held)];
                        if (dur < 0.25) t += w.shortChange;
                    }
                    else t += functional (p, c) * 0.5f; // nouvelle phrase : changement libre
                }
                const int ns = c * kB + bucket (nh);
                if (t < cost[(size_t) i][(size_t) ns]) { cost[(size_t) i][(size_t) ns] = t; back[(size_t) i][(size_t) ns] = ps; since[(size_t) i][(size_t) ns] = nh; }
            }
        }
        for (int s = 0; s < S; ++s)
            if (std::isfinite (cost[(size_t) i][(size_t) s])) cost[(size_t) i][(size_t) s] += emission (i, s / kB);
    }
    std::vector<int> out ((size_t) n);
    int s = (int) (std::min_element (cost.back().begin(), cost.back().end()) - cost.back().begin());
    for (int i = n - 1; i >= 0; --i) { out[(size_t) i] = s / kB; s = back[(size_t) i][(size_t) s]; if (s < 0 && i > 0) s = 0; }
    return out;
}

//==============================================================================
namespace
{
std::vector<int> searchVoice (const std::vector<LeadNote>& lead, const Key& key, const std::vector<int>& chords,
                              const VoiceRole& role, HarmonyStyle style, const HarmonyWeights& w,
                              const std::vector<std::vector<int>>& others, const std::vector<VoiceRole>& otherRoles,
                              const std::vector<int>* forced, float* totalCost, const std::vector<int>* locked = nullptr);
}

std::vector<int> harmonizeVoice (const std::vector<LeadNote>& lead, const Key& key, const std::vector<int>& chords,
                                 const VoiceRole& role, HarmonyStyle style, const HarmonyWeights& w,
                                 const std::vector<std::vector<int>>& others, const std::vector<VoiceRole>& otherRoles,
                                 const std::vector<int>& locked)
{
    return searchVoice (lead, key, chords, role, style, w, others, otherRoles, nullptr, nullptr,
                        locked.empty() ? nullptr : &locked);
}

float scoreVoiceLine (const std::vector<LeadNote>& lead, const Key& key, const std::vector<int>& chords,
                      const VoiceRole& role, const HarmonyWeights& w, const std::vector<int>& line,
                      const std::vector<std::vector<int>>& others, const std::vector<VoiceRole>& otherRoles)
{
    if (line.size() != lead.size()) return kInf;
    float c = kInf;
    searchVoice (lead, key, chords, role, HarmonyStyle::pop, w, others, otherRoles, &line, &c);
    return c;
}

namespace
{
std::vector<int> searchVoice (const std::vector<LeadNote>& lead, const Key& key, const std::vector<int>& chords,
                              const VoiceRole& role, HarmonyStyle style, const HarmonyWeights& w,
                              const std::vector<std::vector<int>>& others, const std::vector<VoiceRole>& otherRoles,
                              const std::vector<int>* forced, float* totalCost, const std::vector<int>* locked)
{
    const int n = (int) lead.size();
    std::vector<int> out ((size_t) n, 0);
    if (n == 0) return out;

    // Note verrouillée par l'utilisateur : hauteur MIDI imposée (-1 = libre)
    auto lockAt = [&] (int i) -> int
    {
        if (locked == nullptr || (size_t) i >= locked->size()) return -1;
        const int v = (*locked)[(size_t) i];
        return v >= 0 && v <= 127 ? v : -1;
    };

    if (role.fixedOctave || style == HarmonyStyle::classic)
    {
        // Doublure à l'octave et style classique : note à note, les verrous remplacent simplement la note
        for (int i = 0; i < n; ++i)
        {
            const int l = lockAt (i);
            out[(size_t) i] = l >= 0 ? l
                            : role.fixedOctave ? lead[(size_t) i].pitch + 12
                                               : transposeInScale (lead[(size_t) i].pitch, key, role.degreesClassic);
        }
        return out;
    }

    const auto starts = phraseStarts (lead);

    // ---- Candidats et coût « vertical » de chaque note ------------------------
    struct Cand { int pitch; float cost; bool nonChord; };
    std::vector<std::vector<Cand>> cands ((size_t) n);
    for (int i = 0; i < n; ++i)
    {
        const int L = lead[(size_t) i].pitch;
        const int deg = (size_t) i < chords.size() ? chords[(size_t) i] : -1;
        const auto tones = chordPitchClasses (deg, key);
        const float wt = noteWeight (lead[(size_t) i]);
        const int lk = forced != nullptr ? -1 : lockAt (i);
        // Note verrouillée : un seul candidat, le choix de l'utilisateur, même s'il enfreint
        // une règle (c'est lui qui décide) ; son coût compte pour bien choisir les notes autour.
        const int dFirst = lk >= 0 ? lk - L : role.minInterval, dLast = lk >= 0 ? lk - L : role.maxInterval;
        for (int d = dFirst; d <= dLast; ++d)
        {
            const int m = L + d;
            if (lk < 0)
            {
                if (d == 0 || m < kLowest || m > kHighest) continue;     // unisson, tessiture : impossibles
                if (! allowedPc (pcOf (m), deg, key)) continue;          // hors gamme : impossible
            }
            bool clash = false;
            float doubling = 0.0f;
            for (size_t j = 0; j < others.size() && ! clash; ++j)
            {
                if ((size_t) i >= others[j].size()) continue;
                const int o = others[j][(size_t) i];
                if (o < 0) continue;                                 // voix libre ici (verrous seuls)
                const float ot = j < otherRoles.size() ? otherRoles[j].target : 0.0f;
                if (m == o) clash = true;                            // deux choristes sur la même note
                else if (ot < role.target && m < o) clash = true;    // pas de croisement
                else if (ot > role.target && m > o) clash = true;
                if (pcOf (m) == pcOf (o)) doubling += w.otherDoubling;
            }
            if (clash && lk < 0) continue;

            const int ic = std::abs (d) % 12;
            float c = doubling;
            switch (ic)
            {
                case 3: case 4:  break;                              // tierces
                case 8: case 9:  c += 0.15f; break;                  // sixtes
                case 7:          c += w.perfect; break;
                case 5:          c += w.perfect * (d > 0 ? 1.3f : 2.0f); break;
                case 0:          c += w.unisonOctave; break;
                case 1: case 11: c += w.dissonance * 1.5f * wt; break;
                case 6:          c += w.dissonance * 1.2f * wt; break;
                default:         c += w.dissonance * wt; break;      // secondes, septièmes
            }
            const bool nonChord = ! tones.empty() && std::find (tones.begin(), tones.end(), pcOf (m)) == tones.end();
            if (nonChord) c += w.nonChord * wt;
            else if (! tones.empty() && pcOf (m) != pcOf (L))
            {
                bool covered = false;
                for (const auto& o : others) if ((size_t) i < o.size() && o[(size_t) i] >= 0 && pcOf (o[(size_t) i]) == pcOf (m)) covered = true;
                if (! covered) c -= w.completeChord; // l'accord sonne plus complet
            }
            c += w.target * std::abs ((float) d - role.target) * 0.5f;
            if (forced != nullptr && m != (*forced)[(size_t) i]) continue;
            cands[(size_t) i].push_back ({ m, c, nonChord });
        }
        if (forced != nullptr && cands[(size_t) i].empty()) { if (totalCost) *totalCost = kInf; return out; }
        if (cands[(size_t) i].empty()) // contraintes impossibles ici : on retombe sur la transposition
            cands[(size_t) i].push_back ({ transposeInScale (L, key, role.degreesClassic), 0.0f, false });
    }

    // ---- Recherche en faisceau sur la phrase entière --------------------------
    struct St { float cost; int p1, p0, run, hold; bool nc; int back; int cand; };
    constexpr int kBeam = 160;
    std::vector<std::vector<St>> steps ((size_t) n);

    auto motionCost = [&] (int a) -> float
    {
        if (a == 0) return 0.0f;
        if (a <= 2) return w.stepCost;
        if (a <= 4) return w.thirdLeap;
        if (a == 5 || a == 7) return w.bigLeap;
        if (a <= 12) return w.hugeLeap + 0.5f * (float) (a - 7);
        return kInf;
    };

    for (int k = 0; k < (int) cands[0].size(); ++k)
    {
        const auto& c = cands[0][(size_t) k];
        steps[0].push_back ({ c.cost, c.pitch, -1, 0, 0, c.nonChord, -1, k });
    }

    for (int i = 1; i < n; ++i)
    {
        const int L = lead[(size_t) i].pitch, Lp = lead[(size_t) i - 1].pitch;
        const int lm = L - Lp;
        const float wPrev = noteWeight (lead[(size_t) i - 1]);
        const bool prevShort = lead[(size_t) i - 1].end - lead[(size_t) i - 1].start < 0.4;
        std::map<std::tuple<int, int, int, int, bool>, St> best;

        for (int s = 0; s < (int) steps[(size_t) i - 1].size(); ++s)
        {
            const auto& st = steps[(size_t) i - 1][(size_t) s];
            for (int k = 0; k < (int) cands[(size_t) i].size(); ++k)
            {
                const auto& c = cands[(size_t) i][(size_t) k];
                const int mv = c.pitch - st.p1, a = std::abs (mv);
                float t = c.cost;
                int run = 0, hold = 0;
                if (starts[(size_t) i])
                {
                    t += a > 7 ? 0.5f : 0.0f; // nouvelle phrase : la voix repart librement
                }
                else
                {
                    const float mc = motionCost (a);
                    if (! std::isfinite (mc)) continue;
                    t += mc;
                    if (lm != 0 && mv == 0) t -= w.oblique;                     // note tenue
                    if (lm * mv < 0) t -= w.contrary;                           // mouvement contraire
                    const int icPrev = std::abs (Lp - st.p1) % 12, icNow = std::abs (L - c.pitch) % 12;
                    if (lm != 0 && mv != 0 && sgn (lm) == sgn (mv) && icPrev == icNow && (icNow == 7 || icNow == 0))
                        t += w.parallelPerfect;                                 // quintes / octaves parallèles
                    if (lm != 0 && sgn (mv) == sgn (lm) && std::abs (a - std::abs (lm)) <= 1)
                        run = st.run + 1;                                       // la voix imite le mouvement de la mélodie
                    t += w.parallelRun * (float) std::max (0, run - 1);
                    if (mv == 0) hold = st.hold + 1;                            // voix figée ?
                    t += w.longHold * (float) std::max (0, hold - 2);
                    if (st.p0 >= 0)
                    {
                        const int prev = st.p1 - st.p0;
                        if (std::abs (prev) >= 5 && ! (sgn (mv) == -sgn (prev) && a <= 2)) t += w.leapRecovery;
                        else if (std::abs (prev) >= 3 && a >= 3 && sgn (prev) == sgn (mv)) t += w.leapRecovery * 0.8f;
                    }
                    if (st.nc) // note hors accord précédente : se résout-elle par degré conjoint ?
                    {
                        if (a >= 1 && a <= 2 && prevShort) t -= w.nonChord * wPrev * 0.85f; // note de passage brève
                        else if (a >= 1 && a <= 2) t -= w.nonChord * wPrev * 0.3f;          // appoggiature résolue
                        else t += 1.0f;
                    }
                    const int dv = std::abs ((c.pitch - L) - (st.p1 - Lp));
                    if (dv > 4) t += w.intervalJump * (float) (dv - 4) / 3.0f;
                }
                St ns { st.cost + t, c.pitch, st.p1, std::min (run, 4), std::min (hold, 4), c.nonChord, s, k };
                const auto key4 = std::make_tuple (ns.p1, ns.p0, ns.run, ns.hold, ns.nc);
                auto it = best.find (key4);
                if (it == best.end() || ns.cost < it->second.cost) best[key4] = ns;
            }
        }
        auto& v = steps[(size_t) i];
        v.reserve (best.size());
        for (auto& kv : best) v.push_back (kv.second);
        if (v.empty()) // aucune continuation possible (saut trop grand partout) : on repart
        {
            const float base = steps[(size_t) i - 1].empty() ? 0.0f : steps[(size_t) i - 1][0].cost;
            for (int k = 0; k < (int) cands[(size_t) i].size(); ++k)
                v.push_back ({ base + cands[(size_t) i][(size_t) k].cost + 5.0f, cands[(size_t) i][(size_t) k].pitch, -1, 0, 0,
                               cands[(size_t) i][(size_t) k].nonChord, 0, k });
        }
        std::sort (v.begin(), v.end(), [] (const St& x, const St& y)
        {
            if (x.cost != y.cost) return x.cost < y.cost;
            return std::tie (x.p1, x.p0, x.run, x.hold) < std::tie (y.p1, y.p0, y.run, y.hold); // départage stable
        });
        if ((int) v.size() > kBeam) v.resize (kBeam);
    }

    // Une note hors accord en toute fin n'a pas de résolution
    int bestIdx = 0;
    float bestCost = kInf;
    for (int s = 0; s < (int) steps.back().size(); ++s)
    {
        const auto& st = steps.back()[(size_t) s];
        const float c = st.cost + (st.nc ? 0.8f : 0.0f);
        if (c < bestCost) { bestCost = c; bestIdx = s; }
    }
    if (totalCost) *totalCost = bestCost;
    for (int i = n - 1; i >= 0; --i)
    {
        const auto& st = steps[(size_t) i][(size_t) bestIdx];
        out[(size_t) i] = st.p1;
        bestIdx = st.back;
    }
    return out;
}
} // namespace

//==============================================================================
std::vector<std::vector<int>> harmonizeChoir (const std::vector<LeadNote>& lead, const Key& key, int mask, HarmonyStyle style,
                                              const std::vector<std::vector<int>>& locks)
{
    auto locksOf = [&] (int b) -> const std::vector<int>&
    {
        static const std::vector<int> none;
        return (size_t) b < locks.size() && locks[(size_t) b].size() == lead.size() ? locks[(size_t) b] : none;
    };
    const auto w = HarmonyWeights::forStyle (style);
    const auto chords = style == HarmonyStyle::classic ? std::vector<int>() : inferChords (lead, key, w);

    // Ordre de composition : la voix la plus proche d'abord, puis celles qui s'appuient dessus
    static const int order[4] = { 0, 2, 1, 3 };
    std::vector<std::vector<int>> lines (4);
    std::vector<std::vector<int>> done;
    std::vector<VoiceRole> doneRoles;
    for (int b : order)
    {
        if (! (mask & (1 << b))) continue;
        const auto role = choirRole (b);
        // Les notes verrouillées des voix pas encore composées comptent déjà : on ne les croise pas
        auto ctx = done;
        auto ctxRoles = doneRoles;
        bool seen = false;
        for (int later : order)
        {
            if (later == b) { seen = true; continue; }
            if (! seen || ! (mask & (1 << later)) || choirRole (later).fixedOctave) continue;
            const auto& lk = locksOf (later);
            if (std::any_of (lk.begin(), lk.end(), [] (int v) { return v >= 0; }))
            { ctx.push_back (lk); ctxRoles.push_back (choirRole (later)); }
        }
        lines[(size_t) b] = harmonizeVoice (lead, key, chords, role, style, w, ctx, ctxRoles, locksOf (b));
        if (! role.fixedOctave) { done.push_back (lines[(size_t) b]); doneRoles.push_back (role); }
    }
    std::vector<std::vector<int>> out;
    for (int b = 0; b < 4; ++b)
        if (mask & (1 << b)) out.push_back (std::move (lines[(size_t) b]));
    return out;
}

} // namespace solfa
