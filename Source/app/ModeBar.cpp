// Solfa Studio — barre des modes de travail
// SPDX-License-Identifier: AGPL-3.0-or-later
#include "ModeBar.h"
#include "Theme.h"

#include <cmath>

namespace solfa
{
using namespace solfa::theme;

static const ModeInfo kModes[modeCount] = {
    { "Éditeur", "Justesse & expression", "MODE ÉDITEUR", "Chaque note à sa place",
      "Corrige la justesse, garde la dérive naturelle, dose le vibrato.", 0xffff8a3d },
    { "Chœur", "Harmonies composées", "MODE CHŒUR", "Des voix qui chantent",
      "Chaque voix suit sa propre ligne, composée sur toute la phrase.", 0xffc4a1ff },
    { "Audio → MIDI", "Ta prise en notes", "AUDIO → MIDI", "Ta prise, en partition",
      "Des notes MIDI prêtes à rejouer sur un synthé ou un piano.", 0xff5cc8ff },
    { "Réglages", "Analyse & export", "RÉGLAGES", "Sous le capot",
      "Ce qui n'a pas besoin d'être sous tes yeux en permanence.", 0xffe9edf4 },
};

// Icônes (tracés SVG de la maquette, boîte 24 × 24)
static const char* kIcons[modeCount] = {
    "M3 15c3 0 3-6 6-6s3 8 6 8 3-5 6-5",
    "M8 18a3 3 0 1 1 0-6 3 3 0 0 1 0 6zM16 15a3 3 0 1 1 0-6 3 3 0 0 1 0 6zM11 15V4l8 2v6",
    "M4 6h5v12H4zM10 6h4v8h-4zM15 6h5v12h-5z",
    "M12 15a3 3 0 1 0 0-6 3 3 0 0 0 0 6zM19 12h2M3 12h2M12 3v2M12 19v2M17 7l1.5-1.5M5.5 18.5 7 17M17 17l1.5 1.5M5.5 5.5 7 7",
};

const ModeInfo& modeInfo (int m) { return kModes[juce::jlimit (0, (int) modeCount - 1, m)]; }
juce::Colour modeColour (int m) { return juce::Colour (modeInfo (m).colour); }
juce::Colour voiceColour (int v)
{
    static const juce::uint32 c[4] = { 0xffc4a1ff, 0xffff8ad8, 0xff7ee0b5, 0xffffd36b };
    return juce::Colour (c[juce::jlimit (0, 3, v)]);
}

ModeBar::ModeBar()
{
    for (int i = 0; i < modeCount; ++i)
        icons[(size_t) i] = juce::Drawable::parseSVGPath (kIcons[i]);
    colour = modeColour (mode);
    setTitle ("Modes");
    setTooltip (juce::String::fromUTF8 ("Modes de travail · touches 1 à 4"));
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

void ModeBar::setMode (int m, bool animate)
{
    m = juce::jlimit (0, (int) modeCount - 1, m);
    if (! animate) { pill = (float) m; colour = modeColour (m); }
    if (m == mode) { repaint(); return; }
    mode = m;
    repaint();
}

bool ModeBar::tick (float dt)
{
    bool moving = false;
    const float k = 1.0f - std::exp (-dt / 0.075f);
    if (std::abs ((float) mode - pill) > 0.001f) { pill += ((float) mode - pill) * k; moving = true; }
    else pill = (float) mode;
    const auto target = modeColour (mode);
    if (colour != target)
    {
        colour = colour.interpolatedWith (target, juce::jmax (k, 0.12f));
        if (std::abs (colour.getFloatRed() - target.getFloatRed()) + std::abs (colour.getFloatGreen() - target.getFloatGreen())
            + std::abs (colour.getFloatBlue() - target.getFloatBlue()) < 0.01f)
            colour = target;
        moving = true;
    }
    const float kh = 1.0f - std::exp (-dt / 0.08f);
    for (int i = 0; i < modeCount; ++i)
    {
        const float t = i == hover ? 1.0f : 0.0f;
        if (std::abs (t - hoverAmt[(size_t) i]) > 0.002f) { hoverAmt[(size_t) i] += (t - hoverAmt[(size_t) i]) * kh; moving = true; }
    }
    if (moving) repaint();
    return moving;
}

juce::Rectangle<float> ModeBar::segment (int i) const
{
    auto r = getLocalBounds().toFloat().reduced (4.0f);
    const float w = r.getWidth() / (float) modeCount;
    return { r.getX() + w * (float) i, r.getY(), w, r.getHeight() };
}

int ModeBar::segmentAt (juce::Point<float> p) const
{
    for (int i = 0; i < modeCount; ++i)
        if (segment (i).contains (p)) return i;
    return -1;
}

void ModeBar::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    g.setColour (bg);
    g.fillRoundedRectangle (r.reduced (0.5f), 16.0f);
    g.setColour (line);
    g.drawRoundedRectangle (r.reduced (0.5f), 16.0f, 1.0f);

    // Pastille du mode choisi : elle glisse et prend la couleur du mode
    const auto s0 = segment (0);
    const auto pr = s0.withX (s0.getX() + s0.getWidth() * pill);
    juce::Path pillPath;
    pillPath.addRoundedRectangle (pr, 12.0f);
    juce::DropShadow (colour.withAlpha (0.30f), 22, { 0, 8 }).drawForPath (g, pillPath);
    g.setColour (bg.interpolatedWith (colour, 0.13f));
    g.fillPath (pillPath);
    g.setColour (colour.withAlpha (0.35f));
    g.strokePath (pillPath, juce::PathStrokeType (3.0f));
    g.setColour (colour);
    g.strokePath (pillPath, juce::PathStrokeType (1.0f));

    const bool showHint = s0.getWidth() >= 140.0f;
    const bool showIcon = s0.getWidth() >= 104.0f;
    for (int i = 0; i < modeCount; ++i)
    {
        auto seg = segment (i).reduced (12.0f, 0.0f);
        const float sel = juce::jlimit (0.0f, 1.0f, 1.0f - std::abs (pill - (float) i));
        const auto ink = juce::Colour (0xffc7d0de).brighter (0.25f * hoverAmt[(size_t) i]).interpolatedWith (modeColour (i), sel);

        float textX = seg.getX();
        if (showIcon)
        {
            const auto ib = juce::Rectangle<float> (seg.getX(), seg.getCentreY() - 11.0f, 22.0f, 22.0f);
            g.setColour (ink);
            g.strokePath (icons[(size_t) i], juce::PathStrokeType (1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded),
                          juce::AffineTransform::scale (22.0f / 24.0f).translated (ib.getX(), ib.getY()));
            textX += 32.0f;
        }
        const auto tr = juce::Rectangle<float> (textX, seg.getY(), seg.getRight() - textX, seg.getHeight());
        g.setColour (ink);
        g.setFont (sans (14.0f, true));
        if (showHint)
        {
            g.drawText (juce::String::fromUTF8 (kModes[i].label), tr.withTrimmedBottom (tr.getHeight() * 0.5f - 1.0f).withTrimmedTop (6.0f),
                        juce::Justification::bottomLeft, true);
            g.setFont (sans (11.0f));
            g.setColour (juce::Colour (sel > 0.5f ? 0xffc7d0de : 0xff8f9aae));
            g.drawText (juce::String::fromUTF8 (kModes[i].hint), tr.withTrimmedTop (tr.getHeight() * 0.5f + 1.0f).withTrimmedBottom (6.0f),
                        juce::Justification::topLeft, true);
        }
        else
            g.drawText (juce::String::fromUTF8 (kModes[i].label), tr, juce::Justification::centredLeft, true);
    }
}

void ModeBar::mouseDown (const juce::MouseEvent& e)
{
    const int i = segmentAt (e.position);
    if (i < 0 || i == mode) return;
    setMode (i);
    if (onChange) onChange (i);
}

void ModeBar::mouseMove (const juce::MouseEvent& e)
{
    const int i = segmentAt (e.position);
    if (i != hover) { hover = i; repaint(); }
}

void ModeBar::mouseExit (const juce::MouseEvent&)
{
    hover = -1;
    repaint();
}

} // namespace solfa
