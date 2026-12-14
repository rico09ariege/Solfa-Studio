// Solfa Studio — petit synthé d'écoute pour le mode Audio → MIDI
// Synthèse additive déterministe (aucun échantillon, aucun fichier externe) :
// piano, basse (une octave plus bas), violon, synthé ; notes courtes ou longues.
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <cstdint>
#include <vector>

namespace solfa
{

enum class Instrument { piano = 0, bass = 1, violin = 2, synth = 3 };
constexpr int kNumInstruments = 4;

struct SynthNote
{
    double start = 0.0, end = 0.1; // secondes
    int pitch = 60;                 // MIDI
    int velocity = 96;              // 1..127
};

/** Rend les notes en mono dans `out` (redimensionné à `length` échantillons).
    `shortNotes` : chaque note dure au plus 0,15 s (aperçu « staccato »).
    `cancel` (facultatif) : appelé régulièrement, renvoie vrai pour abandonner. */
void renderMidiPreview (const std::vector<SynthNote>& notes, double sampleRate, int64_t length,
                        Instrument instrument, bool shortNotes, std::vector<float>& out,
                        bool (*cancel) (void*) = nullptr, void* cancelCtx = nullptr);

/** Transposition appliquée par l'instrument (la basse joue une octave plus bas). */
int instrumentTranspose (Instrument instrument);

} // namespace solfa
