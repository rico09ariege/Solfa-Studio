// Solfa Studio — session : fichier audio, analyse, éditions, rendu, lecture
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_data_structures/juce_data_structures.h>

#include "NoteModel.h"
#include "Renderer.h"

#include <atomic>
#include <memory>
#include <mutex>
#include <vector>

namespace solfa
{

class Session : private juce::Thread
{
public:
    enum class State { empty, loading, analysing, ready, error };

    Session();
    ~Session() override;

    // ---- Fichier ---------------------------------------------------------
    /** Charge un fichier (en arrière-plan). Renvoie false si refusé d'emblée. */
    bool loadFile (const juce::File& file, juce::String& errorOut);
    void setProcessingSampleRate (double sr);

    State getState() const noexcept { return state.load(); }
    float getProgress() const noexcept { return progress.load(); }
    juce::String getStatusText() const;
    juce::File getFile() const;
    double getSampleRate() const noexcept { return sampleRate.load(); }
    int64_t getLength() const noexcept { return length.load(); }

    // ---- Notes (lecture : copie protégée) ----------------------------------
    std::vector<Note> getNotes() const;
    std::vector<PitchFrame> getFrames() const;
    int getHopSamples() const noexcept { return hop; }
    uint32_t getNotesVersion() const noexcept { return notesVersion.load(); }

    // ---- Édition (annulable) ---------------------------------------------
    void setShifts (const std::vector<int>& indices, const std::vector<float>& newShifts,
                    bool undoable = true, const juce::String& name = juce::String::fromUTF8 ("Déplacer"));
    juce::UndoManager& getUndoManager() noexcept { return undo; }

    // ---- Lecture (appelé par le thread audio) -----------------------------
    /** Remplit le buffer si un fichier est chargé et en lecture. Renvoie true si a écrit. */
    bool renderPlayback (juce::AudioBuffer<float>& buffer, int numSamples);

    std::atomic<bool> playing { false };
    std::atomic<bool> loop { true };
    std::atomic<bool> listenEdited { true }; // Avant / Après
    std::atomic<int64_t> playhead { 0 };

    // ---- Export -----------------------------------------------------------
    bool exportTo (const juce::File& dest, const juce::String& format, juce::String& errorOut);

    // ---- Sauvegarde dans le projet du DAW ---------------------------------
    juce::ValueTree toState() const;
    void restoreState (const juce::ValueTree& tree);

    static juce::String supportedWildcard() { return "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3"; }

private:
    void run() override;
    void doLoad (const juce::File& f);
    void doRender();
    void applyPendingEdits();

    juce::AudioFormatManager formats;
    juce::UndoManager undo;

    mutable std::mutex dataMutex;          // protège notes, frames, file
    std::vector<Note> notes;
    std::vector<PitchFrame> frames;
    juce::File currentFile;
    std::shared_ptr<AudioData> original;   // audio d'origine (fréquence de traitement)

    juce::SpinLock playLock;               // protège les deux pointeurs de lecture
    std::shared_ptr<const AudioData> playOriginal, playEdited;

    std::atomic<State> state { State::empty };
    std::atomic<float> progress { 0.0f };
    std::atomic<double> sampleRate { 48000.0 };
    std::atomic<int64_t> length { 0 };
    std::atomic<uint32_t> notesVersion { 0 };
    std::atomic<bool> renderRequested { false };
    std::atomic<bool> loadRequested { false };
    juce::File pendingFile;
    juce::String lastError;
    int hop = 256;

    // Éditions à réappliquer après un rechargement (sauvegarde du projet)
    std::vector<std::pair<double, float>> pendingEdits; // (secondes, décalage)

    class ShiftAction;
};

} // namespace solfa
