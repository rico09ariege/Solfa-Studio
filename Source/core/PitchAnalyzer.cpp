// SPDX-License-Identifier: AGPL-3.0-or-later
#include "PitchAnalyzer.h"

#include <algorithm>
#include <cmath>

namespace solfa
{

void fftInPlace (std::vector<std::complex<double>>& a, bool inverse)
{
    const size_t n = a.size();
    if (n < 2 || (n & (n - 1)) != 0)
        return; // taille invalide : on ne touche à rien

    for (size_t i = 1, j = 0; i < n; ++i)
    {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1)
            j ^= bit;
        j ^= bit;
        if (i < j)
            std::swap (a[i], a[j]);
    }

    const double pi = 3.14159265358979323846;
    for (size_t len = 2; len <= n; len <<= 1)
    {
        const double ang = 2.0 * pi / (double) len * (inverse ? 1.0 : -1.0);
        const std::complex<double> wl (std::cos (ang), std::sin (ang));
        for (size_t i = 0; i < n; i += len)
        {
            std::complex<double> w (1.0, 0.0);
            for (size_t k = 0; k < len / 2; ++k)
            {
                auto u = a[i + k];
                auto v = a[i + k + len / 2] * w;
                a[i + k] = u + v;
                a[i + k + len / 2] = u - v;
                w *= wl;
            }
        }
    }

    if (inverse)
        for (auto& x : a)
            x /= (double) n;
}

static size_t nextPow2 (size_t v)
{
    size_t p = 1;
    while (p < v)
        p <<= 1;
    return p;
}

std::vector<PitchFrame> PitchAnalyzer::analyze (const float* x, int64_t numSamples,
                                                double sampleRate,
                                                const AnalyzerSettings& s,
                                                const std::function<bool (float)>& progress)
{
    std::vector<PitchFrame> frames;
    if (x == nullptr || numSamples <= 0 || sampleRate < 8000.0 || sampleRate > 384000.0)
        return frames;

    const int tauMin = std::max (2, (int) std::floor (sampleRate / s.maxHz));
    const int tauMax = std::max (tauMin + 2, (int) std::ceil (sampleRate / s.minHz));
    const int W = tauMax;                // fenêtre d'intégration ≈ une période de la note la plus grave
    const int span = W + tauMax + 1;     // échantillons nécessaires par trame
    const int hop = std::max (32, s.hopSamples);
    const size_t N = nextPow2 ((size_t) (span + W));

    // Pic global pour le seuil de silence
    float peak = 0.0f;
    for (int64_t i = 0; i < numSamples; ++i)
        peak = std::max (peak, std::abs (x[i]));
    const float silenceLin = peak * std::pow (10.0f, s.silenceDb / 20.0f);

    std::vector<double> seg ((size_t) span), cum ((size_t) span + 1), d ((size_t) tauMax + 1), cm ((size_t) tauMax + 1);
    std::vector<std::complex<double>> A (N), B (N);

    int counter = 0;
    for (int64_t centre = 0; centre < numSamples; centre += hop)
    {
        // Progression + possibilité d'annuler (toutes les 200 trames)
        if (progress && ++counter % 200 == 0 && ! progress ((float) centre / (float) numSamples))
            return {};

        PitchFrame fr;
        fr.sample = centre;

        const int64_t first = centre - span / 2;
        double energy = 0.0;
        for (int i = 0; i < span; ++i)
        {
            const int64_t idx = first + i;
            const double v = (idx >= 0 && idx < numSamples) ? (double) x[idx] : 0.0;
            seg[(size_t) i] = v;
            cum[(size_t) i + 1] = cum[(size_t) i] + v * v;
        }
        for (int i = (span - W) / 2; i < (span + W) / 2; ++i)
            energy += seg[(size_t) i] * seg[(size_t) i];
        fr.rms = (float) std::sqrt (energy / (double) W);

        if (fr.rms < silenceLin || fr.rms < 1.0e-6f)
        {
            frames.push_back (fr);
            continue;
        }

        // Corrélation croisée r(tau) = sum_{j<W} seg[j] * seg[j+tau] via FFT
        std::fill (A.begin(), A.end(), std::complex<double> (0.0, 0.0));
        std::fill (B.begin(), B.end(), std::complex<double> (0.0, 0.0));
        for (int j = 0; j < W; ++j)
            A[(size_t) j] = seg[(size_t) j];
        for (int j = 0; j < span; ++j)
            B[(size_t) j] = seg[(size_t) j];
        fftInPlace (A, false);
        fftInPlace (B, false);
        for (size_t k = 0; k < N; ++k)
            A[k] = std::conj (A[k]) * B[k];
        fftInPlace (A, true);

        // Fonction de différence YIN : d(tau) = E(0..W) + E(tau..tau+W) - 2 r(tau)
        const double e0 = cum[(size_t) W] - cum[0];
        d[0] = 0.0;
        for (int tau = 1; tau <= tauMax; ++tau)
        {
            const double et = cum[(size_t) (tau + W)] - cum[(size_t) tau];
            d[(size_t) tau] = std::max (0.0, e0 + et - 2.0 * A[(size_t) tau].real());
        }

        // Différence moyenne normalisée cumulative
        cm[0] = 1.0;
        double running = 0.0;
        for (int tau = 1; tau <= tauMax; ++tau)
        {
            running += d[(size_t) tau];
            cm[(size_t) tau] = running > 0.0 ? d[(size_t) tau] * (double) tau / running : 1.0;
        }

        // Premier minimum sous le seuil (sinon minimum global)
        int best = -1;
        for (int tau = tauMin; tau < tauMax; ++tau)
        {
            if (cm[(size_t) tau] < s.yinThreshold)
            {
                while (tau + 1 < tauMax && cm[(size_t) tau + 1] < cm[(size_t) tau])
                    ++tau;
                best = tau;
                break;
            }
        }
        if (best < 0)
        {
            best = tauMin;
            for (int tau = tauMin; tau < tauMax; ++tau)
                if (cm[(size_t) tau] < cm[(size_t) best])
                    best = tau;
        }

        // Interpolation parabolique
        double tauF = (double) best;
        if (best > 1 && best < tauMax)
        {
            const double a = d[(size_t) best - 1], b = d[(size_t) best], c = d[(size_t) best + 1];
            const double den = a - 2.0 * b + c;
            if (std::abs (den) > 1.0e-12)
                tauF = (double) best + 0.5 * (a - c) / den;
        }

        fr.confidence = (float) std::clamp (1.0 - cm[(size_t) best], 0.0, 1.0);
        if (tauF > 0.0)
        {
            const double fc = sampleRate / tauF;
            if (fc >= s.minHz * 0.95 && fc <= s.maxHz * 1.05)
                fr.candidate = hzToMidi ((float) fc); // indice « faible » pour le suivi des notes
        }
        if (fr.confidence >= s.minConfidence && tauF > 0.0)
        {
            fr.f0 = (float) (sampleRate / tauF);
            if (fr.f0 >= s.minHz * 0.95f && fr.f0 <= s.maxHz * 1.05f)
            {
                fr.voiced = true;
                fr.midi = hzToMidi (fr.f0);
            }
            else
            {
                fr.f0 = 0.0f;
            }
        }
        frames.push_back (fr);
    }
    return frames;
}

} // namespace solfa
