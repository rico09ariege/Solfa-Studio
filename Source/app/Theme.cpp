// SPDX-License-Identifier: AGPL-3.0-or-later
#include "Theme.h"
#include "BinaryData.h"

namespace solfa::theme
{

static juce::Typeface::Ptr sansFace()
{
    static auto tf = juce::Typeface::createSystemTypefaceFor (BinaryData::SpaceGroteskVariable_ttf,
                                                              BinaryData::SpaceGroteskVariable_ttfSize);
    return tf;
}

static juce::Typeface::Ptr monoFace()
{
    static auto tf = juce::Typeface::createSystemTypefaceFor (BinaryData::JetBrainsMonoVariable_ttf,
                                                              BinaryData::JetBrainsMonoVariable_ttfSize);
    return tf;
}

juce::Font sans (float height, bool bold)
{
    auto opts = juce::FontOptions (sansFace()).withHeight (height);
    juce::Font f (opts);
    if (bold)
        f = f.withExtraKerningFactor (-0.01f).boldened();
    return f;
}

juce::Font mono (float height)
{
    return juce::Font (juce::FontOptions (monoFace()).withHeight (height));
}

LookAndFeel::LookAndFeel()
{
    setColour (juce::ResizableWindow::backgroundColourId, bg);
    setColour (juce::TextButton::buttonColourId, panel2);
    setColour (juce::TextButton::buttonOnColourId, accent);
    setColour (juce::Slider::trackColourId, accent);
    setColour (juce::TextButton::textColourOffId, text);
    setColour (juce::TextButton::textColourOnId, onAccent);
    setColour (juce::ComboBox::outlineColourId, line);
    setColour (juce::ComboBox::backgroundColourId, panel2);
    setColour (juce::ComboBox::textColourId, text);
    setColour (juce::ComboBox::arrowColourId, muted);
    setColour (juce::ComboBox::focusedOutlineColourId, accent2);
    setColour (juce::PopupMenu::backgroundColourId, panel);
    setColour (juce::PopupMenu::textColourId, text);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, accent);
    setColour (juce::PopupMenu::highlightedTextColourId, onAccent);
    setColour (juce::Slider::thumbColourId, text);
    setColour (juce::Slider::trackColourId, accent);
    setColour (juce::Slider::backgroundColourId, panel2);
    setColour (juce::Label::textColourId, text);
    setColour (juce::TooltipWindow::backgroundColourId, panel2);
    setColour (juce::TooltipWindow::textColourId, text);
    setColour (juce::TooltipWindow::outlineColourId, line);
    setColour (juce::AlertWindow::backgroundColourId, panel);
    setColour (juce::AlertWindow::textColourId, text);
    setColour (juce::AlertWindow::outlineColourId, line);
}

juce::Typeface::Ptr LookAndFeel::getTypefaceForFont (const juce::Font& f)
{
    if (f.getTypefaceName() == juce::Font::getDefaultSansSerifFontName())
        return sansFace();
    return LookAndFeel_V4::getTypefaceForFont (f);
}

void LookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour& base, bool over, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    const bool on = b.getToggleState();
    auto fill = on ? b.findColour (juce::TextButton::buttonOnColourId) : base;
    if (down)      fill = fill.brighter (0.12f);
    else if (over) fill = fill.brighter (0.06f);
    g.setColour (fill);
    g.fillRoundedRectangle (r, 9.0f);
    if (! on && fill.getAlpha() > 0)
    {
        g.setColour (line);
        g.drawRoundedRectangle (r, 9.0f, 1.0f);
    }
    if (b.hasKeyboardFocus (true))
    {
        g.setColour (accent2.withAlpha (0.8f));
        g.drawRoundedRectangle (r.reduced (1.0f), 8.0f, 1.5f);
    }
}

juce::Font LookAndFeel::getTextButtonFont (juce::TextButton&, int h)
{
    return sans (juce::jmin (15.0f, (float) h * 0.42f));
}

juce::Font LookAndFeel::getPopupMenuFont()
{
    return sans (15.0f);
}

void LookAndFeel::drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float,
                                    juce::Slider::SliderStyle, juce::Slider& slider)
{
    const bool bipolar = (bool) slider.getProperties().getWithDefault ("bipolar", false);
    if (! slider.isEnabled()) g.setOpacity (0.4f);
    const float cy = (float) y + (float) h * 0.5f;
    juce::Rectangle<float> track ((float) x, cy - 3.0f, (float) w, 6.0f);
    g.setColour (panel2);
    g.fillRoundedRectangle (track, 3.0f);
    g.setColour (line);
    g.drawRoundedRectangle (track, 3.0f, 1.0f);
    g.setColour (slider.findColour (juce::Slider::trackColourId)); // couleur du mode de travail
    if (bipolar)
    {
        const float mid = track.getCentreX();
        g.fillRoundedRectangle (juce::Rectangle<float> (std::min (mid, pos), track.getY(), std::abs (pos - mid), track.getHeight()), 3.0f);
        g.setColour (muted);
        g.fillRect (mid - 0.5f, track.getY() - 3.0f, 1.0f, track.getHeight() + 6.0f);
    }
    else
        g.fillRoundedRectangle (track.withRight (pos), 3.0f);
    g.setColour (text);
    const float r = w < 90 ? 6.0f : (h < 24 ? 7.0f : 8.0f);
    g.fillEllipse (pos - r, cy - r, r * 2.0f, r * 2.0f);
}

} // namespace solfa::theme
