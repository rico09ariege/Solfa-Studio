// Solfa Studio — vue piano-roll : clavier, notes (« blobs »), courbe de voix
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
    void fitAll();

    const std::set<int>& getSelection() const noexcept { return selection; }
    void selectAll();
    void selectOnly (int index);
    void clearSelection();
    std::function<void()> onSelectionChanged;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void mouseMagnify (const juce::MouseEvent&, float scale) override;

    static constexpr int keysWidth = 64;
    static constexpr int rulerHeight = 28;

private:
    double xToSeconds (float x) const;
    float secondsToX (double s) const;
    float pitchToY (float midi) const;
    float yToPitch (float y) const;
    juce::Rectangle<float> blobBounds (const Note& n, bool original = false) const;
    int hitNote (juce::Point<float> p) const;
    juce::Rectangle<float> gridArea() const;
    void clampView();
    void zoomTime (float factor, float anchorX);

    Session& session;
    std::vector<Note> notes;
    std::vector<PitchFrame> frames;
    uint32_t version = 0;
    float maxLevel = 1.0f;

    // Vue
    double viewStart = 0.0;     // secondes au bord gauche
    double pxPerSecond = 120.0;
    float semitoneH = 20.0f;
    float topMidi = 79.0f;      // hauteur en haut de la vue

    // Interaction
    std::set<int> selection;
    enum class Drag { none, notes, pan, scrub } drag = Drag::none;
    int dragAnchor = -1;
    std::vector<float> dragStartShifts;
    juce::Point<float> downPos;
    double downViewStart = 0.0;
    float downTopMidi = 0.0f;
    int hover = -1;
};

} // namespace solfa
