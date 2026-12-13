// Solfa Studio — barre des modes de travail : Éditeur · Chœur · Audio → MIDI · Réglages
// Une pastille glisse sous le mode choisi et prend sa couleur.
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <array>

namespace solfa
{

enum Mode { modeEditor = 0, modeChoir = 1, modeMidi = 2, modeSettings = 3, modeCount = 4 };

struct ModeInfo
{
    const char* label;   // UTF-8
    const char* hint;    // UTF-8
    const char* kicker;  // UTF-8 (petit titre en capitales dans l'inspecteur)
    const char* title;
    const char* desc;
    juce::uint32 colour;
};

/** Description et couleur de chaque mode (validées sur la maquette). */
const ModeInfo& modeInfo (int mode);
juce::Colour modeColour (int mode);
/** Couleur de chaque voix du chœur : tierce ↑ violet, quinte ↑ rose, tierce ↓ menthe, octave ↑ or. */
juce::Colour voiceColour (int voice);

class ModeBar : public juce::Component, public juce::SettableTooltipClient
{
public:
    ModeBar();

    void setMode (int m, bool animate = true);
    int getMode() const noexcept { return mode; }
    /** Couleur courante (animée pendant le changement de mode). */
    juce::Colour currentColour() const noexcept { return colour; }
    std::function<void (int)> onChange;

    /** Avance les animations ; renvoie vrai si quelque chose bouge encore. */
    bool tick (float dt);

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;

private:
    juce::Rectangle<float> segment (int i) const;
    int segmentAt (juce::Point<float> p) const;

    int mode = modeEditor, hover = -1;
    float pill = 0.0f;                    // position animée de la pastille (index fractionnaire)
    std::array<float, modeCount> hoverAmt {};
    juce::Colour colour;
    std::array<juce::Path, modeCount> icons;
};

} // namespace solfa
