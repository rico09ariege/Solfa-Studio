// Solfa Studio — tonalité : détection automatique et notes de la gamme
// Détection par corrélation avec les profils tonaux de Krumhansl & Kessler (1982).
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "NoteModel.h"
#include <string>
#include <vector>

namespace solfa
{

struct Key
{
    int tonic = -1;      // 0 = Do … 11 = Si ; -1 = chromatique (toutes les notes)
    bool minor = false;
    float confidence = 0.0f;

    bool isChromatic() const noexcept { return tonic < 0; }
    bool operator== (const Key& o) const noexcept { return tonic == o.tonic && minor == o.minor; }
};

/** Devine la tonalité à partir des notes : durée × volume de chaque hauteur, note finale
    renforcée, gammes qui laissent de côté des notes tenues pénalisées.
    `confidence` = avance du score sur la 2e tonalité (0 = égalité). */
Key detectKey (const std::vector<Note>& notes);

/** Toutes les tonalités classées, la plus probable d'abord (confidence = avance sur la suivante). */
std::vector<Key> rankKeys (const std::vector<Note>& notes);

/** En dessous de cette avance, Solfa signale une tonalité incertaine. */
constexpr float kKeyUncertain = 0.08f;

/** La classe de hauteur (0..11) appartient-elle à la gamme ?
    En mineur, la sensible (7e majeure) est acceptée en plus de la 7e mineure. */
bool inScale (int pitchClass, const Key& key);

/** Hauteur MIDI entière la plus proche qui appartient à la gamme. */
int nearestInScale (float midiPitch, const Key& key);

/** Nom français de la tonalité, par ex. « La mineur ». */
std::string keyName (const Key& key);

} // namespace solfa
