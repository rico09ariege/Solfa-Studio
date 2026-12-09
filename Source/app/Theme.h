// Solfa Studio — thème « Nuit de studio »
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace solfa::theme
{
// Palette (validée sur la maquette)
inline const juce::Colour bg        { 0xff0b0e14 };
inline const juce::Colour panel     { 0xff121722 };
inline const juce::Colour panel2    { 0xff181e2b };
inline const juce::Colour line      { 0xff262e3e };
inline const juce::Colour grid      { 0xff161c27 };
inline const juce::Colour text      { 0xffe9edf4 };
inline const juce::Colour muted     { 0xff8f9aae };
inline const juce::Colour accent    { 0xffff8a3d }; // orange ambré : les notes
inline const juce::Colour accent2   { 0xff5cc8ff }; // cyan : la courbe de voix
inline const juce::Colour onAccent  { 0xff1a0d03 };
inline const juce::Colour laneWhite { 0xff0d1119 };
inline const juce::Colour laneBlack { 0xff0a0d13 };
inline const juce::Colour keyWhite  { 0xff1c2331 };
inline const juce::Colour keyBlack  { 0xff0e121a };
inline const juce::Colour ok        { 0xff4ade80 };

juce::Font sans (float height, bool bold = false);
juce::Font mono (float height);

class LookAndFeel : public juce::LookAndFeel_V4
{
public:
    LookAndFeel();
    juce::Typeface::Ptr getTypefaceForFont (const juce::Font&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
    juce::Font getTextButtonFont (juce::TextButton&, int buttonHeight) override;
    void drawLinearSlider (juce::Graphics&, int x, int y, int w, int h, float pos, float minPos, float maxPos,
                           juce::Slider::SliderStyle, juce::Slider&) override;
    juce::Font getPopupMenuFont() override;
};
} // namespace solfa::theme
