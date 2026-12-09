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
    openButton.setVisible (! busy);
    auto c = r.getCentre();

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
                        : juce::String::fromUTF8 ("Solfa écoute la piste et capture le passage joué. Ou ouvre un fichier :"),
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

    for (auto* b : { (juce::Button*) &openBtn, (juce::Button*) &playBtn, (juce::Button*) &stopBtn, (juce::Button*) &loopBtn,
                     (juce::Button*) &undoBtn, (juce::Button*) &redoBtn, (juce::Button*) &fitBtn })
    {
        addAndMakeVisible (b);
        b->setWantsKeyboardFocus (false);
    }
    loopBtn.setClickingTogglesState (true);
    loopBtn.setToggleState (session.loop.load(), juce::dontSendNotification);

    openBtn.onClick = [this] { chooseFile(); };
    empty.openButton.onClick = [this] { chooseFile(); };
    playBtn.onClick = [this] { togglePlay(); };
    stopBtn.onClick = [this] { session.playing = false; session.playhead = 0; roll.repaint(); };
    loopBtn.onClick = [this] { session.loop = loopBtn.getToggleState(); };
    undoBtn.onClick = [this] { session.getUndoManager().undo(); };
    redoBtn.onClick = [this] { session.getUndoManager().redo(); };
    fitBtn.onClick = [this] { roll.fitAll(); };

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
    openBtn.setBounds (h.removeFromLeft (40));
    h.removeFromLeft (8);
    h.removeFromLeft (210); // nom du fichier (dessiné)
    h.removeFromLeft (8);
    playBtn.setBounds (h.removeFromLeft (40)); h.removeFromLeft (6);
    stopBtn.setBounds (h.removeFromLeft (40)); h.removeFromLeft (6);
    loopBtn.setBounds (h.removeFromLeft (40)); h.removeFromLeft (16);
    beforeBtn.setBounds (h.removeFromLeft (76));
    afterBtn.setBounds (h.removeFromLeft (76));

    exportBtn.setBounds (h.removeFromRight (112));
    h.removeFromRight (12);
    if (captureBtn.isVisible()) { captureBtn.setBounds (h.removeFromRight (40)); h.removeFromRight (12); }
    fitBtn.setBounds (h.removeFromRight (40)); h.removeFromRight (6);
    redoBtn.setBounds (h.removeFromRight (40)); h.removeFromRight (6);
    undoBtn.setBounds (h.removeFromRight (40));

    auto ins = inspectorArea.reduced (20, 20);
    ins.removeFromTop (128);  // note sélectionnée (dessinée)
    ins.removeFromTop (30);   // libellé « Force de correction »
    amount.setBounds (ins.removeFromTop (24));
    ins.removeFromTop (16);
    correctSelBtn.setBounds (ins.removeFromTop (40));
    ins.removeFromTop (8);
    resetBtn.setBounds (ins.removeFromTop (40));
    correctAllBtn.setBounds (inspectorArea.reduced (20, 20).removeFromBottom (48));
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
    auto chip = juce::Rectangle<float> ((float) openBtn.getRight() + 8.0f, 14.0f, 210.0f, 36.0f);
    g.setColour (panel2);
    g.fillRoundedRectangle (chip, 8.0f);
    g.setColour (line);
    g.drawRoundedRectangle (chip, 8.0f, 1.0f);
    const auto f = session.getFile();
    const double sr = session.getSampleRate();
    juce::String chipText = juce::CharPointer_UTF8 ("Aucun fichier");
    if (f.existsAsFile())
    {
        const int secs = (int) ((double) session.getLength() / sr);
 chipText = (session.isFromCapture() ? juce::String::fromUTF8 ("Piste capturée") : f.getFileName()) + juce::String (juce::CharPointer_UTF8 (" · ")) + juce::String (secs / 60) + ":" + juce::String (secs % 60).paddedLeft ('0', 2);
    }
    g.setColour (f.existsAsFile() ? text : muted);
    g.setFont (mono (12.0f));
    g.drawFittedText (chipText, chip.reduced (10.0f, 0.0f).toNearestInt(), juce::Justification::centredLeft, 1, 0.8f);

    // ---- Inspecteur ----------------------------------------------------------
    g.setColour (panel);
    g.fillRect (inspectorArea);
    g.setColour (line);
    g.drawVerticalLine (inspectorArea.getX(), (float) inspectorArea.getY(), (float) inspectorArea.getBottom());
    auto ins = inspectorArea.reduced (20, 20).toFloat();
    g.setColour (muted);
    g.setFont (sans (11.0f));
    g.drawText (juce::CharPointer_UTF8 ("NOTE SÉLECTIONNÉE"), ins.removeFromTop (16.0f), juce::Justification::centredLeft);
    ins.removeFromTop (4.0f);
    auto big = ins.removeFromTop (54.0f);
    g.setColour (selTitle.isEmpty() ? muted : text);
    g.setFont (sans (selTitle.isEmpty() ? 22.0f : 44.0f, true));
    const auto title = selTitle.isEmpty() ? juce::String (juce::CharPointer_UTF8 ("Aucune")) : selTitle;
    g.drawText (title, big, juce::Justification::centredLeft);
    const float tw = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), title);
    g.setColour (accent2);
    g.setFont (mono (15.0f));
    g.drawText (selCents, big.withTrimmedLeft (tw + 12.0f).withTrimmedTop (14.0f), juce::Justification::centredLeft);
    g.setColour (muted);
    g.setFont (sans (12.5f));
    g.drawFittedText (selInfo, ins.removeFromTop (52.0f).toNearestInt(), juce::Justification::topLeft, 3, 0.9f);

    auto lab = juce::Rectangle<float> ((float) amount.getX(), (float) amount.getY() - 28.0f, (float) amount.getWidth(), 22.0f);
    g.setColour (text);
    g.setFont (sans (13.5f));
    g.drawText ("Force de correction", lab, juce::Justification::centredLeft);
    g.setColour (muted);
    g.setFont (mono (13.0f));
    g.drawText (juce::String ((int) amount.getValue()) + " %", lab, juce::Justification::centredRight);

    auto tip = juce::Rectangle<float> ((float) resetBtn.getX(), (float) resetBtn.getBottom() + 20.0f,
                                       (float) resetBtn.getWidth(), (float) (correctAllBtn.getY() - resetBtn.getBottom() - 36));
    g.setColour (muted);
    g.setFont (sans (12.5f));
    g.drawFittedText (juce::String::fromUTF8 ("Glisser une note : au demi-ton près\n"
                                              "Alt + glisser : réglage fin, au cent près\n"
                                              "Double-clic : rendre la note juste\n"
                                              "Flèches haut / bas : ±1 demi-ton\n"
                                              "Ctrl + molette : zoom · Alt + molette : hauteur\n"
                                              "Clic sur une note : l'écouter\n"
                                              "Clic sur le clavier : note de piano\n"
                                              "Glisser sur la règle : zone de travail\n"
                                              "Double-clic sur la zone (ou Z) : zoom dessus\n"
                                              "Clic sur la règle : déplacer la lecture\n"
                                              "A : avant / après · Échap : tout désélectionner"),
                      tip.toNearestInt(), juce::Justification::topLeft, 12, 1.0f);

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
    g.setFont (mono (11.0f));
    g.drawText (processor.isStandalone() ? "AUTONOME" : (session.isFromCapture() ? juce::String::fromUTF8 ("PLUGIN · PISTE CAPTURÉE") : juce::String ("PLUGIN")),
                ft, juce::Justification::centredRight);
}

//==============================================================================
void SolfaEditor::timerCallback()
{
    const double now = juce::Time::getMillisecondCounterHiRes() * 0.001;
    const float dt = lastTick > 0.0 ? (float) (now - lastTick) : 1.0f / 60.0f;
    lastTick = now;

    const auto st = session.getState();
    const bool capturing = session.isCaptureArmed();
    const bool ready = st == Session::State::ready && ! capturing;
    empty.setVisible (! ready);
    if (! ready) { empty.time += dt; empty.repaint(); }

    for (auto* b : { &openBtn, &playBtn, &stopBtn, &loopBtn, &undoBtn, &redoBtn, &fitBtn, &captureBtn })
        b->tick (dt);
    captureBtn.setToggleState (capturing, juce::dontSendNotification);

    roll.refresh();
    roll.tick (dt);
    const auto status = session.getStatusText();
    if (status != lastStatus) { lastStatus = status; repaint (footerArea); repaint (headerArea); }
    if (session.getNotesVersion() != lastVersion)
    {
        lastVersion = session.getNotesVersion();
        updateInspector();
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
        roll.selectOnly (1);
        session.rangeStart = (int64_t) (0.75 * session.getSampleRate());
        session.rangeEnd = (int64_t) (3.6 * session.getSampleRate());
    }
   #endif
}

void SolfaEditor::updateInspector()
{
    const auto notes = session.getNotes();
    const auto& sel = roll.getSelection();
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
                  + (n.isEdited() ? juce::String (juce::CharPointer_UTF8 ("\nModifiée de ")) + juce::String (juce::roundToInt (n.shift * 100.0f)) + " cents" : juce::String());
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
void SolfaEditor::correctNotes (bool allNotes)
{
    const auto notes = session.getNotes();
    const float k = (float) amount.getValue() / 100.0f;
    std::vector<int> idx;
    std::vector<float> vals;
    for (int i = 0; i < (int) notes.size(); ++i)
    {
        if (! allNotes && ! roll.getSelection().count (i)) continue;
        const auto& n = notes[(size_t) i];
        // Rapproche la note de la note juste la plus proche, selon la force choisie
        const float target = std::round (n.editedPitch());
        idx.push_back (i);
        vals.push_back (n.shift + (target - n.editedPitch()) * k);
    }
    if (! idx.empty())
        session.setShifts (idx, vals, true, allNotes ? "Corriger toute la piste" : "Corriger la justesse");
}

void SolfaEditor::resetSelection()
{
    std::vector<int> idx (roll.getSelection().begin(), roll.getSelection().end());
    if (! idx.empty())
        session.setShifts (idx, std::vector<float> (idx.size(), 0.0f), true, "Remettre d'origine");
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
    if (k == juce::KeyPress::homeKey)                          { session.playhead = 0; return true; }
    if (k == juce::KeyPress::escapeKey)                        { roll.clearSelection(); roll.clearRange(); return true; }
    if (k.getKeyCode() == 'A' && ! cmd)                        { session.listenEdited = ! session.listenEdited.load(); updateAB(); return true; }
    if (k.getKeyCode() == 'Z' && ! cmd)                        { roll.zoomToRange(); return true; }
    if (k.getKeyCode() == 'F' && ! cmd)                        { roll.fitAll(); return true; }
    return false;
}

//==============================================================================
void SolfaEditor::openFile (const juce::File& f)
{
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
        auto def = src.getSiblingFile (src.getFileNameWithoutExtension() + "_solfa." + fmt);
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
