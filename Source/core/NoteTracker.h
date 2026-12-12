// Solfa Studio — suivi des notes par modèle de Markov caché (décodage de Viterbi)
// Méthode inspirée de la deuxième étape de pYIN / Tony :
//   M. Mauch & S. Dixon, « pYIN: a fundamental frequency estimator using probabilistic
//   threshold distributions », ICASSP 2014 ;
//   M. Mauch et al., « Computer-aided melody note transcription using the Tony software:
//   accuracy and efficiency », TENOR 2015.
// Réécriture indépendante (aucun code repris), adaptée aux trames YIN de Solfa.
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "NoteModel.h"
#include <vector>

namespace solfa
{

struct NoteTrackerSettings
{
    int binsPerSemitone = 3;        // finesse de la grille de hauteurs (chanteur un peu faux = OK)
    float sigmaStable = 0.5f;       // tolérance de hauteur dans la partie tenue (vibrato), demi-tons
    float sigmaAttack = 2.0f;       // tolérance pendant l'attaque (glissés, notes « prises par en dessous »)
    float noteEndPerSecond = 0.9f;  // probabilité de finir une note, par seconde
    float changePerSecond = 1.2f;   // probabilité de passer à une autre hauteur sans silence, par seconde
    float minInterval = 0.9f;       // écart sous lequel on reste sur la même note (demi-tons)
    float reattack = 0.0002f;       // nouvelle attaque sur la même hauteur sans indice de niveau
    float onsetDb = 6.0f;           // remontée de niveau qui signale une attaque
    double minNoteSeconds = 0.05;   // notes plus courtes : écartées
    double phraseGapSeconds = 0.25; // silence qui coupe le décodage en phrases indépendantes
};

class NoteTracker
{
public:
    /** Notes d'une courbe de hauteur (mêmes conventions que NoteSegmenter::segment). */
    static std::vector<Note> track (const std::vector<PitchFrame>& frames, double sampleRate,
                                    int hopSamples, const NoteTrackerSettings& settings = {});
};

} // namespace solfa
