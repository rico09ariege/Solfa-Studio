// Solfa Studio — session : fichier audio, analyse, éditions, rendu, lecture
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_data_structures/juce_data_structures.h>

#include "NoteModel.h"
#include "Scale.h"
#include "Renderer.h"

#include <array>
#include <limits>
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
    bool loadFile (const juce::File& file, juce::String& errorOut, bool keepContentInfo = false);
    void setProcessingSampleRate (double sr);
    /** Charge l'audio d'une source ARA (lu en arrière-plan). sourceId identifie la source. */
    void loadFromReader (std::unique_ptr<juce::AudioFormatReader> reader, const juce::String& name, uintptr_t sourceId);
    uintptr_t getAraSourceId() const noexcept { return araSourceId.load(); }
    juce::String getDisplayName() const;
    /** Thread audio (ARA) : copie la version de Solfa pour les échantillons [sourceStart, +n) de la source. */
    bool renderSourceRange (juce::AudioBuffer<float>& buffer, int startInBuffer, int numSamples, int64_t sourceStart) noexcept;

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
    /** Change à chaque nouvelle analyse (pas lors d'une coupe ou d'un recollage). */
    uint32_t getAnalysisId() const noexcept { return analysisId.load(); }

    // ---- Édition (annulable) ---------------------------------------------
    /** Valeurs d'édition d'une note ; NaN = inchangé. */
    struct EditValues
    {
        float shift = std::numeric_limits<float>::quiet_NaN();
        float flatten = std::numeric_limits<float>::quiet_NaN();
        float vibrato = std::numeric_limits<float>::quiet_NaN();
        float transition = std::numeric_limits<float>::quiet_NaN();
    };
    /** Applique des éditions. `newTransaction` = false : s'ajoute à la dernière annulation (glisser un curseur). */
    void applyEdits (const std::vector<int>& indices, const std::vector<EditValues>& values,
                     bool undoable, const juce::String& name, bool newTransaction = true);

    /** Modifie hauteur et lissage de dérive (newFlattens vide = lissage inchangé). */
    void setEdits (const std::vector<int>& indices, const std::vector<float>& newShifts,
                   const std::vector<float>& newFlattens, bool undoable = true,
                   const juce::String& name = juce::String::fromUTF8 ("Corriger"));
    void setShifts (const std::vector<int>& indices, const std::vector<float>& newShifts,
                    bool undoable = true, const juce::String& name = juce::String::fromUTF8 ("Déplacer"));
    juce::UndoManager& getUndoManager() noexcept { return undo; }

    // ---- Découpe des notes (annulable) -------------------------------------
    /** Coupe la note `index` en deux à l'échantillon `atSample` (fin de mot, inflexion…).
        Les deux parties gardent les retouches de la note : rien ne change à l'écoute
        tant qu'on ne les modifie pas. Renvoie false (avec la raison) si c'est impossible. */
    bool splitNote (int index, int64_t atSample, juce::String& why);
    /** Recolle la note `index` avec la suivante. */
    bool mergeWithNext (int index, juce::String& why);
    /** Vrai si l'utilisateur a coupé ou recollé des notes (le découpage est alors sauvegardé). */
    bool isLayoutEdited() const noexcept { return layoutEdited.load(); }

    // ---- Lecture (appelé par le thread audio) -----------------------------
    /** Remplit le buffer si un fichier est chargé et en lecture. Renvoie true si a écrit. */
    bool renderPlayback (juce::AudioBuffer<float>& buffer, int numSamples);

    std::atomic<bool> playing { false };
    std::atomic<bool> loop { true };
    std::atomic<bool> listenEdited { true }; // Avant / Après
    std::atomic<int> uiMode { 0 };
    /** Instant (ms, horloge haute précision) où le moteur audio a avancé la tête de lecture,
        et taille du bloc : l'affichage avance à partir de cet instant exact. 0 = à l'arrêt. */
    std::atomic<double> playheadStamp { 0.0 };
    std::atomic<int> playheadBlock { 0 };
    /** Décalage du curseur réglé par l'utilisateur (ms, −500..+500) : compense la latence de sa carte son. */
    std::atomic<double> cursorOffsetMs { 0.0 };
    /** Appelé par le moteur audio après chaque bloc joué (sans verrou). */
    void notePlayhead (int64_t pos, int blockSize) noexcept
    {
        playheadSeq.fetch_add (1); // impair : écriture en cours
        playhead = pos;
        playheadBlock = blockSize;
        playheadStamp = juce::Time::getMillisecondCounterHiRes();
        playheadSeq.fetch_add (1); // pair : cohérent
    }
    /** Lecture cohérente (position, taille du bloc, instant) : jamais une position neuve avec un instant ancien. */
    void readPlayhead (int64_t& pos, int& block, double& stamp) const noexcept
    {
        for (int tries = 0; tries < 64; ++tries)
        {
            const auto a = playheadSeq.load();
            pos = playhead.load(); block = playheadBlock.load(); stamp = playheadStamp.load();
            if ((a & 1u) == 0 && a == playheadSeq.load()) return;
        }
    }
    std::atomic<uint32_t> playheadSeq { 0 };          // mode de travail affiché (0 éditeur, 1 chœur, 2 MIDI, 3 réglages)
    std::atomic<int64_t> playhead { 0 };

    // ---- Capture de la piste depuis le DAW (mode plugin) -------------------
    void armCapture (bool shouldArm);
    bool isCaptureArmed() const noexcept { return captureArmed.load(); }
    bool isCapturing() const noexcept { return captureActive.load(); }
    double getCapturedSeconds() const noexcept;
    /** Thread audio : enregistre l'entrée à sa position sur la timeline du projet. */
    void captureInput (const juce::AudioBuffer<float>& in, int numSamples, int64_t hostPos) noexcept;
    /** Thread audio : position du curseur du DAW (pour préparer la mémoire à l'avance). */
    void noteHostPosition (int64_t pos) noexcept { hostPosHint = pos; }
    void requestCaptureFinish() noexcept { captureFinishRequested = true; notify(); }
    /** Thread audio : remplace l'entrée par la version de Solfa, calée sur la timeline. */
    void renderHostPlayback (juce::AudioBuffer<float>& buffer, int numSamples, int64_t hostPos) noexcept;
    int64_t getContentStart() const noexcept { return contentStart.load(); }
    /** ARA : position du début de la source sur la timeline du projet (pour caler les exports). */
    void setContentStart (int64_t s) noexcept { contentStart = std::max<int64_t> (0, s); }
    bool isFromCapture() const noexcept { return fromCapture.load(); }
    /** La dernière capture ne contenait aucune note (Solfa s'est remis en attente). */
    std::atomic<bool> lastCaptureEmpty { false };

    // ---- Zone de travail (sélection sur la règle) ---------------------------
    std::atomic<int64_t> rangeStart { -1 }, rangeEnd { -1 };
    /** Zone où il y a des notes (avec marge), en échantillons ; voiceEnd < 0 si aucune note. */
    std::atomic<int64_t> voiceStart { 0 }, voiceEnd { -1 };
    bool hasRange() const noexcept { return rangeStart.load() >= 0 && rangeEnd.load() > rangeStart.load(); }

    // ---- Écoute directe : aperçu d'une note, piano de référence -----------
    void prepareRealtime (double sampleRate, int maxBlockSize);
    /** Joue la note (audio d'origine) en boucle, transposée de `shift` demi-tons. */
    void startNotePreview (int noteIndex, float shift);
    void setPreviewShift (float shift) noexcept { previewShift = shift; }
    void stopNotePreview() noexcept { previewStop = true; }
    void pianoNoteOn (int midi) noexcept;
    void pianoNoteOff (int midi) noexcept;
    /** Thread audio : ajoute l'aperçu et le piano au buffer. */
    void renderExtras (juce::AudioBuffer<float>& buffer, int numSamples) noexcept;

    // ---- Export -----------------------------------------------------------
    /** Exporte la version corrigée. `selectionOnly` : silence hors de la zone sélectionnée
        (le fichier garde sa place sur la timeline : il démarre au début du projet). */
    bool exportTo (const juce::File& dest, const juce::String& format, juce::String& errorOut, bool selectionOnly = false);
    // ---- Notes MIDI (mode audio → MIDI) ------------------------------------
    /** Une note MIDI, en secondes depuis le début de la prise. */
    struct MidiNote { double start = 0.0, end = 0.1; int pitch = 60; int velocity = 96; };
    /** Les notes MIDI : celles retouchées à la main, sinon une par note chantée (hauteur corrigée). */
    std::vector<MidiNote> getMidiNotes() const;
    bool isMidiEdited() const noexcept { return midiEdited.load(); }
    /** Remplace les notes MIDI (vérifiées, triées) ; annulable. Faux si la liste est refusée. */
    bool setMidiNotes (std::vector<MidiNote> notes, const juce::String& actionName);
    /** Revient aux notes calculées depuis la voix ; annulable. */
    void resetMidiNotes();
    uint32_t getMidiVersion() const noexcept { return midiVersion.load(); }
    /** Une note MIDI par note chantée. */
    static std::vector<MidiNote> midiFromNotes (const std::vector<Note>& notes, double sampleRate, bool edited = true);
    /** Vérifie et range une liste : valeurs finies, durées ≥ 10 ms, hauteurs 0..127, triée. Faux si invalide. */
    static bool sanitizeMidi (std::vector<MidiNote>& notes);
    static constexpr size_t kMaxMidiNotes = 100000;

    // ---- Écoute du MIDI avec un petit synthé (aperçu) -----------------------
    std::atomic<bool> midiSynthOn { false };   // jouer le MIDI pendant la lecture
    std::atomic<bool> midiWithVoice { true };  // garder la voix en même temps
    std::atomic<float> midiLevel { 0.8f };     // 0..1,5
    void setMidiInstrument (int instrument);   // 0 piano, 1 basse, 2 violon, 3 synthé
    int getMidiInstrument() const noexcept { return midiInstrument.load(); }
    void setMidiShort (bool shortNotes);
    bool isMidiShort() const noexcept { return midiShort.load(); }
    void setMidiSynthOn (bool on);
    /** Vrai quand le son du synthé est prêt pour les notes MIDI actuelles. */
    bool isMidiSynthReady() const noexcept { return midiSynthReady.load(); }
    bool midiRenderPending() const noexcept { return midiRenderRequested.load(); }

    /** Exporte les notes MIDI (retouchées ou calculées), calé sur le début du projet. */
    bool exportMidi (const juce::File& dest, juce::String& errorOut, bool selectionOnly = false);
    /** Dossier des fichiers créés pour le glisser-déposer : Documents/Solfa Studio/Exports */
    static juce::File exportsFolder();
    std::atomic<double> hostBpm { 120.0 };

    // ---- Chœur ------------------------------------------------------------
    enum ChoirBits { choirThirdUp = 1, choirFifthUp = 2, choirThirdDown = 4, choirOctaveUp = 8 };
    void setChoirMask (int mask);
    int getChoirMask() const noexcept { return choirMask.load(); }
    std::atomic<float> choirLevel { 1.0f };
    /** Volume (0..2) et place gauche/droite (-1..1) de chaque voix : tierce ↑, quinte ↑, tierce ↓, octave ↑. */
    std::array<std::atomic<float>, 4> voiceGain { 1.0f, 1.0f, 1.0f, 1.0f };
    std::array<std::atomic<float>, 4> voicePan { -0.45f, 0.45f, 0.25f, -0.25f };
    std::atomic<bool> choirListen { true };
    bool isChoirBusy() const noexcept { return choirBusy.load(); }
    /** Vrai tant qu'un rendu des retouches est demandé ou en cours. */
    bool isRendering() const noexcept { return renderRequested.load() || renderBusy.load(); }
    /** Style d'harmonie : 0 classique (transposition), 1 pop, 2 choral (voir Harmonizer.h). */
    void setChoirStyle (int style);
    int getChoirStyle() const noexcept { return choirStyle.load(); }
    /** Lignes du chœur calculées au dernier rendu (une par bit actif, dans l'ordre des bits),
        avec le masque et le nombre de notes pour lesquels elles valent. Pour l'affichage. */
    struct ChoirLines { std::vector<std::vector<int>> lines; int mask = 0; size_t notes = 0; int style = 0; };
    ChoirLines getChoirLines() const;
    /** Change à chaque nouveau calcul des lignes du chœur (pour rafraîchir l'affichage). */
    uint32_t getChoirLinesVersion() const noexcept { return choirLinesVersion.load(); }
    /** Calcule les lignes du chœur pour ces notes (même calcul que le rendu). */
    static std::vector<std::vector<int>> computeChoirLines (const std::vector<Note>& notes, double sampleRate,
                                                            const Key& key, int mask, int style,
                                                            const std::vector<std::vector<int>>& locks = {});

    /** Note du chœur déplacée à la main : elle est « verrouillée » à cette hauteur et le reste
        du chœur se recompose autour. Repérée par l'instant du milieu de la note (en secondes),
        pour survivre aux coupes, recollages et changements de fréquence. */
    struct ChoirLock { int voice = 0; double at = 0.0; int pitch = 60; };
    /** Verrouille la note `noteIndex` de la voix `voice` (0 tierce ↑, 1 quinte ↑, 2 tierce ↓, 3 octave ↑)
        à `pitch` (MIDI) ; pitch < 0 : libère la note. Annulable. Faux si rien n'a changé. */
    bool setChoirLock (int voice, int noteIndex, int pitch);
    /** Plusieurs notes du chœur d'un coup (une seule annulation). pitch < 0 : libère. Renvoie le nombre traité. */
    struct ChoirEdit { int voice = 0, note = 0, pitch = -1; };
    int setChoirLocks (const std::vector<ChoirEdit>& edits);
    /** Libère toutes les notes verrouillées d'une voix (-1 : tout le chœur). Annulable. Renvoie le nombre libéré. */
    int clearChoirLocks (int voice);
    std::vector<ChoirLock> getChoirLocks() const;
    uint32_t getChoirLocksVersion() const noexcept { return choirLocksVersion.load(); }
    /** Pour chaque voix (4 lignes), la hauteur verrouillée de chaque note, -1 = libre. */
    static std::vector<std::vector<int>> locksPerNote (const std::vector<ChoirLock>& locks, const std::vector<Note>& notes,
                                                       double sampleRate);
    static constexpr size_t kMaxChoirLocks = 20000;
    bool exportChoir (const juce::File& dest, juce::String& errorOut, bool selectionOnly = false);
    /** Demande un nouveau calcul (après un changement de tonalité, par exemple). */
    void requestRender() { ++notesVersion; renderRequested = true; notify(); }

    // ---- Tonalité ---------------------------------------------------------
    std::atomic<int> keyTonic { -1 };       // -1 = chromatique
    std::atomic<bool> keyMinor { false };
    std::atomic<bool> keyAuto { true };     // suit la tonalité détectée
    std::atomic<int> detectedTonic { -1 };
    std::atomic<bool> detectedMinor { false };
    /** Avance de la tonalité détectée sur la suivante (petite = incertaine, voir kKeyUncertain). */
    std::atomic<float> detectedConfidence { 1.0f };
    /** 2e et 3e tonalités les plus probables (-1 : aucune). */
    std::array<std::atomic<int>, 2> altTonic { -1, -1 };
    std::array<std::atomic<bool>, 2> altMinor { false, false };
    bool isKeyUncertain() const noexcept { return detectedTonic.load() >= 0 && detectedConfidence.load() < kKeyUncertain; }

    // ---- Sauvegarde dans le projet du DAW ---------------------------------
    juce::ValueTree toState() const;
    void restoreState (const juce::ValueTree& tree);

    static juce::String supportedWildcard() { return "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3"; }

private:
    void run() override;
    void doLoad (const juce::File& f);
    void doLoadReader (std::unique_ptr<juce::AudioFormatReader> reader, const juce::File& f);
    std::unique_ptr<juce::AudioFormatReader> pendingReader;
    juce::String pendingReaderName, araName;
    uintptr_t pendingReaderId = 0;
    std::atomic<bool> readerRequested { false };
    std::atomic<uintptr_t> araSourceId { 0 };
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
    std::shared_ptr<const AudioData> playOriginal, playEdited, playChoir; // playChoir : une piste mono par voix
    std::array<int, 4> choirChanBit { 0, 0, 0, 0 };   // piste du chœur → numéro de voix (0..3)
    std::atomic<int> choirMask { 0 };
    std::atomic<int> choirStyle { 1 };   // nouveaux projets : harmonie « pop » ; anciens projets : classique
    ChoirLines lastChoirLines;           // protégé par dataMutex
    std::vector<ChoirLock> choirLocks, pendingChoirLocks; // protégés par dataMutex (pending : à rétablir après l'analyse)
    std::atomic<uint32_t> choirLocksVersion { 0 }, choirLinesVersion { 0 };
    std::vector<MidiNote> midiNotes, pendingMidi;  // protégés par dataMutex
    std::atomic<bool> midiEdited { false }, pendingMidiEdited { false };
    std::atomic<uint32_t> midiVersion { 0 };
    class MidiAction;
    std::atomic<int> midiInstrument { 0 };
    std::atomic<bool> midiShort { false }, midiRenderRequested { false }, midiSynthReady { false };
    std::shared_ptr<const AudioData> playMidi;     // protégé par playLock
    void doRenderMidi();
    void setMidiNow (std::vector<MidiNote> notes, bool edited);
    class ChoirLockAction;
    void setChoirLocksNow (std::vector<ChoirLock> locks);
    std::atomic<bool> choirBusy { false };
    bool writeAudio (const AudioData& d, float gain, const juce::File& dest, const juce::String& format,
                     juce::String& err, bool selectionOnly);

    std::atomic<State> state { State::empty };
    std::atomic<float> progress { 0.0f };
    std::atomic<double> sampleRate { 48000.0 };
    std::atomic<int64_t> length { 0 };
    std::atomic<uint32_t> notesVersion { 0 };
    std::atomic<bool> renderRequested { false };
    std::atomic<bool> renderBusy { false };
    std::atomic<bool> loadRequested { false };
    juce::File pendingFile;
    juce::String lastError;
    int hop = 256;

    // Éditions à réappliquer après un rechargement (sauvegarde du projet)
    struct PendingEdit { double t; float shift; float flatten; float vibrato; float transition; };
    std::vector<PendingEdit> pendingEdits;

    class ShiftAction;
    class LayoutAction;
    void setNotesLayout (std::vector<Note> newNotes);
    static Note noteFromFrames (const std::vector<PitchFrame>& frames, int hopSamples, int64_t start, int64_t end, const Note& editsFrom);
    std::vector<std::pair<double, double>> pendingLayout; // découpage sauvegardé, en secondes (protégé par dataMutex)
    std::atomic<bool> layoutEdited { false };
    std::atomic<uint32_t> analysisId { 0 };
    struct Realtime;
    std::unique_ptr<Realtime> rt;
    std::atomic<int> previewRequest { 0 };
    std::atomic<int64_t> previewSegStart { 0 }, previewSegEnd { 0 };
    std::atomic<float> previewShift { 0.0f };
    std::atomic<bool> previewStop { false };

    // Capture : blocs de 5 s alloués à l'avance par le thread de travail
    static constexpr int kMaxCaptureBlocks = 720; // 60 minutes
    void ensureCaptureBlocks();
    void finishCapture();
    void freeCaptureBlocks();
    std::array<std::atomic<float*>, kMaxCaptureBlocks> capBlocks {};
    std::vector<std::unique_ptr<float[]>> capStorage;
    int capBlockLen = 240000;
    std::atomic<bool> captureArmed { false }, captureActive { false }, captureFinishRequested { false };
    std::atomic<int> audioInCapture { 0 };
    std::atomic<int64_t> capMin { -1 }, capMax { -1 }, hostPosHint { 0 };
    std::atomic<int64_t> contentStart { 0 };
    std::atomic<bool> fromCapture { false };
};

} // namespace solfa
