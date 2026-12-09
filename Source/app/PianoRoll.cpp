// SPDX-License-Identifier: AGPL-3.0-or-later
#include "PianoRoll.h"
#include "Theme.h"

#include <cmath>

namespace solfa
{
using namespace theme;

juce::String noteName (int midi)
{
    static const char* names[] = { "Do", "Do#", "Ré", "Ré#", "Mi", "Fa", "Fa#", "Sol", "Sol#", "La", "La#", "Si" };
    const int pc = ((midi % 12) + 12) % 12;
    const int octave = (int) std::floor (midi / 12.0) - 2; // Do3 = 60 (convention française)
    return juce::String (juce::CharPointer_UTF8 (names[pc])) + juce::String (octave);
}

static bool isBlackKey (int midi)
{
    const int pc = ((midi % 12) + 12) % 12;
    return pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10;
}

PianoRoll::PianoRoll (Session& s) : session (s)
{
    setWantsKeyboardFocus (false);
    setOpaque (true);
}

juce::Rectangle<float> PianoRoll::gridArea() const
{
    return getLocalBounds().toFloat().withTrimmedLeft ((float) keysWidth).withTrimmedTop ((float) rulerHeight);
}

double PianoRoll::xToSeconds (float x) const { return viewStart + (double) (x - gridArea().getX()) / pxPerSecond; }
float PianoRoll::secondsToX (double s) const { return gridArea().getX() + (float) ((s - viewStart) * pxPerSecond); }
float PianoRoll::pitchToY (float midi) const { return gridArea().getY() + (topMidi - midi) * semitoneH; }
float PianoRoll::yToPitch (float y) const { return topMidi - (y - gridArea().getY()) / semitoneH; }

void PianoRoll::refresh()
{
    const auto v = session.getNotesVersion();
    if (v == version && drag != Drag::notes)
        return;
    const bool firstLoad = notes.empty();
    version = v;
    if (drag == Drag::notes)
        return; // on garde l'aperçu local pendant le glisser
    notes = session.getNotes();
    frames = session.getFrames();
    maxLevel = 1.0e-6f;
    for (auto& n : notes)
        maxLevel = std::max (maxLevel, n.level);
    for (auto it = selection.begin(); it != selection.end();)
        it = (*it >= (int) notes.size()) ? selection.erase (it) : std::next (it);
    if (firstLoad && ! notes.empty())
        fitAll();
    repaint();
}

void PianoRoll::fitAll()
{
    const double sr = session.getSampleRate();
    const double dur = std::max (1.0, (double) session.getLength() / sr);
    const float w = std::max (100.0f, gridArea().getWidth());
    pxPerSecond = (double) w / (dur * 1.02);
    viewStart = 0.0;

    float lo = 127.0f, hi = 0.0f;
    for (auto& n : notes)
    {
        lo = std::min (lo, n.editedPitch());
        hi = std::max (hi, n.editedPitch());
    }
    if (notes.empty()) { lo = 48.0f; hi = 72.0f; }
    const float span = std::max (12.0f, hi - lo + 6.0f);
    semitoneH = juce::jlimit (8.0f, 40.0f, gridArea().getHeight() / span);
    const float visible = gridArea().getHeight() / semitoneH;
    topMidi = (hi + lo) * 0.5f + visible * 0.5f;
    clampView();
    repaint();
}

void PianoRoll::clampView()
{
    const double dur = (double) session.getLength() / session.getSampleRate();
    const double visible = (double) gridArea().getWidth() / pxPerSecond;
    viewStart = juce::jlimit (0.0, std::max (0.0, dur - visible * 0.5), viewStart);
    topMidi = juce::jlimit (24.0f + gridArea().getHeight() / semitoneH, 108.0f, topMidi);
}

void PianoRoll::zoomTime (float factor, float anchorX)
{
    const double anchorSec = xToSeconds (anchorX);
    pxPerSecond = juce::jlimit (5.0, 4000.0, pxPerSecond * factor);
    viewStart = anchorSec - (double) (anchorX - gridArea().getX()) / pxPerSecond;
    clampView();
    repaint();
}

void PianoRoll::selectAll()
{
    selection.clear();
    for (int i = 0; i < (int) notes.size(); ++i) selection.insert (i);
    if (onSelectionChanged) onSelectionChanged();
    repaint();
}

void PianoRoll::selectOnly (int index)
{
    selection.clear();
    if (index >= 0 && index < (int) notes.size()) selection.insert (index);
    if (onSelectionChanged) onSelectionChanged();
    repaint();
}

void PianoRoll::clearSelection()
{
    selection.clear();
    if (onSelectionChanged) onSelectionChanged();
    repaint();
}

juce::Rectangle<float> PianoRoll::blobBounds (const Note& n, bool original) const
{
    const double sr = session.getSampleRate();
    const float x1 = secondsToX ((double) n.start / sr);
    const float x2 = secondsToX ((double) n.end / sr);
    const float lvl = juce::jlimit (0.0f, 1.0f, n.level / maxLevel);
    const float h = juce::jlimit (8.0f, semitoneH * 0.95f, semitoneH * (0.45f + 0.55f * std::sqrt (lvl)));
    const float cy = pitchToY (original ? n.pitchCenter : n.editedPitch());
    return { x1, cy - h * 0.5f, std::max (3.0f, x2 - x1 - 1.0f), h };
}

int PianoRoll::hitNote (juce::Point<float> p) const
{
    for (int i = (int) notes.size() - 1; i >= 0; --i)
        if (blobBounds (notes[(size_t) i]).expanded (0.0f, 3.0f).contains (p))
            return i;
    return -1;
}

void PianoRoll::resized()
{
    clampView();
}

//==============================================================================
void PianoRoll::paint (juce::Graphics& g)
{
    g.fillAll (bg);
    const auto area = gridArea();
    const double sr = session.getSampleRate();

    // ---- Lignes de hauteur -----------------------------------------------
    const int midiTop = (int) std::ceil (topMidi);
    const int midiBottom = (int) std::floor (yToPitch (area.getBottom()));
    for (int m = midiTop; m >= midiBottom - 1; --m)
    {
        const float y = pitchToY ((float) m + 0.5f);
        g.setColour (isBlackKey (m) ? laneBlack : laneWhite);
        g.fillRect (area.getX(), y, area.getWidth(), semitoneH);
        g.setColour (((m % 12) + 12) % 12 == 0 ? line : grid);
        g.drawHorizontalLine ((int) (y + semitoneH), area.getX(), area.getRight());
    }

    // ---- Grille de temps --------------------------------------------------
    static const double steps[] = { 0.1, 0.25, 0.5, 1, 2, 5, 10, 15, 30, 60, 120 };
    double step = 120;
    for (double s : steps)
        if (s * pxPerSecond >= 90.0) { step = s; break; }
    const double t0 = std::floor (viewStart / step) * step;
    const double t1 = xToSeconds (area.getRight());
    g.setColour (grid.brighter (0.15f));
    for (double t = t0; t <= t1; t += step)
        g.drawVerticalLine ((int) secondsToX (t), area.getY(), area.getBottom());

    // ---- Notes ------------------------------------------------------------
    g.saveState();
    g.reduceClipRegion (area.toNearestInt());

    for (int i = 0; i < (int) notes.size(); ++i)
    {
        const auto& n = notes[(size_t) i];
        auto b = blobBounds (n);
        if (b.getRight() < area.getX() || b.getX() > area.getRight())
            continue;
        const bool sel = selection.count (i) > 0;

        if (n.isEdited())
        {
            auto o = blobBounds (n, true);
            juce::Path p;
            p.addRoundedRectangle (o, o.getHeight() * 0.5f);
            juce::PathStrokeType st (1.5f);
            const float dashes[] = { 4.0f, 3.0f };
            juce::Path dashed;
            st.createDashedStroke (dashed, p, dashes, 2);
            g.setColour (muted.withAlpha (0.8f));
            g.fillPath (dashed);
            g.drawLine (o.getCentreX(), o.getCentreY(), b.getCentreX(), b.getCentreY(), 1.0f);
        }

        g.setColour (accent.withAlpha (sel ? 1.0f : (i == hover ? 0.95f : 0.85f)));
        g.fillRoundedRectangle (b, b.getHeight() * 0.5f);
        if (sel)
        {
            g.setColour (accent2.withAlpha (0.25f));
            g.drawRoundedRectangle (b.expanded (3.0f), b.getHeight() * 0.5f + 3.0f, 3.0f);
            g.setColour (accent2);
            g.drawRoundedRectangle (b, b.getHeight() * 0.5f, 2.0f);
        }
    }

    // ---- Courbe de la voix (hauteur réelle, décalée comme la note) ---------
    for (const auto& n : notes)
    {
        juce::Path curve;
        bool started = false;
        for (int f = n.firstFrame; f <= n.lastFrame && f < (int) frames.size(); ++f)
        {
            const auto& fr = frames[(size_t) f];
            if (! fr.voiced) { started = false; continue; }
            const float x = secondsToX ((double) fr.sample / sr);
            const float y = pitchToY (fr.midi + n.shift);
            if (! started) { curve.startNewSubPath (x, y); started = true; }
            else curve.lineTo (x, y);
        }
        g.setColour (bg.withAlpha (0.55f));
        g.strokePath (curve, juce::PathStrokeType (3.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (accent2);
        g.strokePath (curve, juce::PathStrokeType (1.7f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    // ---- Étiquette de la note sélectionnée (au-dessus du blob) -------------
    if (selection.size() == 1 && *selection.begin() < (int) notes.size())
    {
        const auto& n = notes[(size_t) *selection.begin()];
        const auto b = blobBounds (n);
        const int nearest = (int) std::lround (n.editedPitch());
        const int cents = juce::roundToInt ((n.editedPitch() - (float) nearest) * 100.0f);
        const auto label = noteName (nearest) + (cents == 0 ? juce::String() : (cents > 0 ? " +" : juce::String::fromUTF8 (" −")) + juce::String (std::abs (cents)));
        g.setFont (mono (11.5f));
        const float w = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), label) + 14.0f;
        juce::Rectangle<float> chip (b.getX(), b.getY() - 24.0f, w, 19.0f);
        g.setColour (accent2);
        g.fillRoundedRectangle (chip, 5.0f);
        g.setColour (bg);
        g.drawText (label, chip, juce::Justification::centred, false);
    }

    // ---- Tête de lecture -------------------------------------------------
    const float px = secondsToX ((double) session.playhead.load() / sr);
    g.setColour (text.withAlpha (0.9f));
    g.fillRect (px - 1.0f, area.getY(), 2.0f, area.getHeight());
    g.restoreState();

    // ---- Règle de temps ----------------------------------------------------
    auto ruler = getLocalBounds().toFloat().withHeight ((float) rulerHeight).withTrimmedLeft ((float) keysWidth);
    g.setColour (panel);
    g.fillRect (ruler);
    g.setColour (line);
    g.drawHorizontalLine (rulerHeight - 1, ruler.getX(), ruler.getRight());
    g.setFont (mono (11.0f));
    for (double t = t0; t <= t1; t += step)
    {
        const float x = secondsToX (t);
        if (x < ruler.getX()) continue;
        g.setColour (line);
        g.drawVerticalLine ((int) x, ruler.getY() + 14.0f, ruler.getBottom());
        const int mins = (int) (t / 60.0);
        const double secs = t - mins * 60.0;
        const auto label = juce::String (mins) + ":" + (secs < 10.0 ? "0" : "") + juce::String (secs, step < 1.0 ? 1 : 0);
        g.setColour (muted);
        g.drawText (label, juce::Rectangle<float> (x + 4.0f, ruler.getY(), 60.0f, 16.0f), juce::Justification::centredLeft, false);
    }
    juce::Path tri;
    tri.addTriangle (px - 6.0f, ruler.getY() + 2.0f, px + 6.0f, ruler.getY() + 2.0f, px, ruler.getY() + 12.0f);
    if (px >= ruler.getX()) { g.setColour (text); g.fillPath (tri); }

    // ---- Clavier ------------------------------------------------------------
    auto keys = getLocalBounds().toFloat().withWidth ((float) keysWidth).withTrimmedTop ((float) rulerHeight);
    g.setColour (panel);
    g.fillRect (getLocalBounds().toFloat().withWidth ((float) keysWidth).withHeight ((float) rulerHeight));
    g.saveState();
    g.reduceClipRegion (keys.toNearestInt());
    for (int m = midiTop; m >= midiBottom - 1; --m)
    {
        const float y = pitchToY ((float) m + 0.5f);
        const bool black = isBlackKey (m);
        g.setColour (black ? keyBlack : keyWhite);
        g.fillRect (keys.getX(), y, keys.getWidth(), semitoneH);
        g.setColour (line);
        g.drawHorizontalLine ((int) (y + semitoneH), keys.getX(), keys.getRight());
        const bool label = ((m % 12) + 12) % 12 == 0 || (! black && semitoneH >= 15.0f);
        if (label)
        {
            g.setColour (black ? muted : text.withAlpha (((m % 12) + 12) % 12 == 0 ? 1.0f : 0.7f));
            g.setFont (mono (juce::jmin (11.0f, semitoneH * 0.7f)));
            g.drawText (noteName (m), juce::Rectangle<float> (keys.getX(), y, keys.getWidth() - 8.0f, semitoneH),
                        juce::Justification::centredRight, false);
        }
    }
    g.restoreState();
    g.setColour (line);
    g.drawVerticalLine (keysWidth - 1, 0.0f, (float) getHeight());
}

//==============================================================================
void PianoRoll::mouseMove (const juce::MouseEvent& e)
{
    const int h = hitNote (e.position);
    if (h != hover) { hover = h; repaint(); }
    setMouseCursor (h >= 0 ? juce::MouseCursor::UpDownResizeCursor : juce::MouseCursor::NormalCursor);
}

void PianoRoll::mouseDown (const juce::MouseEvent& e)
{
    downPos = e.position;
    downViewStart = viewStart;
    downTopMidi = topMidi;
    const double sr = session.getSampleRate();

    if (e.position.y < (float) rulerHeight && e.position.x > (float) keysWidth)
    {
        drag = Drag::scrub;
        session.playhead = (int64_t) juce::jlimit (0.0, (double) session.getLength(), xToSeconds (e.position.x) * sr);
        repaint();
        return;
    }

    const int h = hitNote (e.position);
    if (h >= 0)
    {
        if (e.mods.isShiftDown())
        {
            if (selection.count (h)) selection.erase (h); else selection.insert (h);
        }
        else if (! selection.count (h))
        {
            selection = { h };
        }
        if (onSelectionChanged) onSelectionChanged();

        if (selection.count (h))
        {
            drag = Drag::notes;
            dragAnchor = h;
            dragStartShifts.clear();
            for (auto& n : notes) dragStartShifts.push_back (n.shift);
        }
        repaint();
        return;
    }

    if (! e.mods.isShiftDown() && ! selection.empty())
        clearSelection();
    drag = Drag::pan;
    setMouseCursor (juce::MouseCursor::DraggingHandCursor);
}

void PianoRoll::mouseDrag (const juce::MouseEvent& e)
{
    const double sr = session.getSampleRate();
    switch (drag)
    {
        case Drag::scrub:
            session.playhead = (int64_t) juce::jlimit (0.0, (double) session.getLength(), xToSeconds (e.position.x) * sr);
            repaint();
            break;

        case Drag::pan:
            viewStart = downViewStart - (double) (e.position.x - downPos.x) / pxPerSecond;
            topMidi = downTopMidi + (e.position.y - downPos.y) / semitoneH;
            clampView();
            repaint();
            break;

        case Drag::notes:
        {
            if (dragAnchor < 0 || dragAnchor >= (int) notes.size()) break;
            const float raw = -(e.position.y - downPos.y) / semitoneH;
            const auto& a = notes[(size_t) dragAnchor];
            const float startPitch = a.pitchCenter + dragStartShifts[(size_t) dragAnchor];
            float delta = raw;
            // Par défaut : la note s'aimante aux demi-tons. Alt (ou Ctrl) : réglage fin libre.
            if (! (e.mods.isAltDown() || e.mods.isCtrlDown() || e.mods.isCommandDown()))
                delta = std::round (startPitch + raw) - startPitch;
            for (int i : selection)
                if (i < (int) notes.size())
                    notes[(size_t) i].shift = juce::jlimit (-24.0f, 24.0f, dragStartShifts[(size_t) i] + delta);
            if (onSelectionChanged) onSelectionChanged();
            repaint();
            break;
        }
        case Drag::none: break;
    }
}

void PianoRoll::mouseUp (const juce::MouseEvent&)
{
    if (drag == Drag::notes)
    {
        std::vector<int> idx;
        std::vector<float> vals;
        for (int i : selection)
            if (i < (int) notes.size() && std::abs (notes[(size_t) i].shift - dragStartShifts[(size_t) i]) > 1.0e-5f)
            {
                idx.push_back (i);
                vals.push_back (notes[(size_t) i].shift);
            }
        drag = Drag::none;
        if (! idx.empty())
        {
            // on remet l'état d'avant pour que l'annulation enregistre le bon « avant »
            for (int i : idx) notes[(size_t) i].shift = dragStartShifts[(size_t) i];
            session.setShifts (idx, vals, true, juce::String::fromUTF8 ("Déplacer la note"));
        }
    }
    drag = Drag::none;
    setMouseCursor (hover >= 0 ? juce::MouseCursor::UpDownResizeCursor : juce::MouseCursor::NormalCursor);
}

void PianoRoll::mouseDoubleClick (const juce::MouseEvent& e)
{
    const int h = hitNote (e.position);
    if (h < 0) return;
    if (! selection.count (h)) selection = { h };
    std::vector<int> idx;
    std::vector<float> vals;
    for (int i : selection)
    {
        const auto& n = notes[(size_t) i];
        idx.push_back (i);
        vals.push_back (std::round (n.editedPitch()) - n.pitchCenter); // juste au demi-ton
    }
    session.setShifts (idx, vals, true, "Corriger la justesse");
    if (onSelectionChanged) onSelectionChanged();
}

void PianoRoll::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    if (e.mods.isCtrlDown() || e.mods.isCommandDown())
    {
        zoomTime (std::pow (1.15f, w.deltaY * 6.0f), e.position.x);
        return;
    }
    if (e.mods.isAltDown())
    {
        const float anchorPitch = yToPitch (e.position.y);
        semitoneH = juce::jlimit (8.0f, 48.0f, semitoneH * std::pow (1.12f, w.deltaY * 6.0f));
        topMidi = anchorPitch + (e.position.y - gridArea().getY()) / semitoneH;
        clampView();
        repaint();
        return;
    }
    if (e.mods.isShiftDown() || std::abs (w.deltaX) > std::abs (w.deltaY))
        viewStart -= (double) (w.deltaX != 0.0f ? w.deltaX : w.deltaY) * 300.0 / pxPerSecond;
    else
        topMidi += w.deltaY * 12.0f;
    clampView();
    repaint();
}

void PianoRoll::mouseMagnify (const juce::MouseEvent& e, float scale)
{
    zoomTime (scale, e.position.x);
}

} // namespace solfa
