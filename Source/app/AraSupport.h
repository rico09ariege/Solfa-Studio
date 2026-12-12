// Solfa Studio — extension ARA2 (Solfa lit directement l'objet audio du DAW)
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

/** Diagnostic : le DAW a-t-il demandé l'usine ARA de Solfa ? (compteur global) */
int solfaAraFactoryRequests() noexcept;

#if JucePlugin_Enable_ARA

namespace solfa { class Session; }

/** Lecture ARA : pour chaque région du DAW, on joue la version retouchée par Solfa. */
class SolfaPlaybackRenderer final : public juce::ARAPlaybackRenderer
{
public:
    using juce::ARAPlaybackRenderer::ARAPlaybackRenderer;

    void prepareToPlay (double sampleRate, int maxBlock, int numChannels,
                        juce::AudioProcessor::ProcessingPrecision, AlwaysNonRealtime) override;
    void releaseResources() override {}

    /** Thread audio. Remplit tout le bloc (silence hors des régions). */
    void render (juce::AudioBuffer<float>& buffer, solfa::Session& session,
                 const juce::AudioPlayHead::PositionInfo& pos) noexcept;

    using juce::ARAPlaybackRenderer::processBlock;

private:
    double sampleRate = 48000.0;
};

class SolfaDocumentController final : public juce::ARADocumentControllerSpecialisation
{
public:
    using juce::ARADocumentControllerSpecialisation::ARADocumentControllerSpecialisation;

protected:
    juce::ARAPlaybackRenderer* doCreatePlaybackRenderer() noexcept override;
    // Les retouches sont enregistrées avec l'état du plugin (getStateInformation) :
    // l'archive ARA reste vide mais valide.
    bool doRestoreObjectsFromStream (juce::ARAInputStream&, const juce::ARARestoreObjectsFilter*) noexcept override { return true; }
    bool doStoreObjectsToStream (juce::ARAOutputStream&, const juce::ARAStoreObjectsFilter*) noexcept override { return true; }
};

#endif
