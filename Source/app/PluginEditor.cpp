// SPDX-License-Identifier: AGPL-3.0-or-later
#include "PluginEditor.h"

#include <cmath>

using namespace solfa;
using namespace solfa::theme;

//==============================================================================
IconButton::IconButton (const juce::String& name, Icon i, bool p) : juce::Button (name), icon (i), primary (p)
{
    setTooltip (name);
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

void IconButton::paintButton (juce::Graphics& g, bool over, bool down)
{
    juce::ignoreUnused (over, down);
    auto r = getLocalBounds().toFloat().reduced (0.5f + 0.8f * downAmt);
    const bool on = getToggleState();
    juce::Colour fill = primary ? accent : (on ? panel2.brighter (0.15f) : panel2);
    fill = fill.brighter (0.09f * hoverAmt + 0.06f * downAmt);
    if (! isEnabled()) fill = fill.withMultipliedAlpha (0.5f);
    g.setColour (fill);
    g.fillRoundedRectangle (r, 10.0f);
    if (! primary)
    {
        g.setColour (on ? accent : line);
        g.drawRoundedRectangle (r, 10.0f, on ? 1.5f : 1.0f);
    }

    const auto c = r.getCentre();
    const float s = juce::jmin (r.getWidth(), r.getHeight()) * 0.22f;
    juce::Colour ink = primary ? onAccent : (on ? accent : solfa::theme::text);
    if (! isEnabled()) ink = ink.withMultipliedAlpha (0.4f);
    g.setColour (ink);
    juce::Path p;
    const juce::PathStrokeType stroke (1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);

    switch (icon)
    {
        case Icon::help:
            g.setFont (sans (r.getHeight() * 0.48f, true));
            g.drawText ("?", r, juce::Justification::centred, false);
            break;
        case Icon::record:
        {
            const float rr = s * (on ? 0.95f + 0.12f * std::sin (pulse * 6.0f) : 0.9f);
            g.setColour (on ? juce::Colour (0xffff4d4d) : ink);
            g.fillEllipse (c.x - rr, c.y - rr, rr * 2.0f, rr * 2.0f);
            break;
        }
        case Icon::play:  p.addTriangle (c.x - s * 0.8f, c.y - s, c.x - s * 0.8f, c.y + s, c.x + s * 1.1f, c.y); g.fillPath (p); break;
        case Icon::pause: g.fillRoundedRectangle (c.x - s * 0.9f, c.y - s, s * 0.6f, s * 2.0f, 1.5f);
                          g.fillRoundedRectangle (c.x + s * 0.3f, c.y - s, s * 0.6f, s * 2.0f, 1.5f); break;
        case Icon::stop:  g.fillRoundedRectangle (c.x - s * 0.85f, c.y - s * 0.85f, s * 1.7f, s * 1.7f, 2.0f); break;
        case Icon::loop:
            p.startNewSubPath (c.x - s * 1.2f, c.y + s * 0.2f);
            p.lineTo (c.x - s * 1.2f, c.y - s * 0.4f); p.quadraticTo (c.x - s * 1.2f, c.y - s, c.x - s * 0.5f, c.y - s);
            p.lineTo (c.x + s * 1.2f, c.y - s);
            p.startNewSubPath (c.x + s * 1.2f, c.y - s * 0.2f);
            p.lineTo (c.x + s * 1.2f, c.y + s * 0.4f); p.quadraticTo (c.x + s * 1.2f, c.y + s, c.x + s * 0.5f, c.y + s);
            p.lineTo (c.x - s * 1.2f, c.y + s);
            g.strokePath (p, stroke);
            p.clear(); p.addTriangle (c.x + s * 0.7f, c.y - s * 1.5f, c.x + s * 0.7f, c.y - s * 0.5f, c.x + s * 1.4f, c.y - s); g.fillPath (p);
            p.clear(); p.addTriangle (c.x - s * 0.7f, c.y + s * 0.5f, c.x - s * 0.7f, c.y + s * 1.5f, c.x - s * 1.4f, c.y + s); g.fillPath (p);
            break;
        case Icon::undo:
        case Icon::redo:
        {
            const float dir = icon == Icon::undo ? 1.0f : -1.0f;
            p.startNewSubPath (c.x - dir * s * 0.9f, c.y - s * 0.4f);
            p.lineTo (c.x + dir * s * 0.4f, c.y - s * 0.4f);
            p.quadraticTo (c.x + dir * s * 1.3f, c.y - s * 0.4f, c.x + dir * s * 1.3f, c.y + s * 0.35f);
            p.quadraticTo (c.x + dir * s * 1.3f, c.y + s * 1.1f, c.x + dir * s * 0.4f, c.y + s * 1.1f);
            p.lineTo (c.x - dir * s * 0.3f, c.y + s * 1.1f);
            g.strokePath (p, stroke);
            juce::Path a; a.addTriangle (c.x - dir * s * 1.4f, c.y - s * 0.4f, c.x - dir * s * 0.6f, c.y - s * 1.1f, c.x - dir * s * 0.6f, c.y + s * 0.3f);
            g.fillPath (a);
            break;
        }
        case Icon::open:
            p.startNewSubPath (c.x - s * 1.3f, c.y + s);
            p.lineTo (c.x - s * 1.3f, c.y - s); p.lineTo (c.x - s * 0.3f, c.y - s); p.lineTo (c.x, c.y - s * 0.6f);
            p.lineTo (c.x + s * 1.3f, c.y - s * 0.6f); p.lineTo (c.x + s * 1.3f, c.y + s); p.closeSubPath();
            g.strokePath (p, stroke);
            break;
        case Icon::fit:
            for (int k = 0; k < 4; ++k)
            {
                const float sx = (k & 1) ? 1.0f : -1.0f, sy = (k & 2) ? 1.0f : -1.0f;
                juce::Path q;
                q.startNewSubPath (c.x + sx * s * 1.2f, c.y + sy * s * 0.4f);
                q.lineTo (c.x + sx * s * 1.2f, c.y + sy * s * 1.1f);
                q.lineTo (c.x + sx * s * 0.5f, c.y + sy * s * 1.1f);
                g.strokePath (q, stroke);
            }
            break;
    }
}

void IconButton::tick (float dt)
{
    const float k = 1.0f - std::exp (-dt / 0.08f);
    const float th = isOver() && isEnabled() ? 1.0f : 0.0f, td = isDown() ? 1.0f : 0.0f;
    const float oh = hoverAmt, od = downAmt;
    hoverAmt += (th - hoverAmt) * k;
    downAmt += (td - downAmt) * (1.0f - std::exp (-dt / 0.04f));
    if (getToggleState() && icon == Icon::record) { pulse += dt; repaint(); }
    else if (std::abs (oh - hoverAmt) > 0.002f || std::abs (od - downAmt) > 0.002f) repaint();
}

//==============================================================================
DragCard::DragCard (Session& s, Kind k) : session (s), kind (k)
{
    setMouseCursor (juce::MouseCursor::DraggingHandCursor);
    setTooltip (k == Kind::audio
        ? juce::String::fromUTF8 ("Glisse cette carte dans ton DAW : la voix corrigée arrive sur une nouvelle piste.\nLâche-la au tout début de la timeline : elle tombe pile en face de l'original.")
        : k == Kind::midi ? juce::String::fromUTF8 ("Glisse cette carte sur une piste d'instrument : ta mélodie devient des notes MIDI.")
                          : juce::String::fromUTF8 ("Glisse cette carte dans ton DAW : le chœur arrive sur sa propre piste, calé comme la voix."));
}

juce::File DragCard::prepareFile (juce::String& err)
{
    const bool sel = session.hasRange();
    auto base = session.getAraSourceId() != 0 ? session.getDisplayName()
              : session.isFromCapture() ? juce::String ("Voix") : session.getFile().getFileNameWithoutExtension();
    base = juce::File::createLegalFileName (base);
    const auto stamp = juce::Time::getCurrentTime().formatted ("%H-%M-%S");
    auto dir = Session::exportsFolder();
    if (kind == Kind::audio)
    {
        auto f = dir.getChildFile (base + " - Solfa" + (sel ? " zone" : "") + " " + stamp + ".flac");
        return session.exportTo (f, "flac", err, sel) ? f : juce::File();
    }
    if (kind == Kind::choir)
    {
        auto f = dir.getChildFile (base + juce::String::fromUTF8 (" - Solfa choeur") + (sel ? " zone" : "") + " " + stamp + ".flac");
        return session.exportChoir (f, err, sel) ? f : juce::File();
    }
    auto f = dir.getChildFile (base + " - Solfa notes" + (sel ? " zone" : "") + " " + stamp + ".mid");
    return session.exportMidi (f, err, sel) ? f : juce::File();
}

void DragCard::mouseDown (const juce::MouseEvent&)
{
    dragging = false;
}

void DragCard::mouseDrag (const juce::MouseEvent& e)
{
    if (dragging || e.getDistanceFromDragStart() < 6 || ! isEnabled())
        return;
    dragging = true;
    lift = 1.0f;
    repaint();

    juce::String err;
    const auto f = prepareFile (err);
    if (f == juce::File())
    {
        dragging = false;
        if (onMessage) onMessage (err);
        return;
    }
    juce::Component::SafePointer<DragCard> safe (this);
    juce::DragAndDropContainer::performExternalDragDropOfFiles ({ f.getFullPathName() }, false, this, [safe, f]
    {
        if (safe == nullptr) return;
        safe->dragging = false;
        safe->done = 1.0f;
        if (safe->onMessage)
            safe->onMessage (juce::String::fromUTF8 ("Déposé ✓  ") + f.getFileName());
    });
}

void DragCard::tick (float dt)
{
    const float k = 1.0f - std::exp (-dt / 0.1f);
    const float before = hoverAmt + lift + done;
    hoverAmt += (((hovered || dragging) ? 1.0f : 0.0f) - hoverAmt) * k;
    if (! dragging) lift += (0.0f - lift) * k;
    done = std::max (0.0f, done - dt / 2.5f);
    if (hoverAmt > 0.01f || dragging) { shimmer += dt * (dragging ? 1.6f : 0.7f); if (shimmer > 1.6f) shimmer -= 1.6f; }
    if (std::abs (before - (hoverAmt + lift + done)) > 0.001f || hoverAmt > 0.01f || dragging)
        repaint();
}

void DragCard::paint (juce::Graphics& g)
{
    const bool audio = kind != Kind::midi;
    const auto col = kind == Kind::audio ? accent : (kind == Kind::midi ? accent2 : juce::Colour (0xffc4a1ff));
    auto r = getLocalBounds().toFloat().reduced (2.0f).translated (0.0f, -2.0f * std::max (hoverAmt * 0.6f, lift));
    if (! isEnabled()) g.setOpacity (0.45f);

    // Ombre portée qui s'élargit quand la carte « décolle »
    g.setColour (juce::Colours::black.withAlpha (0.25f + 0.2f * hoverAmt));
    g.fillRoundedRectangle (r.translated (0.0f, 2.0f + 3.0f * hoverAmt).expanded (1.0f), 12.0f);

    g.setColour (panel2.brighter (0.05f * hoverAmt));
    g.fillRoundedRectangle (r, 12.0f);
    g.setColour (done > 0.0f ? ok.withAlpha (0.4f + 0.6f * done) : col.withAlpha (0.25f + 0.6f * hoverAmt));
    g.drawRoundedRectangle (r, 12.0f, 1.0f + 0.6f * hoverAmt);

    // Reflet qui balaie la carte (au survol et pendant le transport)
    if (hoverAmt > 0.01f)
    {
        g.saveState();
        juce::Path clip; clip.addRoundedRectangle (r, 12.0f);
        g.reduceClipRegion (clip);
        const float x = r.getX() + (shimmer - 0.3f) * r.getWidth();
        juce::ColourGradient sh (juce::Colours::transparentWhite, x - 40.0f, 0.0f, juce::Colours::transparentWhite, x + 40.0f, 0.0f, false);
        sh.addColour (0.5, juce::Colours::white.withAlpha (0.07f * hoverAmt));
        g.setGradientFill (sh);
        g.fillRect (r);
        g.restoreState();
    }

    // Vignette : mini forme d'onde ou mini piano-roll
    auto thumb = r.removeFromLeft (58.0f).reduced (10.0f, 10.0f);
    g.setColour (bg.withAlpha (0.6f));
    g.fillRoundedRectangle (thumb.expanded (4.0f, 4.0f), 8.0f);
    const auto notes = session.getNotes();
    if (! notes.empty())
    {
        const double total = std::max<double> (1.0, (double) session.getLength());
        float lo = 127.0f, hi = 0.0f, maxLv = 1.0e-6f;
        for (auto& n : notes) { lo = std::min (lo, n.editedPitch()); hi = std::max (hi, n.editedPitch()); maxLv = std::max (maxLv, n.level); }
        const float span = std::max (6.0f, hi - lo);
        for (size_t i = 0; i < notes.size(); ++i)
        {
            const auto& n = notes[i];
            const float x1 = thumb.getX() + thumb.getWidth() * (float) ((double) n.start / total);
            const float x2 = thumb.getX() + thumb.getWidth() * (float) ((double) n.end / total);
            if (audio)
            {
                // barres de volume qui « respirent » pendant le transport
                const float wob = dragging ? 0.25f * std::sin (shimmer * 12.0f + (float) i) : 0.0f;
                const float h = thumb.getHeight() * juce::jlimit (0.15f, 1.0f, 0.25f + 0.55f * std::sqrt (n.level / maxLv) + wob);
                g.setColour (col.withAlpha (0.9f));
                g.fillRoundedRectangle (x1, thumb.getCentreY() - h * 0.5f, std::max (1.5f, x2 - x1 - 1.6f), h, 1.0f);
            }
            else
            {
                const float y = thumb.getBottom() - thumb.getHeight() * (n.editedPitch() - lo) / span;
                g.setColour (col);
                g.fillRoundedRectangle (x1, y - 2.0f, std::max (2.0f, x2 - x1 - 0.8f), 4.0f, 1.5f);
            }
        }
    }

    // Textes
    auto txt = r.reduced (4.0f, 7.0f).withTrimmedRight (22.0f);
    g.setColour (text);
    g.setFont (sans (14.0f, true));
    g.drawText (done > 0.0f ? juce::String::fromUTF8 ("Déposé !")
                            : (kind == Kind::audio ? juce::String::fromUTF8 ("Voix corrigée")
                                                   : kind == Kind::midi ? juce::String ("Notes MIDI") : juce::String::fromUTF8 ("Chœur")),
                txt.removeFromTop (20.0f), juce::Justification::centredLeft);
    g.setColour (muted);
    g.setFont (sans (11.5f));
    const auto scope = session.hasRange() ? juce::String::fromUTF8 ("Zone sélectionnée") : juce::String::fromUTF8 ("Morceau entier");
    g.drawText (dragging ? juce::String::fromUTF8 ("Lâche dans ton DAW…") : scope + juce::String::fromUTF8 (" · glisser →"),
                txt, juce::Justification::centredLeft);

    // Poignée (6 points) qui s'anime vers la droite
    const float gx = r.getRight() - 18.0f + 3.0f * std::sin (shimmer * 6.0f) * hoverAmt, gy = r.getCentreY();
    g.setColour (done > 0.0f ? ok : col.withAlpha (0.6f + 0.4f * hoverAmt));
    for (int i = 0; i < 2; ++i)
        for (int j = -1; j <= 1; ++j)
            g.fillEllipse (gx + (float) i * 6.0f - 1.8f, gy + (float) j * 6.0f - 1.8f, 3.6f, 3.6f);
}

//==============================================================================
EmptyState::EmptyState (Session& s) : session (s)
{
    addAndMakeVisible (openButton);
    openButton.setColour (juce::TextButton::buttonColourId, accent);
    openButton.setColour (juce::TextButton::textColourOffId, onAccent);
    setInterceptsMouseClicks (false, true);
}

void EmptyState::resized()
{
    openButton.setBounds (getLocalBounds().withSizeKeepingCentre (260, 46).translated (0, 60));
}

void EmptyState::paint (juce::Graphics& g)
{
    g.fillAll (bg.withAlpha (0.94f));
    auto r = getLocalBounds().toFloat().reduced (40.0f);
    juce::Path zone;
    zone.addRoundedRectangle (r, 18.0f);
    const float dashes[] = { 8.0f, 6.0f };
    juce::Path dashed;
    juce::PathStrokeType (1.5f).createDashedStroke (dashed, zone, dashes, 2);
    g.setColour (dragHover ? accent : line.brighter (0.3f));
    g.fillPath (dashed);

    const auto st = session.getState();
    const bool busy = st == Session::State::loading || st == Session::State::analysing;
    openButton.setVisible (! busy && ! araMode);
    auto c = r.getCentre();

    if (! busy && araMode)
    {
        g.setColour (text);
        g.setFont (sans (28.0f, true));
        g.drawText (juce::String::fromUTF8 ("Solfa est branché en ARA"),
                    juce::Rectangle<float> (r.getX(), c.y - 72.0f, r.getWidth(), 36.0f), juce::Justification::centred);
        g.setColour (muted);
        g.setFont (sans (15.0f));
        g.drawText (juce::String::fromUTF8 ("Il lit directement l'objet audio de ta piste. S'il n'apparaît pas, vérifie que l'objet est bien sur cette piste."),
                    juce::Rectangle<float> (r.getX(), c.y - 30.0f, r.getWidth(), 24.0f), juce::Justification::centred);
        return;
    }

    if (! busy && pluginMode && session.isCaptureArmed())
    {
        const bool rec = session.isCapturing();
        const float pr = 9.0f + (rec ? 2.0f * std::sin (time * 6.0f) : 0.0f);
        g.setColour (juce::Colour (0xffff4d4d).withAlpha (rec ? 0.25f : 0.12f));
        g.fillEllipse (c.x - pr * 2.2f, c.y - 118.0f - pr * 1.2f, pr * 4.4f, pr * 4.4f);
        g.setColour (juce::Colour (0xffff4d4d).withAlpha (rec ? 1.0f : 0.6f));
        g.fillEllipse (c.x - pr, c.y - 118.0f + pr * 0.0f, pr * 2.0f, pr * 2.0f);

        g.setColour (text);
        g.setFont (sans (28.0f, true));
        const auto title = rec ? juce::String::fromUTF8 ("Capture en cours… ") + juce::String (session.getCapturedSeconds(), 1) + " s"
                               : juce::String::fromUTF8 ("Lance la lecture dans ton DAW");
        g.drawText (title, juce::Rectangle<float> (r.getX(), c.y - 72.0f, r.getWidth(), 36.0f), juce::Justification::centred);
        g.setColour (muted);
        g.setFont (sans (15.0f));
        g.drawText (rec ? juce::String::fromUTF8 ("Arrête la lecture quand le passage est fini : Solfa analyse aussitôt les notes.")
                        : (session.lastCaptureEmpty.load()
                               ? juce::String::fromUTF8 ("Aucune note trouvée dans le passage capturé (silence ?). Rejoue un passage chanté.")
                               : juce::String::fromUTF8 ("Solfa écoute la piste et capture le passage joué. Ou ouvre un fichier :")),
                    juce::Rectangle<float> (r.getX(), c.y - 30.0f, r.getWidth(), 24.0f), juce::Justification::centred);
        return;
    }

    g.setColour (text);
    g.setFont (sans (28.0f, true));
    g.drawText (busy ? juce::String (juce::CharPointer_UTF8 ("Analyse de ta prise…")) : juce::String (juce::CharPointer_UTF8 ("Glisse un fichier audio ici")),
                juce::Rectangle<float> (r.getX(), c.y - 60.0f, r.getWidth(), 36.0f), juce::Justification::centred);
    g.setColour (muted);
    g.setFont (sans (15.0f));
    const juce::String sub = busy ? session.getStatusText()
                                  : (st == Session::State::error ? session.getStatusText()
                                                                  : juce::String (juce::CharPointer_UTF8 ("WAV, AIFF, FLAC, OGG ou MP3 · une voix ou un instrument seul (monophonique)")));
    g.drawText (sub, juce::Rectangle<float> (r.getX(), c.y - 20.0f, r.getWidth(), 24.0f), juce::Justification::centred);

    if (busy)
    {
        juce::Rectangle<float> bar (c.x - 160.0f, c.y + 20.0f, 320.0f, 6.0f);
        g.setColour (panel2);
        g.fillRoundedRectangle (bar, 3.0f);
        g.setColour (accent);
        g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * juce::jlimit (0.02f, 1.0f, session.getProgress())), 3.0f);
    }
}

//==============================================================================
SolfaEditor::SolfaEditor (SolfaProcessor& p)
    : AudioProcessorEditor (p), processor (p), session (p.getSession()), roll (session), empty (session)
{
    setLookAndFeel (&lnf);
    setWantsKeyboardFocus (true);

    addAndMakeVisible (roll);
    addAndMakeVisible (empty);
    roll.onSelectionChanged = [this] { updateInspector(); };
    roll.onMessage = [this] (const juce::String& m) { toast = m; toastTime = 3.5f; repaint(); };

    for (auto* b : { (juce::Button*) &openBtn, (juce::Button*) &playBtn, (juce::Button*) &stopBtn, (juce::Button*) &loopBtn,
                     (juce::Button*) &undoBtn, (juce::Button*) &redoBtn, (juce::Button*) &fitBtn, (juce::Button*) &helpBtn })
    {
        addAndMakeVisible (b);
        b->setWantsKeyboardFocus (false);
    }
    loopBtn.setClickingTogglesState (true);
    loopBtn.setToggleState (session.loop.load(), juce::dontSendNotification);

    openBtn.onClick = [this] { chooseFile(); };
    empty.openButton.onClick = [this] { chooseFile(); };
    playBtn.onClick = [this] { togglePlay(); };
    stopBtn.onClick = [this] { session.playing = false; session.playhead = session.voiceStart.load(); roll.repaint(); };
    loopBtn.onClick = [this] { session.loop = loopBtn.getToggleState(); };
    undoBtn.onClick = [this] { session.getUndoManager().undo(); };
    redoBtn.onClick = [this] { session.getUndoManager().redo(); };
    fitBtn.onClick = [this] { roll.fitAll(); };
    helpBtn.onClick = [this] { showHelp(); };

    for (auto* b : { &beforeBtn, &afterBtn })
    {
        addAndMakeVisible (b);
        b->setWantsKeyboardFocus (false);
    }
    beforeBtn.setTooltip (juce::String::fromUTF8 ("Écouter la prise d'origine (touche A)"));
    afterBtn.setTooltip (juce::String::fromUTF8 ("Écouter la version corrigée (touche A)"));
    beforeBtn.onClick = [this] { session.listenEdited = false; updateAB(); };
    afterBtn.onClick = [this] { session.listenEdited = true; updateAB(); };
    updateAB();

    addAndMakeVisible (exportBtn);
    exportBtn.setColour (juce::TextButton::buttonColourId, text);
    exportBtn.setColour (juce::TextButton::textColourOffId, bg);
    exportBtn.setTooltip (juce::String::fromUTF8 ("Enregistrer la version corrigée (WAV, AIFF, FLAC, OGG)"));
    exportBtn.onClick = [this] { chooseExport(); };

    empty.pluginMode = ! processor.isStandalone();
    if (! processor.isStandalone())
    {
        addAndMakeVisible (captureBtn);
        captureBtn.setWantsKeyboardFocus (false);
        captureBtn.onClick = [this]
        {
            const bool arm = ! session.isCaptureArmed();
            if (arm && session.getState() == Session::State::ready)
            {
                juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::QuestionIcon, "Nouvelle capture",
                    juce::String::fromUTF8 ("Remplacer l'analyse actuelle par une nouvelle capture de la piste ?\nTes corrections actuelles seront perdues."),
                    "Capturer", "Annuler", nullptr,
                    juce::ModalCallbackFunction::create ([this] (int r) { if (r == 1) { roll.clearSelection(); session.armCapture (true); } }));
                return;
            }
            session.armCapture (arm);
        };
    }

    for (auto* b : { &tabTune, &tabExpr, &tabChoir })
    {
        addAndMakeVisible (b);
        b->setWantsKeyboardFocus (false);
    }
    tabTune.onClick = [this] { showTab (0); };
    tabExpr.onClick = [this] { showTab (1); };
    tabChoir.onClick = [this] { showTab (2); };

    for (auto* sl : { &vibSlider, &transSlider })
    {
        sl->setSliderStyle (juce::Slider::LinearHorizontal);
        sl->setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        sl->onDragStart = [this] { sliderNewTx = true; };
        addChildComponent (sl);
    }
    vibSlider.setRange (0.0, 200.0, 1.0);
    vibSlider.setValue (100.0, juce::dontSendNotification);
    vibSlider.setDoubleClickReturnValue (true, 100.0);
    vibSlider.setTooltip (juce::String::fromUTF8 ("0 % : vibrato effacé · 100 % : d'origine · 200 % : accentué (double-clic : 100 %)"));
    vibSlider.onValueChange = [this] { applyExpression (true); };
    transSlider.setRange (0.0, 100.0, 1.0);
    transSlider.setValue (50.0, juce::dontSendNotification);
    transSlider.setDoubleClickReturnValue (true, 50.0);
    transSlider.setTooltip (juce::String::fromUTF8 ("À gauche : attaque franche · milieu : naturelle · à droite : glissé depuis la note précédente"));
    transSlider.onValueChange = [this] { applyExpression (false); };
    addChildComponent (exprResetBtn);
    exprResetBtn.setWantsKeyboardFocus (false);
    exprResetBtn.onClick = [this]
    {
        std::vector<int> idx (roll.getSelection().begin(), roll.getSelection().end());
        if (idx.empty()) return;
        Session::EditValues v; v.vibrato = 1.0f; v.transition = 0.5f;
        session.applyEdits (idx, std::vector<Session::EditValues> (idx.size(), v), true, juce::String::fromUTF8 ("Expression d'origine"));
    };
    for (int k = 0; k < 4; ++k)
    {
        addChildComponent (choirChip[k]);
        choirChip[k].setWantsKeyboardFocus (false);
        choirChip[k].setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xffc4a1ff));
        choirChip[k].onClick = [this, k]
        {
            session.setChoirMask (session.getChoirMask() ^ (1 << k));
            choirChip[k].setToggleState ((session.getChoirMask() >> k) & 1, juce::dontSendNotification);
            repaint (inspectorArea);
        };
        choirChip[k].setToggleState ((session.getChoirMask() >> k) & 1, juce::dontSendNotification);
    }
    for (int k = 0; k < 4; ++k)
    {
        for (auto* sl : { &voiceVol[k], &voicePanS[k] })
        {
            sl->setSliderStyle (juce::Slider::LinearHorizontal);
            sl->setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
            addChildComponent (sl);
        }
        voiceVol[k].setRange (0.0, 200.0, 1.0);
        voiceVol[k].setValue (session.voiceGain[(size_t) k].load() * 100.0, juce::dontSendNotification);
        voiceVol[k].setDoubleClickReturnValue (true, 100.0);
        voiceVol[k].setTooltip (juce::String::fromUTF8 ("Volume de cette voix (double-clic : 100 %)"));
        voiceVol[k].onValueChange = [this, k] { session.voiceGain[(size_t) k] = (float) voiceVol[k].getValue() / 100.0f; };
        voicePanS[k].setRange (-100.0, 100.0, 1.0);
        voicePanS[k].setValue (session.voicePan[(size_t) k].load() * 100.0, juce::dontSendNotification);
        voicePanS[k].setDoubleClickReturnValue (true, 0.0);
        voicePanS[k].getProperties().set ("bipolar", true);
        voicePanS[k].setTooltip (juce::String::fromUTF8 ("Place de la voix : à gauche ou à droite (double-clic : au centre)"));
        voicePanS[k].onValueChange = [this, k] { session.voicePan[(size_t) k] = (float) voicePanS[k].getValue() / 100.0f; };
    }
    choirLevel.setSliderStyle (juce::Slider::LinearHorizontal);
    choirLevel.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    choirLevel.setRange (0.0, 200.0, 1.0);
    choirLevel.setValue (session.choirLevel.load() * 100.0, juce::dontSendNotification);
    choirLevel.setDoubleClickReturnValue (true, 100.0);
    choirLevel.onValueChange = [this] { session.choirLevel = (float) choirLevel.getValue() / 100.0f; repaint (inspectorArea); };
    addChildComponent (choirLevel);
    choirStyleBox.addItem (juce::String::fromUTF8 ("Pop : voix chantantes"), 2);
    choirStyleBox.addItem (juce::String::fromUTF8 ("Choral : conduite stricte"), 3);
    choirStyleBox.addItem (juce::String::fromUTF8 ("Classique : copie transposée"), 1);
    choirStyleBox.setSelectedId (session.getChoirStyle() + 1, juce::dontSendNotification);
    choirStyleBox.setTooltip (juce::String::fromUTF8 ("Pop et Choral composent une vraie partie pour chaque voix (accords déduits de la mélodie, "
                                                      "notes tenues, mouvements contraires). Classique transpose chaque note, comme avant."));
    choirStyleBox.onChange = [this]
    {
        const int id = choirStyleBox.getSelectedId();
        if (id >= 1 && id <= 3) session.setChoirStyle (id - 1);
        repaint (inspectorArea);
    };
    addChildComponent (choirStyleBox);
    addChildComponent (choirListenBtn);
    choirListenBtn.setWantsKeyboardFocus (false);
    choirListenBtn.setToggleState (session.choirListen.load(), juce::dontSendNotification);
    choirListenBtn.onClick = [this] { session.choirListen = ! session.choirListen.load(); choirListenBtn.setToggleState (session.choirListen.load(), juce::dontSendNotification); };
    showTab (0);

    for (auto* c : { &audioCard, &midiCard, &choirCard })
    {
        addAndMakeVisible (c);
        c->onMessage = [this] (const juce::String& m) { toast = m; toastTime = 3.5f; repaint(); };
    }

    drift.setSliderStyle (juce::Slider::LinearHorizontal);
    drift.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    drift.setRange (0.0, 100.0, 1.0);
    drift.setValue (100.0, juce::dontSendNotification);
    drift.setTooltip (juce::String::fromUTF8 ("100 % : la voix garde ses petites variations naturelles.\n0 % : la hauteur est lissée sur le centre de chaque note (plus « droit »)."));
    drift.onValueChange = [this] { repaint (inspectorArea); };
    addAndMakeVisible (drift);

    keyBox.setTooltip (juce::String::fromUTF8 ("Les corrections visent les notes de cette gamme"));
    keyBox.onChange = [this]
    {
        const int id = keyBox.getSelectedId();
        if (id == 1) { session.keyAuto = true; session.keyTonic = session.detectedTonic.load(); session.keyMinor = session.detectedMinor.load(); }
        else if (id == 2) { session.keyAuto = false; session.keyTonic = -1; }
        else if (id >= 10) { session.keyAuto = false; session.keyTonic = (id - 10) / 2; session.keyMinor = ((id - 10) % 2) == 1; }
        roll.repaint();
        if (session.getChoirMask() != 0) session.requestRender();
    };
    addAndMakeVisible (keyBox);
    refreshKeyBox();

    amount.setSliderStyle (juce::Slider::LinearHorizontal);
    amount.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    amount.setRange (0.0, 100.0, 1.0);
    amount.setValue (100.0, juce::dontSendNotification);
    amount.onValueChange = [this] { repaint (inspectorArea); };
    addAndMakeVisible (amount);

    for (auto* b : { &correctSelBtn, &correctAllBtn, &resetBtn })
    {
        addAndMakeVisible (b);
        b->setWantsKeyboardFocus (false);
    }
    correctAllBtn.setColour (juce::TextButton::buttonColourId, accent);
    correctAllBtn.setColour (juce::TextButton::textColourOffId, onAccent);
    correctSelBtn.setTooltip (juce::String::fromUTF8 ("Corriger les notes sélectionnées"));
    resetBtn.setTooltip (juce::String::fromUTF8 ("Remettre les notes sélectionnées comme à l'origine"));
    correctSelBtn.onClick = [this] { correctNotes (false); };
    correctAllBtn.onClick = [this] { correctNotes (true); };
    resetBtn.onClick = [this] { resetSelection(); };

    setResizable (true, true);
    setResizeLimits (980, 600, 4000, 2400);
    setSize (1280, 760);
    updateInspector();
    startTimerHz (60);

   #if SOLFA_DEV_HOOKS // uniquement pour les captures d'écran automatiques (désactivé par défaut)
    if (auto path = juce::SystemStats::getEnvironmentVariable ("SOLFA_DEV_OPEN", {}); path.isNotEmpty())
        openFile (juce::File (path));
   #endif
}

SolfaEditor::~SolfaEditor()
{
    setLookAndFeel (nullptr);
}

//==============================================================================
void SolfaEditor::resized()
{
    auto r = getLocalBounds();
    headerArea = r.removeFromTop (64);
    footerArea = r.removeFromBottom (40);
    inspectorArea = r.removeFromRight (290);
    roll.setBounds (r);
    empty.setBounds (r);

    auto h = headerArea.reduced (16, 12);
    h.removeFromLeft (200); // logo + titre
    if (openBtn.isVisible()) { openBtn.setBounds (h.removeFromLeft (40)); h.removeFromLeft (8); }
    if (captureBtn.isVisible()) { captureBtn.setBounds (h.removeFromLeft (40)); h.removeFromLeft (8); }
    chipX = h.getX();
    h.removeFromLeft (200); // nom du fichier (dessiné)
    h.removeFromLeft (8);
    playBtn.setBounds (h.removeFromLeft (40)); h.removeFromLeft (6);
    stopBtn.setBounds (h.removeFromLeft (40)); h.removeFromLeft (6);
    loopBtn.setBounds (h.removeFromLeft (40)); h.removeFromLeft (16);
    beforeBtn.setBounds (h.removeFromLeft (76));
    afterBtn.setBounds (h.removeFromLeft (76));

    exportBtn.setBounds (h.removeFromRight (112));
    h.removeFromRight (12);
    helpBtn.setBounds (h.removeFromRight (40)); h.removeFromRight (6);
    fitBtn.setBounds (h.removeFromRight (40)); h.removeFromRight (6);
    redoBtn.setBounds (h.removeFromRight (40)); h.removeFromRight (6);
    undoBtn.setBounds (h.removeFromRight (40));

    auto ins = inspectorArea.reduced (20, 18);
    ins.removeFromTop (102);  // note sélectionnée (dessinée)
    auto tabs = ins.removeFromTop (32);
    const int tw = tabs.getWidth() / 3;
    tabTune.setBounds (tabs.removeFromLeft (tw));
    tabExpr.setBounds (tabs.removeFromLeft (tw));
    tabChoir.setBounds (tabs);
    ins.removeFromTop (12);

    // Bas : les cartes à glisser
    auto bottom = inspectorArea.reduced (20, 18);
    choirCard.setBounds (bottom.removeFromBottom (54));
    bottom.removeFromBottom (6);
    midiCard.setBounds (bottom.removeFromBottom (54));
    bottom.removeFromBottom (6);
    audioCard.setBounds (bottom.removeFromBottom (54));

    // Onglet Justesse
    auto t = ins;
    t.removeFromTop (20);
    keyBox.setBounds (t.removeFromTop (30));
    t.removeFromTop (10 + 20);
    amount.setBounds (t.removeFromTop (20));
    t.removeFromTop (6 + 20);
    drift.setBounds (t.removeFromTop (20));
    t.removeFromTop (12);
    auto row = t.removeFromTop (34);
    correctSelBtn.setBounds (row.removeFromLeft (row.getWidth() / 2 - 4));
    row.removeFromLeft (8);
    resetBtn.setBounds (row);
    t.removeFromTop (8);
    correctAllBtn.setBounds (t.removeFromTop (40));

    // Onglet Expression
    auto e = ins;
    e.removeFromTop (20);
    vibSlider.setBounds (e.removeFromTop (20));
    e.removeFromTop (14 + 20);
    transSlider.setBounds (e.removeFromTop (20));
    e.removeFromTop (34);
    exprResetBtn.setBounds (e.removeFromTop (34));

    // Onglet Chœur : une ligne par voix (activer · volume · gauche/droite)
    auto c = ins;
    {
        auto r = c.removeFromTop (28);
        r.removeFromLeft (52); // « Style » (dessiné)
        choirStyleBox.setBounds (r);
    }
    c.removeFromTop (22);
    for (int k = 0; k < 4; ++k)
    {
        auto r = c.removeFromTop (28);
        choirChip[k].setBounds (r.removeFromLeft (92));
        r.removeFromLeft (8);
        const int w = (r.getWidth() - 8) / 2;
        voiceVol[k].setBounds (r.removeFromLeft (w));
        r.removeFromLeft (8);
        voicePanS[k].setBounds (r);
        c.removeFromTop (3);
    }
    c.removeFromTop (18);
    choirLevel.setBounds (c.removeFromTop (20));
    c.removeFromTop (8);
    choirListenBtn.setBounds (c.removeFromTop (30));
}

void SolfaEditor::paint (juce::Graphics& g)
{
    g.fillAll (bg);

    // ---- En-tête -----------------------------------------------------------
    g.setColour (panel);
    g.fillRect (headerArea);
    g.setColour (line);
    g.drawHorizontalLine (headerArea.getBottom() - 1, 0.0f, (float) getWidth());

    auto logo = juce::Rectangle<float> (16.0f, 15.0f, 34.0f, 34.0f);
    g.setColour (accent);
    g.fillRoundedRectangle (logo, 9.0f);
    juce::Path wave;
    wave.startNewSubPath (logo.getX() + 6, logo.getY() + 22);
    wave.cubicTo (logo.getX() + 10, logo.getY() + 22, logo.getX() + 11, logo.getY() + 12, logo.getX() + 15, logo.getY() + 12);
    wave.cubicTo (logo.getX() + 19, logo.getY() + 12, logo.getX() + 20, logo.getY() + 20, logo.getX() + 24, logo.getY() + 17);
    wave.cubicTo (logo.getX() + 26, logo.getY() + 15, logo.getX() + 27, logo.getY() + 11, logo.getX() + 29, logo.getY() + 11);
    g.setColour (onAccent);
    g.strokePath (wave, juce::PathStrokeType (2.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    g.setColour (text);
    g.setFont (sans (19.0f, true));
    g.drawText ("Solfa Studio", 60, 14, 150, 22, juce::Justification::centredLeft);
    g.setColour (muted);
    g.setFont (sans (11.5f));
    g.drawText (juce::CharPointer_UTF8 ("Chaque note à sa juste place"), 60, 35, 150, 16, juce::Justification::centredLeft);

    // Nom du fichier
    auto chip = juce::Rectangle<float> ((float) chipX, 14.0f, 200.0f, 36.0f);
    g.setColour (panel2);
    g.fillRoundedRectangle (chip, 8.0f);
    g.setColour (line);
    g.drawRoundedRectangle (chip, 8.0f, 1.0f);
    const auto f = session.getFile();
    const double sr = session.getSampleRate();
    juce::String chipText = juce::CharPointer_UTF8 ("Aucun fichier");
    const bool araLoaded = session.getAraSourceId() != 0 && session.getLength() > 0;
    if (araLoaded)
    {
        const int secs = (int) ((double) session.getLength() / sr);
        chipText = session.getDisplayName() + juce::String (juce::CharPointer_UTF8 (" · ")) + juce::String (secs / 60) + ":" + juce::String (secs % 60).paddedLeft ('0', 2);
    }
    else if (f.existsAsFile())
    {
        const int secs = (int) ((double) session.getLength() / sr);
 chipText = (session.isFromCapture() ? juce::String::fromUTF8 ("Piste capturée") : f.getFileName()) + juce::String (juce::CharPointer_UTF8 (" · ")) + juce::String (secs / 60) + ":" + juce::String (secs % 60).paddedLeft ('0', 2);
    }
    g.setColour (f.existsAsFile() || araLoaded ? text : muted);
    g.setFont (mono (12.0f));
    g.drawFittedText (chipText, chip.reduced (10.0f, 0.0f).toNearestInt(), juce::Justification::centredLeft, 1, 0.8f);

    // ---- Inspecteur ----------------------------------------------------------
    g.setColour (panel);
    g.fillRect (inspectorArea);
    g.setColour (line);
    g.drawVerticalLine (inspectorArea.getX(), (float) inspectorArea.getY(), (float) inspectorArea.getBottom());
    auto ins = inspectorArea.reduced (20, 18).toFloat();
    g.setColour (muted);
    g.setFont (sans (11.0f));
    g.drawText (juce::CharPointer_UTF8 ("NOTE SÉLECTIONNÉE"), ins.removeFromTop (16.0f), juce::Justification::centredLeft);
    ins.removeFromTop (4.0f);
    auto big = ins.removeFromTop (46.0f);
    g.setColour (selTitle.isEmpty() ? muted : text);
    g.setFont (sans (selTitle.isEmpty() ? 22.0f : 40.0f, true));
    const auto title = selTitle.isEmpty() ? juce::String (juce::CharPointer_UTF8 ("Aucune")) : selTitle;
    g.drawText (title, big, juce::Justification::centredLeft);
    const float tw = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), title);
    g.setColour (accent2);
    g.setFont (mono (15.0f));
    g.drawText (selCents, big.withTrimmedLeft (tw + 12.0f).withTrimmedTop (14.0f), juce::Justification::centredLeft);
    g.setColour (muted);
    g.setFont (sans (12.5f));
    g.drawFittedText (selInfo, ins.removeFromTop (30.0f).toNearestInt(), juce::Justification::topLeft, 2, 0.9f);

    auto label = [&] (juce::Component& c, const juce::String& left, const juce::String& right)
    {
        auto lab = juce::Rectangle<float> ((float) c.getX(), (float) c.getY() - 22.0f, (float) c.getWidth(), 18.0f);
        g.setColour (text);
        g.setFont (sans (13.0f));
        g.drawText (left, lab, juce::Justification::centredLeft);
        g.setColour (muted);
        g.setFont (mono (12.0f));
        g.drawText (right, lab, juce::Justification::centredRight);
    };
    if (tab == 1)
    {
        const bool sel = ! roll.getSelection().empty();
        label (vibSlider, "Vibrato", juce::String ((int) vibSlider.getValue()) + " %");
        const int tv = (int) transSlider.getValue();
        label (transSlider, "Transition", tv < 45 ? juce::String ("franche") : (tv > 55 ? juce::String::fromUTF8 ("glissée") : juce::String ("naturelle")));
        g.setColour (muted);
        g.setFont (sans (10.5f));
        auto tb = transSlider.getBounds().toFloat().translated (0.0f, 20.0f).withHeight (14.0f);
        g.drawText ("franche", tb, juce::Justification::centredLeft);
        g.drawText ("naturelle", tb, juce::Justification::centred);
        g.drawText (juce::String::fromUTF8 ("glissée"), tb, juce::Justification::centredRight);
        auto info = juce::Rectangle<float> ((float) exprResetBtn.getX(), (float) exprResetBtn.getBottom() + 10.0f,
                                            (float) exprResetBtn.getWidth(), 34.0f);
        g.setFont (sans (12.0f));
        g.drawFittedText (sel ? juce::String::fromUTF8 ("S'applique aux notes sélectionnées.\nLa courbe cyan montre le résultat.")
                              : juce::String::fromUTF8 ("Sélectionne des notes (Ctrl + A : toutes)\npour régler leur expression."),
                          info.toNearestInt(), juce::Justification::topLeft, 2, 1.0f);
    }
    else if (! choirTab)
    {
        label (keyBox, juce::String::fromUTF8 ("Tonalité"), {});
        label (amount, "Force de correction", juce::String ((int) amount.getValue()) + " %");
        label (drift, juce::String::fromUTF8 ("Garder la dérive naturelle"), juce::String ((int) drift.getValue()) + " %");
    }
    else
    {
        Key k = currentKey();
        g.setFont (sans (11.0f));
        g.setColour (muted);
        const float hy = (float) choirChip[0].getY() - 18.0f;
        g.setFont (sans (12.5f));
        g.setColour (text);
        g.drawText ("Style", juce::Rectangle<float> ((float) choirChip[0].getX(), (float) choirStyleBox.getY(), 52.0f, (float) choirStyleBox.getHeight()), juce::Justification::centredLeft);
        g.setFont (sans (11.0f));
        g.setColour (muted);
        g.drawText (juce::String::fromUTF8 ("VOIX (EMPILABLES)"), juce::Rectangle<float> ((float) choirChip[0].getX(), hy, 100.0f, 14.0f), juce::Justification::centredLeft);
        g.drawText ("VOLUME", voiceVol[0].getBounds().toFloat().withY (hy).withHeight (14.0f), juce::Justification::centred);
        g.drawText (juce::String::fromUTF8 ("G ↔ D"), voicePanS[0].getBounds().toFloat().withY (hy).withHeight (14.0f), juce::Justification::centred);
        label (choirLevel, juce::String::fromUTF8 ("Volume du chœur"), juce::String ((int) choirLevel.getValue()) + " %");
        auto info = juce::Rectangle<float> ((float) choirListenBtn.getX(), (float) choirListenBtn.getBottom() + 6.0f,
                                            (float) choirListenBtn.getWidth(), 16.0f);
        g.setColour (muted);
        g.setFont (sans (12.0f));
        const juce::String state = session.isChoirBusy() ? juce::String::fromUTF8 ("calcul…")
                                 : (session.getChoirMask() == 0 ? juce::String::fromUTF8 ("choisis une voix")
                                                                : juce::String::fromUTF8 ("prêt"));
        g.drawFittedText (juce::String::fromUTF8 ("Gamme : ") + juce::String::fromUTF8 (keyName (k).c_str()) + juce::String::fromUTF8 (" · chœur ") + state,
                          info.toNearestInt(), juce::Justification::centredLeft, 1, 0.9f);
    }

    g.setColour (muted);
    g.setFont (sans (11.0f));
    g.drawText (juce::String::fromUTF8 ("ENVOYER VERS LE DAW"), juce::Rectangle<float> ((float) audioCard.getX(), (float) audioCard.getY() - 20.0f, (float) audioCard.getWidth(), 16.0f),
                juce::Justification::centredLeft);

    // ---- Barre d'état --------------------------------------------------------
    g.setColour (panel);
    g.fillRect (footerArea);
    g.setColour (line);
    g.drawHorizontalLine (footerArea.getY(), 0.0f, (float) getWidth());
    auto ft = footerArea.reduced (18, 0).toFloat();
    const auto st = session.getState();
    g.setColour (st == Session::State::ready ? ok : (st == Session::State::error ? juce::Colour (0xffff6b6b) : muted));
    g.fillEllipse (ft.getX(), ft.getCentreY() - 4.0f, 8.0f, 8.0f);
    ft.removeFromLeft (18.0f);
    const auto notes = session.getNotes();
    float devSum = 0.0f;
    for (auto& n : notes) devSum += std::abs ((n.editedPitch() - std::round (n.editedPitch())) * 100.0f);
    juce::String status = session.getStatusText();
    if (st == Session::State::ready)
    {
        const juce::String dot (juce::CharPointer_UTF8 (" · "));
        status += dot + juce::String ((int) notes.size()) + " notes" + dot + juce::String (sr / 1000.0, 1) + " kHz" + dot
                  + juce::String (juce::CharPointer_UTF8 ("écart moyen à la note juste : "))
                  + juce::String (juce::roundToInt (notes.empty() ? 0.0f : devSum / (float) notes.size())) + " cents";
    }
    g.setColour (muted);
    g.setFont (sans (12.5f));
    g.drawText (status, ft, juce::Justification::centredLeft);
 if (toastTime > 0.0f)
    {
        g.setFont (sans (12.5f, true));
        g.setColour (ok.withAlpha (juce::jlimit (0.0f, 1.0f, toastTime)));
        g.drawText (toast, ft.withTrimmedRight (200.0f), juce::Justification::centredRight);
    }
    g.setColour (muted);
    g.setFont (mono (11.0f));
    g.drawText ((processor.isStandalone() ? juce::String ("AUTONOME")
                : processor.isUsingAra() ? juce::String::fromUTF8 ("PLUGIN · ARA")
                : (session.isFromCapture() ? juce::String::fromUTF8 ("PLUGIN · PISTE CAPTURÉE") : juce::String ("PLUGIN"))
                  + juce::String::fromUTF8 (" · ") + processor.araStatus())
                + juce::String::fromUTF8 (" · v") + JucePlugin_VersionString,
                ft, juce::Justification::centredRight);
}

//==============================================================================
void SolfaEditor::timerCallback()
{
    const double now = juce::Time::getMillisecondCounterHiRes() * 0.001;
    const float dt = lastTick > 0.0 ? (float) (now - lastTick) : 1.0f / 60.0f;
    lastTick = now;

    const auto st = session.getState();
    const bool ara = processor.isUsingAra();
    if (ara != empty.araMode)
    {
        empty.araMode = ara;
        captureBtn.setVisible (! ara && ! processor.isStandalone());
        openBtn.setVisible (! ara);
        resized();
    }
    const bool capturing = session.isCaptureArmed();
    const bool ready = st == Session::State::ready && ! capturing;
    empty.setVisible (! ready);
    if (! ready) { empty.time += dt; empty.repaint(); }

    for (auto* b : { &openBtn, &playBtn, &stopBtn, &loopBtn, &undoBtn, &redoBtn, &fitBtn, &captureBtn, &helpBtn })
        b->tick (dt);
    captureBtn.setToggleState (capturing, juce::dontSendNotification);
    for (auto* c : { &audioCard, &midiCard }) { c->setEnabled (ready); c->tick (dt); }
    choirCard.setEnabled (ready && session.getChoirMask() != 0 && ! session.isChoirBusy());
    choirCard.tick (dt);
    if (choirTab && (session.isChoirBusy() != lastChoirBusy)) { lastChoirBusy = session.isChoirBusy(); repaint (inspectorArea); }
    if (toastTime > 0.0f) { toastTime -= dt; repaint (footerArea); }

    roll.refresh();
    roll.tick (dt);
    const auto status = session.getStatusText();
    if (status != lastStatus) { lastStatus = status; repaint (footerArea); repaint (headerArea); }
    if (session.getNotesVersion() != lastVersion)
    {
        lastVersion = session.getNotesVersion();
        updateInspector();
        refreshKeyBox();
        repaint (headerArea);
        repaint (footerArea);
    }

    playBtn.setIcon (session.playing.load() ? IconButton::Icon::pause : IconButton::Icon::play);
    undoBtn.setEnabled (session.getUndoManager().canUndo());
    redoBtn.setEnabled (session.getUndoManager().canRedo());
    for (auto* b : { (juce::Component*) &playBtn, (juce::Component*) &stopBtn, (juce::Component*) &exportBtn,
                     (juce::Component*) &correctAllBtn, (juce::Component*) &fitBtn })
        b->setEnabled (ready);

   #if SOLFA_DEV_HOOKS
    static bool done = false;
    if (ready && ! done && session.getNotes().size() > 2)
    {
        done = true;
        session.setShifts ({ 1 }, { 1.0f });
        roll.fitAll();
        roll.selectOnly (4);
        session.setChoirMask (1 | 2);
        for (int k = 0; k < 4; ++k) choirChip[k].setToggleState ((session.getChoirMask() >> k) & 1, juce::dontSendNotification);
        showTab (2);
        session.rangeStart = (int64_t) (0.75 * session.getSampleRate());
        session.rangeEnd = (int64_t) (3.6 * session.getSampleRate());
    }
   #endif
}

void SolfaEditor::updateInspector()
{
    const auto notes = session.getNotes();
    const auto& sel = roll.getSelection();
    {
        float vb = 0.0f, tr = 0.0f; int c = 0;
        for (int i : sel) if (i < (int) notes.size()) { vb += notes[(size_t) i].vibrato; tr += notes[(size_t) i].transition; ++c; }
        if (! vibSlider.isMouseButtonDown() && ! transSlider.isMouseButtonDown())
        {
            vibSlider.setValue (c > 0 ? vb / (float) c * 100.0 : 100.0, juce::dontSendNotification);
            transSlider.setValue (c > 0 ? tr / (float) c * 100.0 : 50.0, juce::dontSendNotification);
        }
        vibSlider.setEnabled (c > 0);
        transSlider.setEnabled (c > 0);
        exprResetBtn.setEnabled (c > 0);
    }
    correctSelBtn.setEnabled (! sel.empty());
    resetBtn.setEnabled (! sel.empty());
    if (sel.empty() || notes.empty())
    {
        selTitle = {};
        selCents = {};
        selInfo = notes.empty() ? juce::String()
                                : juce::String (juce::CharPointer_UTF8 ("Clique sur une note pour la voir ici. Shift + clic pour en choisir plusieurs, Ctrl + A pour tout sélectionner."));
    }
    else if (sel.size() == 1 && *sel.begin() < (int) notes.size())
    {
        const auto& n = notes[(size_t) *sel.begin()];
        const float p = n.editedPitch();
        const int nearest = (int) std::lround (p);
        const float cents = (p - (float) nearest) * 100.0f;
        selTitle = noteName (nearest);
        selCents = (cents >= 0.5f ? "+" : (cents <= -0.5f ? juce::String (juce::CharPointer_UTF8 ("−")) : juce::String (juce::CharPointer_UTF8 ("±"))))
                   + juce::String (juce::roundToInt (std::abs (cents))) + " cents";
        const double sr = session.getSampleRate();
        selInfo = juce::String (juce::CharPointer_UTF8 ("Origine : ")) + noteName (n.nearestSemitone()) + " "
                  + (n.deviationCents() >= 0 ? "+" : juce::String (juce::CharPointer_UTF8 ("−"))) + juce::String (juce::roundToInt (std::abs (n.deviationCents()))) + " cents"
                  + juce::String (juce::CharPointer_UTF8 (" · durée ")) + juce::String ((double) (n.end - n.start) / sr, 2) + " s"
                  + (std::abs (n.shift) > 1.0e-4f ? juce::String::fromUTF8 ("\nModifiée de ") + juce::String (juce::roundToInt (n.shift * 100.0f)) + " cents"
                                       : (n.isEdited() ? juce::String::fromUTF8 ("\nExpression modifiée") : juce::String()));
    }
    else
    {
        selTitle = juce::String ((int) sel.size()) + " notes";
        selCents = {};
        selInfo = juce::CharPointer_UTF8 ("Les déplacements et corrections s'appliquent à toutes les notes sélectionnées.");
    }
    repaint (inspectorArea);
}

//==============================================================================
Key SolfaEditor::currentKey() const
{
    Key k;
    k.tonic = session.keyTonic.load();
    k.minor = session.keyMinor.load();
    return k;
}

void SolfaEditor::refreshKeyBox()
{
    const int sel = session.keyAuto.load() ? 1 : (session.keyTonic.load() < 0 ? 2 : 10 + session.keyTonic.load() * 2 + (session.keyMinor.load() ? 1 : 0));
    keyBox.clear (juce::dontSendNotification);
    Key det; det.tonic = session.detectedTonic.load(); det.minor = session.detectedMinor.load();
    keyBox.addItem (juce::String::fromUTF8 ("Auto : ") + juce::String::fromUTF8 (keyName (det).c_str()), 1);
    keyBox.addItem ("Chromatique (toutes les notes)", 2);
    keyBox.addSeparator();
    for (int t = 0; t < 12; ++t)
        for (int m = 0; m < 2; ++m)
        {
            Key k; k.tonic = t; k.minor = m == 1;
            keyBox.addItem (juce::String::fromUTF8 (keyName (k).c_str()), 10 + t * 2 + m);
        }
    keyBox.setSelectedId (sel, juce::dontSendNotification);
}

void SolfaEditor::showHelp()
{
    auto lab = std::make_unique<juce::Label>();
    lab->setText (juce::String::fromUTF8 (
        "Glisser une note : la déplacer au demi-ton près\n"
        "Alt + glisser : réglage fin, au cent près\n"
        "Clic sur une note : l'écouter (le son suit le geste)\n"
        "Double-clic sur une note : la rendre juste (dans la gamme)\n"
        "C (souris sur la note) ou clic droit : couper la note à cet endroit\n"
        "Clic droit : recoller avec la note voisine\n"
        "Chœur : glisser une note violette pour l'essayer ailleurs (verrouillée)\n"
        "Double-clic sur une note violette : la libérer · clic droit : tout libérer\n"
        "Flèches haut / bas : ±1 demi-ton · Alt : ±10 cents\n"
        "Suppr : remettre la note d'origine\n"
        "Clic sur le clavier : note de piano de référence\n"
        "Glisser sur la règle : zone de travail · Z : zoom dessus\n"
        "Ctrl + molette : zoom · Alt + molette : hauteur\n"
        "A : avant / après · Espace : lecture · F : tout afficher\n"
        "Cartes « Voix corrigée » / « Notes MIDI » : glisse-les dans ton DAW"), juce::dontSendNotification);
    lab->setFont (sans (14.0f));
    lab->setColour (juce::Label::textColourId, text);
    lab->setSize (490, 326);
    juce::CallOutBox::launchAsynchronously (std::move (lab), helpBtn.getScreenBounds(), nullptr);
}

void SolfaEditor::correctNotes (bool allNotes)
{
    const auto notes = session.getNotes();
    const float k = (float) amount.getValue() / 100.0f;
    const float flatten = (1.0f - (float) drift.getValue() / 100.0f) * k;
    const auto key = currentKey();
    std::vector<int> idx;
    std::vector<float> vals, flats;
    for (int i = 0; i < (int) notes.size(); ++i)
    {
        if (! allNotes && ! roll.getSelection().count (i)) continue;
        const auto& n = notes[(size_t) i];
        // Rapproche la note de la note de la gamme la plus proche, selon la force choisie
        const float target = (float) nearestInScale (n.editedPitch(), key);
        idx.push_back (i);
        vals.push_back (n.shift + (target - n.editedPitch()) * k);
        flats.push_back (flatten);
    }
    if (! idx.empty())
        session.setEdits (idx, vals, flats, true, allNotes ? "Corriger toute la piste" : "Corriger la justesse");
}

void SolfaEditor::resetSelection()
{
    std::vector<int> idx (roll.getSelection().begin(), roll.getSelection().end());
    if (! idx.empty())
    {
        Session::EditValues v; v.shift = 0.0f; v.flatten = 0.0f; v.vibrato = 1.0f; v.transition = 0.5f;
        session.applyEdits (idx, std::vector<Session::EditValues> (idx.size(), v), true, "Remettre d'origine");
    }
}

void SolfaEditor::nudgeSelection (float semis)
{
    const auto notes = session.getNotes();
    std::vector<int> idx;
    std::vector<float> vals;
    for (int i : roll.getSelection())
        if (i < (int) notes.size())
        {
            idx.push_back (i);
            vals.push_back (notes[(size_t) i].shift + semis);
        }
    if (! idx.empty())
        session.setShifts (idx, vals, true, "Transposer");
}

void SolfaEditor::applyExpression (bool vibrato)
{
    std::vector<int> idx (roll.getSelection().begin(), roll.getSelection().end());
    if (idx.empty()) return;
    Session::EditValues v;
    if (vibrato) v.vibrato = (float) vibSlider.getValue() / 100.0f;
    else v.transition = (float) transSlider.getValue() / 100.0f;
    session.applyEdits (idx, std::vector<Session::EditValues> (idx.size(), v), true,
                        vibrato ? juce::String ("Vibrato") : juce::String ("Transition"), sliderNewTx);
    // pendant un glisser, toutes les retouches forment une seule annulation
    sliderNewTx = ! (vibSlider.isMouseButtonDown() || transSlider.isMouseButtonDown());
    repaint (inspectorArea);
}

void SolfaEditor::showTab (int which)
{
    tab = which;
    const bool choir = which == 2;
    choirTab = choir;
    tabTune.setToggleState (which == 0, juce::dontSendNotification);
    tabExpr.setToggleState (which == 1, juce::dontSendNotification);
    tabChoir.setToggleState (choir, juce::dontSendNotification);
    for (juce::Component* c : { (juce::Component*) &keyBox, (juce::Component*) &amount, (juce::Component*) &drift,
                                (juce::Component*) &correctSelBtn, (juce::Component*) &resetBtn, (juce::Component*) &correctAllBtn })
        c->setVisible (which == 0);
    for (juce::Component* c : { (juce::Component*) &vibSlider, (juce::Component*) &transSlider, (juce::Component*) &exprResetBtn })
        c->setVisible (which == 1);
    for (auto& chip : choirChip) chip.setVisible (choir);
    for (int k = 0; k < 4; ++k) { voiceVol[k].setVisible (choir); voicePanS[k].setVisible (choir); }
    choirLevel.setVisible (choir);
    choirStyleBox.setVisible (choir);
    choirListenBtn.setVisible (choir);
    repaint (inspectorArea);
}

void SolfaEditor::updateAB()
{
    const bool edited = session.listenEdited.load();
    beforeBtn.setToggleState (! edited, juce::dontSendNotification);
    afterBtn.setToggleState (edited, juce::dontSendNotification);
    roll.repaint();
}

void SolfaEditor::togglePlay()
{
    if (session.getState() != Session::State::ready) return;
    if (! session.playing.load() && session.playhead.load() >= session.getLength())
        session.playhead = 0;
    session.playing = ! session.playing.load();
}

bool SolfaEditor::keyPressed (const juce::KeyPress& k)
{
    const auto mods = k.getModifiers();
    const bool cmd = mods.isCommandDown() || mods.isCtrlDown();
    if (k == juce::KeyPress::spaceKey)                         { togglePlay(); return true; }
    if (cmd && k.getKeyCode() == 'Z' && mods.isShiftDown())   { session.getUndoManager().redo(); return true; }
    if (cmd && k.getKeyCode() == 'Z')                          { session.getUndoManager().undo(); return true; }
    if (cmd && k.getKeyCode() == 'Y')                          { session.getUndoManager().redo(); return true; }
    if (cmd && k.getKeyCode() == 'A')                          { roll.selectAll(); return true; }
    if (cmd && k.getKeyCode() == 'O')                          { chooseFile(); return true; }
    if (cmd && k.getKeyCode() == 'E')                          { chooseExport(); return true; }
    if (k == juce::KeyPress::upKey)                            { nudgeSelection (mods.isAltDown() ? 0.1f : 1.0f); return true; }
    if (k == juce::KeyPress::downKey)                          { nudgeSelection (mods.isAltDown() ? -0.1f : -1.0f); return true; }
    if (k == juce::KeyPress::deleteKey || k == juce::KeyPress::backspaceKey) { resetSelection(); return true; }
    if (k == juce::KeyPress::homeKey)                          { session.playhead = session.voiceStart.load(); return true; }
    if (k == juce::KeyPress::escapeKey)                        { roll.clearSelection(); roll.clearRange(); return true; }
    if (k.getKeyCode() == 'A' && ! cmd)                        { session.listenEdited = ! session.listenEdited.load(); updateAB(); return true; }
    if (k.getKeyCode() == 'Z' && ! cmd)                        { roll.zoomToRange(); return true; }
    if (k.getKeyCode() == 'F' && ! cmd)                        { roll.fitAll(); return true; }
    if (k.getKeyCode() == 'C' && ! cmd)                        { roll.cutAtMouse(); return true; }
    return false;
}

//==============================================================================
void SolfaEditor::openFile (const juce::File& f)
{
    if (processor.isUsingAra())
        return;
    juce::String err;
    session.playing = false;
    roll.clearSelection();
    if (! session.loadFile (f, err))
        showError (err);
}

void SolfaEditor::chooseFile()
{
    chooser = std::make_unique<juce::FileChooser> ("Choisir un fichier audio", juce::File(), Session::supportedWildcard());
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [this] (const juce::FileChooser& fc)
                          {
                              const auto f = fc.getResult();
                              if (f.existsAsFile()) openFile (f);
                          });
}

void SolfaEditor::chooseExport()
{
    if (session.getState() != Session::State::ready) return;
    juce::PopupMenu m;
    m.addSectionHeader ("Format d'export");
    m.addItem (1, "WAV 24 bits (studio)");
    m.addItem (2, "AIFF 24 bits");
    m.addItem (3, juce::String::fromUTF8 ("FLAC 24 bits (sans perte, compressé)"));
    m.addItem (4, juce::String::fromUTF8 ("OGG Vorbis (léger)"));
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&exportBtn), [this] (int r)
    {
        if (r <= 0) return;
        static const char* ext[] = { "", "wav", "aiff", "flac", "ogg" };
        const juce::String fmt = ext[r];
        auto src = session.getFile();
        auto def = src.existsAsFile() ? src.getSiblingFile (src.getFileNameWithoutExtension() + "_solfa." + fmt)
                                      : Session::exportsFolder().getChildFile (juce::File::createLegalFileName (session.getDisplayName()) + "_solfa." + fmt);
        chooser = std::make_unique<juce::FileChooser> (juce::String::fromUTF8 ("Enregistrer la version corrigée"), def, "*." + fmt);
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting,
                              [this, fmt] (const juce::FileChooser& fc)
                              {
                                  auto f = fc.getResult();
                                  if (f == juce::File()) return;
                                  if (! f.hasFileExtension (fmt)) f = f.withFileExtension (fmt);
                                  juce::String err;
                                  if (session.exportTo (f, fmt, err))
                                      juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, juce::CharPointer_UTF8 ("Export terminé"),
                                                                              juce::String (juce::CharPointer_UTF8 ("Fichier enregistré :\n")) + f.getFullPathName());
                                  else
                                      showError (err);
                              });
    });
}

void SolfaEditor::showError (const juce::String& msg)
{
    juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Solfa Studio", msg);
}

bool SolfaEditor::isInterestedInFileDrag (const juce::StringArray& files)
{
    if (processor.isUsingAra())
        return false; // en ARA, l'audio vient de l'objet du DAW
    for (auto& f : files)
        if (juce::File (f).hasFileExtension ("wav;aif;aiff;flac;ogg;mp3"))
            return true;
    return false;
}

void SolfaEditor::fileDragEnter (const juce::StringArray&, int, int) { empty.dragHover = true; empty.repaint(); }
void SolfaEditor::fileDragExit (const juce::StringArray&) { empty.dragHover = false; empty.repaint(); }

void SolfaEditor::filesDropped (const juce::StringArray& files, int, int)
{
    empty.dragHover = false;
    for (auto& path : files)
    {
        juce::File f (path);
        if (f.hasFileExtension ("wav;aif;aiff;flac;ogg;mp3")) { openFile (f); return; }
    }
}
