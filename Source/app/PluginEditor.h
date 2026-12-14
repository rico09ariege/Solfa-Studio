// Solfa Studio — fenêtre principale
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "ModeBar.h"
#include "Shortcuts.h"
#include "PianoRoll.h"
#include "PluginProcessor.h"
#include "Theme.h"
#include "Scale.h"

#include <juce_audio_processors/juce_audio_processors.h>

/** Bouton à icône vectorielle (lecture, stop, boucle, annuler…). */
class IconButton : public juce::Button
{
public:
    enum class Icon { play, pause, stop, loop, undo, redo, open, fit, record, help, fullscreen, exitFullscreen };
    IconButton (const juce::String& name, Icon i, bool primary = false);
    void setIcon (Icon i) { if (icon != i) { icon = i; repaint(); } }
    void paintButton (juce::Graphics&, bool over, bool down) override;
    void tick (float dt);
    float pulse = 0.0f; // animation (enregistrement)
    juce::Colour tint { solfa::theme::accent }; // couleur du bouton principal (suit le mode)
private:
    Icon icon;
    bool primary;
    float hoverAmt = 0.0f, downAmt = 0.0f;
};

/** Écran d'accueil : zone de dépôt et progression de l'analyse. */
class EmptyState : public juce::Component
{
public:
    explicit EmptyState (solfa::Session& s);
    void paint (juce::Graphics&) override;
    void resized() override;
    juce::TextButton openButton { "Ouvrir un fichier audio" };
    bool dragHover = false;
    bool pluginMode = false;
    bool araMode = false;
    float time = 0.0f, fade = 0.0f;
private:
    solfa::Session& session;
};

/** Carte à glisser vers le DAW : la voix corrigée (audio) ou les notes (MIDI). */
class DragCard : public juce::Component, public juce::SettableTooltipClient
{
public:
    enum class Kind { audio, midi, choir };
    DragCard (solfa::Session& s, Kind k);
    void paint (juce::Graphics&) override;
    void mouseEnter (const juce::MouseEvent&) override { hovered = true; }
    void mouseExit (const juce::MouseEvent&) override { hovered = false; }
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void tick (float dt);
    std::function<void (const juce::String&)> onMessage;
private:
    juce::File prepareFile (juce::String& err);
    solfa::Session& session;
    Kind kind;
    bool hovered = false, dragging = false;
    float hoverAmt = 0.0f, shimmer = 0.0f, done = 0.0f, lift = 0.0f;
};

/** Page « Réglages » : des cartes pour ce qui n'a pas besoin d'être sous les yeux en permanence. */
class SettingsPage : public juce::Component
{
public:
    explicit SettingsPage (bool standalone);
    void paint (juce::Graphics&) override;
    void resized() override;
    juce::TextButton folderBtn { juce::String::fromUTF8 ("Ouvrir le dossier") };
    juce::TextButton helpOpenBtn { juce::String::fromUTF8 ("Modifier les raccourcis") };
    juce::Slider offsetSlider;            // décalage du curseur de lecture (ms)
    juce::Component* keyCtl = nullptr;    // menu de tonalité (prêté par l'éditeur)
    juce::Component* exportCtl = nullptr; // bouton d'export
    juce::String modeText, keyText;
private:
    std::array<juce::Rectangle<int>, 6> cards;
    bool standalone;
};

/** Fenêtre (posée sur l'éditeur) pour modifier les raccourcis clavier. */
class ShortcutPanel : public juce::Component
{
public:
    explicit ShortcutPanel (solfa::Shortcuts& s);
    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void refresh();
    std::function<void()> onClose;
private:
    class Rows;
    solfa::Shortcuts& shortcuts;
    juce::Viewport view;
    std::unique_ptr<Rows> rows;
    juce::TextButton resetBtn { juce::String::fromUTF8 ("Valeurs d'origine") }, closeBtn { "Fermer" };
    int capturing = -1;
    juce::String message;
    juce::Rectangle<int> panel;
    friend class Rows;
};

class SolfaEditor : public juce::AudioProcessorEditor,
                    public juce::FileDragAndDropTarget,
                    private juce::Timer
{
public:
    explicit SolfaEditor (SolfaProcessor&);
    ~SolfaEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;

    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void fileDragEnter (const juce::StringArray&, int, int) override;
    void fileDragExit (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray&, int, int) override;

private:
    void timerCallback() override;
    void openFile (const juce::File&);
    void chooseFile();
    void chooseExport();
    void togglePlay();
    void updateAB();
    void correctNotes (bool allNotes);
    void resetSelection();
    void nudgeSelection (float semis);
    void updateInspector();
    void showError (const juce::String&);
    void setMode (int m, bool animate = true);
    void perform (solfa::Action a);
    void toggleFullscreen();
    bool isFullscreen() const;
    void showShortcuts();
    void refreshMidiTools();
    void applyMode();
    juce::String footerStatus() const;

    SolfaProcessor& processor;
    solfa::Session& session;
    solfa::theme::LookAndFeel lnf;

    solfa::PianoRoll roll;
    EmptyState empty;
    solfa::ModeBar modeBar;
    SettingsPage settings;
    int mode = solfa::modeEditor;

    IconButton openBtn { "Ouvrir un fichier", IconButton::Icon::open };
    IconButton playBtn { "Lecture / pause (espace)", IconButton::Icon::play, true };
    IconButton stopBtn { juce::String::fromUTF8 ("Revenir au début"), IconButton::Icon::stop };
    IconButton loopBtn { "Lecture en boucle", IconButton::Icon::loop };
    IconButton undoBtn { "Annuler (Ctrl+Z)", IconButton::Icon::undo };
    IconButton redoBtn { juce::String::fromUTF8 ("Rétablir (Ctrl+Y)"), IconButton::Icon::redo };
    IconButton fitBtn  { "Tout afficher (F)", IconButton::Icon::fit };
    IconButton helpBtn { juce::String::fromUTF8 ("Gestes et raccourcis"), IconButton::Icon::help };
    juce::TextButton beforeBtn { "Avant" }, afterBtn { juce::String::fromUTF8 ("Après") };
    juce::TextButton exportBtn { "Exporter" };
    IconButton captureBtn { juce::String::fromUTF8 ("Capturer la piste du DAW (puis lance la lecture)"), IconButton::Icon::record };

    juce::Slider amount, drift;
    juce::ComboBox keyBox;
    void refreshKeyBox();
    void showHelp();
    solfa::Key currentKey() const;
    juce::TextButton correctSelBtn { juce::String::fromUTF8 ("Corriger") };
    juce::TextButton correctAllBtn { "Corriger toute la piste" };
    juce::TextButton resetBtn { juce::String::fromUTF8 ("Remettre d'origine") };

    DragCard audioCard { session, DragCard::Kind::audio };
    DragCard midiCard { session, DragCard::Kind::midi };
    DragCard choirCard { session, DragCard::Kind::choir };

    // Mode éditeur : deux onglets
    juce::TextButton tabTune { "Justesse" }, tabExpr { "Expression" };
    int tab = 0; // 0 justesse, 1 expression
    bool lastChoirBusy = false;
    size_t lastLockCount = 0;
    // Mode chœur
    juce::TextButton styleBtn[3] { juce::TextButton ("Pop"), juce::TextButton ("Choral"), juce::TextButton ("Classique") };
    juce::TextButton releaseAllBtn { juce::String::fromUTF8 ("Libérer les notes verrouillées") };
    void refreshStyleButtons();
    // Mode audio → MIDI
    juce::TextButton midiSrcBtn[3] { juce::TextButton ("Voix"), juce::TextButton ("Guitare"), juce::TextButton ("Basse") };
    juce::TextButton midiToolBtn[4] { juce::TextButton (juce::String::fromUTF8 ("Déplacer")), juce::TextButton ("Couper"),
                                      juce::TextButton ("Effacer"), juce::TextButton (juce::String::fromUTF8 ("Créer")) };
    juce::TextButton midiResetBtn { juce::String::fromUTF8 ("Recalculer depuis la voix") };
    // Écoute du MIDI (synthé intégré)
    juce::TextButton midiListenBtn { juce::String::fromUTF8 ("Écouter le MIDI") };
    juce::TextButton instrBtn[4] { juce::TextButton ("Piano"), juce::TextButton ("Basse"), juce::TextButton ("Violon"),
                                   juce::TextButton (juce::String::fromUTF8 ("Synthé")) };
    juce::TextButton lenBtn[2] { juce::TextButton ("Notes courtes"), juce::TextButton ("Notes longues") };
    juce::TextButton withVoiceBtn { "Avec la voix" };
    juce::Slider midiLevelSlider;
    void refreshSynthControls();
    // Raccourcis et plein écran
    solfa::Shortcuts shortcuts;
    std::unique_ptr<ShortcutPanel> shortcutPanel;
    IconButton fullBtn { juce::String::fromUTF8 ("Plein écran"), IconButton::Icon::fullscreen };
    bool pluginFull = false;
    juce::Rectangle<int> sizeBeforeFull;
    void showTab (int which);
    juce::Slider vibSlider, transSlider;
    juce::TextButton exprResetBtn { juce::String::fromUTF8 ("Expression d'origine") };
    bool sliderNewTx = true;
    void applyExpression (bool vibrato);
    juce::TextButton choirChip[4] { juce::TextButton (juce::String::fromUTF8 ("Tierce ↑")), juce::TextButton (juce::String::fromUTF8 ("Quinte ↑")),
                                    juce::TextButton (juce::String::fromUTF8 ("Tierce ↓")), juce::TextButton (juce::String::fromUTF8 ("Octave ↑")) };
    juce::Slider choirLevel;
    juce::Slider voiceVol[4], voicePanS[4];
    juce::TextButton choirListenBtn { juce::String::fromUTF8 ("Entendre le chœur avec la voix") };
    juce::String toast;
    float toastTime = 0.0f;

    juce::TooltipWindow tooltips { this, 600 };
    std::unique_ptr<juce::FileChooser> chooser;

    juce::Rectangle<int> headerArea, inspectorArea, footerArea;
    juce::String selTitle, selCents, selInfo;
    uint32_t lastVersion = 0, lastAnalysis = 0;
    bool lastSynthReady = false;
    double lastTick = 0.0;
    int chipX = 0;
    juce::String lastStatus;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SolfaEditor)
};
