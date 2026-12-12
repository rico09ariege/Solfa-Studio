// Solfa Studio — cas difficiles pour le découpage des notes (voix de synthèse dont on connaît la vérité)
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include <algorithm>
#include "NoteModel.h"
#include <cmath>
#include <functional>
#include <random>
#include <string>
#include <vector>
namespace segcases {
struct PA { float midi; float amp; bool noise = false; };
inline std::vector<float> synthCurve (double total, double sr, const std::function<PA(double)>& fn, float noiseDb = -90.0f, unsigned seed = 1)
{
    std::vector<float> x ((size_t) (total * sr), 0.0f);
    std::mt19937 rng (seed); std::normal_distribution<float> g (0.0f, 1.0f);
    const float nz = std::pow (10.0f, noiseDb / 20.0f);
    double phase = 0.0; const double pi = 3.14159265358979323846;
    float ampS = 0.0f;
    for (size_t i = 0; i < x.size(); ++i)
    {
        const double t = (double) i / sr;
        const PA p = fn (t);
        ampS += (p.amp - ampS) * 0.004f; // lissage ~5 ms
        const double f = solfa::midiToHz (p.midi);
        phase += 2 * pi * f / sr;
        double v = 0.0;
        for (int h = 1; h <= 24; ++h)
            {
                const double fh = f * h; if (fh > sr * 0.45) break;
                const double gg = 1.0 / h * (1.0 + 2.5 * std::exp (-std::pow ((fh - 700) / 250, 2)) + 1.5 * std::exp (-std::pow ((fh - 1200) / 300, 2)));
                v += gg * std::sin (h * phase);
            }
        if (p.noise) v = 0.35 * v + 0.9 * g (rng); // voix très soufflée : la hauteur se perd
        x[i] = (float) (0.25 * ampS * v) + nz * g (rng);
    }
    return x;
}
struct Case { std::string name; double total; std::function<PA(double)> fn; std::vector<float> truth; float noiseDb = -90.0f; };
inline float vib (double t, double cents, double hz) { return (float) (cents / 100.0 * std::sin (2 * 3.14159265358979 * hz * t)); }
inline std::vector<Case> cases()
{
    std::vector<Case> c;
    // 1. vibrato large (±70 cents à 6 Hz) sur des notes longues
    c.push_back ({ "vibrato large", 3.2, [] (double t) -> PA {
        if (t < 0.1 || t > 3.0 || (t > 1.5 && t < 1.7)) return { 60, 0 };
        const float m = t < 1.5 ? 62.f : 65.f;
        return { m + vib (t, 70, 6.0), 1 }; }, { 62, 65 } });
    // 2. legato : Do Ré Mi enchaînés sans silence, glissé de 80 ms
    c.push_back ({ "legato glissé", 2.2, [] (double t) -> PA {
        if (t < 0.1 || t > 2.0) return { 60, 0 };
        const double seg[4] = { 0.1, 0.73, 1.37, 2.0 }; const float m[3] = { 60, 62, 64 };
        for (int k = 0; k < 3; ++k) if (t < seg[k + 1]) {
            const double into = t - seg[k];
            float p = m[k];
            if (k > 0 && into < 0.08) p = (float) (m[k - 1] + (m[k] - m[k - 1]) * into / 0.08);
            return { p + vib (t, 15, 5.5), 1 }; }
        return { 64, 1 }; }, { 60, 62, 64 } });
    // 3. même note répétée, ré-articulée par une baisse de niveau de 50 ms
    c.push_back ({ "note répétée", 2.0, [] (double t) -> PA {
        if (t < 0.1 || t > 1.9) return { 67, 0 };
        float a = 1.0f; if (t > 0.95 && t < 1.0) a = 0.15f;
        return { 67 + vib (t, 15, 5.5), a }; }, { 67, 67 } });
    // 4. attaque prise 2 demi-tons en dessous (glissé de 150 ms)
    c.push_back ({ "attaque glissée", 2.4, [] (double t) -> PA {
        if (t < 0.1 || t > 2.3 || (t > 1.1 && t < 1.3)) return { 69, 0 };
        const double s0 = t < 1.1 ? 0.1 : 1.3; const float m = t < 1.1 ? 69.f : 72.f;
        const double into = t - s0; float p = m;
        if (into < 0.15) p = (float) (m - 2.0 * (1.0 - into / 0.15));
        return { p + vib (t, 20, 5.5), 1 }; }, { 69, 72 } });
    // 5. souffle : la hauteur se perd 30 ms au milieu d'une note (bruit au même niveau)
    c.push_back ({ "souffle (hauteur perdue 30 ms)", 1.6, [] (double t) -> PA {
        if (t < 0.1 || t > 1.5) return { 64, 0 };
        if (t > 0.78 && t < 0.81) return { 64, 1.0f, true };
        return { 64 + vib (t, 15, 5.5), 1 }; }, std::vector<float>{ 64 }, -90.0f });
    // 6. chanteur un peu faux (-35 cents) et dérive
    c.push_back ({ "voix fausse", 1.6, [] (double t) -> PA {
        if (t < 0.1 || t > 1.5) return { 60, 0 };
        return { 59.65f + (float) (0.15 * (t - 0.8)) + vib (t, 20, 5.0), 1 }; }, std::vector<float>{ 59.65f } });
    // 7. vocalise rapide (notes de 110 ms)
    c.push_back ({ "vocalise rapide", 1.2, [] (double t) -> PA {
        if (t < 0.1 || t >= 1.09) return { 60, 0 };
        const float m[9] = { 60, 62, 64, 65, 67, 65, 64, 62, 60 };
        int k = std::min (8, (int) ((t - 0.1) / 0.11));
        return { m[k], 1 }; }, { 60, 62, 64, 65, 67, 65, 64, 62, 60 } });
    // 8. bruit de fond à -30 dB sur 3 notes
    c.push_back ({ "bruit de fond", 2.0, [] (double t) -> PA {
        if (t < 0.1 || t > 1.9 || (t > 0.68 && t < 0.72) || (t > 1.28 && t < 1.32)) return { 60, 0 };
        const float m = t < 0.7 ? 57.f : (t < 1.3 ? 60.f : 55.f);
        return { m + vib (t, 18, 5.5), 1 }; }, { 57, 60, 55 }, -30.0f });
    // 9. mordant : la broderie courte doit rester une note
    c.push_back ({ "mordant", 1.6, [] (double t) -> PA {
        if (t < 0.1 || t > 1.5) return { 60, 0 };
        const float p = (t > 0.75 && t < 0.84) ? 62.f : 60.f;
        return { p + vib (t, 15, 5.5), 1 }; }, { 60, 62, 60 } });
    // 10. trille : huit notes alternées de 90 ms
    c.push_back ({ "trille", 1.0, [] (double t) -> PA {
        if (t < 0.1 || t >= 0.1 + 8 * 0.09) return { 60, 0 };
        const int k = (int) ((t - 0.1) / 0.09);
        return { k % 2 ? 62.f : 60.f, 1 }; }, { 60, 62, 60, 62, 60, 62, 60, 62 } });
    // 11. vibrato d'opéra (±1 demi-ton à 6 Hz)
    c.push_back ({ "vibrato d'opéra", 2.2, [] (double t) -> PA {
        if (t < 0.1 || t > 2.0) return { 60, 0 };
        return { 62 + vib (t, 100, 6.0), 1 }; }, { 62 } });
    // 12. chute en fin de note
    c.push_back ({ "chute de fin", 1.4, [] (double t) -> PA {
        if (t < 0.1 || t > 1.3) return { 60, 0 };
        float p = 67; if (t > 1.15) p = (float) (67 - 3 * (t - 1.15) / 0.15);
        return { p + vib (t, 20, 5.5), 1 }; }, { 67 } });
    return c;
}
}
