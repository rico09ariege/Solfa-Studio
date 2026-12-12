// Solfa Studio — découpage de la courbe de hauteur en notes (« blobs »)
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "NoteModel.h"
#include <vector>

namespace solfa
{

struct SegmenterSettings
{
    float splitSemitones = 0.70f;  // écart qui déclenche une nouvelle note
    int splitHoldFrames = 6;       // l'écart doit durer ce nombre de trames
    int maxGapFrames = 3;          // trous non voisés tolérés dans une note
    double minNoteSeconds = 0.045; // notes plus courtes : ignorées
    float onsetDb = 7.0f;          // remontée de niveau = nouvelle attaque
    bool hmmTracker = true;        // suivi des notes par modèle de Markov (NoteTracker) ; false = ancienne méthode
};

class NoteSegmenter
{
public:
    static std::vector<Note> segment (const std::vector<PitchFrame>& frames,
                                      double sampleRate, int hopSamples,
                                      const SegmenterSettings& settings = {});

    /** Ancienne méthode (règles simples), gardée pour comparaison et en secours. */
    static std::vector<Note> segmentSimple (const std::vector<PitchFrame>& frames,
                                            double sampleRate, int hopSamples,
                                            const SegmenterSettings& settings = {});

    /** Hauteur perçue d'une note : médiane de la partie centrale (ignore attaque et relâche). */
    static float robustCenter (const std::vector<PitchFrame>& frames, int first, int last);
};

} // namespace solfa
