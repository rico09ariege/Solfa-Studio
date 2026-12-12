// SPDX-License-Identifier: AGPL-3.0-or-later
#include "Choir.h"

#include <algorithm>
#include <cmath>

namespace solfa
{

// Gamme à 7 notes utilisée pour compter les degrés.
// En mineur : naturelle, sauf si la mélodie chante la sensible (mineur harmonique).
static void scale7 (const Key& key, int leadPc, int out[7])
{
    static const int major[7] = { 0, 2, 4, 5, 7, 9, 11 };
    static const int natMinor[7] = { 0, 2, 3, 5, 7, 8, 10 };
    const bool harmonic = key.minor && ((leadPc - key.tonic) % 12 + 12) % 12 == 11;
    for (int i = 0; i < 7; ++i)
    {
        int d = key.minor ? natMinor[i] : major[i];
        if (harmonic && i == 6) d = 11;
        out[i] = (key.tonic + d) % 12;
    }
}

int transposeInScale (int midi, const Key& key, int degrees)
{
    if (key.isChromatic())
    {
        static const int up[8] = { 0, 2, 4, 5, 7, 9, 11, 12 }; // degrés → demi-tons (majeur)
        const int a = std::abs (degrees);
        const int semis = (a / 7) * 12 + up[a % 7];
        return midi + (degrees >= 0 ? semis : -semis);
    }
    const int leadPc = ((midi % 12) + 12) % 12;
    int pcs[7];
    scale7 (key, leadPc, pcs);
    auto inS = [&] (int m) { const int pc = ((m % 12) + 12) % 12; for (int p : pcs) if (p == pc) return true; return false; };

    int cur = midi;
    if (! inS (cur)) cur = nearestInScale ((float) midi, key);
    const int step = degrees >= 0 ? 1 : -1;
    for (int k = 0; k < std::abs (degrees); ++k)
    {
        do cur += step; while (! inS (cur));
    }
    return cur;
}

static float noteJitter (int index, int voice)
{
    // pseudo-aléatoire reproductible : même résultat à chaque rendu
    uint32_t h = (uint32_t) index * 2654435761u ^ (uint32_t) (voice + 1) * 40503u;
    h ^= h >> 13; h *= 0x5bd1e995u; h ^= h >> 15;
    return (float) (h & 0xffff) / 32767.5f - 1.0f; // -1 … 1
}

void renderChoir (const AudioData& src, const std::vector<Note>& notes,
                  const std::vector<PitchFrame>& frames, const Key& key,
                  const std::vector<ChoirVoice>& voices, AudioData& out,
                  const std::function<bool()>& shouldStop)
{
    const int64_t len = src.length();
    const double sr = src.sampleRate;
    out.sampleRate = sr;
    out.channels.assign (voices.size(), std::vector<float> ((size_t) len, 0.0f));
    if (len == 0 || notes.empty() || voices.empty())
        return;

    // Masque : 1 pendant les notes, fondus de 15 ms, 0 ailleurs (pas de respirations doublées)
    std::vector<float> mask ((size_t) len, 0.0f);
    const auto fade = (int64_t) (0.015 * sr);
    for (const auto& n : notes)
        for (int64_t t = std::max<int64_t> (0, n.start); t < std::min (len, n.end); ++t)
        {
            const float g = (float) std::min ({ (int64_t) fade, t - n.start, n.end - 1 - t }) / (float) fade;
            mask[(size_t) t] = std::max (mask[(size_t) t], std::clamp (g, 0.0f, 1.0f));
        }

    for (int v = 0; v < (int) voices.size(); ++v)
    {
        if (shouldStop && shouldStop()) return;
        const auto& voice = voices[(size_t) v];
        std::vector<Note> harm = notes;
        for (int i = 0; i < (int) harm.size(); ++i)
        {
            auto& n = harm[(size_t) i];
            const int lead = (int) std::lround (n.editedPitch());
            const int target = (size_t) i < voice.targets.size() ? voice.targets[(size_t) i]
                                                                 : transposeInScale (lead, key, voice.degrees);
            n.shift = (float) target - n.pitchCenter + voice.detuneCents * 0.01f * noteJitter (i, v);
        }
        AudioData tmp;
        Renderer::renderAll (src, harm, tmp, &frames, voice.formantSemis);

        const auto delay = (int64_t) (voice.delayMs * 0.001 * sr);
        const int C = tmp.numChannels();
        for (int64_t t = 0; t + delay < len; ++t)
        {
            const float m = mask[(size_t) t];
            if (m <= 0.0f) continue;
            float s = 0.0f;
            for (int c = 0; c < C; ++c) s += tmp.channels[(size_t) c][(size_t) t];
            s = s / (float) C * m;
            out.channels[(size_t) v][(size_t) (t + delay)] += s * voice.gain;
        }
    }
}

void mixChoir (const AudioData& in, const std::vector<float>& gains, const std::vector<float>& pans, AudioData& out)
{
    const int64_t len = in.length();
    out.sampleRate = in.sampleRate;
    out.channels.assign (2, std::vector<float> ((size_t) len, 0.0f));
    for (int v = 0; v < in.numChannels(); ++v)
    {
        const float g = v < (int) gains.size() ? gains[(size_t) v] : 1.0f;
        const float p = v < (int) pans.size() ? std::clamp (pans[(size_t) v], -1.0f, 1.0f) : 0.0f;
        const float gl = g * std::sqrt (0.5f * (1.0f - p)), gr = g * std::sqrt (0.5f * (1.0f + p));
        const auto& src = in.channels[(size_t) v];
        for (int64_t t = 0; t < len; ++t)
        {
            out.channels[0][(size_t) t] += src[(size_t) t] * gl;
            out.channels[1][(size_t) t] += src[(size_t) t] * gr;
        }
    }
}

} // namespace solfa
