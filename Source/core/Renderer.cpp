// SPDX-License-Identifier: AGPL-3.0-or-later
#include "Renderer.h"

#include <signalsmith-stretch/signalsmith-stretch.h>

#include <algorithm>
#include <cmath>
#include <climits>

namespace solfa
{

static constexpr double kPadSeconds = 0.15;   // marge autour d'une zone
static constexpr double kMergeSeconds = 0.25; // zones plus proches : fusionnées
static constexpr double kFadeSeconds = 0.03;  // fondu d'entrée/sortie
static constexpr double kRampSeconds = 0.012; // transition entre deux notes

std::vector<RenderRegion> Renderer::findRegions (const std::vector<Note>& notes,
                                                 double sr, int64_t total)
{
    std::vector<RenderRegion> out;
    const auto pad = (int64_t) (kPadSeconds * sr);
    const auto merge = (int64_t) (kMergeSeconds * sr);

    for (int i = 0; i < (int) notes.size(); ++i)
    {
        const auto& n = notes[(size_t) i];
        if (! n.isEdited())
            continue;
        RenderRegion r { std::max<int64_t> (0, n.start - pad), std::min (total, n.end + pad), i, i };
        if (! out.empty() && r.start <= out.back().end + merge)
        {
            out.back().end = std::max (out.back().end, r.end);
            out.back().lastNote = i;
        }
        else
        {
            out.push_back (r);
        }
    }

    // Inclure les notes non modifiées situées dans une zone (elles restent à 0)
    for (auto& r : out)
    {
        while (r.firstNote > 0 && notes[(size_t) r.firstNote - 1].end > r.start)
            --r.firstNote;
        while (r.lastNote + 1 < (int) notes.size() && notes[(size_t) r.lastNote + 1].start < r.end)
            ++r.lastNote;
    }
    return out;
}

float Renderer::slowPitchAt (const Note& n, const std::vector<PitchFrame>& frames, int64_t t, double sr)
{
    const auto win = (int64_t) (0.075 * sr);
    double sum = 0.0;
    int count = 0;
    for (int f = n.firstFrame; f <= n.lastFrame && f < (int) frames.size(); ++f)
    {
        const auto& fr = frames[(size_t) f];
        if (! fr.voiced || fr.sample < t - win) continue;
        if (fr.sample > t + win) break;
        sum += fr.midi;
        ++count;
    }
    return count > 0 ? (float) (sum / count) : n.pitchCenter;
}

float Renderer::rawPitchAt (const Note& n, const std::vector<PitchFrame>& frames, int64_t t)
{
    float best = n.pitchCenter;
    int64_t bestD = INT64_MAX;
    for (int f = n.firstFrame; f <= n.lastFrame && f < (int) frames.size(); ++f)
    {
        const auto& fr = frames[(size_t) f];
        if (! fr.voiced) continue;
        const int64_t d = fr.sample > t ? fr.sample - t : t - fr.sample;
        if (d < bestD) { bestD = d; best = fr.midi; }
        else if (fr.sample > t) break;
    }
    return best;
}

float Renderer::expressionOffset (const std::vector<Note>& notes, int i,
                                  const std::vector<PitchFrame>& frames, int64_t t, double sr)
{
    const auto& n = notes[(size_t) i];
    const bool vib = std::abs (n.vibrato - 1.0f) > 1.0e-3f;
    const bool tr = std::abs (n.transition - 0.5f) > 1.0e-3f;
    if (n.driftFlatten <= 0.0f && ! vib && ! tr)
        return 0.0f;

    const float slow = slowPitchAt (n, frames, t, sr);
    float off = 0.0f;

    // Lissage de la dérive lente
    if (n.driftFlatten > 0.0f)
        off -= n.driftFlatten * (slow - n.pitchCenter);

    // Vibrato : la partie rapide (mesurée - lente) est réduite ou amplifiée
    if (vib)
        off += (n.vibrato - 1.0f) * (rawPitchAt (n, frames, t) - slow);

    if (tr)
    {
        const double since = (double) (t - n.start) / sr; // secondes depuis le début de la note
        if (n.transition < 0.5f)
        {
            // Attaque plus franche : on efface l'écart d'attaque (le « glissé » naturel) sur 120 ms
            const double w = 0.12;
            if (since < w)
            {
                const float k = (0.5f - n.transition) * 2.0f;
                const float fade = (float) (1.0 - since / w);
                off -= k * fade * (slow - n.pitchCenter + (rawPitchAt (n, frames, t) - slow));
            }
        }
        else if (i > 0)
        {
            // Glissé : la note part de la hauteur de la précédente (si elles sont proches)
            const auto& p = notes[(size_t) i - 1];
            const double gap = (double) (n.start - p.end) / sr;
            const double g = (n.transition - 0.5f) * 2.0 * 0.18; // jusqu'à 180 ms de glissé
            if (gap < 0.2 && since < g && g > 0.0)
            {
                const double x = since / g;
                const float s = (float) (x * x * (3.0 - 2.0 * x)); // courbe douce
                off += (1.0f - s) * (p.editedPitch() - n.editedPitch());
            }
        }
    }
    return off;
}

float Renderer::shiftAt (const std::vector<Note>& notes, const RenderRegion& r,
                         int64_t t, double sr, const std::vector<PitchFrame>* frames)
{
    // Décalage d'une note à l'instant t, expression comprise
    int currentIndex = -1;
    auto noteShift = [&] (const Note& n, double at) -> float
    {
        float s = n.shift;
        if (frames != nullptr && currentIndex >= 0)
            s += expressionOffset (notes, currentIndex, *frames, (int64_t) at, sr);
        return s;
    };

    // Points de contrôle : 0 aux bords de la zone, palier sur chaque note
    struct P { double t; float v; };
    P prev { (double) r.start, 0.0f };
    const double ramp = kRampSeconds * sr;

    for (int i = r.firstNote; i <= r.lastNote; ++i)
    {
        const auto& n = notes[(size_t) i];
        currentIndex = i;
        const double len = (double) (n.end - n.start);
        const double rr = std::min (ramp, len * 0.25);
        const P a { (double) n.start + rr, noteShift (n, (double) n.start + rr) };
        const P b { (double) n.end - rr, noteShift (n, (double) n.end - rr) };

        if ((double) t < a.t)
        {
            const double span = a.t - prev.t;
            const double k = span > 0.0 ? ((double) t - prev.t) / span : 1.0;
            return (float) (prev.v + (a.v - prev.v) * std::clamp (k, 0.0, 1.0));
        }
        if ((double) t <= b.t)
            return noteShift (n, (double) t);
        prev = b;
    }

    const double span = (double) r.end - prev.t;
    const double k = span > 0.0 ? ((double) t - prev.t) / span : 1.0;
    return (float) (prev.v * (1.0 - std::clamp (k, 0.0, 1.0)));
}

void Renderer::renderRegion (const AudioData& src, const std::vector<Note>& notes,
                             const RenderRegion& r, AudioData& dst, const std::vector<PitchFrame>* frames,
                             float formantSemitones)
{
    const int C = src.numChannels();
    const int64_t total = src.length();
    if (C == 0 || r.end <= r.start || dst.numChannels() != C || dst.length() != total)
        return;

    const double sr = src.sampleRate;
    const int64_t S = r.end - r.start;

    // Fréquence de référence pour la conservation des formants
    std::vector<float> f0s;
    for (int i = r.firstNote; i <= r.lastNote; ++i)
        f0s.push_back (midiToHz (notes[(size_t) i].pitchCenter));
    std::sort (f0s.begin(), f0s.end());
    const float baseHz = f0s.empty() ? 200.0f : f0s[f0s.size() / 2];

    signalsmith::stretch::SignalsmithStretch<float> st;
    st.presetDefault (C, (float) sr);
    st.setFormantSemitones (formantSemitones, true);
    st.setFormantBase (baseHz / (float) sr);

    const int Lin = st.inputLatency();
    const int Lout = st.outputLatency();
    constexpr int B = 128;

    auto read = [&] (int c, int64_t idx) -> float
    {
        const int64_t a = r.start + idx;
        return (a >= 0 && a < total) ? src.channels[(size_t) c][(size_t) a] : 0.0f;
    };

    std::vector<std::vector<float>> inBuf ((size_t) C, std::vector<float> ((size_t) std::max (B, Lin)));
    std::vector<std::vector<float>> outBuf ((size_t) C, std::vector<float> ((size_t) std::max (B, Lout)));
    std::vector<float*> inPtr ((size_t) C), outPtr ((size_t) C);
    for (int c = 0; c < C; ++c)
    {
        inPtr[(size_t) c] = inBuf[(size_t) c].data();
        outPtr[(size_t) c] = outBuf[(size_t) c].data();
    }

    std::vector<std::vector<float>> proc ((size_t) C);
    for (auto& p : proc)
        p.reserve ((size_t) (S + Lout + B));

    // Amorçage : le temps de traitement démarre au début de la zone
    for (int c = 0; c < C; ++c)
        for (int i = 0; i < Lin; ++i)
            inBuf[(size_t) c][(size_t) i] = read (c, i);
    st.seek (inPtr.data(), Lin, 1.0);

    int64_t pos = Lin;
    for (int64_t t = 0; t < S; t += B)
    {
        const int n = (int) std::min<int64_t> (B, S - t);
        st.setTransposeSemitones (shiftAt (notes, r, r.start + t + n / 2, sr, frames));
        for (int c = 0; c < C; ++c)
            for (int i = 0; i < n; ++i)
                inBuf[(size_t) c][(size_t) i] = read (c, pos + i);
        st.process (inPtr.data(), n, outPtr.data(), n);
        for (int c = 0; c < C; ++c)
            proc[(size_t) c].insert (proc[(size_t) c].end(), outBuf[(size_t) c].begin(), outBuf[(size_t) c].begin() + n);
        pos += n;
    }

    // Vidage de la fin
    for (int c = 0; c < C; ++c)
        for (int i = 0; i < Lin; ++i)
            inBuf[(size_t) c][(size_t) i] = read (c, pos + i);
    st.setTransposeSemitones (0.0f);
    st.process (inPtr.data(), Lin, outPtr.data(), Lin);
    for (int c = 0; c < C; ++c)
        proc[(size_t) c].insert (proc[(size_t) c].end(), outBuf[(size_t) c].begin(), outBuf[(size_t) c].begin() + Lin);
    st.flush (outPtr.data(), Lout);
    for (int c = 0; c < C; ++c)
        proc[(size_t) c].insert (proc[(size_t) c].end(), outBuf[(size_t) c].begin(), outBuf[(size_t) c].begin() + Lout);

    // Le résultat est en retard de Lout échantillons : on recale et on fond-enchaîne
    const auto fade = std::max<int64_t> (1, std::min<int64_t> ((int64_t) (kFadeSeconds * sr), S / 4));
    for (int c = 0; c < C; ++c)
    {
        auto& d = dst.channels[(size_t) c];
        const auto& o = src.channels[(size_t) c];
        const auto& p = proc[(size_t) c];
        for (int64_t t = 0; t < S; ++t)
        {
            const size_t k = (size_t) (t + Lout);
            if (k >= p.size())
                break;
            float g = 1.0f;
            if (t < fade)
                g = (float) t / (float) fade;
            else if (t >= S - fade)
                g = (float) (S - 1 - t) / (float) fade;
            const size_t a = (size_t) (r.start + t);
            d[a] = o[a] * (1.0f - g) + p[k] * g;
        }
    }
}

void Renderer::renderAll (const AudioData& src, const std::vector<Note>& notes, AudioData& dst,
                          const std::vector<PitchFrame>* frames, float formantSemitones)
{
    dst = src;
    for (const auto& r : findRegions (notes, src.sampleRate, src.length()))
        renderRegion (src, notes, r, dst, frames, formantSemitones);
}

} // namespace solfa
