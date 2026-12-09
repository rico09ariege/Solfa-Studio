// Solfa Studio — détection de hauteur monophonique (algorithme YIN)
// Référence : A. de Cheveigné & H. Kawahara, « YIN, a fundamental frequency
// estimator for speech and music », JASA 111(4), 2002.
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "NoteModel.h"
#include <complex>
#include <functional>
#include <vector>

namespace solfa
{

struct AnalyzerSettings
{
    float minHz = 60.0f;          // note la plus grave recherchée
    float maxHz = 1400.0f;        // note la plus aiguë recherchée
    int hopSamples = 256;         // pas d'analyse (≈ 5,3 ms à 48 kHz)
    float yinThreshold = 0.15f;   // seuil de la fonction normalisée
    float minConfidence = 0.70f;  // en dessous : trame non voisée
    float silenceDb = -50.0f;     // en dessous (relatif au pic) : silence
};

class PitchAnalyzer
{
public:
    /** Analyse un signal mono complet. Renvoie une trame par pas d'analyse. */
    static std::vector<PitchFrame> analyze (const float* mono, int64_t numSamples,
                                            double sampleRate,
                                            const AnalyzerSettings& settings = {},
                                            const std::function<bool (float)>& progress = {});
};

/** Petite FFT radix 2 en place (taille puissance de 2). */
void fftInPlace (std::vector<std::complex<double>>& data, bool inverse);

} // namespace solfa
