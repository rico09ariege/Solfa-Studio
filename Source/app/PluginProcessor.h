// Solfa Studio — processeur audio (logiciel autonome et plugin)
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "Session.h"
#include "AraSupport.h"
#include <juce_audio_processors/juce_audio_processors.h>

class SolfaProcessor : public juce::AudioProcessor
                     #if JucePlugin_Enable_ARA
                      , public juce::AudioProcessorARAExtension
                     #endif
                      , private juce::Timer
{
public:
    SolfaProcessor();
    ~SolfaProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Solfa Studio"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override;

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    solfa::Session& getSession() noexcept { return session; }
    bool isStandalone() const noexcept { return wrapperType == wrapperType_Standalone; }

    /** Dans un DAW : la lecture de Solfa suit la tête de lecture du projet. */
    std::atomic<bool> followHost { true };

    /** Vrai quand le DAW a branché Solfa en extension ARA (lecture directe de l'objet audio). */
    bool isUsingAra() const noexcept;
    /** ARA : cette instance joue l'audio des régions (rôle « playback renderer »). */
    bool isAraPlayback() const noexcept;
    /** ARA : cette instance porte l'interface (rôle éditeur) — ses retouches font foi. */
    bool isAraEditor() const noexcept;
    /** Texte court qui explique l'état ARA (pour le pied de page). */
    juce::String araStatus() const;

    /** Fil principal : charge dans Solfa l'objet audio ARA s'il a changé. */
    void syncAra();

private:
    void timerCallback() override { syncAra(); }
   #if JucePlugin_Enable_ARA
    SolfaDocumentController* araDoc() const noexcept;
   #endif
    static BusesProperties makeBuses();
    solfa::Session session;
    bool hostWasPlaying = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SolfaProcessor)
};
