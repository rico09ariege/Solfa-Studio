// SPDX-License-Identifier: AGPL-3.0-or-later
#include "NoteTracker.h"
#include "NoteSegmenter.h" // robustCenter

#include <algorithm>
#include <functional>
#include <cmath>
#include <limits>

namespace solfa
{

namespace
{
constexpr double kNegInf = -std::numeric_limits<double>::infinity();
constexpr double kPi = 3.14159265358979323846;

double logAdd (double a, double b)
{
    if (a == kNegInf) return b;
    if (b == kNegInf) return a;
    const double m = std::max (a, b);
    return m + std::log (std::exp (a - m) + std::exp (b - m));
}

// Probabilité qu'une trame soit chantée, à partir de la confiance YIN et du niveau.
// Une trame sans hauteur nette mais aussi forte que le chant (souffle, consonne, voix
// éraillée) reste plausible dans une note ; une trame faible est plutôt un silence.
double voicingOf (const PitchFrame& f, float loudRef)
{
    if (f.rms <= 0.0f) return 0.005;
    if (f.voiced) return std::clamp (0.55 + 0.45 * ((double) f.confidence - 0.7) / 0.3, 0.55, 0.99);
    if (loudRef > 0.0f && f.rms >= loudRef * 0.1f) return 0.35;   // à moins de 20 dB du chant
    if (f.candidate > 0.0f) return std::clamp (0.05 + ((double) f.confidence - 0.3) * 0.6, 0.02, 0.3);
    return 0.01;
}

float observedPitch (const PitchFrame& f) { return f.voiced ? f.midi : f.candidate; }
} // namespace

std::vector<Note> NoteTracker::track (const std::vector<PitchFrame>& frames, double sampleRate,
                                      int hop, const NoteTrackerSettings& s)
{
    std::vector<Note> notes;
    const int T = (int) frames.size();
    if (T == 0 || sampleRate <= 0.0 || hop <= 0)
        return notes;

    const double fps = sampleRate / hop;
    const double pEnd = std::clamp (s.noteEndPerSecond / fps, 1.0e-6, 0.2);
    const double pChange = std::clamp (s.changePerSecond / fps, 1.0e-6, 0.2);
    const double onsetRatio = std::pow (10.0, s.onsetDb / 20.0);
    const int gapFrames = std::max (1, (int) std::lround (s.phraseGapSeconds * fps));
    const int minFrames = std::max (2, (int) std::ceil (s.minNoteSeconds * fps));
    const int bps = std::max (1, s.binsPerSemitone);

    // Niveau de référence du chant : médiane du niveau des trames voisées
    float loudRef = 0.0f;
    {
        std::vector<float> lv;
        for (const auto& f : frames) if (f.voiced) lv.push_back (f.rms);
        if (! lv.empty())
        {
            std::nth_element (lv.begin(), lv.begin() + (long) (lv.size() / 2), lv.end());
            loudRef = lv[lv.size() / 2];
        }
    }
    std::vector<double> v ((size_t) T);
    for (int t = 0; t < T; ++t) v[(size_t) t] = voicingOf (frames[(size_t) t], loudRef);

    // ---- Phrases : zones chantées séparées par de vrais silences -------------
    std::vector<std::pair<int, int>> phrases;
    {
        int start = -1, lastVoiced = -1;
        for (int t = 0; t < T; ++t)
        {
            if (frames[(size_t) t].voiced)
            {
                if (start < 0) start = t;
                else if (t - lastVoiced > gapFrames) { phrases.push_back ({ start, lastVoiced }); start = t; }
                lastVoiced = t;
            }
        }
        if (start >= 0) phrases.push_back ({ start, lastVoiced });
    }

    for (auto [a0, b0] : phrases)
    {
        // un peu de marge pour laisser l'attaque et la fin respirer
        const int a = std::max (0, a0 - 3), b = std::min (T - 1, b0 + 3);
        const int n = b - a + 1;

        float lo = 1.0e9f, hi = -1.0e9f;
        for (int t = a; t <= b; ++t)
            if (frames[(size_t) t].voiced) { lo = std::min (lo, frames[(size_t) t].midi); hi = std::max (hi, frames[(size_t) t].midi); }
        lo = std::floor (lo - 1.5f); hi = std::ceil (hi + 1.5f);
        const int B = std::max (1, (int) std::lround ((hi - lo) * (float) bps) + 1);
        auto centre = [&] (int bin) { return lo + (float) bin / (float) bps; };
        const double range = (double) (hi - lo) + 3.0;
        const double lnUniform = -std::log (range);

        // ---- Transitions (log) ---------------------------------------------
        const double lnAA = std::log (0.4), lnAS = std::log (0.6);
        const double lnSS = std::log (std::max (1.0e-9, 1.0 - pEnd - pChange - (double) s.reattack));
        const double lnSEnd = std::log (pEnd);
        const double lnSilSil = std::log (0.97), lnSilA = std::log (0.03 / B);
        std::vector<double> lnG ((size_t) B * (size_t) B, kNegInf);
        for (int from = 0; from < B; ++from)
        {
            double z = 0.0;
            for (int to = 0; to < B; ++to)
            {
                const double d = std::abs (centre (to) - centre (from));
                if (to != from && d >= s.minInterval) z += std::exp (-d / 5.0);
            }
            for (int to = 0; to < B; ++to)
            {
                if (to == from) continue;
                const double d = std::abs (centre (to) - centre (from));
                lnG[(size_t) from * (size_t) B + (size_t) to] = d >= s.minInterval && z > 0.0
                    ? std::log (pChange * std::exp (-d / 5.0) / z)
                    : std::log (pChange * 1.0e-6); // petit écart : c'est la même note qui bouge
            }
        }

        // ---- Émissions (log) -----------------------------------------------
        const double lnNormS = -std::log (s.sigmaStable * std::sqrt (2.0 * kPi));
        const double lnNormA = -std::log (s.sigmaAttack * std::sqrt (2.0 * kPi));
        auto emitNote = [&] (int t, int bin, bool attack)
        {
            const auto& f = frames[(size_t) t];
            const double lv = std::log (v[(size_t) t]);
            const float o = observedPitch (f);
            if (o <= 0.0f) return lv + lnUniform;
            const double sg = attack ? s.sigmaAttack : s.sigmaStable;
            const double d = (double) o - (double) centre (bin);
            const double g = -0.5 * d * d / (sg * sg) + (attack ? lnNormA : lnNormS);
            // mélange : quelques erreurs d'octave ou trames aberrantes sont tolérées
            return lv + logAdd (std::log (0.9) + g, std::log (0.1) + lnUniform);
        };
        auto emitSil = [&] (int t) { return std::log (1.0 - v[(size_t) t]) + lnUniform; };
        auto onsetAt = [&] (int t)
        {
            return t >= 2 && frames[(size_t) t - 2].rms > 0.0f
                   && (double) frames[(size_t) t].rms > (double) frames[(size_t) t - 2].rms * onsetRatio;
        };

        // États : attaque 0..B-1, tenue B..2B-1, silence 2B
        const int S = 2 * B + 1, SIL = 2 * B;
        std::vector<double> cur ((size_t) S, kNegInf), nxt ((size_t) S);
        std::vector<int> back ((size_t) n * (size_t) S, -1);
        cur[(size_t) SIL] = std::log (0.5) + emitSil (a);
        for (int k = 0; k < B; ++k) cur[(size_t) k] = std::log (0.5 / B) + emitNote (a, k, true);

        for (int i = 1; i < n; ++i)
        {
            const int t = a + i;
            const bool onset = onsetAt (t);
            const double lnRe = std::log ((double) s.reattack * (onset ? 500.0 : 1.0));
            const double onsetBoost = onset ? std::log (3.0) : 0.0;
            int* bp = back.data() + (size_t) i * (size_t) S;

            // silence
            {
                double best = cur[(size_t) SIL] + lnSilSil; int arg = SIL;
                for (int k = 0; k < B; ++k)
                {
                    const double c = cur[(size_t) (B + k)] + lnSEnd;
                    if (c > best) { best = c; arg = B + k; }
                }
                nxt[(size_t) SIL] = best + emitSil (t);
                bp[SIL] = arg;
            }
            for (int m = 0; m < B; ++m)
            {
                // tenue m : depuis l'attaque m ou la tenue m
                {
                    const double c1 = cur[(size_t) m] + lnAS, c2 = cur[(size_t) (B + m)] + lnSS;
                    const bool fromA = c1 >= c2;
                    nxt[(size_t) (B + m)] = (fromA ? c1 : c2) + emitNote (t, m, false);
                    bp[B + m] = fromA ? m : B + m;
                }
                // attaque m : continue, sort du silence, nouvelle attaque, ou change de hauteur
                double best = cur[(size_t) m] + lnAA; int arg = m;
                double c = cur[(size_t) SIL] + lnSilA;
                if (c > best) { best = c; arg = SIL; }
                c = cur[(size_t) (B + m)] + lnRe;
                if (c > best) { best = c; arg = B + m; }
                for (int k = 0; k < B; ++k)
                {
                    if (k == m) continue;
                    c = cur[(size_t) (B + k)] + lnG[(size_t) k * (size_t) B + (size_t) m] + onsetBoost;
                    if (c > best) { best = c; arg = B + k; }
                }
                nxt[(size_t) m] = best + emitNote (t, m, true);
                bp[m] = arg;
            }
            std::swap (cur, nxt);
        }

        // ---- Chemin le plus probable -----------------------------------------
        std::vector<int> path ((size_t) n);
        int st = (int) (std::max_element (cur.begin(), cur.end()) - cur.begin());
        for (int i = n - 1; i >= 0; --i)
        {
            path[(size_t) i] = st;
            if (i > 0) st = back[(size_t) i * (size_t) S + (size_t) st];
            if (st < 0) st = SIL;
        }
        // ---- Notes : une note commence à chaque entrée dans une attaque ----------
        auto binOf = [&] (int state) { return state < B ? state : state - B; };
        int noteStart = -1;
        std::function<void (int, int)> closeNote;
        closeNote = [&] (int first, int last)
        {
            // on resserre la note sur ses trames réellement chantées
            while (first <= last && v[(size_t) (a + first)] < 0.2) ++first;
            while (last >= first && v[(size_t) (a + last)] < 0.2) --last;
            if (last - first + 1 < minFrames) return;
            const int f0 = a + first, f1 = a + last;
            bool anyVoiced = false;
            for (int t = f0; t <= f1 && ! anyVoiced; ++t) anyVoiced = frames[(size_t) t].voiced;
            if (! anyVoiced) return;
            // Même hauteur ré-articulée : creux de niveau puis remontée nette → deux notes
            {
                std::vector<float> lv;
                for (int t = f0; t <= f1; ++t) lv.push_back (frames[(size_t) t].rms);
                std::nth_element (lv.begin(), lv.begin() + (long) (lv.size() / 2), lv.end());
                const float med = lv[lv.size() / 2];
                const int look = std::max (2, (int) std::lround (0.06 * fps));
                for (int t = f0 + minFrames; t <= f1 - minFrames; ++t)
                {
                    if (! onsetAt (t)) continue;
                    float dip = 1.0e9f;
                    for (int k = std::max (f0, t - look); k < t; ++k) dip = std::min (dip, frames[(size_t) k].rms);
                    if (dip < med * 0.35f && frames[(size_t) t].rms > dip * (float) onsetRatio)
                    {
                        int cut = t - 1;
                        for (int k = std::max (f0, t - look); k < t; ++k) if (frames[(size_t) k].rms <= dip) cut = k;
                        closeNote (first, cut - a);
                        closeNote (t - a, last);
                        return;
                    }
                }
            }
            Note nt;
            nt.firstFrame = f0;
            nt.lastFrame = f1;
            nt.start = std::max<int64_t> (0, frames[(size_t) f0].sample - hop / 2);
            nt.end = frames[(size_t) f1].sample + hop / 2;
            nt.pitchCenter = NoteSegmenter::robustCenter (frames, f0, f1);
            double lv = 0.0;
            for (int t = f0; t <= f1; ++t) lv += frames[(size_t) t].rms;
            nt.level = (float) (lv / (f1 - f0 + 1));
            notes.push_back (nt);
        };
        for (int i = 0; i < n; ++i)
        {
            const int stt = path[(size_t) i];
            const int prev = i > 0 ? path[(size_t) i - 1] : SIL;
            const bool isNote = stt != SIL;
            const bool newNote = isNote && stt < B && ! (prev == stt); // entrée dans une attaque
            if (noteStart >= 0 && (! isNote || newNote || (isNote && prev != SIL && binOf (stt) != binOf (prev))))
            {
                closeNote (noteStart, i - 1);
                noteStart = -1;
            }
            if (isNote && noteStart < 0) noteStart = i;
        }
        if (noteStart >= 0) closeNote (noteStart, n - 1);
    }

    std::sort (notes.begin(), notes.end(), [] (const Note& x, const Note& y) { return x.start < y.start; });

    // ---- Glissés : une « note » courte dont la hauteur file vers sa voisine collée
    // est une attaque prise par en dessous (ou une chute de fin) : on la rattache.
    // Les décisions sont prises sur la liste d'origine, pour éviter les réactions en chaîne.
    auto innerEdges = [&] (const Note& nt, float& a0, float& a1)
    {
        const int len = nt.lastFrame - nt.firstFrame + 1;
        const int trim = std::max (2, len / 5);
        std::vector<float> in;
        for (int t = nt.firstFrame + trim; t <= nt.lastFrame - trim; ++t)
            if (frames[(size_t) t].voiced) in.push_back (frames[(size_t) t].midi);
        if (in.size() < 3) return false;
        const size_t k = std::max<size_t> (1, in.size() / 3);
        std::vector<float> h (in.begin(), in.begin() + (long) k), e (in.end() - (long) k, in.end());
        std::nth_element (h.begin(), h.begin() + (long) (h.size() / 2), h.end());
        std::nth_element (e.begin(), e.begin() + (long) (e.size() / 2), e.end());
        a0 = h[h.size() / 2]; a1 = e[e.size() / 2];
        return true;
    };
    std::vector<int> target (notes.size(), -1); // -1 : garder ; sinon indice de la note qui l'absorbe
    for (size_t i = 0; i < notes.size(); ++i)
    {
        const auto& nt = notes[i];
        const double dur = (double) (nt.end - nt.start) / sampleRate;
        float a0 = 0, a1 = 0;
        const bool okEdges = innerEdges (nt, a0, a1);
        if (dur >= 0.25 || ! okEdges || std::abs (a1 - a0) < 0.2f)
            continue;
        if (i + 1 < notes.size() && notes[i + 1].firstFrame - nt.lastFrame <= 2)
        {
            const float c = notes[i + 1].pitchCenter;
            if (std::abs (c - nt.pitchCenter) <= 3.5f && std::abs (a0 - c) - std::abs (a1 - c) >= 0.2f)
            { target[i] = (int) i + 1; continue; }   // file vers la note suivante : attaque glissée
        }
        if (i > 0 && nt.firstFrame - notes[i - 1].lastFrame <= 2)
        {
            const float c = notes[i - 1].pitchCenter;
            if (std::abs (c - nt.pitchCenter) <= 3.5f && std::abs (a1 - c) - std::abs (a0 - c) >= 0.2f)
                target[i] = (int) i - 1;              // s'éloigne de la précédente : chute de fin
        }
    }
    // une suite de fragments (glissé long) remonte jusqu'à la note qui se pose
    std::vector<int> root (notes.size());
    for (size_t i = 0; i < notes.size(); ++i)
    {
        int r = (int) i, guard = 0;
        while (target[(size_t) r] >= 0 && guard++ < 8) r = target[(size_t) r];
        root[i] = target[(size_t) r] >= 0 ? (int) i : r; // boucle improbable : on garde la note
    }
    std::vector<Note> kept;
    for (size_t i = 0; i < notes.size(); ++i)
    {
        if (root[i] != (int) i) continue; // rattachée à une autre note
        Note nt = notes[i];
        for (size_t j = 0; j < notes.size(); ++j)
        {
            if (j == i || root[j] != (int) i) continue;
            const auto& g = notes[j];
            const double w0 = nt.lastFrame - nt.firstFrame + 1, w1 = g.lastFrame - g.firstFrame + 1;
            nt.level = (float) ((nt.level * w0 + g.level * w1) / (w0 + w1));
            if (g.firstFrame < nt.firstFrame) { nt.firstFrame = g.firstFrame; nt.start = g.start; }
            if (g.lastFrame > nt.lastFrame) { nt.lastFrame = g.lastFrame; nt.end = g.end; }
        }
        kept.push_back (nt);
    }
    notes.swap (kept);

    // ---- Vibrato très large (≈ ±1 demi-ton) : il peut être lu comme une suite de notes
    // courtes qui montent et descendent sans jamais se poser. Une vraie suite de notes
    // rapides (trille, vocalise) a des paliers ; un vibrato, non. On regroupe ces suites.
    auto innerSpread = [&] (const Note& nt)
    {
        const int len = nt.lastFrame - nt.firstFrame + 1, trim = std::max (1, len / 5);
        float lo2 = 1.0e9f, hi2 = -1.0e9f;
        for (int t = nt.firstFrame + trim; t <= nt.lastFrame - trim; ++t)
            if (frames[(size_t) t].voiced) { lo2 = std::min (lo2, frames[(size_t) t].midi); hi2 = std::max (hi2, frames[(size_t) t].midi); }
        return hi2 > lo2 ? hi2 - lo2 : 0.0f;
    };
    for (int pass = 0; pass < 2; ++pass)
    {
        std::vector<Note> out;
        size_t i = 0;
        while (i < notes.size())
        {
            size_t j = i;
            // « palier » : part des trames à ±0,2 demi-ton de la médiane de la note
            auto flatness = [&] (const Note& nt)
            {
                std::vector<float> vals;
                for (int t = nt.firstFrame; t <= nt.lastFrame; ++t) if (frames[(size_t) t].voiced) vals.push_back (frames[(size_t) t].midi);
                if (vals.size() < 3) return 1.0;
                auto tmp = vals;
                std::nth_element (tmp.begin(), tmp.begin() + (long) (tmp.size() / 2), tmp.end());
                const float med = tmp[tmp.size() / 2];
                int in = 0;
                for (float x : vals) if (std::abs (x - med) <= 0.2f) ++in;
                return (double) in / (double) vals.size();
            };
            auto wobbly = [&] (size_t k)
            {
                return (double) (notes[k].end - notes[k].start) / sampleRate < 0.25
                       && (innerSpread (notes[k]) >= 0.4f || flatness (notes[k]) < 0.45);
            };
            if (wobbly (i))
            {
                while (j + 1 < notes.size() && wobbly (j + 1) && notes[j + 1].firstFrame - notes[j].lastFrame <= 2
                       && std::abs (notes[j + 1].pitchCenter - notes[j].pitchCenter) <= 2.5f
                       && (j == i || (notes[j + 1].pitchCenter - notes[j].pitchCenter) * (notes[j].pitchCenter - notes[j - 1].pitchCenter) < 0.0f))
                    ++j;
            }
            if (j - i + 1 >= 3)
            {
                Note nt = notes[i];
                nt.lastFrame = notes[j].lastFrame;
                nt.end = notes[j].end;
                nt.pitchCenter = NoteSegmenter::robustCenter (frames, nt.firstFrame, nt.lastFrame);
                double lv = 0.0;
                for (int t = nt.firstFrame; t <= nt.lastFrame; ++t) lv += frames[(size_t) t].rms;
                nt.level = (float) (lv / (nt.lastFrame - nt.firstFrame + 1));
                // les notes longues collées de part et d'autre, à la même hauteur, font partie du même son
                if (! out.empty() && nt.firstFrame - out.back().lastFrame <= 2 && std::abs (out.back().pitchCenter - nt.pitchCenter) < 0.6f)
                {
                    out.back().lastFrame = nt.lastFrame; out.back().end = nt.end;
                }
                else out.push_back (nt);
                i = j + 1;
                if (i < notes.size() && notes[i].firstFrame - out.back().lastFrame <= 2 && std::abs (notes[i].pitchCenter - out.back().pitchCenter) < 0.6f)
                {
                    out.back().lastFrame = notes[i].lastFrame; out.back().end = notes[i].end; ++i;
                }
                continue;
            }
            // fragment qui oscille autour d'une note longue collée : il en fait partie
            // (la note longue doit elle-même montrer un vibrato large : sinon c'est un ornement)
            if (! out.empty() && notes[i].firstFrame - out.back().lastFrame <= 2
                && (double) (notes[i].end - notes[i].start) / sampleRate < 0.2
                && (double) (out.back().end - out.back().start) / sampleRate >= 0.25
                && innerSpread (out.back()) >= 0.9f
                && std::abs (notes[i].pitchCenter - out.back().pitchCenter) <= 1.3f)
            {
                out.back().lastFrame = notes[i].lastFrame; out.back().end = notes[i].end;
                ++i;
                if (i < notes.size() && notes[i].firstFrame - out.back().lastFrame <= 2 && std::abs (notes[i].pitchCenter - out.back().pitchCenter) < 0.6f)
                {
                    out.back().lastFrame = notes[i].lastFrame; out.back().end = notes[i].end; ++i;
                }
                continue;
            }
            out.push_back (notes[i]);
            ++i;
        }
        notes.swap (out);
    }

    for (size_t i = 1; i < notes.size(); ++i)
        notes[i].start = std::max (notes[i].start, notes[i - 1].end);
    return notes;
}

} // namespace solfa
