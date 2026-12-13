// Solfa Studio — moteur d'harmonisation : des voix composées, pas des copies transposées
// SPDX-License-Identifier: AGPL-3.0-or-later
//
// Principe (deux passes, sans dépendance) :
//  1. Accords implicites : Solfa n'entend que la voix seule, il déduit donc une suite
//     d'accords de la gamme qui « porte » la mélodie (programmation dynamique / Viterbi).
//  2. Chaque voix d'harmonie est choisie sur toute la phrase à la fois (beam search) :
//     on compare des lignes entières selon l'harmonie, la conduite des voix, la fluidité,
//     la tessiture et le style. Les impossibilités sont des contraintes (note hors gamme,
//     croisement, unisson) ; tout le reste est une préférence pondérée et réglable.
#pragma once

#include "Scale.h"
#include <vector>

namespace solfa
{

enum class HarmonyStyle
{
    classic = 0, // ancien moteur : transposition note à note dans la gamme (inchangé)
    pop     = 1, // tierces et sixtes chantantes, accords qui bougent peu, voix souples
    choral  = 2  // conduite des voix plus stricte : mouvement contraire, pas de quintes parallèles
};

/** Une note de la mélodie principale, vue par l'harmoniseur. */
struct LeadNote
{
    int pitch = 60;       // hauteur MIDI entière (après retouche)
    double start = 0.0;   // secondes
    double end = 0.25;    // secondes
    float level = 0.5f;   // 0..1
};

/** Rôle d'une voix : où elle se place par rapport à la mélodie (en demi-tons). */
struct VoiceRole
{
    float target = 4.0f;  // écart préféré (≈ tierce au-dessus)
    int minInterval = 2;  // bornes dures de l'écart à la mélodie
    int maxInterval = 9;
    int degreesClassic = 2; // équivalent en degrés pour le style « classique »
    bool fixedOctave = false; // doublure à l'octave : reste une doublure exacte
};

/** Les 4 voix de Solfa (même ordre que les boutons) : tierce ↑, quinte ↑, tierce ↓, octave ↑. */
VoiceRole choirRole (int index);

/** Poids des préférences musicales (réglables). Valeurs par défaut selon le style. */
struct HarmonyWeights
{
    // Accords implicites
    float leadNonChord = 1.8f;   // note longue de la mélodie hors de l'accord
    float chordChange = 0.5f;    // changer d'accord
    float shortChange = 1.0f;    // … sur une note brève
    float fastHarmony = 1.6f;    // changer d'accord moins d'une demi-seconde après le précédent
    float cadence = 0.8f;        // fin de phrase hors I / V

    // Ligne de la voix
    float dissonance = 2.0f;     // seconde, septième, triton avec la mélodie (× durée)
    float perfect = 0.6f;        // quinte / quarte (moins « chantant » qu'une tierce)
    float unisonOctave = 1.6f;   // octave avec la mélodie (vide)
    float nonChord = 1.8f;       // note hors accord (× durée), remboursée si note de passage
    float target = 0.2f;         // s'éloigner de l'écart préféré
    float stepCost = 0.10f;      // mouvement conjoint
    float thirdLeap = 0.55f;     // saut de tierce
    float bigLeap = 1.4f;        // quarte / quinte
    float hugeLeap = 3.2f;       // au-delà de la quinte
    float leapRecovery = 0.9f;   // après un saut, ne pas repartir dans le même sens
    float parallelPerfect = 2.5f;// quintes / octaves parallèles
    float parallelRun = 0.6f;    // trop de mouvements parallèles d'affilée (effet « copie »)
    float contrary = 0.35f;      // bonus mouvement contraire
    float oblique = 0.25f;       // bonus note tenue pendant que la mélodie bouge
    float intervalJump = 0.5f;   // l'écart à la mélodie change brutalement
    float otherDoubling = 0.8f;  // même classe de hauteur qu'une autre voix du chœur
    float completeChord = 0.35f; // bonus : la voix apporte une note de l'accord qui manquait
    float longHold = 0.4f;       // même note répétée trop longtemps (voix figée)

    static HarmonyWeights forStyle (HarmonyStyle s);
};

/** Accords de la gamme : degré 0..6 (I … VII). -1 en mode chromatique. */
std::vector<int> inferChords (const std::vector<LeadNote>& lead, const Key& key, const HarmonyWeights& w);

/** Classes de hauteur (0..11) de l'accord bâti sur `degree` dans `key` (triade). */
std::vector<int> chordPitchClasses (int degree, const Key& key);

/** Ligne d'une voix (une hauteur MIDI par note de la mélodie).
    `others` : lignes déjà choisies (et leurs rôles) pour éviter croisements et doublures (-1 = rien à cet endroit).
    `locked` : hauteurs imposées par l'utilisateur (-1 = libre), même taille que `lead` ou vide. */
std::vector<int> harmonizeVoice (const std::vector<LeadNote>& lead, const Key& key, const std::vector<int>& chords,
                                 const VoiceRole& role, HarmonyStyle style, const HarmonyWeights& w,
                                 const std::vector<std::vector<int>>& others = {},
                                 const std::vector<VoiceRole>& otherRoles = {},
                                 const std::vector<int>& locked = {});

/** Coût total d'une ligne donnée selon les mêmes critères (infini si elle viole une contrainte).
    Sert aux tests : la ligne choisie doit coûter moins que les alternatives. */
float scoreVoiceLine (const std::vector<LeadNote>& lead, const Key& key, const std::vector<int>& chords,
                      const VoiceRole& role, const HarmonyWeights& w, const std::vector<int>& line,
                      const std::vector<std::vector<int>>& others = {}, const std::vector<VoiceRole>& otherRoles = {});

/** Toutes les voix demandées (`mask` : bit 0 tierce ↑, 1 quinte ↑, 2 tierce ↓, 3 octave ↑).
    `locks` (facultatif) : pour chaque bit, une hauteur MIDI par note de la mélodie, -1 = libre.
    Une note verrouillée garde exactement la hauteur choisie par l'utilisateur, et le reste de la
    voix (et des autres voix) se recompose autour. Résultat : une ligne par bit actif. Déterministe. */
std::vector<std::vector<int>> harmonizeChoir (const std::vector<LeadNote>& lead, const Key& key, int mask, HarmonyStyle style,
                                              const std::vector<std::vector<int>>& locks = {});

} // namespace solfa
