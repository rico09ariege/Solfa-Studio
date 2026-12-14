// SPDX-License-Identifier: AGPL-3.0-or-later
#include "PianoRoll.h"
#include "Theme.h"
#include "Scale.h"
#include "Choir.h"
#include "ModeBar.h"

#include <cmath>

namespace solfa
{
using namespace theme;

juce::String noteName (int midi)
{
    static const char* names[] = { "Do", "Do#", "Ré", "Ré#", "Mi", "Fa", "Fa#", "Sol", "Sol#", "La", "La#", "Si" };
    const int pc = ((midi % 12) + 12) % 12;
    const int octave = (int) std::floor (midi / 12.0) - 2; // Do3 = 60 (convention française)
    return juce::String::fromUTF8 (names[pc]) + juce::String (octave);
}

static bool isBlackKey (int midi)
{
    const int pc = ((midi % 12) + 12) % 12;
    return pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10;
}

static float smoothFactor (float dt, float tau) { return 1.0f - std::exp (-dt / tau); }
static float easeOut (float x) { x = juce::jlimit (0.0f, 1.0f, x); return 1.0f - (1.0f - x) * (1.0f - x) * (1.0f - x); }

PianoRoll::PianoRoll (Session& s) : session (s)
{
    setOpaque (true);
}

juce::Rectangle<float> PianoRoll::gridArea() const
{
    return getLocalBounds().toFloat().withTrimmedLeft ((float) keysWidth).withTrimmedTop ((float) rulerHeight);
}

double PianoRoll::xToSeconds (float x) const { return view.start + (double) (x - gridArea().getX()) / view.pxPerSec; }
float PianoRoll::secondsToX (double s) const { return gridArea().getX() + (float) ((s - view.start) * view.pxPerSec); }
float PianoRoll::pitchToY (float pitch) const { return gridArea().getY() + (view.topMidi - pitch) * view.semitoneH; }
float PianoRoll::yToPitch (float y) const { return view.topMidi - (y - gridArea().getY()) / view.semitoneH; }

//==============================================================================
PianoRoll::View PianoRoll::clamped (View v) const
{
    const auto area = gridArea();
    const double dur = (double) session.getLength() / session.getSampleRate();
    v.pxPerSec = juce::jlimit (5.0, 4000.0, v.pxPerSec);
    v.semitoneH = juce::jlimit (8.0f, 48.0f, v.semitoneH);
    const double visible = (double) area.getWidth() / v.pxPerSec;
    v.start = juce::jlimit (0.0, std::max (0.0, dur - visible * 0.5), v.start);
    v.topMidi = juce::jlimit (24.0f + area.getHeight() / v.semitoneH, 108.0f, v.topMidi);
    return v;
}

void PianoRoll::setTarget (View v, bool immediate)
{
    target = clamped (v);
    if (immediate)
        view = target;
    repaint();
}

void PianoRoll::refresh()
{
    const auto v = session.getNotesVersion();
    if (v == version || drag == Drag::notes)
        return; // pendant un glisser, on garde l'aperçu local
    version = v;

    auto fresh = session.getNotes();
    const bool newAnalysis = session.getAnalysisId() != seenAnalysis;
    seenAnalysis = session.getAnalysisId();
    const bool relayout = ! newAnalysis && fresh.size() != notes.size(); // coupe / recollage / annulation
    std::vector<float> oldAnim = animPitch, oldAppear = appear;
    std::vector<int64_t> oldStarts;
    for (auto& n : notes) oldStarts.push_back (n.start);
    notes = std::move (fresh);
    frames = session.getFrames();
    maxLevel = 1.0e-6f;
    for (auto& n : notes)
        maxLevel = std::max (maxLevel, n.level);
    maxFrameRms = 1.0e-6f;
    for (auto& f : frames)
        maxFrameRms = std::max (maxFrameRms, f.rms);

    const size_t N = notes.size();
    if (newAnalysis)
    {
        animPitch.resize (N);
        appear.resize (N);
        selGlow.assign (N, 0.0f);
        hoverGlow.assign (N, 0.0f);
        animFlatten.assign (N, 0.0f);
        for (size_t i = 0; i < N; ++i)
        {
            animPitch[i] = notes[i].editedPitch();
            appear[i] = -0.012f * (float) std::min<size_t> (i, 60); // apparition en cascade
        }
        selection.clear();
        if (onSelectionChanged) onSelectionChanged();
        if (N > 0) fitAll (false);
    }
    else if (relayout)
    {
        // Même prise, notes coupées ou recollées : on garde la vue et les animations
        // des notes qui n'ont pas bougé, les nouvelles parties apparaissent sur place.
        animPitch.assign (N, 0.0f);
        appear.assign (N, 1.0f);
        selGlow.assign (N, 0.0f);
        hoverGlow.assign (N, 0.0f);
        animFlatten.assign (N, 0.0f);
        for (size_t i = 0; i < N; ++i)
        {
            animPitch[i] = notes[i].editedPitch();
            for (size_t j = 0; j < oldStarts.size(); ++j)
                if (oldStarts[j] == notes[i].start && j < oldAnim.size()) { animPitch[i] = oldAnim[j]; break; }
        }
        selection.clear();
        if (hasPendingSelection)
            for (int i : pendingSelection) if (i >= 0 && i < (int) N) selection.insert (i);
        hasPendingSelection = false;
        hover = -1;
        if (onSelectionChanged) onSelectionChanged();
    }
    // une sélection qui pointerait hors de la liste (annulation…) est nettoyée
    for (auto it = selection.begin(); it != selection.end();)
        it = (*it >= (int) N) ? selection.erase (it) : std::next (it);
    repaint();
}

void PianoRoll::cutNoteAt (int index, float x)
{
    if (index < 0 || index >= (int) notes.size()) return;
    const auto at = (int64_t) std::llround (xToSeconds (x) * session.getSampleRate());
    juce::String why;
    pendingSelection = { index + 1 }; // on sélectionne la fin, celle qu'on veut souvent retoucher
    hasPendingSelection = true;
    if (! session.splitNote (index, at, why))
    {
        hasPendingSelection = false;
        if (onMessage) onMessage (why);
        return;
    }
    if (onMessage) onMessage (juce::String::fromUTF8 ("Note coupée en deux · Ctrl+Z pour annuler"));
}

void PianoRoll::mergeNotes (int first)
{
    juce::String why;
    pendingSelection = { first };
    hasPendingSelection = true;
    if (! session.mergeWithNext (first, why))
    {
        hasPendingSelection = false;
        if (onMessage) onMessage (why);
        return;
    }
    if (onMessage) onMessage (juce::String::fromUTF8 ("Notes recollées · Ctrl+Z pour annuler"));
}

void PianoRoll::cutAtMouse()
{
    const auto p = getMouseXYRelative().toFloat();
    if (rollMode != 0)
    {
        if (onMessage) onMessage (juce::String::fromUTF8 ("La coupe des notes se fait dans le mode Éditeur (touche 1)."));
        return;
    }
    const int h = hitNote (p);
    if (h < 0)
    {
        if (onMessage) onMessage (juce::String::fromUTF8 ("Place la souris sur une note, à l'endroit où couper, puis appuie sur C."));
        return;
    }
    cutNoteAt (h, p.x);
}

void PianoRoll::showNoteMenu (int index, float x)
{
    juce::PopupMenu m;
    m.addSectionHeader (juce::String::fromUTF8 ("Note"));
    m.addItem (1, juce::String::fromUTF8 ("Couper la note ici (C)"));
    m.addItem (2, juce::String::fromUTF8 ("Recoller avec la note suivante"), index + 1 < (int) notes.size());
    m.addItem (3, juce::String::fromUTF8 ("Recoller avec la note précédente"), index > 0);
    juce::Component::SafePointer<PianoRoll> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this)
                                               .withTargetScreenArea ({ getScreenX() + (int) x, getMouseXYRelative().y + getScreenY(), 1, 1 }),
                     [safe, index, x] (int r)
                     {
                         if (safe == nullptr) return;
                         if (r == 1) safe->cutNoteAt (index, x);
                         else if (r == 2) safe->mergeNotes (index);
                         else if (r == 3) safe->mergeNotes (index - 1);
                     });
}

void PianoRoll::tick (float dt)
{
    dt = juce::jlimit (0.0f, 0.1f, dt);
    time += dt;
    bool moving = false;

    // ---- Vue ---------------------------------------------------------------
    const float kv = smoothFactor (dt, 0.085f);
    auto approach = [&] (auto& cur, auto tgt, double eps)
    {
        if (std::abs ((double) (tgt - cur)) > eps) { cur += (tgt - cur) * kv; moving = true; }
        else cur = tgt;
    };
    approach (view.start, target.start, 1.0e-4);
    {
        double lc = std::log (view.pxPerSec), lt = std::log (target.pxPerSec);
        approach (lc, lt, 1.0e-4);
        view.pxPerSec = std::exp (lc);
    }
    approach (view.semitoneH, target.semitoneH, 1.0e-3f);
    approach (view.topMidi, target.topMidi, 1.0e-3f);

    // ---- Notes -------------------------------------------------------------
    const float kp = smoothFactor (dt, 0.06f), kg = smoothFactor (dt, 0.09f);
    for (size_t i = 0; i < notes.size() && i < animPitch.size(); ++i)
    {
        const float tp = session.listenEdited.load() ? notes[i].editedPitch() : notes[i].pitchCenter;
        if (std::abs (tp - animPitch[i]) > 1.0e-3f) { animPitch[i] += (tp - animPitch[i]) * kp; moving = true; }
        else animPitch[i] = tp;
        const float tf = session.listenEdited.load() ? notes[i].driftFlatten : 0.0f;
        if (i < animFlatten.size() && std::abs (tf - animFlatten[i]) > 1.0e-3f) { animFlatten[i] += (tf - animFlatten[i]) * kp; moving = true; }
        if (appear[i] < 1.0f) { appear[i] = std::min (1.0f, appear[i] + dt / 0.32f); moving = true; }
        const float ts = selection.count ((int) i) ? 1.0f : 0.0f;
        if (std::abs (ts - selGlow[i]) > 1.0e-3f) { selGlow[i] += (ts - selGlow[i]) * kg; moving = true; }
        const float th = (int) i == hover ? 1.0f : 0.0f;
        if (std::abs (th - hoverGlow[i]) > 1.0e-3f) { hoverGlow[i] += (th - hoverGlow[i]) * kg; moving = true; }
    }

    // ---- Tête de lecture et défilement automatique ------------------------
    // La position vient du moteur audio avec l'instant exact où le bloc est parti vers la
    // carte son : on avance à partir de cet instant (et non de celui où l'écran le remarque),
    // en retirant l'avance du bloc, plus le réglage « décalage du curseur ».
    int64_t ph = 0;
    int phBlock = 0;
    double phStamp = 0.0;
    session.readPlayhead (ph, phBlock, phStamp);
    const double sr = std::max (1.0, session.getSampleRate());
    const double nowMs = juce::Time::getMillisecondCounterHiRes();
    const double since = (nowMs - phStamp) * 0.001;
    const bool running = phStamp > 0.0 && since >= 0.0 && since < 0.25;
    {
        double t = (double) ph / sr;
        if (running)
        {
            t += since - (double) phBlock / sr + session.cursorOffsetMs.load() * 0.001;
            // petites irrégularités d'arrivée des blocs : on ne recule jamais de quelques millisecondes
            if (ph == lastPlayhead || (t < shownPlayhead && shownPlayhead - t < 0.04)) t = std::max (t, shownPlayhead);
        }
        lastPlayhead = ph;
        shownPlayhead = std::max (0.0, t);
    }
    bool playheadMoved = false;
    if (running && drag == Drag::none)
    {
        const double t = visualPlayheadSeconds();
        const double visible = (double) gridArea().getWidth() / target.pxPerSec;
        if (t > target.start + visible * 0.88 || t < target.start)
        {
            View v = target;
            v.start = t - visible * 0.12;
            setTarget (v, false);
            moving = true;
        }
        playheadMoved = true;
    }
    if (! running && std::abs (secondsToX (shownPlayhead) - lastPlayheadX) > 0.5f) playheadMoved = true; // déplacé à l'arrêt

    // ---- Chœur : les fantômes glissent vers leurs nouvelles hauteurs -------
    if (session.getChoirLinesVersion() != seenChoirLines)
    {
        seenChoirLines = session.getChoirLinesVersion();
        choirCache = session.getChoirLines();
        moving = true;
    }
    if (session.getChoirLocksVersion() != seenLocks || lockNotes != notes.size())
    {
        seenLocks = session.getChoirLocksVersion();
        lockNotes = notes.size();
        lockCache = Session::locksPerNote (session.getChoirLocks(), notes, session.getSampleRate());
        moving = true;
    }
    {
        // Fondu entre les modes
        const float tl = rollMode == 0 ? 1.0f : (rollMode == 1 ? 0.38f : 0.22f);
        const float tg = rollMode == 0 ? 0.45f : (rollMode == 1 ? 1.0f : 0.0f);
        const float tm = rollMode == 2 ? 1.0f : 0.0f;
        const float km = smoothFactor (dt, 0.08f);
        for (auto [cur, tgt] : { std::pair<float*, float> { &leadAmt, tl }, { &ghostAmt, tg }, { &midiAmt, tm } })
        {
            if (std::abs (tgt - *cur) > 0.002f) { *cur += (tgt - *cur) * km; moving = true; }
            else *cur = tgt;
        }
    }
    refreshMidi();
    for (auto it = choirSel.begin(); it != choirSel.end();)   // notes coupées / recollées : sélection nettoyée
        it = (it->second >= (int) notes.size()) ? choirSel.erase (it) : std::next (it);
    updateGhostTargets();
    const float kc = smoothFactor (dt, 0.07f);
    for (int v = 0; v < 4; ++v)
    {
        auto& anim = ghostAnim[(size_t) v];
        const auto& tgt = ghostTarget[(size_t) v];
        if (anim.size() != tgt.size()) anim.assign (tgt.size(), -1.0f);
        for (size_t i = 0; i < tgt.size(); ++i)
        {
            if (tgt[i] < 0) { anim[i] = -1.0f; continue; }
            if (anim[i] < 0.0f) { anim[i] = (float) tgt[i]; moving = true; continue; } // apparition : sur place
            const float d = (float) tgt[i] - anim[i];
            if (std::abs (d) > 1.0e-3f) { anim[i] += d * kc; moving = true; }
            else anim[i] = (float) tgt[i];
        }
    }

    if (moving)
        repaint();
    else if (playheadMoved)
    {
        // Seul le curseur bouge : on ne redessine que sa bande (ancienne et nouvelle position)
        const float nx = secondsToX (shownPlayhead);
        auto strip = [&] (float x) { return juce::Rectangle<int> ((int) std::floor (x) - 9, 0, 19, getHeight()); };
        if (lastPlayheadX >= 0.0f) repaint (strip (lastPlayheadX));
        repaint (strip (nx));
    }
}

void PianoRoll::setMode (int m)
{
    m = juce::jlimit (0, 2, m);
    if (m == rollMode) return;
    rollMode = m;
    if (drag == Drag::midi) { midi = midiStart; midiDrag = MidiDrag::none; previewMidi (-1); }
    if (drag == Drag::notes || drag == Drag::choir || drag == Drag::midi || drag == Drag::lasso) drag = Drag::none;
    lassoRect = {};
    choirMoves.clear();
    midiHover = -1;
    hover = -1;
    choirHover = {};
    repaint();
}

juce::String PianoRoll::voiceName (int voice)
{
    static const char* names[4] = { "tierce ↑", "quinte ↑", "tierce ↓", "octave ↑" };
    return juce::String::fromUTF8 (names[juce::jlimit (0, 3, voice)]);
}

void PianoRoll::updateGhostTargets()
{
    const int mask = session.getChoirMask();
    const bool visible = mask != 0 && session.listenEdited.load();
    static const int degs[4] = { 2, 4, -2, 7 };
    Key key; key.tonic = session.keyTonic.load(); key.minor = session.keyMinor.load();
    // Lignes composées par le moteur (si elles valent pour ces notes), sinon transposition dans la gamme
    const bool useComposed = choirCache.mask == mask && choirCache.notes == notes.size();
    int lineIndex = 0;
    for (int v = 0; v < 4; ++v)
    {
        auto& tgt = ghostTarget[(size_t) v];
        const bool on = visible && (mask & (1 << v)) != 0;
        tgt.assign (notes.size(), -1);
        if (! on) continue;
        const std::vector<int>* line = useComposed && lineIndex < (int) choirCache.lines.size() ? &choirCache.lines[(size_t) lineIndex] : nullptr;
        ++lineIndex;
        for (size_t i = 0; i < notes.size(); ++i)
        {
            const float lead = i < animPitch.size() ? animPitch[i] : notes[i].editedPitch();
            int p = line != nullptr && i < line->size() ? (*line)[i] : transposeInScale ((int) std::lround (lead), key, degs[v]);
            if ((size_t) v < lockCache.size() && i < lockCache[(size_t) v].size() && lockCache[(size_t) v][i] >= 0)
                p = lockCache[(size_t) v][i];                         // verrou : affiché tout de suite
            if (drag == Drag::choir && choirDrag.voice == v && choirDrag.note == (int) i)
                p = choirDragPitch;                                   // la note suit la souris
            else if (drag == Drag::choir && choirMoves.size() > 1)
                for (const auto& mv : choirMoves)
                    if (mv.voice == v && mv.note == (int) i)
                    {
                        const int ld = (int) std::lround (lead);
                        p = juce::jlimit (std::max (24, ld - 24), std::min (108, ld + 24), mv.start + choirDelta);
                    }
            tgt[i] = p;
        }
    }
}

juce::Rectangle<float> PianoRoll::ghostBounds (int note, float pitch) const
{
    const auto b = blobBounds (note);
    return b.withSizeKeepingCentre (b.getWidth(), b.getHeight() * 0.62f).withY (pitchToY (pitch) - b.getHeight() * 0.31f);
}

PianoRoll::GhostHit PianoRoll::hitChoir (juce::Point<float> p) const
{
    if (rollMode != 1 || session.getChoirMask() == 0 || ! session.listenEdited.load() || p.x < (float) keysWidth || p.y < (float) rulerHeight)
        return {}; // les notes du chœur ne se touchent qu'en mode chœur
    for (int v = 3; v >= 0; --v)
    {
        const auto& anim = ghostAnim[(size_t) v];
        for (int i = (int) std::min (anim.size(), notes.size()) - 1; i >= 0; --i)
            if (anim[(size_t) i] >= 0.0f && ghostBounds (i, anim[(size_t) i]).expanded (0.0f, 2.0f).contains (p))
                return { v, i };
    }
    return {};
}

void PianoRoll::releaseChoirNote (GhostHit h)
{
    if (h.voice < 0) return;
    if (session.setChoirLock (h.voice, h.note, -1))
    {
        if (onMessage) onMessage (juce::String::fromUTF8 ("Note du chœur libérée : Solfa la recompose · Ctrl+Z pour annuler"));
    }
    else if (onMessage)
        onMessage (juce::String::fromUTF8 ("Cette note du chœur est déjà libre. Glisse-la pour l'essayer ailleurs."));
}

void PianoRoll::showChoirMenu (GhostHit h)
{
    if (h.voice < 0) return;
    const bool locked = (size_t) h.voice < lockCache.size() && (size_t) h.note < lockCache[(size_t) h.voice].size()
                        && lockCache[(size_t) h.voice][(size_t) h.note] >= 0;
    bool voiceLocks = false, anyLocks = false;
    for (int v = 0; v < (int) lockCache.size(); ++v)
        for (int p : lockCache[(size_t) v])
            if (p >= 0) { anyLocks = true; if (v == h.voice) voiceLocks = true; }
    juce::PopupMenu m;
    m.addSectionHeader (juce::String::fromUTF8 ("Chœur · ") + voiceName (h.voice));
    m.addItem (1, juce::String::fromUTF8 ("Libérer cette note (double-clic)"), locked);
    if (choirSel.size() > 1)
        m.addItem (4, juce::String::fromUTF8 ("Libérer les notes choisies (") + juce::String ((int) choirSel.size()) + ")");
    m.addItem (2, juce::String::fromUTF8 ("Libérer toute la voix ") + voiceName (h.voice), voiceLocks);
    m.addItem (3, juce::String::fromUTF8 ("Libérer tout le chœur"), anyLocks);
    juce::Component::SafePointer<PianoRoll> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this)
                                               .withTargetScreenArea ({ getMouseXYRelative().x + getScreenX(), getMouseXYRelative().y + getScreenY(), 1, 1 }),
                     [safe, h] (int r)
                     {
                         if (safe == nullptr) return;
                         if (r == 1) safe->releaseChoirNote (h);
                         else if (r == 4) safe->releaseSelectedChoir();
                         else if (r == 2 || r == 3)
                         {
                             const int n = safe->session.clearChoirLocks (r == 2 ? h.voice : -1);
                             if (n > 0 && safe->onMessage)
                                 safe->onMessage (juce::String (n) + juce::String::fromUTF8 (n > 1 ? " notes du chœur libérées · Ctrl+Z pour annuler"
                                                                                                   : " note du chœur libérée · Ctrl+Z pour annuler"));
                         }
                     });
}

double PianoRoll::visualPlayheadSeconds() const
{
    return shownPlayhead;
}

void PianoRoll::fitAll (bool animate)
{
    const auto area = gridArea();
    const double sr = session.getSampleRate();
    const double dur = std::max (1.0, (double) session.getLength() / sr);
    View v;
    // On cadre sur les notes (et non sur tout le projet) : une petite capture remplit l'écran
    double a = 0.0, b = dur;
    if (! notes.empty())
    {
        a = (double) notes.front().start / sr;
        b = (double) notes.back().end / sr;
        const double pad = std::max (0.15, (b - a) * 0.04);
        a = std::max (0.0, a - pad);
        b = std::min (dur, b + pad);
    }
    v.pxPerSec = (double) std::max (100.0f, area.getWidth()) / std::max (0.5, b - a);
    v.start = a;

    float lo = 127.0f, hi = 0.0f;
    for (auto& n : notes) { lo = std::min (lo, n.editedPitch()); hi = std::max (hi, n.editedPitch()); }
    // le chœur visible est aussi cadré : ses notes violettes restent à l'écran
    for (const auto& line : ghostTarget)
        for (int p : line)
            if (p >= 0) { lo = std::min (lo, (float) p); hi = std::max (hi, (float) p); }
    if (notes.empty()) { lo = 48.0f; hi = 72.0f; }
    const float span = std::max (12.0f, hi - lo + 6.0f);
    v.semitoneH = juce::jlimit (8.0f, 40.0f, area.getHeight() / span);
    v.topMidi = (hi + lo) * 0.5f + area.getHeight() / v.semitoneH * 0.5f;
    setTarget (v, ! animate);
}

void PianoRoll::zoomTime (float factor, float anchorX)
{
    const auto area = gridArea();
    const double anchorSec = target.start + (double) (anchorX - area.getX()) / target.pxPerSec;
    View v = target;
    v.pxPerSec = juce::jlimit (5.0, 4000.0, target.pxPerSec * factor);
    v.start = anchorSec - (double) (anchorX - area.getX()) / v.pxPerSec;
    setTarget (v, false);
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

void PianoRoll::zoomToRange()
{
    if (! session.hasRange()) return;
    const double sr = session.getSampleRate();
    const double a = (double) session.rangeStart.load() / sr, b = (double) session.rangeEnd.load() / sr;
    View v = target;
    v.pxPerSec = (double) gridArea().getWidth() / ((b - a) * 1.06);
    v.start = a - (b - a) * 0.03;
    // et la hauteur s'ajuste aux notes de la zone
    float lo = 127.0f, hi = 0.0f;
    for (auto& n : notes)
        if ((double) n.end / sr > a && (double) n.start / sr < b) { lo = std::min (lo, n.editedPitch()); hi = std::max (hi, n.editedPitch()); }
    if (hi >= lo)
    {
        const float span = std::max (8.0f, hi - lo + 4.0f);
        v.semitoneH = juce::jlimit (8.0f, 40.0f, gridArea().getHeight() / span);
        v.topMidi = (hi + lo) * 0.5f + gridArea().getHeight() / v.semitoneH * 0.5f;
    }
    setTarget (v, false);
}

void PianoRoll::clearRange()
{
    session.rangeStart = -1;
    session.rangeEnd = -1;
    repaint();
}

juce::Rectangle<float> PianoRoll::blobBounds (int i, bool original) const
{
    const auto& n = notes[(size_t) i];
    const double sr = session.getSampleRate();
    const float x1 = secondsToX ((double) n.start / sr);
    const float x2 = secondsToX ((double) n.end / sr);
    const float lvl = juce::jlimit (0.0f, 1.0f, n.level / maxLevel);
    float h = juce::jlimit (7.0f, view.semitoneH * 0.86f, view.semitoneH * (0.40f + 0.48f * std::sqrt (lvl)));
    const float ap = (size_t) i < appear.size() ? easeOut (appear[(size_t) i]) : 1.0f;
    h *= 0.55f + 0.45f * ap;
    const float pitch = original ? n.pitchCenter
                                 : ((size_t) i < animPitch.size() ? animPitch[(size_t) i] : n.editedPitch());
    const float cy = pitchToY (pitch);
    return { x1, cy - h * 0.5f, std::max (3.0f, x2 - x1 - 1.5f), h };
}

juce::Path PianoRoll::blobShape (int i, juce::Rectangle<float> b) const
{
    // Forme organique : l'épaisseur suit le volume de la note (fine à l'attaque et à la fin)
    const auto& n = notes[(size_t) i];
    const double sr = session.getSampleRate();
    std::vector<juce::Point<float>> pts; // x, demi-épaisseur
    const float maxHalf = b.getHeight() * 0.5f;
    for (int f = n.firstFrame; f <= n.lastFrame && f < (int) frames.size(); ++f)
    {
        float a = 0.0f; int c = 0;
        for (int k = std::max (n.firstFrame, f - 2); k <= std::min (n.lastFrame, f + 2) && k < (int) frames.size(); ++k)
        { a += frames[(size_t) k].rms; ++c; }
        a = c > 0 ? a / (float) c : 0.0f;
        const float half = maxHalf * (0.32f + 0.68f * std::sqrt (juce::jlimit (0.0f, 1.0f, a / maxFrameRms)));
        pts.push_back ({ juce::jlimit (b.getX(), b.getRight(), secondsToX ((double) frames[(size_t) f].sample / sr)), half });
    }
    juce::Path p;
    if (pts.size() < 3 || b.getWidth() < 10.0f)
    {
        p.addRoundedRectangle (b, b.getHeight() * 0.5f);
        return p;
    }
    const float cy = b.getCentreY();
    const float endHalf = std::min (pts.front().y, pts.back().y);
    const float r0 = std::min (endHalf, b.getWidth() * 0.25f);
    // Points intérieurs seulement (les extrémités sont des arrondis), un tous les ~4 px
    std::vector<juce::Point<float>> q;
    for (auto& pt : pts)
        if (pt.x > b.getX() + r0 + 1.0f && pt.x < b.getRight() - r0 - 1.0f && (q.empty() || pt.x - q.back().x >= 4.0f))
            q.push_back (pt);
    q.insert (q.begin(), { b.getX() + r0, pts.front().y });
    q.push_back ({ b.getRight() - r0, pts.back().y });

    auto edge = [&] (juce::Path& path, bool top)
    {
        // Courbe lissée : quadratiques passant par les milieux
        const float sgn = top ? -1.0f : 1.0f;
        const size_t n = q.size();
        for (size_t k = 1; k + 1 < n; ++k)
        {
            const size_t a0 = top ? k : n - 1 - k;
            const size_t a1 = top ? k + 1 : n - 2 - k;
            const auto c = q[a0];
            const auto nx = q[a1];
            path.quadraticTo (c.x, cy + sgn * c.y, (c.x + nx.x) * 0.5f, cy + sgn * (c.y + nx.y) * 0.5f);
        }
        const auto last = top ? q.back() : q.front();
        path.lineTo (last.x, cy + sgn * last.y);
    };

    p.startNewSubPath (q.front().x, cy - q.front().y);
    edge (p, true);
    p.quadraticTo (b.getRight(), cy - q.back().y, b.getRight(), cy);
    p.quadraticTo (b.getRight(), cy + q.back().y, q.back().x, cy + q.back().y);
    edge (p, false);
    p.quadraticTo (b.getX(), cy + q.front().y, b.getX(), cy);
    p.quadraticTo (b.getX(), cy - q.front().y, q.front().x, cy - q.front().y);
    p.closeSubPath();
    return p;
}

int PianoRoll::hitNote (juce::Point<float> p) const
{
    if (rollMode != 0) return -1; // les notes de la voix ne se touchent qu'en mode éditeur
    for (int i = (int) notes.size() - 1; i >= 0; --i)
        if (blobBounds (i).expanded (0.0f, 4.0f).contains (p))
            return i;
    return -1;
}

//==============================================================================
// Voix du chœur : fantômes violets aux hauteurs d'harmonie.
// Une note déplacée à la main est « verrouillée » : trait plein et petit cadenas.
void PianoRoll::drawGhosts (juce::Graphics& g, juce::Rectangle<float> area)
{
    // Une note déplacée à la main est « verrouillée » : trait plein et petit cadenas.
    if (session.getChoirMask() != 0 && session.listenEdited.load() && ghostAmt > 0.01f)
    {
        for (int v = 0; v < 4; ++v)
        {
            const juce::Colour violet = voiceColour (v); // chaque voix a sa couleur (comme dans le panneau)
            const auto& anim = ghostAnim[(size_t) v];
            for (int i = 0; i < (int) std::min (anim.size(), notes.size()); ++i)
            {
                if (anim[(size_t) i] < 0.0f) continue;
                const float ap = ((size_t) i < appear.size() ? easeOut (appear[(size_t) i]) : 1.0f) * ghostAmt;
                const auto b = ghostBounds (i, anim[(size_t) i]);
                if (b.getRight() < area.getX() || b.getX() > area.getRight()) continue;
                const bool dragged = drag == Drag::choir && choirDrag.voice == v && choirDrag.note == i;
                const bool locked = dragged || ((size_t) v < lockCache.size() && (size_t) i < lockCache[(size_t) v].size()
                                                && lockCache[(size_t) v][(size_t) i] >= 0);
                const bool hovered = choirHover.voice == v && choirHover.note == i;
                const bool picked = choirSel.count ({ v, i }) > 0;
                const float rr = b.getHeight() * 0.5f;
                g.setColour (violet.withAlpha ((locked ? 0.48f : 0.26f) * ap + (hovered ? 0.12f : 0.0f)));
                g.fillRoundedRectangle (b, rr);
                g.setColour (violet.withAlpha ((locked || hovered ? 1.0f : 0.85f) * ap));
                g.drawRoundedRectangle (b, rr, locked ? 1.6f : 1.0f);
                if (picked)
                {
                    g.setColour (text.withAlpha (0.9f * ap));
                    g.drawRoundedRectangle (b.expanded (2.0f), rr + 2.0f, 1.4f); // note choisie
                }
                if (locked && b.getWidth() > 16.0f && b.getHeight() > 7.0f)
                {
                    // petit cadenas : anse + corps
                    const float sz = juce::jmin (b.getHeight() * 0.62f, 9.0f);
                    const juce::Rectangle<float> body (b.getX() + rr * 0.7f, b.getCentreY() - sz * 0.1f, sz * 0.8f, sz * 0.55f);
                    juce::Path shackle;
                    shackle.addCentredArc (body.getCentreX(), body.getY(), sz * 0.24f, sz * 0.3f, 0.0f,
                                           -juce::MathConstants<float>::halfPi, juce::MathConstants<float>::halfPi, true);
                    g.setColour (juce::Colour (0xff1b1530).withAlpha (0.9f * ap));
                    g.strokePath (shackle, juce::PathStrokeType (1.1f));
                    g.fillRoundedRectangle (body, 1.0f);
                }
                if (dragged)
                {
                    g.setColour (violet);
                    g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
                    g.drawText (noteName (choirDragPitch) + "  " + voiceName (v),
                                juce::Rectangle<float> (b.getRight() + 6.0f, b.getCentreY() - 9.0f, 140.0f, 18.0f),
                                juce::Justification::centredLeft);
                }
            }
        }
    }

}

// Notes MIDI (mode audio → MIDI) : retouchées à la main, ou une par note chantée
void PianoRoll::drawMidi (juce::Graphics& g, juce::Rectangle<float> area)
{
    if (midiAmt < 0.01f) return;
    const juce::Colour cyan (0xff5cc8ff);
    for (int i = 0; i < (int) midi.size(); ++i)
    {
        const auto r = midiBounds (midi[(size_t) i]);
        if (r.getRight() < area.getX() || r.getX() > area.getRight()) continue;
        const float ap = midiAmt;
        const bool sel = midiSel.count (i) > 0, hov = i == midiHover;
        juce::Path p;
        p.addRoundedRectangle (r, 3.0f);
        g.setColour (cyan.withAlpha ((sel ? 0.28f : 0.14f) * ap)); // halo (sans flou : bien plus rapide)
        g.fillRoundedRectangle (r.expanded (sel ? 4.0f : 3.0f), 5.0f);
        g.setColour (cyan.withAlpha ((sel ? 1.0f : (hov ? 0.92f : 0.82f)) * ap));
        g.fillPath (p);
        g.setColour ((sel ? text : cyan.brighter (0.4f)).withAlpha (ap));
        g.strokePath (p, juce::PathStrokeType (sel ? 2.0f : 1.0f));
        if (hov && midiTool == MidiTool::move && midiHoverEdge)
        {
            g.setColour (text.withAlpha (ap));
            g.fillRoundedRectangle (r.withLeft (r.getRight() - 4.0f).reduced (0.0f, 2.0f), 1.5f);
        }
        if (r.getWidth() > 34.0f && r.getHeight() >= 11.0f)
        {
            g.setColour (bg.withAlpha (0.9f * ap));
            g.setFont (mono (10.0f));
            g.drawText (noteName (midi[(size_t) i].pitch), r.reduced (5.0f, 0.0f), juce::Justification::centredLeft, false);
        }
    }
}

//==============================================================================
// Édition des notes MIDI
juce::Rectangle<float> PianoRoll::midiBounds (const Session::MidiNote& m) const
{
    const float h = juce::jlimit (6.0f, 20.0f, view.semitoneH * 0.55f);
    const float x0 = secondsToX (m.start), x1 = secondsToX (m.end);
    return { x0, pitchToY ((float) m.pitch) - h * 0.5f, std::max (3.0f, x1 - x0), h };
}

int PianoRoll::hitMidi (juce::Point<float> p, bool* atEdge) const
{
    if (rollMode != 2) return -1;
    for (int i = (int) midi.size() - 1; i >= 0; --i)
    {
        const auto r = midiBounds (midi[(size_t) i]);
        if (r.expanded (2.0f, 3.0f).contains (p))
        {
            if (atEdge != nullptr) *atEdge = r.getWidth() > 14.0f && p.x > r.getRight() - 7.0f;
            return i;
        }
    }
    return -1;
}

void PianoRoll::refreshMidi (bool force)
{
    if (drag == Drag::midi && ! force) return; // pendant un geste : copie locale
    // Les notes calculées suivent la voix (retouches, Avant / Après) ; les notes retouchées ne changent qu'avec le MIDI
    const uint64_t key = ((uint64_t) session.getMidiVersion() << 33) ^ ((uint64_t) session.getNotesVersion() << 1)
                       ^ (session.listenEdited.load() ? 1u : 0u);
    if (key == seenMidiKey && ! force) return;
    seenMidiKey = key;
    midi = session.getMidiNotes();
    for (auto it = midiSel.begin(); it != midiSel.end();)
        it = (*it >= (int) midi.size()) ? midiSel.erase (it) : std::next (it);
    if (midiHover >= (int) midi.size()) midiHover = -1;
    repaint();
}

void PianoRoll::setMidiTool (MidiTool t)
{
    midiTool = t;
    updateMidiCursor (getMouseXYRelative().toFloat());
    if (onMidiChanged) onMidiChanged();
    repaint();
}

void PianoRoll::previewMidi (int pitch)
{
    if (pitch == midiPreview) return;
    if (midiPreview >= 0) session.pianoNoteOff (midiPreview);
    midiPreview = pitch;
    if (pitch >= 0) session.pianoNoteOn (pitch);
}

void PianoRoll::commitMidi (const juce::String& name)
{
    if (! session.setMidiNotes (midi, name) && onMessage)
        onMessage (juce::String::fromUTF8 ("Modification MIDI refusée (note trop courte ?)"));
    refreshMidi (true);
    if (onMidiChanged) onMidiChanged();
}

void PianoRoll::cutMidiAt (int index, double t)
{
    if (index < 0 || index >= (int) midi.size()) return;
    auto& m = midi[(size_t) index];
    if (t - m.start < 0.02 || m.end - t < 0.02)
    {
        if (onMessage) onMessage (juce::String::fromUTF8 ("Trop près du bord de la note pour couper."));
        return;
    }
    auto second = m;
    second.start = t;
    m.end = t;
    midi.insert (midi.begin() + index + 1, second);
    midiSel = { index + 1 };
    commitMidi (juce::String::fromUTF8 ("Couper une note MIDI"));
    if (onMessage) onMessage (juce::String::fromUTF8 ("Note MIDI coupée · Ctrl+Z pour annuler"));
}

void PianoRoll::deleteSelectedMidi()
{
    if (rollMode != 2 || midiSel.empty()) return;
    std::vector<Session::MidiNote> kept;
    for (int i = 0; i < (int) midi.size(); ++i)
        if (! midiSel.count (i)) kept.push_back (midi[(size_t) i]);
    const int n = (int) (midi.size() - kept.size());
    midi = std::move (kept);
    midiSel.clear();
    commitMidi (juce::String::fromUTF8 ("Effacer des notes MIDI"));
    if (onMessage) onMessage (juce::String (n) + juce::String::fromUTF8 (n > 1 ? " notes MIDI effacées · Ctrl+Z pour annuler" : " note MIDI effacée · Ctrl+Z pour annuler"));
}

void PianoRoll::updateMidiCursor (juce::Point<float> p)
{
    if (rollMode != 2) return;
    bool edge = false;
    const int h = hitMidi (p, &edge);
    if (h != midiHover || edge != midiHoverEdge) { midiHover = h; midiHoverEdge = edge; repaint(); }
    if (p.x < (float) keysWidth || p.y < (float) rulerHeight) return;
    switch (midiTool)
    {
        case MidiTool::move:  setMouseCursor (h < 0 ? juce::MouseCursor::NormalCursor
                                              : (edge ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::UpDownLeftRightResizeCursor)); break;
        case MidiTool::cut:   setMouseCursor (h >= 0 ? juce::MouseCursor::IBeamCursor : juce::MouseCursor::NormalCursor); break;
        case MidiTool::erase: setMouseCursor (h >= 0 ? juce::MouseCursor::CrosshairCursor : juce::MouseCursor::NormalCursor); break;
        case MidiTool::draw:  setMouseCursor (h >= 0 ? juce::MouseCursor::UpDownLeftRightResizeCursor : juce::MouseCursor::CrosshairCursor); break;
    }
}

bool PianoRoll::midiMouseDown (const juce::MouseEvent& e)
{
    bool edge = false;
    const int h = hitMidi (e.position, &edge);
    const double t = std::max (0.0, xToSeconds (e.position.x));
    midiChanged = false;
    midiStart = midi;

    if (e.mods.isPopupMenu())
    {
        if (h < 0) return false;
        juce::PopupMenu m;
        m.addSectionHeader (juce::String::fromUTF8 ("Note MIDI · ") + noteName (midi[(size_t) h].pitch));
        m.addItem (1, juce::String::fromUTF8 ("Couper ici"));
        m.addItem (2, juce::String::fromUTF8 ("Effacer"));
        juce::Component::SafePointer<PianoRoll> safe (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this)
                                                   .withTargetScreenArea ({ getScreenX() + (int) e.position.x, getScreenY() + (int) e.position.y, 1, 1 }),
                         [safe, h, t] (int r)
                         {
                             if (safe == nullptr || h >= (int) safe->midi.size()) return;
                             if (r == 1) safe->cutMidiAt (h, t);
                             else if (r == 2) { safe->midiSel = { h }; safe->deleteSelectedMidi(); }
                         });
        return true;
    }

    switch (midiTool)
    {
        case MidiTool::cut:
            if (h < 0) return false;
            cutMidiAt (h, t);
            return true;

        case MidiTool::erase:
            drag = Drag::midi;
            midiDrag = MidiDrag::erase;
            midiAction = juce::String::fromUTF8 ("Effacer des notes MIDI");
            if (h >= 0) { midi.erase (midi.begin() + h); midiSel.clear(); midiHover = -1; midiChanged = true; repaint(); }
            return true;

        case MidiTool::draw:
            if (h < 0)
            {
                // nouvelle note : de l'endroit du clic jusqu'au relâcher, sur la hauteur cliquée
                Session::MidiNote n;
                n.start = t;
                n.end = t + 0.25;
                n.pitch = juce::jlimit (0, 127, (int) std::lround (yToPitch (e.position.y)));
                n.velocity = 96;
                midi.push_back (n);
                midiAnchor = (int) midi.size() - 1;
                midiSel = { midiAnchor };
                drag = Drag::midi;
                midiDrag = MidiDrag::draw;
                midiChanged = true;
                midiAction = juce::String::fromUTF8 ("Créer une note MIDI");
                previewMidi (n.pitch);
                repaint();
                return true;
            }
            [[fallthrough]];

        case MidiTool::move:
            if (h < 0) return false;
            if (e.mods.isShiftDown()) { if (midiSel.count (h)) midiSel.erase (h); else midiSel.insert (h); }
            else if (! midiSel.count (h)) midiSel = { h };
            if (! midiSel.count (h)) { repaint(); return true; }
            drag = Drag::midi;
            midiAnchor = h;
            midiDrag = edge ? MidiDrag::resize : MidiDrag::move;
            midiAction = edge ? juce::String::fromUTF8 ("Allonger une note MIDI") : juce::String::fromUTF8 ("Déplacer des notes MIDI");
            previewMidi (midi[(size_t) h].pitch);
            if (onMidiChanged) onMidiChanged();
            repaint();
            return true;
    }
    return false;
}

void PianoRoll::midiMouseDrag (const juce::MouseEvent& e)
{
    const double t = std::max (0.0, xToSeconds (e.position.x));
    const double dt = t - std::max (0.0, xToSeconds (downPos.x));
    switch (midiDrag)
    {
        case MidiDrag::erase:
        {
            const int h = hitMidi (e.position);
            if (h >= 0) { midi.erase (midi.begin() + h); midiChanged = true; midiHover = -1; repaint(); }
            break;
        }
        case MidiDrag::draw:
            if (midiAnchor >= 0 && midiAnchor < (int) midi.size())
            {
                auto& n = midi[(size_t) midiAnchor];
                n.end = std::max (n.start + 0.05, t);
                repaint();
            }
            break;
        case MidiDrag::resize:
            if (midiAnchor >= 0 && midiAnchor < (int) midi.size() && midiAnchor < (int) midiStart.size())
            {
                auto& n = midi[(size_t) midiAnchor];
                n.end = std::max (n.start + 0.03, midiStart[(size_t) midiAnchor].end + dt);
                midiChanged = std::abs (n.end - midiStart[(size_t) midiAnchor].end) > 1.0e-4;
                repaint();
            }
            break;
        case MidiDrag::move:
        {
            const int dp = (int) std::lround (-(e.position.y - downPos.y) / view.semitoneH);
            // ne pas sortir du début de la prise ni du clavier MIDI
            double shift = dt;
            int dpc = dp;
            for (int i : midiSel)
                if (i < (int) midiStart.size())
                {
                    shift = std::max (shift, -midiStart[(size_t) i].start);
                    dpc = juce::jlimit (-midiStart[(size_t) i].pitch, 127 - midiStart[(size_t) i].pitch, dpc);
                }
            for (int i : midiSel)
                if (i < (int) midi.size() && i < (int) midiStart.size())
                {
                    const auto& o = midiStart[(size_t) i];
                    midi[(size_t) i].start = o.start + shift;
                    midi[(size_t) i].end = o.end + shift;
                    midi[(size_t) i].pitch = o.pitch + dpc;
                }
            midiChanged = std::abs (shift) > 1.0e-4 || dpc != 0;
            if (midiAnchor >= 0 && midiAnchor < (int) midi.size()) previewMidi (midi[(size_t) midiAnchor].pitch);
            repaint();
            break;
        }
        case MidiDrag::none: break;
    }
}

void PianoRoll::midiMouseUp()
{
    previewMidi (-1);
    const auto d = midiDrag;
    midiDrag = MidiDrag::none;
    drag = Drag::none;
    if (midiChanged && d != MidiDrag::none)
    {
        // les indices de la sélection suivent le tri par début
        std::vector<std::pair<Session::MidiNote, bool>> tagged;
        for (int i = 0; i < (int) midi.size(); ++i) tagged.push_back ({ midi[(size_t) i], midiSel.count (i) > 0 });
        std::stable_sort (tagged.begin(), tagged.end(), [] (const auto& a, const auto& b) { return a.first.start < b.first.start; });
        midi.clear();
        midiSel.clear();
        for (int i = 0; i < (int) tagged.size(); ++i) { midi.push_back (tagged[(size_t) i].first); if (tagged[(size_t) i].second) midiSel.insert (i); }
        commitMidi (midiAction);
    }
    else
        refreshMidi (true);
    midiChanged = false;
}

void PianoRoll::updateCurveCache()
{
    const bool edited = session.listenEdited.load();
    const uint64_t key = ((uint64_t) version << 2) ^ (edited ? 1u : 0u) ^ ((uint64_t) frames.size() << 32) ^ ((uint64_t) notes.size() << 48);
    if (key == curveKey && curveCache.size() == notes.size()) return;
    curveKey = key;
    const double sr = std::max (1.0, session.getSampleRate());
    curveCache.assign (notes.size(), {});
    for (int i = 0; i < (int) notes.size(); ++i)
    {
        const auto& n = notes[(size_t) i];
        auto& pts = curveCache[(size_t) i];
        for (int f = n.firstFrame; f <= n.lastFrame && f < (int) frames.size(); ++f)
        {
            const auto& fr = frames[(size_t) f];
            if (! fr.voiced) { pts.push_back ({ (float) ((double) fr.sample / sr), std::numeric_limits<float>::quiet_NaN() }); continue; }
            float pm = fr.midi - n.pitchCenter;
            if (edited)
                pm += Renderer::expressionOffset (notes, i, frames, fr.sample, sr); // dérive, vibrato, transition
            pts.push_back ({ (float) ((double) fr.sample / sr), pm });
        }
    }
}

void PianoRoll::resized()
{
    target = clamped (target);
    view = clamped (view);
}

//==============================================================================
void PianoRoll::paint (juce::Graphics& g)
{
    g.fillAll (bg);
    const auto area = gridArea();
    const double sr = session.getSampleRate();
    const float sh = view.semitoneH;

    // ---- Lignes de hauteur -----------------------------------------------
    const int midiTop = (int) std::ceil (view.topMidi);
    const int midiBottom = (int) std::floor (yToPitch (area.getBottom()));
    Key key; key.tonic = session.keyTonic.load(); key.minor = session.keyMinor.load();
    for (int m = midiTop; m >= midiBottom - 1; --m)
    {
        const float y = pitchToY ((float) m + 0.5f);
        const bool dark = key.isChromatic() ? isBlackKey (m) : ! inScale (((m % 12) + 12) % 12, key);
        g.setColour (dark ? laneBlack : laneWhite);
        g.fillRect (area.getX(), y, area.getWidth(), sh);
        if (! key.isChromatic() && ((m - key.tonic) % 12 + 12) % 12 == 0)
            g.setColour (accent.withAlpha (0.035f)); // la tonique est légèrement teintée
        else
            g.setColour (juce::Colours::transparentBlack);
        g.fillRect (area.getX(), y, area.getWidth(), sh);
        const bool octave = ((m % 12) + 12) % 12 == 0;
        g.setColour (octave ? line.withAlpha (0.9f) : grid.withAlpha (0.8f));
        g.fillRect (area.getX(), y + sh - (octave ? 1.0f : 0.5f), area.getWidth(), octave ? 1.0f : 0.5f);
    }

    // ---- Grille de temps --------------------------------------------------
    static const double steps[] = { 0.1, 0.25, 0.5, 1, 2, 5, 10, 15, 30, 60, 120 };
    double step = 120;
    for (double s : steps)
        if (s * view.pxPerSec >= 90.0) { step = s; break; }
    const double t0 = std::floor (view.start / step) * step;
    const double t1 = xToSeconds (area.getRight());
    for (double t = t0; t <= t1 + step; t += step)
    {
        g.setColour (grid.brighter (0.25f).withAlpha (0.7f));
        g.fillRect (secondsToX (t), area.getY(), 0.6f, area.getHeight());
        g.setColour (grid.brighter (0.1f).withAlpha (0.35f));
        g.fillRect (secondsToX (t + step * 0.5), area.getY(), 0.5f, area.getHeight());
    }

    // Passage capturé dans le DAW : légère bande d'indication
    g.saveState();
    g.reduceClipRegion (area.toNearestInt());

    // Zone réellement à redessiner (pendant la lecture : juste la bande du curseur)
    const auto vis = area.getIntersection (g.getClipBounds().toFloat().expanded (2.0f));

    // Voix du chœur : sous la voix en éditeur, au-dessus en mode chœur (on travaille dessus)
    if (rollMode != 1) drawGhosts (g, vis);

    // ---- Voix principale (notes + courbe), atténuée hors du mode éditeur ---
    const bool dimLead = leadAmt < 0.995f;
    if (dimLead) g.beginTransparencyLayer (juce::jmax (0.0f, leadAmt));
    // ---- Notes ------------------------------------------------------------
    for (int i = 0; i < (int) notes.size(); ++i)
    {
        const auto& n = notes[(size_t) i];
        auto b = blobBounds (i);
        if (b.getRight() < vis.getX() - 20.0f || b.getX() > vis.getRight() + 20.0f)
            continue; // hors de la zone à redessiner
        const float ap = (size_t) i < appear.size() ? easeOut (appear[(size_t) i]) : 1.0f;
        if (ap <= 0.0f) continue;
        const float sg = (size_t) i < selGlow.size() ? selGlow[(size_t) i] : 0.0f;
        const float hg = (size_t) i < hoverGlow.size() ? hoverGlow[(size_t) i] : 0.0f;
        const float radius = b.getHeight() * 0.5f;

        // Fantôme : position d'origine
        if (session.listenEdited.load() && (n.isEdited() || std::abs (animPitch[(size_t) i] - n.pitchCenter) > 0.02f))
        {
            auto o = blobBounds (i, true);
            juce::Path p;
            p.addRoundedRectangle (o, o.getHeight() * 0.5f);
            juce::Path dashed;
            const float dashes[] = { 3.5f, 3.0f };
            juce::PathStrokeType (1.1f).createDashedStroke (dashed, p, dashes, 2);
            g.setColour (muted.withAlpha (0.55f * ap));
            g.fillPath (dashed);
            g.setColour (muted.withAlpha (0.35f * ap));
            g.drawLine (o.getX() + 6.0f, o.getCentreY(), b.getX() + 6.0f, b.getCentreY(), 1.0f);
        }

        const auto shape = blobShape (i, b);

        // Ombre douce
        g.setColour (juce::Colours::black.withAlpha (0.32f * ap));
        g.fillPath (shape, juce::AffineTransform::translation (0.0f, 2.0f));

        // Halo de sélection
        if (sg > 0.01f)
        {
            g.setColour (accent2.withAlpha (0.16f * sg * ap));
            g.strokePath (shape, juce::PathStrokeType (7.0f * sg, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        // Corps : dégradé vertical
        juce::ColourGradient grad (accent.brighter (0.2f + 0.12f * hg), b.getX(), b.getY(),
                                   accent.darker (0.25f), b.getX(), b.getBottom(), false);
        g.setGradientFill (grad);
        g.setOpacity (ap);
        g.fillPath (shape);
        g.setOpacity (1.0f);

        // Liseré lumineux
        g.setColour (juce::Colours::white.withAlpha ((0.10f + 0.12f * hg) * ap));
        g.strokePath (shape, juce::PathStrokeType (0.8f));

        if (sg > 0.01f)
        {
            g.setColour (accent2.withAlpha (sg * ap));
            g.strokePath (shape, juce::PathStrokeType (1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
    }

    // ---- Courbe de la voix (suit le déplacement animé de chaque note) -----
    // points en cache ; seule la partie visible est tracée
    updateCurveCache();
    const float tVis0 = (float) xToSeconds (vis.getX() - 8.0f), tVis1 = (float) xToSeconds (vis.getRight() + 8.0f);
    for (int i = 0; i < (int) notes.size() && i < (int) curveCache.size(); ++i)
    {
        const auto& n = notes[(size_t) i];
        const auto& pts = curveCache[(size_t) i];
        if (pts.empty() || pts.back().t < tVis0 || pts.front().t > tVis1) continue;
        const float ap = (size_t) i < appear.size() ? easeOut (appear[(size_t) i]) : 1.0f;
        if (ap <= 0.0f) continue;
        const float base = (size_t) i < animPitch.size() ? animPitch[(size_t) i] : n.editedPitch();
        auto it = std::lower_bound (pts.begin(), pts.end(), tVis0, [] (const CurvePt& p, float t) { return p.t < t; });
        if (it != pts.begin()) --it;
        juce::Path curve;
        bool started = false;
        float lastX = -1.0e9f;
        for (; it != pts.end(); ++it)
        {
            if (std::isnan (it->pm)) { started = false; continue; }
            const float x = secondsToX ((double) it->t), y = pitchToY (base + it->pm);
            if (! started) { curve.startNewSubPath (x, y); started = true; lastX = x; }
            else if (x - lastX >= 0.75f || it + 1 == pts.end()) { curve.lineTo (x, y); lastX = x; } // ~1 point par pixel suffit à l'œil
            if (it->t > tVis1) break;
        }
        g.setColour (accent2.withAlpha (0.16f * ap));
        g.strokePath (curve, juce::PathStrokeType (4.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (accent2.withAlpha (0.95f * ap));
        g.strokePath (curve, juce::PathStrokeType (1.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    // ---- Étiquette de la note sélectionnée --------------------------------
    if (selection.size() == 1 && *selection.begin() < (int) notes.size())
    {
        const int i = *selection.begin();
        const float sg = (size_t) i < selGlow.size() ? selGlow[(size_t) i] : 1.0f;
        const auto b = blobBounds (i);
        const float p = animPitch[(size_t) i];
        const int nearest = (int) std::lround (p);
        const int cents = juce::roundToInt ((p - (float) nearest) * 100.0f);
        const auto label = noteName (nearest) + (cents == 0 ? juce::String() : (cents > 0 ? " +" : juce::String::fromUTF8 (" −")) + juce::String (std::abs (cents)));
        g.setFont (mono (11.0f));
        const float w = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), label) + 14.0f;
        juce::Rectangle<float> chip (b.getX(), b.getY() - 22.0f - 4.0f * (1.0f - sg), w, 18.0f);
        g.setColour (accent2.withAlpha (sg));
        g.fillRoundedRectangle (chip, 5.0f);
        g.setColour (bg.withAlpha (sg));
        g.drawText (label, chip, juce::Justification::centred, false);
    }

    if (dimLead) g.endTransparencyLayer();
    if (rollMode == 1) drawGhosts (g, vis);
    drawMidi (g, vis);
    if (drag == Drag::lasso && ! lassoRect.isEmpty())
    {
        // rectangle de sélection, de la couleur du mode
        const juce::Colour lc = rollMode == 1 ? juce::Colour (0xffc4a1ff) : (rollMode == 2 ? juce::Colour (0xff5cc8ff) : accent);
        g.setColour (lc.withAlpha (0.10f));
        g.fillRect (lassoRect);
        g.setColour (lc.withAlpha (0.9f));
        const float dl[] = { 5.0f, 4.0f };
        juce::Path pth;
        pth.addRectangle (lassoRect);
        juce::Path dashed;
        juce::PathStrokeType (1.2f).createDashedStroke (dashed, pth, dl, 2);
        g.fillPath (dashed);
    }

    // ---- Zone sélectionnée : l'extérieur est assombri ----------------------
    if (session.hasRange())
    {
        const float rx1 = secondsToX ((double) session.rangeStart.load() / sr);
        const float rx2 = secondsToX ((double) session.rangeEnd.load() / sr);
        g.setColour (juce::Colours::black.withAlpha (0.38f));
        g.fillRect (area.withRight (rx1));
        g.fillRect (area.withLeft (rx2));
        g.setColour (accent2.withAlpha (0.5f));
        g.fillRect (rx1, area.getY(), 1.0f, area.getHeight());
        g.fillRect (rx2 - 1.0f, area.getY(), 1.0f, area.getHeight());
    }

    // ---- Mode « Avant » : on montre que l'on écoute l'original -------------
    if (! session.listenEdited.load())
    {
        const auto txt = juce::String::fromUTF8 ("ÉCOUTE : ORIGINAL");
        g.setFont (sans (12.0f, true));
        const float w = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), txt) + 22.0f;
        juce::Rectangle<float> chip (area.getRight() - w - 14.0f, area.getY() + 12.0f, w, 24.0f);
        g.setColour (text.withAlpha (0.92f));
        g.fillRoundedRectangle (chip, 12.0f);
        g.setColour (bg);
        g.drawText (txt, chip, juce::Justification::centred, false);
    }

    // ---- Tête de lecture -------------------------------------------------
    const float px = secondsToX (visualPlayheadSeconds());
    lastPlayheadX = px;
    g.setColour (text.withAlpha (0.12f));
    g.fillRect (px - 2.5f, area.getY(), 5.0f, area.getHeight());
    g.setColour (text.withAlpha (0.92f));
    g.fillRect (px - 0.75f, area.getY(), 1.5f, area.getHeight());
    g.restoreState();

    // ---- Règle de temps ----------------------------------------------------
    auto ruler = getLocalBounds().toFloat().withHeight ((float) rulerHeight).withTrimmedLeft ((float) keysWidth);
    g.setColour (panel);
    g.fillRect (ruler);
    g.setColour (line);
    g.fillRect (ruler.getX(), ruler.getBottom() - 1.0f, ruler.getWidth(), 1.0f);
    g.setFont (mono (10.5f));
    g.saveState();
    g.reduceClipRegion (ruler.toNearestInt());
    if (session.hasRange())
    {
        const float rx1 = secondsToX ((double) session.rangeStart.load() / sr);
        const float rx2 = secondsToX ((double) session.rangeEnd.load() / sr);
        g.setColour (accent2.withAlpha (0.22f));
        g.fillRect (rx1, ruler.getY(), rx2 - rx1, ruler.getHeight() - 1.0f);
        g.setColour (accent2);
        g.fillRect (rx1, ruler.getBottom() - 4.0f, rx2 - rx1, 3.0f);
    }
    for (double t = t0; t <= t1 + step; t += step)
    {
        const float x = secondsToX (t);
        g.setColour (line.brighter (0.2f));
        g.fillRect (x, ruler.getBottom() - 9.0f, 1.0f, 8.0f);
        g.fillRect (secondsToX (t + step * 0.5), ruler.getBottom() - 5.0f, 1.0f, 4.0f);
        const int mins = (int) (t / 60.0);
        const double secs = t - mins * 60.0;
        const auto label = juce::String (mins) + ":" + (secs < 10.0 ? "0" : "") + juce::String (secs, step < 1.0 ? 1 : 0);
        g.setColour (muted);
        g.drawText (label, juce::Rectangle<float> (x + 4.0f, ruler.getY() + 2.0f, 60.0f, 14.0f), juce::Justification::centredLeft, false);
    }
    juce::Path tri;
    tri.addTriangle (px - 5.5f, ruler.getY() + 3.0f, px + 5.5f, ruler.getY() + 3.0f, px, ruler.getY() + 12.0f);
    g.setColour (text);
    g.fillPath (tri);
    g.restoreState();

    // ---- Clavier ------------------------------------------------------------
    auto keys = getLocalBounds().toFloat().withWidth ((float) keysWidth).withTrimmedTop ((float) rulerHeight);
    g.setColour (panel);
    g.fillRect (getLocalBounds().toFloat().withWidth ((float) keysWidth).withHeight ((float) rulerHeight));
    g.saveState();
    g.reduceClipRegion (keys.toNearestInt());
    int selPitch = -1000;
    if (selection.size() == 1 && *selection.begin() < (int) animPitch.size())
        selPitch = (int) std::lround (animPitch[(size_t) *selection.begin()]);
    for (int m = midiTop; m >= midiBottom - 1; --m)
    {
        const float y = pitchToY ((float) m + 0.5f);
        const bool black = isBlackKey (m);
        g.setColour (m == pianoMidi ? accent : (m == selPitch ? accent2.withAlpha (0.35f) : (black ? keyBlack : keyWhite)));
        g.fillRect (keys.getX(), y, keys.getWidth(), sh);
        g.setColour (line.withAlpha (0.8f));
        g.fillRect (keys.getX(), y + sh - 0.5f, keys.getWidth(), 0.5f);
        const bool isC = ((m % 12) + 12) % 12 == 0;
        if (isC || (! black && sh >= 15.0f) || m == selPitch)
        {
            g.setColour (m == selPitch ? text : (black ? muted : text.withAlpha (isC ? 0.95f : 0.6f)));
            g.setFont (mono (juce::jmin (10.5f, sh * 0.68f)));
            g.drawText (noteName (m), juce::Rectangle<float> (keys.getX(), y, keys.getWidth() - 8.0f, sh),
                        juce::Justification::centredRight, false);
        }
    }
    g.restoreState();
    g.setColour (line);
    g.fillRect ((float) keysWidth - 1.0f, 0.0f, 1.0f, (float) getHeight());
}

//==============================================================================
void PianoRoll::mouseMove (const juce::MouseEvent& e)
{
    if (rollMode == 2 && e.position.x >= (float) keysWidth && e.position.y >= (float) rulerHeight)
    {
        updateMidiCursor (e.position);
        return;
    }
    const int h = hitNote (e.position);
    if (h != hover) { hover = h; repaint(); }
    const auto gh = h < 0 ? hitChoir (e.position) : GhostHit{};
    if (gh.voice != choirHover.voice || gh.note != choirHover.note) { choirHover = gh; repaint(); }
    if (e.position.x < (float) keysWidth || e.position.y < (float) rulerHeight)
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
    else
        setMouseCursor (h >= 0 || gh.voice >= 0 ? juce::MouseCursor::UpDownResizeCursor : juce::MouseCursor::NormalCursor);
}

void PianoRoll::mouseExit (const juce::MouseEvent&)
{
    hover = -1;
    choirHover = {};
}

void PianoRoll::mouseDown (const juce::MouseEvent& e)
{
    downPos = e.position;
    downView = view;
    target = view; // on interrompt toute animation de vue
    const double sr = session.getSampleRate();

    if (e.position.y < (float) rulerHeight && e.position.x > (float) keysWidth)
    {
        drag = Drag::ruler;
        rulerMoved = false;
        rulerDownSec = juce::jlimit (0.0, (double) session.getLength() / sr, xToSeconds (e.position.x));
        return;
    }

    if (e.position.x < (float) keysWidth && e.position.y > (float) rulerHeight)
    {
        // Piano de référence
        drag = Drag::piano;
        pianoMidi = (int) std::lround (yToPitch (e.position.y));
        session.pianoNoteOn (pianoMidi);
        repaint();
        return;
    }

    // Bouton du milieu : déplacer la vue, où que l'on clique
    if (e.mods.isMiddleButtonDown())
    {
        drag = Drag::pan;
        setMouseCursor (juce::MouseCursor::DraggingHandCursor);
        return;
    }

    if (rollMode == 2 && midiMouseDown (e))
        return;

    const int h = hitNote (e.position);
    if (h >= 0 && e.mods.isPopupMenu())
    {
        if (! selection.count (h)) { selection = { h }; if (onSelectionChanged) onSelectionChanged(); }
        drag = Drag::none;
        showNoteMenu (h, e.position.x);
        repaint();
        return;
    }
    if (h >= 0)
    {
        session.startNotePreview (h, notes[(size_t) h].shift); // on entend la note tout de suite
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

    // Note du chœur : clic droit = menu, glisser = l'essayer ailleurs (elle sera verrouillée)
    if (const auto gh = hitChoir (e.position); gh.voice >= 0)
    {
        if (e.mods.isPopupMenu())
        {
            drag = Drag::none;
            showChoirMenu (gh);
            return;
        }
        const std::pair<int, int> key { gh.voice, gh.note };
        if (e.mods.isShiftDown())
        {
            if (choirSel.count (key)) { choirSel.erase (key); repaint(); return; }
            choirSel.insert (key);
        }
        else if (! choirSel.count (key))
            choirSel = { key };
        drag = Drag::choir;
        choirDrag = gh;
        choirDelta = 0;
        choirMoves.clear();
        for (const auto& [v, i] : choirSel)
            if ((size_t) v < ghostAnim.size() && (size_t) i < ghostAnim[(size_t) v].size() && ghostAnim[(size_t) v][(size_t) i] >= 0.0f)
                choirMoves.push_back ({ v, i, (int) std::lround (ghostAnim[(size_t) v][(size_t) i]) });
        choirDragStart = choirDragPitch = (int) std::lround (ghostAnim[(size_t) gh.voice][(size_t) gh.note]);
        session.pianoNoteOn (choirDragPitch); // on entend la note du choriste
        repaint();
        return;
    }

    // Alt + glisser dans le vide : déplacer la vue
    if (e.mods.isAltDown())
    {
        drag = Drag::pan;
        setMouseCursor (juce::MouseCursor::DraggingHandCursor);
        return;
    }
    // Glisser dans le vide : rectangle de sélection (Maj : ajoute à la sélection)
    if (! e.mods.isShiftDown())
    {
        if (rollMode == 0 && ! selection.empty()) clearSelection();
        if (rollMode == 1) choirSel.clear();
        if (rollMode == 2 && ! midiSel.empty()) { midiSel.clear(); if (onMidiChanged) onMidiChanged(); }
    }
    selBase = selection;
    choirSelBase = choirSel;
    midiSelBase = midiSel;
    lassoRect = { e.position, e.position };
    drag = Drag::lasso;
    repaint();
}

void PianoRoll::updateLasso()
{
    const auto r = lassoRect;
    if (rollMode == 0)
    {
        selection = selBase;
        for (int i = 0; i < (int) notes.size(); ++i)
            if (blobBounds (i).intersects (r)) selection.insert (i);
        if (onSelectionChanged) onSelectionChanged();
    }
    else if (rollMode == 1)
    {
        choirSel = choirSelBase;
        for (int v = 0; v < 4; ++v)
            for (int i = 0; i < (int) std::min (ghostAnim[(size_t) v].size(), notes.size()); ++i)
                if (ghostAnim[(size_t) v][(size_t) i] >= 0.0f && ghostBounds (i, ghostAnim[(size_t) v][(size_t) i]).intersects (r))
                    choirSel.insert ({ v, i });
    }
    else
    {
        midiSel = midiSelBase;
        for (int i = 0; i < (int) midi.size(); ++i)
            if (midiBounds (midi[(size_t) i]).intersects (r)) midiSel.insert (i);
        if (onMidiChanged) onMidiChanged();
    }
    repaint();
}

void PianoRoll::releaseSelectedChoir()
{
    if (rollMode != 1 || choirSel.empty()) return;
    std::vector<Session::ChoirEdit> ed;
    for (const auto& [v, i] : choirSel) ed.push_back ({ v, i, -1 });
    const int n = session.setChoirLocks (ed);
    if (onMessage)
        onMessage (n > 0 ? juce::String (n) + juce::String::fromUTF8 (n > 1 ? " notes du chœur libérées · Ctrl+Z pour annuler" : " note du chœur libérée · Ctrl+Z pour annuler")
                         : juce::String::fromUTF8 ("Ces notes du chœur sont déjà libres."));
}

void PianoRoll::mouseDrag (const juce::MouseEvent& e)
{
    const double sr = session.getSampleRate();
    switch (drag)
    {
        case Drag::ruler:
        {
            if (std::abs (e.position.x - downPos.x) < 4.0f && ! rulerMoved) break;
            rulerMoved = true;
            const double t = juce::jlimit (0.0, (double) session.getLength() / sr, xToSeconds (e.position.x));
            session.rangeStart = (int64_t) (std::min (t, rulerDownSec) * sr);
            session.rangeEnd = (int64_t) (std::max (t, rulerDownSec) * sr);
            repaint();
            break;
        }

        case Drag::piano:
        {
            const int m = (int) std::lround (yToPitch (e.position.y));
            if (m != pianoMidi)
            {
                session.pianoNoteOff (pianoMidi);
                pianoMidi = m;
                session.pianoNoteOn (m);
                repaint();
            }
            break;
        }

        case Drag::pan:
        {
            View v = downView;
            v.start = downView.start - (double) (e.position.x - downPos.x) / downView.pxPerSec;
            v.topMidi = downView.topMidi + (e.position.y - downPos.y) / downView.semitoneH;
            setTarget (v, true);
            break;
        }

        case Drag::notes:
        {
            if (dragAnchor < 0 || dragAnchor >= (int) notes.size()) break;
            const float raw = -(e.position.y - downPos.y) / view.semitoneH;
            const auto& a = notes[(size_t) dragAnchor];
            const float startPitch = a.pitchCenter + dragStartShifts[(size_t) dragAnchor];
            float delta = raw;
            // Par défaut, la note s'aimante aux demi-tons. Alt (ou Ctrl) : réglage fin libre.
            if (! (e.mods.isAltDown() || e.mods.isCtrlDown() || e.mods.isCommandDown()))
                delta = std::round (startPitch + raw) - startPitch;
            for (int i : selection)
                if (i < (int) notes.size())
                    notes[(size_t) i].shift = juce::jlimit (-24.0f, 24.0f, dragStartShifts[(size_t) i] + delta);
            session.setPreviewShift (notes[(size_t) dragAnchor].shift); // le son suit le geste
            if (onSelectionChanged) onSelectionChanged();
            repaint();
            break;
        }
        case Drag::lasso:
            lassoRect = juce::Rectangle<float> (downPos, e.position);
            updateLasso();
            break;
        case Drag::choir:
        {
            if (choirDrag.note < 0 || choirDrag.note >= (int) notes.size()) break;
            choirDelta = (int) std::lround (-(e.position.y - downPos.y) / view.semitoneH);
            const int lead = (int) std::lround (notes[(size_t) choirDrag.note].editedPitch());
            const int m = juce::jlimit (std::max (24, lead - 24), std::min (108, lead + 24), choirDragStart + choirDelta);
            if (m != choirDragPitch)
            {
                session.pianoNoteOff (choirDragPitch);
                choirDragPitch = m;
                session.pianoNoteOn (m);
                repaint();
            }
            break;
        }
        case Drag::midi: midiMouseDrag (e); break;
        case Drag::none: break;
    }
}

void PianoRoll::mouseUp (const juce::MouseEvent& e)
{
    const double sr = session.getSampleRate();
    if (drag == Drag::ruler && rulerMoved)
        zoomToRange(); // la zone sélectionnée remplit l'écran
    if (drag == Drag::ruler && ! rulerMoved)
    {
        // simple clic sur la règle : on place la lecture
        session.playhead = (int64_t) (rulerDownSec * sr);
        juce::ignoreUnused (e);
        repaint();
    }
    if (drag == Drag::piano)
    {
        session.pianoNoteOff (pianoMidi);
        pianoMidi = -1;
    }
    session.stopNotePreview();
    if (drag == Drag::midi) { midiMouseUp(); return; }
    if (drag == Drag::lasso)
    {
        drag = Drag::none;
        lassoRect = {};
        repaint();
        return;
    }
    if (drag == Drag::choir && choirMoves.size() > 1)
    {
        // plusieurs notes du chœur déplacées ensemble : une seule annulation
        session.pianoNoteOff (choirDragPitch);
        drag = Drag::none;
        choirDrag = {};
        if (choirDelta != 0)
        {
            std::vector<Session::ChoirEdit> ed;
            for (const auto& mv : choirMoves) ed.push_back ({ mv.voice, mv.note, mv.start + choirDelta });
            const int n = session.setChoirLocks (ed);
            lockCache = Session::locksPerNote (session.getChoirLocks(), notes, session.getSampleRate());
            seenLocks = session.getChoirLocksVersion();
            if (n > 0 && onMessage)
                onMessage (juce::String (n) + juce::String::fromUTF8 (" notes du chœur déplacées et verrouillées · Ctrl+Z pour annuler"));
        }
        choirMoves.clear();
        repaint();
        return;
    }
    if (drag == Drag::choir)
    {
        session.pianoNoteOff (choirDragPitch);
        const auto h = choirDrag;
        drag = Drag::none;
        choirDrag = {};
        choirMoves.clear();
        if (choirDragPitch != choirDragStart && session.setChoirLock (h.voice, h.note, choirDragPitch))
        {
            // affichage immédiat du verrou, avant même le nouveau calcul du chœur
            lockCache = Session::locksPerNote (session.getChoirLocks(), notes, session.getSampleRate());
            seenLocks = session.getChoirLocksVersion();
            if (onMessage)
                onMessage (juce::String::fromUTF8 ("Note du chœur fixée sur ") + noteName (choirDragPitch)
                           + juce::String::fromUTF8 (" · le chœur s'adapte autour · double-clic pour la libérer"));
        }
        repaint();
    }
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
            session.setShifts (idx, vals, true, juce::String::fromUTF8 ("Déplacer la note"));
    }
    drag = Drag::none;
    setMouseCursor (hover >= 0 ? juce::MouseCursor::UpDownResizeCursor : juce::MouseCursor::NormalCursor);
}

void PianoRoll::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (e.position.y < (float) rulerHeight && e.position.x > (float) keysWidth)
    {
        // Double-clic sur la règle : zoom sur la zone, ou l'efface si on clique en dehors
        const auto t = (int64_t) (xToSeconds (e.position.x) * session.getSampleRate());
        if (session.hasRange() && t >= session.rangeStart.load() && t <= session.rangeEnd.load()) zoomToRange();
        else { clearRange(); fitAll(); }
        return;
    }
    if (e.position.x < (float) keysWidth) return;
    if (rollMode == 2 && hitMidi (e.position) >= 0) return; // double-clic sur une note MIDI : rien de spécial
    const int h = hitNote (e.position);
    if (h < 0)
    {
        if (const auto gh = hitChoir (e.position); gh.voice >= 0)
        {
            if (choirSel.size() > 1 && choirSel.count ({ gh.voice, gh.note })) releaseSelectedChoir();
            else releaseChoirNote (gh);
            return;
        }
        fitAll();
        return;
    }
    if (! selection.count (h)) selection = { h };
    std::vector<int> idx;
    std::vector<float> vals;
    for (int i : selection)
    {
        const auto& n = notes[(size_t) i];
        idx.push_back (i);
        Key k; k.tonic = session.keyTonic.load(); k.minor = session.keyMinor.load();
        vals.push_back ((float) nearestInScale (n.editedPitch(), k) - n.pitchCenter); // juste, dans la gamme
    }
    session.setShifts (idx, vals, true, "Corriger la justesse");
    if (onSelectionChanged) onSelectionChanged();
}

void PianoRoll::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    if (e.mods.isCtrlDown() || e.mods.isCommandDown())
    {
        zoomTime (std::pow (1.18f, w.deltaY * 6.0f), e.position.x);
        return;
    }
    View v = target;
    if (e.mods.isAltDown())
    {
        const float anchorPitch = target.topMidi - (e.position.y - gridArea().getY()) / target.semitoneH;
        v.semitoneH = juce::jlimit (8.0f, 48.0f, target.semitoneH * std::pow (1.14f, w.deltaY * 6.0f));
        v.topMidi = anchorPitch + (e.position.y - gridArea().getY()) / v.semitoneH;
    }
    else if (e.mods.isShiftDown() || std::abs (w.deltaX) > std::abs (w.deltaY))
    {
        v.start -= (double) (w.deltaX != 0.0f ? w.deltaX : w.deltaY) * 360.0 / target.pxPerSec;
    }
    else
    {
        v.topMidi += w.deltaY * 14.0f;
    }
    setTarget (v, false);
}

void PianoRoll::mouseMagnify (const juce::MouseEvent& e, float scale)
{
    zoomTime (scale, e.position.x);
}

} // namespace solfa
