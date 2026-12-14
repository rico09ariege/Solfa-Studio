// Solfa Studio — vue piano-roll : clavier, notes (« blobs »), courbe de voix
// Toutes les transitions (zoom, défilement, déplacement des notes, sélection)
// sont animées en douceur par tick(), appelé 60 fois par seconde.
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "Session.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <array>
#include <set>

namespace solfa
{

juce::String noteName (int midi); // convention française : Do3 = MIDI 60

class PianoRoll : public juce::Component
{
public:
    explicit PianoRoll (Session& s);

    /** Relit les notes depuis la session si elles ont changé. */
    void refresh();
    /** Avance les animations de dt secondes. */
    void tick (float dt);
    void fitAll (bool animate = true);

    const std::set<int>& getSelection() const noexcept { return selection; }
    void selectAll();
    void selectOnly (int index);
    void clearSelection();
    void zoomToRange();
    void clearRange();
    std::function<void()> onSelectionChanged;
    /** Message court à afficher (ex. : coupe impossible). */
    std::function<void (const juce::String&)> onMessage;

    /** Coupe la note survolée sous la souris (touche C). */
    void cutAtMouse();
    /** Coupe la note `index` à la position x (pixels). */
    void cutNoteAt (int index, float x);
    void mergeNotes (int first);

    /** Mode de travail (voir ModeBar.h) : 0 éditeur, 1 chœur, 2 audio → MIDI.
        Change ce qui est mis en avant et ce qui répond à la souris. */
    void setMode (int m);
    int getMode() const noexcept { return rollMode; }

    /** Outils du mode audio → MIDI. */
    enum class MidiTool { move = 0, cut = 1, erase = 2, draw = 3 };
    void setMidiTool (MidiTool t);
    MidiTool getMidiTool() const noexcept { return midiTool; }
    std::function<void()> onMidiChanged;   // outil ou sélection MIDI changés
    /** Efface les notes MIDI sélectionnées (touche Suppr). */
    void deleteSelectedMidi();
    int getMidiSelectionSize() const noexcept { return (int) midiSel.size(); }
    /** Libère les notes du chœur sélectionnées (touche Suppr en mode chœur). */
    void releaseSelectedChoir();
    int getChoirSelectionSize() const noexcept { return (int) choirSel.size(); }

   #if SOLFA_DEV_HOOKS // pour les tests d'intégration (gestes simulés)
    juce::Point<float> devPoint (double seconds, float pitch) const { return { secondsToX (seconds), pitchToY (pitch) }; }
    std::vector<Session::MidiNote> devMidi() const { return midi; }
    double devPlayhead() const { return visualPlayheadSeconds(); }
   #endif

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void mouseMagnify (const juce::MouseEvent&, float scale) override;

    static constexpr int keysWidth = 64;
    static constexpr int rulerHeight = 28;

private:
    struct View { double start = 0.0, pxPerSec = 120.0; float semitoneH = 20.0f, topMidi = 79.0f; };

    void showNoteMenu (int index, float x);

    // ---- Notes du chœur (fantômes violets) : glisser pour essayer, verrou, libération ----
    struct GhostHit { int voice = -1, note = -1; };
    GhostHit hitChoir (juce::Point<float> p) const;
    juce::Rectangle<float> ghostBounds (int note, float pitch) const;
    void updateGhostTargets();
    void showChoirMenu (GhostHit h);
    void releaseChoirNote (GhostHit h);
    static juce::String voiceName (int voice);
    Session::ChoirLines choirCache;
    uint32_t seenChoirLines = 0xffffffffu, seenLocks = 0xffffffffu;
    size_t lockNotes = 0;
    std::vector<std::vector<int>> lockCache;            // [voix][note] hauteur verrouillée, -1 = libre
    std::array<std::vector<int>, 4> ghostTarget;        // hauteur visée par voix (-1 = voix éteinte)
    std::array<std::vector<float>, 4> ghostAnim;        // hauteur affichée (glisse vers la visée)
    GhostHit choirHover, choirDrag;
    // Sélection multiple : rectangle (clic-glisser dans le vide), Maj pour ajouter
    std::set<std::pair<int, int>> choirSel, choirSelBase;  // (voix, note)
    std::set<int> selBase, midiSelBase;
    juce::Rectangle<float> lassoRect;
    void updateLasso();
    struct ChoirMove { int voice, note, start; };
    std::vector<ChoirMove> choirMoves;                    // notes du chœur déplacées ensemble
    int choirDelta = 0;
    int choirDragStart = 0, choirDragPitch = 0;

    // Mode : notes de la voix atténuées en chœur / MIDI, chœur mis en avant, notes MIDI visibles
    int rollMode = 0;
    float leadAmt = 1.0f, ghostAmt = 0.45f, midiAmt = 0.0f;
    void drawGhosts (juce::Graphics& g, juce::Rectangle<float> area);
    void drawMidi (juce::Graphics& g, juce::Rectangle<float> area);

    // ---- Notes MIDI éditables -------------------------------------------------
    std::vector<Session::MidiNote> midi;           // copie locale (modifiée pendant un geste)
    uint64_t seenMidiKey = ~0ull;
    std::set<int> midiSel;
    MidiTool midiTool = MidiTool::move;
    int midiHover = -1;
    bool midiHoverEdge = false;
    enum class MidiDrag { none, move, resize, draw, erase } midiDrag = MidiDrag::none;
    std::vector<Session::MidiNote> midiStart;
    int midiAnchor = -1, midiPreview = -1;
    bool midiChanged = false;
    juce::String midiAction;
    juce::Rectangle<float> midiBounds (const Session::MidiNote& m) const;
    int hitMidi (juce::Point<float> p, bool* atEdge = nullptr) const;
    void refreshMidi (bool force = false);
    bool midiMouseDown (const juce::MouseEvent& e);
    void midiMouseDrag (const juce::MouseEvent& e);
    void midiMouseUp();
    void commitMidi (const juce::String& name);
    void cutMidiAt (int index, double t);
    void previewMidi (int pitch);
    void updateMidiCursor (juce::Point<float> p);
    uint32_t seenAnalysis = 0xffffffffu;
    std::set<int> pendingSelection;
    bool hasPendingSelection = false;
    double xToSeconds (float x) const;
    float secondsToX (double s) const;
    float pitchToY (float midi) const;
    float yToPitch (float y) const;
    juce::Rectangle<float> blobBounds (int index, bool original = false) const;
    juce::Path blobShape (int index, juce::Rectangle<float> bounds) const;
    int hitNote (juce::Point<float> p) const;
    juce::Rectangle<float> gridArea() const;
    View clamped (View v) const;
    void setTarget (View v, bool immediate);
    void zoomTime (float factor, float anchorX);
    double visualPlayheadSeconds() const;

    Session& session;
    std::vector<Note> notes;
    std::vector<PitchFrame> frames;
    uint32_t version = 0;
    float maxLevel = 1.0f, maxFrameRms = 1.0f;

    // Vue courante (animée) et vue visée
    View view, target;

    // Animations par note
    std::vector<float> animPitch;   // hauteur affichée (glisse vers la hauteur réelle)
    std::vector<float> appear;      // apparition 0 → 1 après l'analyse
    std::vector<float> selGlow;     // halo de sélection 0 → 1
    std::vector<float> hoverGlow;   // survol 0 → 1
    std::vector<float> animFlatten; // lissage de dérive affiché
    float time = 0.0f;

    // Tête de lecture lissée
    int64_t lastPlayhead = 0;
    double lastPlayheadTime = 0.0;
    double shownPlayhead = 0.0;       // position affichée (s), calculée une fois par image
    float lastPlayheadX = -1.0f;       // pour ne redessiner que la bande du curseur
    // Courbe de la voix mise en cache (temps, hauteur sans le décalage animé) : recalculée
    // seulement quand les notes changent, pas à chaque image
    struct CurvePt { float t, pm; };
    std::vector<std::vector<CurvePt>> curveCache;
    uint64_t curveKey = ~0ull;
    void updateCurveCache();

    // Interaction
    std::set<int> selection;
    enum class Drag { none, notes, pan, ruler, piano, choir, midi, lasso } drag = Drag::none;
    int pianoMidi = -1;
    double rulerDownSec = 0.0;
    bool rulerMoved = false;
    int dragAnchor = -1;
    std::vector<float> dragStartShifts;
    juce::Point<float> downPos;
    View downView;
    int hover = -1;
};

} // namespace solfa
