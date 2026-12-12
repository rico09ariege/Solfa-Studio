// Solfa Studio — extension ARA2 (Solfa lit directement l'objet audio du DAW)
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <map>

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

    /** Thread audio. Remplit tout le bloc (silence hors des régions).
        Chaque région est jouée depuis la session « maîtresse » de sa source (celle de
        l'instance qui a l'interface), sinon depuis la session de cette instance. */
    void render (juce::AudioBuffer<float>& buffer, solfa::Session& ownSession,
                 const juce::AudioPlayHead::PositionInfo& pos) noexcept;

    using juce::ARAPlaybackRenderer::processBlock;

private:
    double sampleRate = 48000.0;
};

class SolfaDocumentController final : public juce::ARADocumentControllerSpecialisation
{
public:
    using juce::ARADocumentControllerSpecialisation::ARADocumentControllerSpecialisation;

    static SolfaDocumentController* from (ARA::PlugIn::DocumentController* dc) noexcept
    {
        return dc != nullptr ? getSpecialisedDocumentController<SolfaDocumentController> (dc) : nullptr;
    }

    // ---- Sessions maîtresses --------------------------------------------------
    // Certains DAW (REAPER) séparent l'instance qui affiche l'interface de celles qui
    // jouent l'audio. Les retouches vivent dans la session de l'instance « interface » ;
    // les instances de lecture viennent jouer depuis elle.
    void setMaster (uintptr_t sourceId, solfa::Session* s);   // fil principal
    void removeMaster (solfa::Session* s);                    // fil principal
    bool hasMaster (uintptr_t sourceId);                      // fil principal

    /** Thread audio : appelle f (session) si une maîtresse existe pour cette source. */
    template <typename F>
    bool withMaster (uintptr_t sourceId, F&& f) noexcept
    {
        const juce::SpinLock::ScopedTryLockType sl (mastersLock);
        if (! sl.isLocked()) return false;
        auto it = masters.find (sourceId);
        if (it == masters.end() || it->second == nullptr) return false;
        f (*it->second);
        return true;
    }

protected:
    juce::ARAPlaybackRenderer* doCreatePlaybackRenderer() noexcept override;
    // Les retouches sont enregistrées avec l'état du plugin (getStateInformation) :
    // l'archive ARA reste vide mais valide.
    bool doRestoreObjectsFromStream (juce::ARAInputStream&, const juce::ARARestoreObjectsFilter*) noexcept override { return true; }
    bool doStoreObjectsToStream (juce::ARAOutputStream&, const juce::ARAStoreObjectsFilter*) noexcept override { return true; }

private:
    juce::SpinLock mastersLock;
    std::map<uintptr_t, solfa::Session*> masters;
};

#endif
