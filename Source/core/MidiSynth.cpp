// Solfa Studio — petit synthé d'écoute pour le mode Audio → MIDI
// SPDX-License-Identifier: AGPL-3.0-or-later
#include "MidiSynth.h"

#include <algorithm>
#include <cmath>

namespace solfa
{

namespace
{
constexpr double kPi = 3.14159265358979323846;

struct Partial { double ratio; double amp; double decay; }; // decay : temps (s) pour perdre ~63 %

// Timbre de chaque instrument : partiels (rapport de fréquence, amplitude, déclin)
void partialsFor (Instrument ins, double f0, double sr, std::vector<Partial>& p)
{
    p.clear();
    const double nyq = 0.45 * sr;
    switch (ins)
    {
        case Instrument::piano:
        {
            // cordes légèrement inharmoniques ; les aigus s'éteignent plus vite
            const double B = 0.00035;
            const double base = std::clamp (3.2 * std::pow (261.6 / f0, 0.55), 0.6, 6.0);
            for (int h = 1; h <= 14; ++h)
            {
                const double r = h * std::sqrt (1.0 + B * h * h);
                if (f0 * r > nyq) break;
                p.push_back ({ r, 1.0 / std::pow ((double) h, 1.15) * (h == 1 ? 1.0 : 0.8), base / (1.0 + 0.45 * (h - 1)) });
            }
            break;
        }
        case Instrument::bass:
        {
            for (int h = 1; h <= 9; ++h)
            {
                if (f0 * h > nyq) break;
                p.push_back ({ (double) h, 1.0 / std::pow ((double) h, 1.7), 2.4 / (1.0 + 0.6 * (h - 1)) });
            }
            break;
        }
        case Instrument::violin:
        {
            // dent de scie filtrée par deux « résonances de caisse » (~500 Hz et ~2,6 kHz)
            for (int h = 1; h <= 40; ++h)
            {
                const double f = f0 * h;
                if (f > nyq) break;
                const double body = 0.35 + std::exp (-std::pow (std::log (f / 500.0) / 0.45, 2.0))
                                         + 0.7 * std::exp (-std::pow (std::log (f / 2600.0) / 0.35, 2.0));
                p.push_back ({ (double) h, body / h, 0.0 });
            }
            break;
        }
        case Instrument::synth:
        {
            // carré doux (harmoniques impaires) + un peu de paires
            for (int h = 1; h <= 25; ++h)
            {
                if (f0 * h > nyq) break;
                const double a = (h % 2 == 1 ? 1.0 : 0.18) / std::pow ((double) h, 1.1);
                p.push_back ({ (double) h, a, 0.0 });
            }
            break;
        }
    }
    // amplitude totale ramenée à ~1 (le volume ne dépend pas du nombre de partiels)
    double sum = 0.0;
    for (auto& x : p) sum += x.amp;
    if (sum > 0.0) for (auto& x : p) x.amp /= sum;
}

double gainFor (Instrument ins)
{
    switch (ins)
    {
        case Instrument::piano:  return 0.55;
        case Instrument::bass:   return 0.65;
        case Instrument::violin: return 0.85;
        case Instrument::synth:  return 0.95;
    }
    return 0.4;
}
} // namespace

int instrumentTranspose (Instrument instrument) { return instrument == Instrument::bass ? -12 : 0; }

void renderMidiPreview (const std::vector<SynthNote>& notes, double sr, int64_t length,
                        Instrument ins, bool shortNotes, std::vector<float>& out,
                        bool (*cancel) (void*), void* ctx)
{
    out.assign ((size_t) std::max<int64_t> (0, length), 0.0f);
    if (length <= 0 || ! (sr > 1000.0) || ! std::isfinite (sr)) return;

    std::vector<Partial> parts;
    const double release = ins == Instrument::violin ? 0.16 : (ins == Instrument::piano ? 0.09 : 0.07);
    const double attack  = ins == Instrument::violin ? (shortNotes ? 0.03 : 0.09) : (ins == Instrument::synth ? 0.012 : 0.004);
    int count = 0;
    for (const auto& n : notes)
    {
        if ((++count & 15) == 0 && cancel != nullptr && cancel (ctx)) return;
        if (! std::isfinite (n.start) || ! std::isfinite (n.end) || n.end <= n.start || n.start < 0.0) continue;
        const int pitch = std::clamp (n.pitch + instrumentTranspose (ins), 12, 120);
        const double f0 = 440.0 * std::pow (2.0, (pitch - 69) / 12.0);
        double dur = n.end - n.start;
        dur = shortNotes ? std::min (dur, 0.15) : std::max (dur, 0.08);
        const double vel = std::clamp (n.velocity, 1, 127) / 127.0;
        const double amp = gainFor (ins) * (0.35 + 0.65 * vel);

        const int64_t s0 = (int64_t) std::llround (n.start * sr);
        const int64_t sEnd = std::min<int64_t> (length, s0 + (int64_t) std::llround ((dur + release) * sr));
        if (s0 >= length || sEnd <= s0) continue;
        const int64_t sOff = s0 + (int64_t) std::llround (dur * sr); // relâchement de la touche

        partialsFor (ins, f0, sr, parts);
        for (const auto& pt : parts)
        {
            // oscillateur par rotation de phaseur (pas de sin() par échantillon)
            const double w = 2.0 * kPi * f0 * pt.ratio / sr;
            const double vibDepth = ins == Instrument::violin ? 0.0045 : 0.0; // ~ ±8 cents
            double c = std::cos (w), s = std::sin (w);
            double re = 1.0, im = 0.0;          // départ en sinus (phase 0)
            const double decayK = pt.decay > 0.0 ? std::exp (-1.0 / (pt.decay * sr)) : 1.0;
            double dec = 1.0;
            for (int64_t i = s0; i < sEnd; ++i)
            {
                const double t = (double) (i - s0) / sr;
                double env = t < attack ? t / attack : 1.0;
                if (i >= sOff) env *= std::exp (-(double) (i - sOff) / (release * sr / 5.0)); // amorti en ~release
                if (vibDepth > 0.0 && t > 0.25 && ((i - s0) & 31) == 0) // vibrato recalculé tous les 32 échantillons
                {
                    // vibrato du violon : arrive doucement après le début de la note
                    const double depth = vibDepth * std::min (1.0, (t - 0.25) / 0.35);
                    const double wv = w * (1.0 + depth * std::sin (2.0 * kPi * 5.5 * t));
                    c = std::cos (wv);
                    s = std::sin (wv);
                }
                out[(size_t) i] += (float) (amp * pt.amp * env * dec * im);
                const double nr = re * c - im * s, ni = re * s + im * c;
                re = nr; im = ni;
                dec *= decayK;
                if (((i - s0) & 1023) == 1023)
                {
                    const double mag = std::sqrt (re * re + im * im); // évite la dérive numérique
                    re /= mag; im /= mag;
                }
            }
        }
    }
    // pas de saturation brutale si beaucoup de notes se superposent
    for (auto& v : out)
    {
        const float a = std::abs (v);
        if (a > 0.8f) v = std::copysign (0.8f + 0.2f * std::tanh ((a - 0.8f) / 0.2f), v); // genou doux, continu, plafond 1
    }
}

} // namespace solfa
