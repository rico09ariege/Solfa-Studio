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
    juce::Colour fill = primary ? tint : (on ? panel2.brighter (0.15f) : panel2);
    fill = fill.brighter (0.09f * hoverAmt + 0.06f * downAmt);
    if (! isEnabled()) fill = fill.withMultipliedAlpha (0.5f);
    g.setColour (fill);
    g.fillRoundedRectangle (r, 10.0f);
    if (! primary)
    {
        g.setColour (on ? tint : line);
        g.drawRoundedRectangle (r, 10.0f, on ? 1.5f : 1.0f);
    }

    const auto c = r.getCentre();
    const float s = juce::jmin (r.getWidth(), r.getHeight()) * 0.22f;
    juce::Colour ink = primary ? onAccent : (on ? tint : solfa::theme::text);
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
        case Icon::fullscreen:
        case Icon::exitFullscreen:
        {
            // deux flèches en diagonale : vers les coins (agrandir) ou vers le centre (réduire)
            const bool out = icon == Icon::fullscreen;
            for (int k = 0; k < 2; ++k)
            {
                const float d = k == 0 ? -1.0f : 1.0f;
                const juce::Point<float> tip = out ? juce::Point<float> (c.x + d * s * 1.25f, c.y + d * s * 1.25f)
                                                   : juce::Point<float> (c.x + d * s * 0.25f, c.y + d * s * 0.25f);
                const juce::Point<float> tail = out ? juce::Point<float> (c.x + d * s * 0.25f, c.y + d * s * 0.25f)
                                                    : juce::Point<float> (c.x + d * s * 1.25f, c.y + d * s * 1.25f);
                g.drawLine ({ tail, tip }, 1.8f);
                const float a = -d * (out ? 1.0f : -1.0f) * s * 0.75f;
                juce::Path h;
                h.startNewSubPath (tip.x + a, tip.y);
                h.lineTo (tip);
                h.lineTo (tip.x, tip.y + a);
                g.strokePath (h, stroke);
            }
            break;
        }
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
// Raccourcis modifiables : une ligne par action, clic sur la touche puis appui sur la nouvelle touche
class ShortcutPanel::Rows : public juce::Component
{
public:
    explicit Rows (ShortcutPanel& p) : owner (p)
    {
        for (int i = 0; i < Shortcuts::numActions; ++i)
        {
            auto* b = keyBtns.add (new juce::TextButton());
            b->setWantsKeyboardFocus (false);
            b->onClick = [this, i] { owner.capturing = owner.capturing == i ? -1 : i; owner.message = {}; owner.refresh(); owner.grabKeyboardFocus(); };
            addAndMakeVisible (b);
            auto* c = clearBtns.add (new juce::TextButton (juce::String::fromUTF8 ("×")));
            c->setWantsKeyboardFocus (false);
            c->setTooltip (juce::String::fromUTF8 ("Retirer ce raccourci"));
            c->onClick = [this, i] { owner.shortcuts.clear ((Action) i); owner.capturing = -1; owner.refresh(); };
            addAndMakeVisible (c);
        }
        setSize (100, Shortcuts::numActions * rowH);
    }
    void resized() override
    {
        for (int i = 0; i < keyBtns.size(); ++i)
        {
            auto r = juce::Rectangle<int> (0, i * rowH, getWidth(), rowH).reduced (0, 3);
            clearBtns[i]->setBounds (r.removeFromRight (30));
            r.removeFromRight (6);
            keyBtns[i]->setBounds (r.removeFromRight (170));
        }
    }
    void paint (juce::Graphics& g) override
    {
        juce::String lastGroup;
        for (int i = 0; i < Shortcuts::numActions; ++i)
        {
            const auto& inf = Shortcuts::info ((Action) i);
            auto r = juce::Rectangle<int> (0, i * rowH, getWidth() - 212, rowH);
            if (i % 2 == 0) { g.setColour (panel2.withAlpha (0.45f)); g.fillRoundedRectangle (juce::Rectangle<int> (0, i * rowH, getWidth(), rowH).toFloat(), 6.0f); }
            g.setColour (muted);
            g.setFont (sans (11.0f));
            const auto grp = juce::String::fromUTF8 (inf.group);
            g.drawText (grp != lastGroup ? grp.toUpperCase() : juce::String(), r.removeFromLeft (110).withTrimmedLeft (10), juce::Justification::centredLeft);
            lastGroup = grp;
            g.setColour (text);
            g.setFont (sans (13.5f));
            g.drawText (juce::String::fromUTF8 (inf.label), r, juce::Justification::centredLeft, true);
        }
    }
    void refresh()
    {
        for (int i = 0; i < keyBtns.size(); ++i)
        {
            const bool cap = owner.capturing == i;
            keyBtns[i]->setButtonText (cap ? juce::String::fromUTF8 ("Appuie sur une touche…") : Shortcuts::describe (owner.shortcuts.get ((Action) i)));
            keyBtns[i]->setToggleState (cap, juce::dontSendNotification);
            clearBtns[i]->setEnabled (owner.shortcuts.get ((Action) i).isValid());
        }
    }
    static constexpr int rowH = 36;
private:
    ShortcutPanel& owner;
    juce::OwnedArray<juce::TextButton> keyBtns, clearBtns;
};

ShortcutPanel::ShortcutPanel (Shortcuts& s) : shortcuts (s)
{
    setWantsKeyboardFocus (true);
    rows = std::make_unique<Rows> (*this);
    view.setViewedComponent (rows.get(), false);
    view.setScrollBarsShown (true, false);
    addAndMakeVisible (view);
    for (auto* b : { &resetBtn, &closeBtn })
    {
        addAndMakeVisible (b);
        b->setWantsKeyboardFocus (false);
    }
    closeBtn.setColour (juce::TextButton::buttonColourId, text);
    closeBtn.setColour (juce::TextButton::textColourOffId, bg);
    resetBtn.onClick = [this] { shortcuts.resetAll(); capturing = -1; message = juce::String::fromUTF8 ("Raccourcis remis comme à l'origine."); refresh(); };
    closeBtn.onClick = [this] { if (onClose) onClose(); };
    refresh();
}

void ShortcutPanel::refresh()
{
    rows->refresh();
    repaint();
}

void ShortcutPanel::resized()
{
    const int w = juce::jmin (620, getWidth() - 40), h = juce::jmin (640, getHeight() - 40);
    panel = getLocalBounds().withSizeKeepingCentre (w, h);
    auto r = panel.reduced (24, 20);
    r.removeFromTop (70);
    auto bottom = r.removeFromBottom (40);
    closeBtn.setBounds (bottom.removeFromRight (120));
    bottom.removeFromRight (10);
    resetBtn.setBounds (bottom.removeFromRight (170));
    r.removeFromBottom (30);
    view.setBounds (r);
    rows->setSize (r.getWidth() - view.getScrollBarThickness() - 4, Shortcuts::numActions * Rows::rowH);
}

void ShortcutPanel::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colours::black.withAlpha (0.55f));
    juce::Path p;
    p.addRoundedRectangle (panel.toFloat(), 18.0f);
    juce::DropShadow (juce::Colours::black.withAlpha (0.6f), 30, { 0, 10 }).drawForPath (g, p);
    g.setColour (solfa::theme::panel);
    g.fillPath (p);
    g.setColour (line);
    g.strokePath (p, juce::PathStrokeType (1.0f));
    auto r = panel.reduced (24, 20);
    g.setColour (text);
    g.setFont (sans (22.0f, true));
    g.drawText (juce::String::fromUTF8 ("Raccourcis clavier"), r.removeFromTop (30), juce::Justification::centredLeft);
    g.setColour (muted);
    g.setFont (sans (13.0f));
    g.drawFittedText (juce::String::fromUTF8 ("Clique sur une touche puis appuie sur la nouvelle. Échap : annuler. "
                                              "Enregistrés pour toi, dans tous tes projets."),
                      r.removeFromTop (36), juce::Justification::topLeft, 2, 0.9f);
    auto msg = panel.reduced (24, 20).removeFromBottom (40 + 30).removeFromTop (26);
    g.setColour (message.isEmpty() ? muted : ok);
    g.setFont (sans (12.5f));
    g.drawText (message.isEmpty() ? juce::String::fromUTF8 ("Réservées : flèches, Suppr, Retour arrière, Début, Échap, Tab, Entrée.") : message,
                msg, juce::Justification::centredLeft);
}

bool ShortcutPanel::keyPressed (const juce::KeyPress& k)
{
    if (capturing < 0)
    {
        if (k == juce::KeyPress::escapeKey) { if (onClose) onClose(); }
        return true; // la fenêtre garde le clavier tant qu'elle est ouverte
    }
    if (k == juce::KeyPress::escapeKey) { capturing = -1; message = {}; refresh(); return true; }
    if (Shortcuts::isReserved (k))
    {
        message = juce::String::fromUTF8 ("Cette touche est réservée, choisis-en une autre.");
        refresh();
        return true;
    }
    const auto lost = shortcuts.set ((Action) capturing, k);
    message = lost != Action::count
                ? juce::String::fromUTF8 ("« ") + juce::String::fromUTF8 (Shortcuts::info (lost).label)
                  + juce::String::fromUTF8 (" » n'a plus de raccourci (la touche lui a été reprise).")
                : juce::String::fromUTF8 ("Enregistré.");
    capturing = -1;
    refresh();
    return true;
}

void ShortcutPanel::mouseDown (const juce::MouseEvent& e)
{
    if (! panel.contains (e.getPosition()) && onClose) onClose(); // clic à côté : on ferme
}

//==============================================================================
SettingsPage::SettingsPage (bool isStandalone) : standalone (isStandalone)
{
    for (auto* b : { &folderBtn, &helpOpenBtn })
    {
        addAndMakeVisible (b);
        b->setWantsKeyboardFocus (false);
    }
    folderBtn.setTooltip (juce::String::fromUTF8 ("Documents/Solfa Studio : les fichiers glissés vers le DAW et les captures"));
    addAndMakeVisible (offsetSlider);
    offsetSlider.setSliderStyle (juce::Slider::LinearHorizontal);
    offsetSlider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    offsetSlider.setRange (-300.0, 300.0, 5.0);
    offsetSlider.setDoubleClickReturnValue (true, 0.0);
    offsetSlider.setTooltip (juce::String::fromUTF8 ("Vers la droite : le curseur passe plus tôt (s'il est en retard sur le son). Vers la gauche : plus tard. Double-clic : 0"));
}

namespace
{
struct CardText { const char* title; const char* text; const char* icon; };
const CardText kCards[6] = {
    { "Tonalité", "Les corrections et le chœur visent les notes de cette gamme. Auto : Solfa la devine.",
      "M9 18V5l12-2v13M9 18a3 3 0 1 1-6 0 3 3 0 0 1 6 0zM21 16a3 3 0 1 1-6 0 3 3 0 0 1 6 0z" },
    { "Export", "La voix corrigée dans un fichier : WAV, AIFF, FLAC ou OGG.", "M12 3v12M7 10l5 5 5-5M5 21h14" },
    { "Dossier de Solfa", "Les fichiers glissés vers le DAW et les captures sont rangés dans Documents/Solfa Studio.",
      "M3 7h6l2 2h10v10H3z" },
    { "Découpage des notes", "Modèle de Markov (principe pYIN / Tony) : vibrato, attaques et fins de mots ne coupent plus les notes. Coupe à la main : touche C.",
      "M4 6h16M4 12h10M4 18h6" },
    { "Raccourcis clavier", "Toutes les touches de Solfa sont modifiables. Enregistrés pour toi, dans tous tes projets.",
      "M4 7h16v10H4zM7 10h.01M11 10h.01M15 10h.01M8 14h8" },
    { "Curseur de lecture", "En avance ou en retard sur le son (carte son, casque Bluetooth…) ? Décale-le ici. Réglage gardé pour tous tes projets.",
      "M12 3v18M8 7l4-4 4 4M5 12h14" },
};
}

void SettingsPage::resized()
{
    auto r = getLocalBounds().reduced (28);
    const int cols = r.getWidth() >= 820 ? 3 : 2;
    const int gap = 16;
    const int cw = (r.getWidth() - gap * (cols - 1)) / cols;
    const int chh = 176;
    for (int i = 0; i < 6; ++i)
        cards[(size_t) i] = { r.getX() + (i % cols) * (cw + gap), r.getY() + (i / cols) * (chh + gap), cw, chh };
    auto slot = [&] (int i) { return cards[(size_t) i].reduced (20).removeFromBottom (34); };
    if (keyCtl != nullptr && keyCtl->getParentComponent() == this) keyCtl->setBounds (slot (0));
    if (exportCtl != nullptr) exportCtl->setBounds (slot (1));
    folderBtn.setBounds (slot (2));
    helpOpenBtn.setBounds (slot (4));
    offsetSlider.setBounds (slot (5).withTrimmedRight (86));
}

void SettingsPage::paint (juce::Graphics& g)
{
    g.fillAll (bg);
    for (int i = 0; i < 6; ++i)
    {
        const auto c = cards[(size_t) i].toFloat();
        g.setColour (panel);
        g.fillRoundedRectangle (c, 16.0f);
        g.setColour (line);
        g.drawRoundedRectangle (c.reduced (0.5f), 16.0f, 1.0f);
        auto in = c.reduced (20.0f);
        auto head = in.removeFromTop (22.0f);
        const auto icon = juce::Drawable::parseSVGPath (kCards[i].icon);
        g.setColour (juce::Colour (0xffc7d0de));
        g.strokePath (icon, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded),
                      juce::AffineTransform::scale (20.0f / 24.0f).translated (head.getX(), head.getY() + 1.0f));
        g.setColour (text);
        g.setFont (sans (16.0f, true));
        g.drawText (juce::String::fromUTF8 (kCards[i].title), head.withTrimmedLeft (30.0f), juce::Justification::centredLeft);
        in.removeFromTop (10.0f);
        g.setColour (muted);
        g.setFont (sans (13.0f));
        g.drawFittedText (juce::String::fromUTF8 (kCards[i].text), in.removeFromTop (60.0f).toNearestInt(), juce::Justification::topLeft, 3, 0.9f);

        // Valeur en bas de carte (si pas de bouton)
        juce::String chip;
        if (i == 3) chip = "Markov";
        if (i == 5)
        {
            const int ms = juce::roundToInt (offsetSlider.getValue());
            chip = ms == 0 ? juce::String ("0 ms") : (ms > 0 ? "+" : juce::String::fromUTF8 ("−")) + juce::String (std::abs (ms)) + " ms";
        }
        if (chip.isNotEmpty())
        {
            g.setFont (mono (12.0f));
            const float w = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), chip) + 18.0f;
            auto cr = i == 5 ? juce::Rectangle<float> (in.getRight() - w, in.getBottom() - 30.0f, w, 26.0f)
                             : juce::Rectangle<float> (in.getX(), in.getBottom() - 26.0f, w, 26.0f);
            g.setColour (panel2);
            g.fillRoundedRectangle (cr, 7.0f);
            g.setColour (line);
            g.drawRoundedRectangle (cr, 7.0f, 1.0f);
            g.setColour (text);
            g.drawText (chip, cr, juce::Justification::centred);
        }
    }
    juce::ignoreUnused (standalone);
}

//==============================================================================
SolfaEditor::SolfaEditor (SolfaProcessor& p)
    : AudioProcessorEditor (p), processor (p), session (p.getSession()), roll (session), empty (session),
      settings (p.isStandalone())
{
    setLookAndFeel (&lnf);
    setWantsKeyboardFocus (true);

    addAndMakeVisible (roll);
    addAndMakeVisible (empty);
    roll.onSelectionChanged = [this] { updateInspector(); };
    roll.onMessage = [this] (const juce::String& m) { toast = m; toastTime = 3.5f; repaint(); };
    addAndMakeVisible (modeBar);
    modeBar.onChange = [this] (int m) { setMode (m); };
    addChildComponent (settings);
    settings.folderBtn.onClick = []
    {
        auto dir = Session::exportsFolder();
        dir.createDirectory();
        dir.revealToUser();
    };
    settings.helpOpenBtn.onClick = [this] { showShortcuts(); };
    // Décalage du curseur : préférence de l'utilisateur (dépend de sa carte son, pas du projet)
    session.cursorOffsetMs = juce::jlimit (-300.0, 300.0, shortcuts.getPref ("cursorOffsetMs", 0.0));
    settings.offsetSlider.setValue (session.cursorOffsetMs.load(), juce::dontSendNotification);
    settings.offsetSlider.onValueChange = [this]
    {
        const double v = juce::jlimit (-300.0, 300.0, settings.offsetSlider.getValue());
        session.cursorOffsetMs = v;
        shortcuts.setPref ("cursorOffsetMs", v);
        settings.repaint();
    };
    roll.onMidiChanged = [this] { refreshMidiTools(); };
    addAndMakeVisible (fullBtn);
    fullBtn.setWantsKeyboardFocus (false);
    fullBtn.onClick = [this] { toggleFullscreen(); };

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
    stopBtn.onClick = [this] { session.playing = false; session.playheadStamp = 0.0; session.playhead = session.voiceStart.load(); roll.repaint(); };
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

    settings.addAndMakeVisible (exportBtn);
    settings.exportCtl = &exportBtn;
    exportBtn.setButtonText (juce::String::fromUTF8 ("Exporter la voix corrigée…"));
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

    for (auto* b : { &tabTune, &tabExpr })
    {
        addAndMakeVisible (b);
        b->setWantsKeyboardFocus (false);
    }
    tabTune.onClick = [this] { showTab (0); };
    tabExpr.onClick = [this] { showTab (1); };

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
        choirChip[k].setColour (juce::TextButton::buttonOnColourId, voiceColour (k));
        choirChip[k].setColour (juce::TextButton::textColourOnId, bg);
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
        voiceVol[k].setColour (juce::Slider::trackColourId, voiceColour (k));
        voicePanS[k].setColour (juce::Slider::trackColourId, voiceColour (k));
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
    // Style d'harmonie : Pop (1), Choral (2), Classique (0)
    static const int styleOf[3] = { 1, 2, 0 };
    static const char* styleTips[3] = {
        "Pop : voix chantantes, accords qui bougent peu",
        "Choral : conduite des voix plus stricte (mouvements contraires, pas de quintes parallèles)",
        "Classique : chaque note transposée dans la gamme, comme avant la 0.3" };
    for (int k = 0; k < 3; ++k)
    {
        addChildComponent (styleBtn[k]);
        styleBtn[k].setWantsKeyboardFocus (false);
        styleBtn[k].setRadioGroupId (701);
        styleBtn[k].setColour (juce::TextButton::buttonOnColourId, modeColour (modeChoir));
        styleBtn[k].setColour (juce::TextButton::textColourOnId, bg);
        styleBtn[k].setTooltip (juce::String::fromUTF8 (styleTips[k]));
        styleBtn[k].onClick = [this, k] { session.setChoirStyle (styleOf[k]); refreshStyleButtons(); repaint (inspectorArea); };
    }
    refreshStyleButtons();
    addChildComponent (releaseAllBtn);
    releaseAllBtn.setWantsKeyboardFocus (false);
    releaseAllBtn.setTooltip (juce::String::fromUTF8 ("Rend toutes les notes du chœur déplacées à la main au moteur d'harmonie (Ctrl+Z pour annuler)"));
    releaseAllBtn.onClick = [this]
    {
        const int n = session.clearChoirLocks (-1);
        if (n > 0) { toast = juce::String (n) + juce::String::fromUTF8 (n > 1 ? " notes du chœur libérées" : " note du chœur libérée"); toastTime = 3.5f; }
    };
    // Outils MIDI : déplacer, couper, effacer, créer
    static const char* toolTips[4] = {
        "Déplacer : glisse une note (hauteur et temps), son bord droit pour l'allonger. Maj + clic : plusieurs notes",
        "Couper : clique dans une note à l'endroit où la couper",
        "Effacer : clique sur une note, ou glisse sur plusieurs",
        "Créer : glisse dans le vide pour dessiner une note" };
    for (int k = 0; k < 4; ++k)
    {
        addChildComponent (midiToolBtn[k]);
        midiToolBtn[k].setWantsKeyboardFocus (false);
        midiToolBtn[k].setRadioGroupId (703);
        midiToolBtn[k].setColour (juce::TextButton::buttonOnColourId, modeColour (modeMidi));
        midiToolBtn[k].setColour (juce::TextButton::textColourOnId, bg);
        midiToolBtn[k].setTooltip (juce::String::fromUTF8 (toolTips[k]));
        midiToolBtn[k].onClick = [this, k] { roll.setMidiTool ((PianoRoll::MidiTool) k); };
    }
    addChildComponent (midiResetBtn);
    midiResetBtn.setWantsKeyboardFocus (false);
    midiResetBtn.setTooltip (juce::String::fromUTF8 ("Oublie les retouches MIDI : une note par note chantée, comme au départ (Ctrl+Z pour annuler)"));
    midiResetBtn.onClick = [this] { session.resetMidiNotes(); };
    // Écoute du MIDI avec un petit synthé intégré
    const auto cyan = modeColour (modeMidi);
    auto styleToggle = [&] (juce::TextButton& b)
    {
        addChildComponent (b);
        b.setWantsKeyboardFocus (false);
        b.setColour (juce::TextButton::buttonOnColourId, cyan);
        b.setColour (juce::TextButton::textColourOnId, bg);
    };
    styleToggle (midiListenBtn);
    midiListenBtn.setClickingTogglesState (true);
    midiListenBtn.setTooltip (juce::String::fromUTF8 ("Joue les notes MIDI avec l'instrument choisi pendant la lecture (Espace)"));
    midiListenBtn.onClick = [this] { session.setMidiSynthOn (midiListenBtn.getToggleState()); refreshSynthControls(); };
    static const char* instrTips[4] = { "Piano", "Basse (jouée une octave plus bas)", "Violon (avec vibrato)", "Synthé" };
    for (int k = 0; k < 4; ++k)
    {
        styleToggle (instrBtn[k]);
        instrBtn[k].setRadioGroupId (704);
        instrBtn[k].setTooltip (juce::String::fromUTF8 (instrTips[k]));
        instrBtn[k].onClick = [this, k]
        {
            session.setMidiInstrument (k);
            if (! session.midiSynthOn.load()) session.setMidiSynthOn (true); // choisir un instrument, c'est vouloir l'entendre
            refreshSynthControls();
        };
    }
    for (int k = 0; k < 2; ++k)
    {
        styleToggle (lenBtn[k]);
        lenBtn[k].setRadioGroupId (705);
        lenBtn[k].onClick = [this, k] { session.setMidiShort (k == 0); refreshSynthControls(); };
    }
    lenBtn[0].setTooltip (juce::String::fromUTF8 ("Chaque note dure au plus 0,15 s : on entend bien les attaques et le rythme"));
    lenBtn[1].setTooltip (juce::String::fromUTF8 ("Chaque note dure toute sa longueur"));
    styleToggle (withVoiceBtn);
    withVoiceBtn.setClickingTogglesState (true);
    withVoiceBtn.setTooltip (juce::String::fromUTF8 ("Désactivé : on n'entend que le MIDI"));
    withVoiceBtn.onClick = [this] { session.midiWithVoice = withVoiceBtn.getToggleState(); };
    addChildComponent (midiLevelSlider);
    midiLevelSlider.setSliderStyle (juce::Slider::LinearHorizontal);
    midiLevelSlider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    midiLevelSlider.setRange (0.0, 150.0, 1.0);
    midiLevelSlider.setTooltip (juce::String::fromUTF8 ("Volume du synthé"));
    midiLevelSlider.onValueChange = [this] { session.midiLevel = (float) (midiLevelSlider.getValue() / 100.0); repaint (inspectorArea); };
    refreshSynthControls();
    refreshMidiTools();
    // Sources audio → MIDI : la voix aujourd'hui, guitare et basse au prochain chantier
    for (int k = 0; k < 3; ++k)
    {
        addChildComponent (midiSrcBtn[k]);
        midiSrcBtn[k].setWantsKeyboardFocus (false);
        midiSrcBtn[k].setRadioGroupId (702);
        midiSrcBtn[k].setColour (juce::TextButton::buttonOnColourId, modeColour (modeMidi));
        midiSrcBtn[k].setColour (juce::TextButton::textColourOnId, bg);
        midiSrcBtn[k].setToggleState (k == 0, juce::dontSendNotification);
        midiSrcBtn[k].setEnabled (k == 0);
        midiSrcBtn[k].setTooltip (k == 0 ? juce::String::fromUTF8 ("Une voix ou un instrument seul : une note MIDI par note jouée")
                                         : juce::String::fromUTF8 ("Bientôt : prochain chantier"));
    }
    addChildComponent (choirListenBtn);
    choirListenBtn.setWantsKeyboardFocus (false);
    choirListenBtn.setToggleState (session.choirListen.load(), juce::dontSendNotification);
    choirListenBtn.onClick = [this] { session.choirListen = ! session.choirListen.load(); choirListenBtn.setToggleState (session.choirListen.load(), juce::dontSendNotification); };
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
        else if (id == 3 || id == 4)
        {
            const int t = session.altTonic[(size_t) (id - 3)].load();
            if (t >= 0) { session.keyAuto = false; session.keyTonic = t; session.keyMinor = session.altMinor[(size_t) (id - 3)].load(); }
            juce::Component::SafePointer<SolfaEditor> sp (this); // (écrit ainsi pour le compilateur Microsoft)
            juce::MessageManager::callAsync ([sp] { if (sp != nullptr) sp->refreshKeyBox(); });
        }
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
    setSize (1280, 800);
    setMode (session.uiMode.load(), false);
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
    headerArea = r.removeFromTop (72);
    footerArea = r.removeFromBottom (40);
    inspectorArea = r.removeFromRight (320);
    roll.setBounds (r);
    empty.setBounds (r);
    settings.setBounds (r);

    // ---- En-tête : logo · modes · transport ---------------------------------
    auto h = headerArea.reduced (16, 0);
    auto left = h.removeFromLeft (214);            // logo, titre et fichier (dessinés)
    juce::ignoreUnused (left);
    auto mid = h.withSizeKeepingCentre (h.getWidth(), 40);
    if (openBtn.isVisible()) { openBtn.setBounds (mid.removeFromLeft (40)); mid.removeFromLeft (8); }
    if (captureBtn.isVisible()) { captureBtn.setBounds (mid.removeFromLeft (40)); mid.removeFromLeft (8); }
    auto right = mid;
    fullBtn.setBounds (right.removeFromRight (40)); right.removeFromRight (10);
    loopBtn.setBounds (right.removeFromRight (42)); right.removeFromRight (6);
    stopBtn.setBounds (right.removeFromRight (42)); right.removeFromRight (6);
    playBtn.setBounds (right.removeFromRight (42)); right.removeFromRight (16);
    redoBtn.setBounds (right.removeFromRight (40)); right.removeFromRight (6);
    undoBtn.setBounds (right.removeFromRight (40)); right.removeFromRight (16);
    // la barre de modes, centrée dans la fenêtre quand c'est possible
    const int barW = juce::jlimit (300, 4 * 160 + 8, right.getWidth());
    int barX = getWidth() / 2 - barW / 2;
    barX = juce::jlimit (right.getX(), juce::jmax (right.getX(), right.getRight() - barW), barX);
    modeBar.setBounds (barX, headerArea.getCentreY() - 31, barW, 62);

    // ---- Petits boutons posés sur le piano-roll (en haut à droite) ----------
    {
        auto t = juce::Rectangle<int> (r.getRight() - 14 - (2 * 70 + 8 + 34 + 6 + 34), r.getY() + PianoRoll::rulerHeight + 10,
                                       2 * 70 + 8 + 34 + 6 + 34, 30);
        beforeBtn.setBounds (t.removeFromLeft (70));
        afterBtn.setBounds (t.removeFromLeft (70));
        t.removeFromLeft (8);
        fitBtn.setBounds (t.removeFromLeft (34));
        t.removeFromLeft (6);
        helpBtn.setBounds (t.removeFromLeft (34));
    }

    // ---- Inspecteur -----------------------------------------------------------
    auto bottom = inspectorArea.reduced (20, 18);
    const auto card = bottom.removeFromBottom (54);
    for (auto* c : { &audioCard, &midiCard, &choirCard }) c->setBounds (card);

    auto ins = inspectorArea.reduced (20, 18);
    if (mode == modeEditor)
    {
        ins.removeFromTop (16 + 4 + 46 + 34);    // note sélectionnée (dessinée)
        auto tabs = ins.removeFromTop (32);
        tabTune.setBounds (tabs.removeFromLeft (tabs.getWidth() / 2));
        tabExpr.setBounds (tabs);
        ins.removeFromTop (12);

        // Onglet Justesse
        auto t = ins;
        t.removeFromTop (20);
        if (keyBox.getParentComponent() == this) keyBox.setBounds (t.removeFromTop (30)); else t.removeFromTop (30);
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
    }
    else if (mode == modeChoir)
    {
        ins.removeFromTop (16 + 34 + 40 + 10);  // titre et description (dessinés)
        auto st = ins.removeFromTop (32);
        const int sw = st.getWidth() / 3;
        styleBtn[0].setBounds (st.removeFromLeft (sw));
        styleBtn[1].setBounds (st.removeFromLeft (sw));
        styleBtn[2].setBounds (st);
        ins.removeFromTop (26);
        for (int k = 0; k < 4; ++k)
        {
            auto rr = ins.removeFromTop (28);
            choirChip[k].setBounds (rr.removeFromLeft (92));
            rr.removeFromLeft (8);
            const int w = (rr.getWidth() - 8) / 2;
            voiceVol[k].setBounds (rr.removeFromLeft (w));
            rr.removeFromLeft (8);
            voicePanS[k].setBounds (rr);
            ins.removeFromTop (3);
        }
        ins.removeFromTop (24);
        choirLevel.setBounds (ins.removeFromTop (20));
        ins.removeFromTop (10);
        choirListenBtn.setBounds (ins.removeFromTop (30));
        ins.removeFromTop (6);
        releaseAllBtn.setBounds (ins.removeFromTop (30));
    }
    else if (mode == modeMidi)
    {
        ins.removeFromTop (16 + 34 + 40 + 10);
        auto st = ins.removeFromTop (32);
        const int sw = st.getWidth() / 3;
        midiSrcBtn[0].setBounds (st.removeFromLeft (sw));
        midiSrcBtn[1].setBounds (st.removeFromLeft (sw));
        midiSrcBtn[2].setBounds (st);
        ins.removeFromTop (12 + 46 + 28);       // nombre de notes + titre « Outils » (dessinés)
        for (int row = 0; row < 2; ++row)
        {
            auto rr = ins.removeFromTop (34);
            const int w = (rr.getWidth() - 6) / 2;
            midiToolBtn[row * 2].setBounds (rr.removeFromLeft (w));
            rr.removeFromLeft (6);
            midiToolBtn[row * 2 + 1].setBounds (rr);
            ins.removeFromTop (6);
        }
        midiResetBtn.setBounds (ins.removeFromTop (30));
        ins.removeFromTop (28);                  // titre « Écouter » (dessiné)
        midiListenBtn.setBounds (ins.removeFromTop (32));
        ins.removeFromTop (6);
        {
            auto rr = ins.removeFromTop (30);
            const int w = rr.getWidth() / 4;
            for (int k = 0; k < 3; ++k) instrBtn[k].setBounds (rr.removeFromLeft (w));
            instrBtn[3].setBounds (rr);
        }
        ins.removeFromTop (6);
        {
            auto rr = ins.removeFromTop (28);
            lenBtn[0].setBounds (rr.removeFromLeft (rr.getWidth() / 2));
            lenBtn[1].setBounds (rr);
        }
        ins.removeFromTop (8);
        {
            auto rr = ins.removeFromTop (26);
            withVoiceBtn.setBounds (rr.removeFromLeft (118));
            rr.removeFromLeft (12);
            midiLevelSlider.setBounds (rr);
        }
    }
    if (shortcutPanel != nullptr) shortcutPanel->setBounds (getLocalBounds());
}

void SolfaEditor::paint (juce::Graphics& g)
{
    g.fillAll (bg);
    const auto mc = modeBar.currentColour();
    const auto& info = modeInfo (mode);

    // ---- En-tête -----------------------------------------------------------
    g.setColour (panel);
    g.fillRect (headerArea);
    g.setColour (mc.withAlpha (0.85f));
    g.fillRect (headerArea.withTop (headerArea.getBottom() - 2));

    const float ly = (float) headerArea.getCentreY() - 18.0f;
    auto logo = juce::Rectangle<float> (16.0f, ly, 36.0f, 36.0f);
    g.setColour (accent);
    g.fillRoundedRectangle (logo, 9.0f);
    juce::Path wave;
    const float sc = 36.0f / 34.0f;
    auto P = [&] (float x, float y) { return juce::Point<float> (logo.getX() + x * sc, logo.getY() + y * sc); };
    wave.startNewSubPath (P (6, 22));
    wave.cubicTo (P (10, 22), P (11, 12), P (15, 12));
    wave.cubicTo (P (19, 12), P (20, 20), P (24, 17));
    wave.cubicTo (P (26, 15), P (27, 11), P (29, 11));
    g.setColour (onAccent);
    g.strokePath (wave, juce::PathStrokeType (2.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    g.setColour (text);
    g.setFont (sans (19.0f, true));
    g.drawText ("Solfa Studio", 62, (int) ly - 1, 152, 22, juce::Justification::centredLeft);

    const auto f = session.getFile();
    const double sr = session.getSampleRate();
    juce::String chipText = juce::String::fromUTF8 ("Aucun fichier");
    const bool araLoaded = session.getAraSourceId() != 0 && session.getLength() > 0;
    auto duration = [&] { const int secs = (int) ((double) session.getLength() / sr); return juce::String (secs / 60) + ":" + juce::String (secs % 60).paddedLeft ('0', 2); };
    if (araLoaded)
        chipText = session.getDisplayName() + juce::String::fromUTF8 (" · ") + duration();
    else if (f.existsAsFile())
        chipText = (session.isFromCapture() ? juce::String::fromUTF8 ("Piste capturée") : f.getFileName()) + juce::String::fromUTF8 (" · ") + duration();
    g.setColour (muted);
    g.setFont (sans (11.5f));
    g.drawFittedText (chipText, juce::Rectangle<int> (62, (int) ly + 21, 150, 16), juce::Justification::centredLeft, 1, 0.85f);

    // ---- Inspecteur ----------------------------------------------------------
    g.setColour (panel);
    g.fillRect (inspectorArea);
    g.setColour (line);
    g.drawVerticalLine (inspectorArea.getX(), (float) inspectorArea.getY(), (float) inspectorArea.getBottom());
    auto ins = inspectorArea.reduced (20, 18).toFloat();

    auto label = [&] (juce::Component& c, const juce::String& l, const juce::String& rgt)
    {
        auto lab = juce::Rectangle<float> ((float) c.getX(), (float) c.getY() - 22.0f, (float) c.getWidth(), 18.0f);
        g.setColour (text);
        g.setFont (sans (13.0f));
        g.drawText (l, lab, juce::Justification::centredLeft);
        g.setColour (muted);
        g.setFont (mono (12.0f));
        g.drawText (rgt, lab, juce::Justification::centredRight);
    };
    auto kicker = [&] (const juce::String& k)
    {
        g.setColour (mc);
        g.setFont (sans (11.0f, true));
        g.drawText (k, ins.removeFromTop (16.0f), juce::Justification::centredLeft);
    };
    auto heading = [&]
    {
        kicker (juce::String::fromUTF8 (info.kicker));
        g.setColour (text);
        g.setFont (sans (24.0f, true));
        g.drawText (juce::String::fromUTF8 (info.title), ins.removeFromTop (34.0f), juce::Justification::centredLeft);
        g.setColour (muted);
        g.setFont (sans (13.0f));
        g.drawFittedText (juce::String::fromUTF8 (info.desc), ins.removeFromTop (40.0f).toNearestInt(), juce::Justification::topLeft, 2, 0.9f);
    };

    if (mode == modeEditor)
    {
        kicker (juce::String::fromUTF8 ("MODE ÉDITEUR · NOTE SÉLECTIONNÉE"));
        ins.removeFromTop (4.0f);
        auto big = ins.removeFromTop (46.0f);
        g.setColour (selTitle.isEmpty() ? muted : text);
        g.setFont (sans (selTitle.isEmpty() ? 22.0f : 40.0f, true));
        const auto title = selTitle.isEmpty() ? juce::String::fromUTF8 ("Aucune") : selTitle;
        g.drawText (title, big, juce::Justification::centredLeft);
        const float tw = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), title);
        g.setColour (accent2);
        g.setFont (mono (15.0f));
        g.drawText (selCents, big.withTrimmedLeft (tw + 12.0f).withTrimmedTop (14.0f), juce::Justification::centredLeft);
        g.setColour (muted);
        g.setFont (sans (12.5f));
        g.drawFittedText (selInfo, ins.removeFromTop (30.0f).toNearestInt(), juce::Justification::topLeft, 2, 0.9f);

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
            auto inf = juce::Rectangle<float> ((float) exprResetBtn.getX(), (float) exprResetBtn.getBottom() + 10.0f, (float) exprResetBtn.getWidth(), 34.0f);
            g.setFont (sans (12.0f));
            g.drawFittedText (sel ? juce::String::fromUTF8 ("S'applique aux notes sélectionnées.\nLa courbe cyan montre le résultat.")
                                  : juce::String::fromUTF8 ("Sélectionne des notes (Ctrl + A : toutes)\npour régler leur expression."),
                              inf.toNearestInt(), juce::Justification::topLeft, 2, 1.0f);
        }
        else
        {
            label (keyBox, juce::String::fromUTF8 ("Tonalité"),
                   session.isKeyUncertain() && session.keyAuto.load() ? juce::String::fromUTF8 ("incertaine : vérifie") : juce::String());
            label (amount, "Force de correction", juce::String ((int) amount.getValue()) + " %");
            label (drift, juce::String::fromUTF8 ("Garder la dérive naturelle"), juce::String ((int) drift.getValue()) + " %");
        }
    }
    else if (mode == modeChoir)
    {
        heading();
        const float hy = (float) choirChip[0].getY() - 18.0f;
        g.setFont (sans (11.0f));
        g.setColour (muted);
        g.drawText (juce::String::fromUTF8 ("VOIX (EMPILABLES)"), juce::Rectangle<float> ((float) choirChip[0].getX(), hy, 110.0f, 14.0f), juce::Justification::centredLeft);
        g.drawText ("VOLUME", voiceVol[0].getBounds().toFloat().withY (hy).withHeight (14.0f), juce::Justification::centred);
        g.drawText (juce::String::fromUTF8 ("G ↔ D"), voicePanS[0].getBounds().toFloat().withY (hy).withHeight (14.0f), juce::Justification::centred);
        label (choirLevel, juce::String::fromUTF8 ("Volume du chœur"), juce::String ((int) choirLevel.getValue()) + " %");
        auto inf = juce::Rectangle<float> ((float) releaseAllBtn.getX(), (float) releaseAllBtn.getBottom() + 10.0f, (float) releaseAllBtn.getWidth(), 56.0f);
        const juce::String state = session.isChoirBusy() ? juce::String::fromUTF8 ("calcul…")
                                 : (session.getChoirMask() == 0 ? juce::String::fromUTF8 ("choisis une voix") : juce::String::fromUTF8 ("prêt"));
        g.setColour (muted);
        g.setFont (sans (12.0f));
        g.drawFittedText (juce::String::fromUTF8 ("Gamme : ") + juce::String::fromUTF8 (keyName (currentKey()).c_str())
                              + (session.isKeyUncertain() && session.keyAuto.load() ? juce::String::fromUTF8 (" (incertaine)") : juce::String())
                              + juce::String::fromUTF8 (" · chœur ") + state
                              + juce::String::fromUTF8 ("\nGlisse une note de couleur pour l'essayer ailleurs.\nDouble-clic : la libérer."),
                          inf.toNearestInt(), juce::Justification::topLeft, 3, 0.9f);
    }
    else if (mode == modeMidi)
    {
        heading();
        auto box = juce::Rectangle<float> ((float) midiSrcBtn[0].getX(), (float) midiSrcBtn[0].getBottom() + 12.0f,
                                           (float) (midiSrcBtn[2].getRight() - midiSrcBtn[0].getX()), 46.0f);
        g.setColour (bg);
        g.fillRoundedRectangle (box, 12.0f);
        g.setColour (line);
        g.drawRoundedRectangle (box, 12.0f, 1.0f);
        auto bi = box.reduced (12.0f, 8.0f);
        g.setColour (muted);
        g.setFont (sans (12.0f));
        g.drawText ("Notes MIDI", bi.removeFromTop (12.0f), juce::Justification::centredLeft);
        g.setColour (text);
        g.setFont (mono (17.0f));
        g.drawText (juce::String ((int) session.getMidiNotes().size()), bi, juce::Justification::centredLeft);
        g.setColour (muted);
        g.setFont (sans (12.0f));
        g.drawText (session.isMidiEdited() ? juce::String::fromUTF8 ("retouché à la main") : juce::String::fromUTF8 ("calculé depuis la voix"),
                    box.reduced (12.0f, 8.0f).withTrimmedTop (12.0f), juce::Justification::centredRight);
        g.setFont (sans (11.0f, true));
        g.drawText ("OUTILS", juce::Rectangle<float> (box.getX(), (float) midiToolBtn[0].getY() - 20.0f, box.getWidth(), 14.0f), juce::Justification::centredLeft);
        g.drawText (juce::String::fromUTF8 ("ÉCOUTER LE MIDI"), juce::Rectangle<float> (box.getX(), (float) midiListenBtn.getY() - 20.0f, box.getWidth(), 14.0f),
                    juce::Justification::centredLeft);
        if (session.midiSynthOn.load())
        {
            g.setFont (sans (11.0f));
            g.drawText (session.isMidiSynthReady() ? juce::String::fromUTF8 ("prêt") : juce::String::fromUTF8 ("préparation du son…"),
                        juce::Rectangle<float> (box.getX(), (float) midiListenBtn.getY() - 20.0f, box.getWidth(), 14.0f), juce::Justification::centredRight);
        }
    }
    else
    {
        heading();
        g.setColour (muted);
        g.setFont (sans (13.0f));
        g.drawFittedText (juce::String::fromUTF8 ("Version ") + JucePlugin_VersionString + juce::String::fromUTF8 (" · licence AGPL-3.0\n"
                              "Logiciel libre et non commercial.\nMoteurs : Signalsmith Stretch, JUCE 8, ARA 2.2.\n\n"
                              "Tout est calculé sur ton ordinateur : rien n'est envoyé sur internet."),
                          ins.removeFromTop (120.0f).toNearestInt(), juce::Justification::topLeft, 6, 0.9f);
    }

    if (mode != modeSettings)
    {
        g.setColour (muted);
        g.setFont (sans (11.0f));
        g.drawText (juce::String::fromUTF8 ("ENVOYER VERS LE DAW"), juce::Rectangle<float> ((float) audioCard.getX(), (float) audioCard.getY() - 20.0f, (float) audioCard.getWidth(), 16.0f),
                    juce::Justification::centredLeft);
    }

    // ---- Barre d'état --------------------------------------------------------
    g.setColour (panel);
    g.fillRect (footerArea);
    g.setColour (line);
    g.drawHorizontalLine (footerArea.getY(), 0.0f, (float) getWidth());
    auto ft = footerArea.reduced (18, 0).toFloat();
    const auto st = session.getState();
    g.setColour (st == Session::State::ready ? mc : (st == Session::State::error ? juce::Colour (0xffff6b6b) : muted));
    g.fillEllipse (ft.getX(), ft.getCentreY() - 4.0f, 8.0f, 8.0f);
    ft.removeFromLeft (18.0f);
    g.setColour (muted);
    g.setFont (sans (12.5f));
    g.drawText (footerStatus(), ft, juce::Justification::centredLeft);
    if (toastTime > 0.0f)
    {
        g.setFont (sans (12.5f, true));
        g.setColour (ok.withAlpha (juce::jlimit (0.0f, 1.0f, toastTime)));
        g.drawText (toast, ft.withTrimmedRight (230.0f), juce::Justification::centredRight);
    }
    const juce::String tag = (processor.isStandalone() ? juce::String ("AUTONOME")
                : processor.isUsingAra() ? juce::String::fromUTF8 ("PLUGIN · ARA")
                : (session.isFromCapture() ? juce::String::fromUTF8 ("PLUGIN · PISTE CAPTURÉE") : juce::String ("PLUGIN"))
                  + juce::String::fromUTF8 (" · ") + processor.araStatus())
                + juce::String::fromUTF8 (" · v") + JucePlugin_VersionString;
    g.setFont (mono (11.0f));
    const float tw = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), tag) + 16.0f;
    auto tagR = juce::Rectangle<float> (ft.getRight() - tw, ft.getCentreY() - 11.0f, tw, 22.0f);
    g.setColour (line);
    g.drawRoundedRectangle (tagR, 6.0f, 1.0f);
    g.setColour (muted);
    g.drawText (tag, tagR, juce::Justification::centred);
}

juce::String SolfaEditor::footerStatus() const
{
    const auto st = session.getState();
    if (st != Session::State::ready)
        return session.getStatusText();
    const juce::String dot = juce::String::fromUTF8 (" · ");
    const auto notes = session.getNotes();
    if (mode == modeChoir)
    {
        static const char* styles[3] = { "Classique", "Pop", "Choral" };
        int voices = 0;
        for (int k = 0; k < 4; ++k) voices += (session.getChoirMask() >> k) & 1;
        const auto locks = session.getChoirLocks().size();
        return juce::String::fromUTF8 (keyName (currentKey()).c_str()) + dot + juce::String (voices) + " voix"
               + dot + "style " + styles[juce::jlimit (0, 2, session.getChoirStyle())]
               + (locks > 0 ? dot + juce::String ((int) locks) + juce::String::fromUTF8 (locks > 1 ? " notes verrouillées" : " note verrouillée") : juce::String());
    }
    if (mode == modeMidi)
        return juce::String ((int) notes.size()) + " notes MIDI" + dot + "voix" + dot
               + (session.listenEdited.load() ? juce::String::fromUTF8 ("hauteurs corrigées") : juce::String::fromUTF8 ("hauteurs d'origine (Avant)"));
    if (mode == modeSettings)
        return juce::String::fromUTF8 ("Les réglages sont enregistrés avec le projet");
    float devSum = 0.0f;
    for (auto& n : notes) devSum += std::abs ((n.editedPitch() - std::round (n.editedPitch())) * 100.0f);
    return session.getStatusText() + dot + juce::String ((int) notes.size()) + " notes" + dot + juce::String (session.getSampleRate() / 1000.0, 1) + " kHz" + dot
           + juce::String::fromUTF8 ("écart moyen à la note juste : ")
           + juce::String (juce::roundToInt (notes.empty() ? 0.0f : devSum / (float) notes.size())) + " cents";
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
    if (session.uiMode.load() != mode) setMode (session.uiMode.load()); // projet rechargé
    empty.setVisible (! ready && mode != modeSettings);
    if (! ready && mode != modeSettings) { empty.time += dt; empty.repaint(); }
    if (modeBar.tick (dt))
    {
        // la couleur du mode glisse : filet de l'en-tête, bouton lecture, inspecteur, point d'état
        for (auto* b : { &playBtn, &loopBtn })
        {
            b->tint = modeBar.currentColour();
            b->repaint();
        }
        repaint (headerArea.withTop (headerArea.getBottom() - 2));
        repaint (inspectorArea.withHeight (40));
        repaint (footerArea);
    }

    for (auto* b : { &openBtn, &playBtn, &stopBtn, &loopBtn, &undoBtn, &redoBtn, &fitBtn, &captureBtn, &helpBtn, &fullBtn })
        b->tick (dt);
    if (mode == modeMidi)
    {
        midiResetBtn.setEnabled (session.isMidiEdited());
        const bool ready = session.isMidiSynthReady();
        if (ready != lastSynthReady) { lastSynthReady = ready; repaint (inspectorArea); }
    }
    {
        const bool full = isFullscreen(); // l'état peut changer hors de Solfa (touche du système)
        fullBtn.setIcon (full ? IconButton::Icon::exitFullscreen : IconButton::Icon::fullscreen);
    }
    captureBtn.setToggleState (capturing, juce::dontSendNotification);
    for (auto* c : { &audioCard, &midiCard }) { c->setEnabled (ready); c->tick (dt); }
    choirCard.setEnabled (ready && session.getChoirMask() != 0 && ! session.isChoirBusy());
    choirCard.tick (dt);
    if (mode == modeChoir && (session.isChoirBusy() != lastChoirBusy)) { lastChoirBusy = session.isChoirBusy(); repaint (inspectorArea); }
    if (mode == modeChoir)
    {
        const auto nLocks = session.getChoirLocks().size();
        releaseAllBtn.setEnabled (nLocks > 0);
        if (nLocks != lastLockCount) { lastLockCount = nLocks; repaint (footerArea); }
    }
    if (toastTime > 0.0f) { toastTime -= dt; repaint (footerArea); }

    roll.refresh();
    roll.tick (dt);
    const auto status = session.getStatusText();
    if (status != lastStatus) { lastStatus = status; repaint (footerArea); repaint (headerArea); }
    if (session.getAnalysisId() != lastAnalysis && st == Session::State::ready)
    {
        lastAnalysis = session.getAnalysisId();
        refreshSynthControls(); // réglages d'écoute rechargés avec le projet
        if (session.isKeyUncertain() && session.keyAuto.load())
        {
            Key a; a.tonic = session.detectedTonic.load(); a.minor = session.detectedMinor.load();
            Key b; b.tonic = session.altTonic[0].load(); b.minor = session.altMinor[0].load();
            toast = juce::String::fromUTF8 ("Tonalité incertaine : ") + juce::String::fromUTF8 (keyName (a).c_str()) + " ou "
                    + juce::String::fromUTF8 (keyName (b).c_str()) + juce::String::fromUTF8 (" ? Choisis dans Tonalité.");
            toastTime = 8.0f;
        }
    }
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
                     (juce::Component*) &correctAllBtn, (juce::Component*) &fitBtn, (juce::Component*) &beforeBtn, (juce::Component*) &afterBtn })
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
        const auto devMode = juce::SystemStats::getEnvironmentVariable ("SOLFA_DEV_MODE", "1").getIntValue();
        setMode (devMode, false);
        if (juce::SystemStats::getEnvironmentVariable ("SOLFA_DEV_SHORTCUTS", {}).isNotEmpty()) showShortcuts();
        if (juce::SystemStats::getEnvironmentVariable ("SOLFA_DEV_FULL", {}).isNotEmpty()) toggleFullscreen();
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
    const bool unsure = session.isKeyUncertain();
    keyBox.addItem (juce::String::fromUTF8 ("Auto : ") + juce::String::fromUTF8 (keyName (det).c_str())
                    + (unsure ? juce::String::fromUTF8 (" (incertaine)") : juce::String()), 1);
    if (unsure)
    {
        // Solfa hésite : les deux autres tonalités les plus probables, tout en haut
        keyBox.addSectionHeading (juce::String::fromUTF8 ("Aussi possibles"));
        for (int a = 0; a < 2; ++a)
        {
            Key k; k.tonic = session.altTonic[(size_t) a].load(); k.minor = session.altMinor[(size_t) a].load();
            if (k.tonic >= 0) keyBox.addItem (juce::String::fromUTF8 (keyName (k).c_str()), 3 + a);
        }
        keyBox.addSeparator();
    }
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
    auto key = [this] (Action a) { return Shortcuts::describe (shortcuts.get (a)); };
    auto lab = std::make_unique<juce::Label>();
    lab->setText (juce::String::fromUTF8 (
        "Glisser une note : la déplacer au demi-ton près\n"
        "Alt + glisser : réglage fin, au cent près\n"
        "Clic sur une note : l'écouter (le son suit le geste)\n"
        "Double-clic sur une note : la rendre juste (dans la gamme)\n")
        + key (Action::cutNote) + juce::String::fromUTF8 (" (souris sur la note) ou clic droit : couper la note\n"
        "Chœur : glisser une note de couleur pour l'essayer ailleurs · double-clic : la libérer\n"
        "MIDI : outils ") + key (Action::midiMove) + " / " + key (Action::cutNote) + " / " + key (Action::midiErase) + " / " + key (Action::midiDraw)
        + juce::String::fromUTF8 (" · Suppr : effacer\n"
        "Flèches haut / bas : ±1 demi-ton · Alt : ±10 cents · Suppr : note d'origine\n"
        "Modes : ") + key (Action::modeEditor) + " " + key (Action::modeChoir) + " " + key (Action::modeMidi) + " " + key (Action::modeSettings)
        + juce::String::fromUTF8 (" · plein écran : ") + key (Action::fullscreen) + juce::String::fromUTF8 ("\n"
        "Lecture : ") + key (Action::play) + juce::String::fromUTF8 (" · avant / après : ") + key (Action::beforeAfter)
        + juce::String::fromUTF8 (" · tout afficher : ") + key (Action::fitAll) + juce::String::fromUTF8 ("\n"
        "Ctrl + molette : zoom · Alt + molette : hauteur\n"
        "Raccourcis modifiables : Réglages → Raccourcis clavier"), juce::dontSendNotification);
    lab->setFont (sans (14.0f));
    lab->setColour (juce::Label::textColourId, text);
    lab->setSize (560, 300);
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
    tab = juce::jlimit (0, 1, which);
    applyMode();
}

void SolfaEditor::setMode (int m, bool animate)
{
    m = juce::jlimit (0, (int) modeCount - 1, m);
    const bool changed = m != mode;
    mode = m;
    session.uiMode = m;
    modeBar.setMode (m, animate);
    if (! animate) { playBtn.tint = modeColour (m); loopBtn.tint = modeColour (m); }
    // les boutons « actifs » et les curseurs prennent la couleur du mode
    lnf.setColour (juce::TextButton::buttonOnColourId, modeColour (m));
    lnf.setColour (juce::Slider::trackColourId, modeColour (m));
    sendLookAndFeelChange();
    applyMode();
    juce::ignoreUnused (changed);
}

void SolfaEditor::refreshStyleButtons()
{
    const int st = session.getChoirStyle(); // 0 classique, 1 pop, 2 choral
    styleBtn[0].setToggleState (st == 1, juce::dontSendNotification);
    styleBtn[1].setToggleState (st == 2, juce::dontSendNotification);
    styleBtn[2].setToggleState (st == 0, juce::dontSendNotification);
}

void SolfaEditor::applyMode()
{
    const bool ed = mode == modeEditor, ch = mode == modeChoir, mi = mode == modeMidi, se = mode == modeSettings;

    // Le menu de tonalité sert en Justesse et dans les Réglages : on le déplace
    if (se && keyBox.getParentComponent() != &settings) { settings.addAndMakeVisible (keyBox); settings.keyCtl = &keyBox; }
    if (! se && keyBox.getParentComponent() != this)    { addChildComponent (keyBox); settings.keyCtl = nullptr; }

    roll.setVisible (! se);
    settings.setVisible (se);
    if (! se) roll.setMode (mode);
    for (auto* c : { (juce::Component*) &beforeBtn, (juce::Component*) &afterBtn, (juce::Component*) &fitBtn, (juce::Component*) &helpBtn })
        c->setVisible (! se);

    tabTune.setVisible (ed);
    tabExpr.setVisible (ed);
    tabTune.setToggleState (tab == 0, juce::dontSendNotification);
    tabExpr.setToggleState (tab == 1, juce::dontSendNotification);
    for (juce::Component* c : { (juce::Component*) &amount, (juce::Component*) &drift,
                                (juce::Component*) &correctSelBtn, (juce::Component*) &resetBtn, (juce::Component*) &correctAllBtn })
        c->setVisible (ed && tab == 0);
    if (! se) keyBox.setVisible (ed && tab == 0);
    for (juce::Component* c : { (juce::Component*) &vibSlider, (juce::Component*) &transSlider, (juce::Component*) &exprResetBtn })
        c->setVisible (ed && tab == 1);

    for (auto& chip : choirChip) chip.setVisible (ch);
    for (int k = 0; k < 4; ++k) { voiceVol[k].setVisible (ch); voicePanS[k].setVisible (ch); }
    for (auto& b : styleBtn) b.setVisible (ch);
    choirLevel.setVisible (ch);
    choirListenBtn.setVisible (ch);
    releaseAllBtn.setVisible (ch);
    if (ch) refreshStyleButtons();
    for (auto& b : midiSrcBtn) b.setVisible (mi);
    for (auto& b : midiToolBtn) b.setVisible (mi);
    midiResetBtn.setVisible (mi);
    for (juce::Component* c : { (juce::Component*) &midiListenBtn, (juce::Component*) &withVoiceBtn, (juce::Component*) &midiLevelSlider })
        c->setVisible (mi);
    for (auto& b : instrBtn) b.setVisible (mi);
    for (auto& b : lenBtn) b.setVisible (mi);
    if (mi) refreshSynthControls();

    audioCard.setVisible (ed);
    choirCard.setVisible (ch);
    midiCard.setVisible (mi);

    resized();
    settings.resized();
    repaint();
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
    if (! session.playing.load()) session.playheadStamp = 0.0; // pause : le curseur s'arrête net
}

bool SolfaEditor::keyPressed (const juce::KeyPress& k)
{
    const auto mods = k.getModifiers();
    const bool cmd = mods.isCommandDown() || mods.isCtrlDown();
    // Touches fixes (non modifiables)
    if (cmd && k.getKeyCode() == 'Z' && mods.isShiftDown())   { session.getUndoManager().redo(); return true; }
    if (k == juce::KeyPress::upKey)                            { nudgeSelection (mods.isAltDown() ? 0.1f : 1.0f); return true; }
    if (k == juce::KeyPress::downKey)                          { nudgeSelection (mods.isAltDown() ? -0.1f : -1.0f); return true; }
    if (k == juce::KeyPress::deleteKey || k == juce::KeyPress::backspaceKey)
    {
        if (mode == modeMidi) roll.deleteSelectedMidi();
        else if (mode == modeChoir) roll.releaseSelectedChoir();
        else resetSelection();
        return true;
    }
    if (k == juce::KeyPress::homeKey)                          { session.playhead = session.voiceStart.load(); return true; }
    if (k == juce::KeyPress::escapeKey)
    {
        if (isFullscreen()) toggleFullscreen();
        roll.clearSelection(); roll.clearRange();
        return true;
    }
    // Raccourcis modifiables (Réglages → Raccourcis clavier)
    Action a;
    if (shortcuts.find (k, a)) { perform (a); return true; }
    return false;
}

void SolfaEditor::perform (Action a)
{
    switch (a)
    {
        case Action::modeEditor:   setMode (modeEditor); break;
        case Action::modeChoir:    setMode (modeChoir); break;
        case Action::modeMidi:     setMode (modeMidi); break;
        case Action::modeSettings: setMode (modeSettings); break;
        case Action::play:         togglePlay(); break;
        case Action::beforeAfter:  session.listenEdited = ! session.listenEdited.load(); updateAB(); break;
        case Action::fitAll:       roll.fitAll(); break;
        case Action::zoomRange:    roll.zoomToRange(); break;
        case Action::cutNote:      if (mode == modeMidi) roll.setMidiTool (PianoRoll::MidiTool::cut); else roll.cutAtMouse(); break;
        case Action::undo:         session.getUndoManager().undo(); break;
        case Action::redo:         session.getUndoManager().redo(); break;
        case Action::selectAll:    roll.selectAll(); break;
        case Action::openFile:     chooseFile(); break;
        case Action::exportAudio:  chooseExport(); break;
        case Action::midiMove:
        case Action::midiErase:
        case Action::midiDraw:
            if (mode != modeMidi) setMode (modeMidi);
            roll.setMidiTool (a == Action::midiMove ? PianoRoll::MidiTool::move
                              : a == Action::midiErase ? PianoRoll::MidiTool::erase : PianoRoll::MidiTool::draw);
            break;
        case Action::fullscreen:   toggleFullscreen(); break;
        case Action::help:         showHelp(); break;
        case Action::count:        break;
    }
}

void SolfaEditor::refreshSynthControls()
{
    const bool on = session.midiSynthOn.load();
    midiListenBtn.setToggleState (on, juce::dontSendNotification);
    midiListenBtn.setButtonText (on ? juce::String::fromUTF8 ("Écoute du MIDI : activée") : juce::String::fromUTF8 ("Écouter le MIDI"));
    for (int k = 0; k < 4; ++k) instrBtn[k].setToggleState (session.getMidiInstrument() == k, juce::dontSendNotification);
    lenBtn[0].setToggleState (session.isMidiShort(), juce::dontSendNotification);
    lenBtn[1].setToggleState (! session.isMidiShort(), juce::dontSendNotification);
    withVoiceBtn.setToggleState (session.midiWithVoice.load(), juce::dontSendNotification);
    midiLevelSlider.setValue (session.midiLevel.load() * 100.0, juce::dontSendNotification);
    for (auto* c : { (juce::Component*) &lenBtn[0], (juce::Component*) &lenBtn[1], (juce::Component*) &withVoiceBtn, (juce::Component*) &midiLevelSlider })
        c->setAlpha (on ? 1.0f : 0.55f);
    repaint (inspectorArea);
}

void SolfaEditor::refreshMidiTools()
{
    const int t = (int) roll.getMidiTool();
    static const Action toolKeys[4] = { Action::midiMove, Action::cutNote, Action::midiErase, Action::midiDraw };
    static const char* names[4] = { "Déplacer", "Couper", "Effacer", "Créer" };
    for (int k = 0; k < 4; ++k)
    {
        midiToolBtn[k].setToggleState (k == t, juce::dontSendNotification);
        const auto key = shortcuts.get (toolKeys[k]);
        midiToolBtn[k].setButtonText (juce::String::fromUTF8 (names[k]) + (key.isValid() ? "  (" + Shortcuts::describe (key) + ")" : juce::String()));
    }
    repaint (inspectorArea);
}

bool SolfaEditor::isFullscreen() const
{
    if (processor.isStandalone())
        return juce::Desktop::getInstance().getKioskModeComponent() != nullptr;
    return pluginFull;
}

void SolfaEditor::toggleFullscreen()
{
    if (processor.isStandalone())
    {
        // Logiciel autonome : vrai plein écran (sans barre de titre ni barre des tâches)
        auto& desk = juce::Desktop::getInstance();
        if (desk.getKioskModeComponent() != nullptr) desk.setKioskModeComponent (nullptr, false);
        else if (auto* top = getTopLevelComponent()) desk.setKioskModeComponent (top, false);
    }
    else
    {
        // Dans un DAW, la fenêtre appartient au DAW : Solfa s'agrandit à la taille de l'écran
        if (! pluginFull)
        {
            sizeBeforeFull = getLocalBounds();
            const auto* d = juce::Desktop::getInstance().getDisplays().getDisplayForRect (getScreenBounds());
            const auto area = d != nullptr ? d->userArea : juce::Rectangle<int> (0, 0, 1600, 1000);
            pluginFull = true;
            setSize (juce::jlimit (980, 4000, area.getWidth()), juce::jlimit (600, 2400, area.getHeight() - 60));
            toast = juce::String::fromUTF8 ("Solfa prend tout l'écran · Échap ou ") + Shortcuts::describe (shortcuts.get (Action::fullscreen)) + " pour revenir";
            toastTime = 4.0f;
        }
        else
        {
            pluginFull = false;
            if (! sizeBeforeFull.isEmpty()) setSize (sizeBeforeFull.getWidth(), sizeBeforeFull.getHeight());
        }
    }
    fullBtn.setIcon (isFullscreen() ? IconButton::Icon::exitFullscreen : IconButton::Icon::fullscreen);
    fullBtn.setTooltip (isFullscreen() ? juce::String::fromUTF8 ("Quitter le plein écran") : juce::String::fromUTF8 ("Plein écran"));
}

void SolfaEditor::showShortcuts()
{
    shortcutPanel = std::make_unique<ShortcutPanel> (shortcuts);
    juce::Component::SafePointer<SolfaEditor> self (this);
    shortcutPanel->onClose = [self]
    {
        juce::MessageManager::callAsync ([sp = self]
        {
            if (sp == nullptr) return;
            sp->shortcutPanel.reset();
            sp->refreshMidiTools();
            sp->repaint();
            sp->grabKeyboardFocus();
        });
    };
    addAndMakeVisible (*shortcutPanel);
    shortcutPanel->setBounds (getLocalBounds());
    shortcutPanel->grabKeyboardFocus();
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
