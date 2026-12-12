// Solfa Studio — générateur de chœurs : voix d'harmonie qui suivent la gamme
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "Renderer.h"
#include "Scale.h"

namespace solfa
{

struct ChoirVoice
{
    int degrees = 2;            // +2 = tierce au-dessus, +4 = quinte, -2 = tierce en dessous, +7 = octave
    float formantSemis = 0.0f;  // timbre décalé (autre « chanteur »)
    float detuneCents = 6.0f;   // légère imprécision humaine, variable d'une note à l'autre
    float delayMs = 18.0f;      // petit retard, comme un vrai choriste
    float pan = 0.0f;           // -1 gauche … +1 droite
    float gain = 0.7f;
    std::vector<int> targets;   // hauteur MIDI voulue pour chaque note (moteur d'harmonie) ;
                                // vide = transposition de `degrees` dans la gamme (classique)
};

/** Transpose une note de `degrees` degrés à l'intérieur de la gamme.
    En chromatique : tierce majeure, quinte juste, octave. */
int transposeInScale (int midi, const Key& key, int degrees);

/** Fabrique le chœur : une piste mono par voix (dans l'ordre de `voices`), déjà retardée
    et multipliée par voice.gain ; uniquement pendant les notes, jamais sur les respirations.
    La place gauche/droite (voice.pan) est appliquée au mixage, voir mixChoir. */
void renderChoir (const AudioData& source, const std::vector<Note>& notes,
                  const std::vector<PitchFrame>& frames, const Key& key,
                  const std::vector<ChoirVoice>& voices, AudioData& out,
                  const std::function<bool()>& shouldStop = {});

/** Mélange les voix en stéréo avec leur volume et leur place gauche/droite. */
void mixChoir (const AudioData& voicesMono, const std::vector<float>& gains, const std::vector<float>& pans, AudioData& stereoOut);

} // namespace solfa
