// Solfa Studio — modèle de données des notes (sans dépendance à JUCE)
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <cmath>
#include <cstdint>
#include <vector>

namespace solfa
{

/** Une trame d'analyse : hauteur détectée à un instant donné. */
struct PitchFrame
{
    int64_t sample = 0;      // position du centre de la trame (échantillons)
    float f0 = 0.0f;         // fréquence fondamentale en Hz (0 = non voisé)
    float confidence = 0.0f; // 0..1
    float rms = 0.0f;        // niveau RMS linéaire
    float midi = 0.0f;       // hauteur en demi-tons MIDI (0 si non voisé)
    bool voiced = false;
    float candidate = 0.0f;  // hauteur la plus probable même si la trame est jugée non voisée (0 = aucune)
};

/** Une note détectée (un « blob »), avec ses modifications utilisateur. */
struct Note
{
    int64_t start = 0;        // échantillon de début
    int64_t end = 0;          // échantillon de fin (exclu)
    int firstFrame = 0;       // index de la première trame d'analyse
    int lastFrame = 0;        // index de la dernière trame (inclus)
    float pitchCenter = 0.0f; // hauteur perçue (MIDI, décimale) avant édition
    float level = 0.0f;       // niveau moyen (0..1)

    // Édition
    float shift = 0.0f;       // décalage appliqué, en demi-tons (décimal)
    float driftFlatten = 0.0f; // 0 = dérive naturelle gardée … 1 = hauteur lissée sur le centre
    float vibrato = 1.0f;      // 0 = vibrato effacé, 1 = d'origine, 2 = accentué
    float transition = 0.5f;   // 0 = attaque franche, 0,5 = naturelle, 1 = glissé depuis la note précédente

    float editedPitch() const noexcept { return pitchCenter + shift; }
    int nearestSemitone() const noexcept { return (int) std::lround (pitchCenter); }
    /** Écart à la note juste la plus proche, en cents (avant édition). */
    float deviationCents() const noexcept { return (pitchCenter - (float) nearestSemitone()) * 100.0f; }
    bool isEdited() const noexcept { return std::abs (shift) > 1.0e-4f || driftFlatten > 1.0e-3f
                                          || std::abs (vibrato - 1.0f) > 1.0e-3f || std::abs (transition - 0.5f) > 1.0e-3f; }
};

inline float hzToMidi (float hz) noexcept { return 69.0f + 12.0f * std::log2 (hz / 440.0f); }
inline float midiToHz (float m) noexcept { return 440.0f * std::pow (2.0f, (m - 69.0f) / 12.0f); }

} // namespace solfa
