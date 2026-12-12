// Solfa Studio — rendu de la correction note par note
// Le changement de hauteur utilise Signalsmith Stretch (licence MIT),
// avec conservation des formants pour garder le timbre de la voix.
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "NoteModel.h"
#include <cstdint>
#include <functional>
#include <vector>

namespace solfa
{

/** Audio multicanal non entrelacé. */
struct AudioData
{
    double sampleRate = 48000.0;
    std::vector<std::vector<float>> channels;

    int numChannels() const noexcept { return (int) channels.size(); }
    int64_t length() const noexcept { return channels.empty() ? 0 : (int64_t) channels[0].size(); }
};

/** Zone de l'audio à recalculer (autour des notes modifiées). */
struct RenderRegion
{
    int64_t start = 0, end = 0;
    int firstNote = 0, lastNote = 0;
};

class Renderer
{
public:
    /** Regroupe les notes modifiées en zones à recalculer. */
    static std::vector<RenderRegion> findRegions (const std::vector<Note>& notes,
                                                  double sampleRate, int64_t totalLength);

    /** Hauteur de décalage (demi-tons) à un instant donné, avec transitions douces. */
    static float shiftAt (const std::vector<Note>& notes, const RenderRegion& r,
                          int64_t sample, double sampleRate,
                          const std::vector<PitchFrame>* frames = nullptr);

    /** Hauteur mesurée (trame voisée la plus proche) d'une note à un instant. */
    static float rawPitchAt (const Note& n, const std::vector<PitchFrame>& frames, int64_t sample);

    /** Correction expressive (demi-tons, hors décalage principal) de la note `index` à l'instant t :
        lissage de la dérive, vibrato, transition. Sert au rendu ET à l'affichage de la courbe. */
    static float expressionOffset (const std::vector<Note>& notes, int index,
                                   const std::vector<PitchFrame>& frames, int64_t sample, double sampleRate);

    /** Hauteur lente (sans vibrato) d'une note à un instant : moyenne glissante sur ±75 ms. */
    static float slowPitchAt (const Note& n, const std::vector<PitchFrame>& frames, int64_t sample, double sampleRate);

    /** Recalcule une zone : lit dans `source`, écrit dans `dest` (même taille). */
    static void renderRegion (const AudioData& source, const std::vector<Note>& notes,
                              const RenderRegion& region, AudioData& dest,
                              const std::vector<PitchFrame>* frames = nullptr,
                              float formantSemitones = 0.0f);

    /** Rendu complet : dest = source + toutes les corrections. */
    static void renderAll (const AudioData& source, const std::vector<Note>& notes, AudioData& dest,
                           const std::vector<PitchFrame>* frames = nullptr,
                           float formantSemitones = 0.0f);
};

} // namespace solfa
