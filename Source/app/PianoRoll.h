// Solfa Studio — vue piano-roll : clavier, notes (« blobs »), courbe de voix
// Toutes les transitions (zoom, défilement, déplacement des notes, sélection)
// sont animées en douceur par tick(), appelé 60 fois par seconde.
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "Session.h"
#include <juce_gui_basics/juce_gui_basics.h>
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

    // Interaction
    std::set<int> selection;
    enum class Drag { none, notes, pan, ruler, piano } drag = Drag::none;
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
