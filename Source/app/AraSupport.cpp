// Solfa Studio — extension ARA2
// SPDX-License-Identifier: AGPL-3.0-or-later
#include "AraSupport.h"
#include <atomic>

static std::atomic<int> araFactoryRequests { 0 };
int solfaAraFactoryRequests() noexcept { return araFactoryRequests.load(); }

#if JucePlugin_Enable_ARA

#include "Session.h"

void SolfaPlaybackRenderer::prepareToPlay (double sr, int, int, juce::AudioProcessor::ProcessingPrecision, AlwaysNonRealtime)
{
    sampleRate = sr > 0.0 ? sr : 48000.0;
}

void SolfaPlaybackRenderer::render (juce::AudioBuffer<float>& buffer, solfa::Session& session,
                                    const juce::AudioPlayHead::PositionInfo& pos) noexcept
{
    const int n = buffer.getNumSamples();
    buffer.clear();
    if (! pos.getIsPlaying())
        return;

    const auto t0 = pos.getTimeInSamples().orFallback (0);
    const auto block = juce::Range<juce::int64>::withStartAndLength (t0, n);
    const auto wanted = session.getAraSourceId();

    for (auto* region : getPlaybackRegions())
    {
        auto* source = region->getAudioModification()->getAudioSource();
        if (source == nullptr || reinterpret_cast<uintptr_t> (source) != wanted)
            continue;

        // Bornes de la région dans le temps du projet, puis dans le temps de la source
        const auto songStart = (juce::int64) std::llround (region->getStartInPlaybackTime() * sampleRate);
        const auto songEnd   = (juce::int64) std::llround (region->getEndInPlaybackTime() * sampleRate);
        const auto r = block.getIntersectionWith ({ songStart, songEnd });
        if (r.isEmpty())
            continue;

        const auto modStart = (juce::int64) std::llround (region->getStartInAudioModificationTime() * sampleRate);
        const int startInBuffer = (int) (r.getStart() - t0);
        const auto sourcePos = r.getStart() - songStart + modStart;

        juce::AudioBuffer<float> view (buffer.getArrayOfWritePointers(), buffer.getNumChannels(), startInBuffer, (int) r.getLength());
        session.renderSourceRange (view, 0, (int) r.getLength(), (int64_t) sourcePos);
    }
}

juce::ARAPlaybackRenderer* SolfaDocumentController::doCreatePlaybackRenderer() noexcept
{
    return new SolfaPlaybackRenderer (getDocumentController());
}

const ARA::ARAFactory* JUCE_CALLTYPE createARAFactory()
{
    ++araFactoryRequests;
    return juce::ARADocumentControllerSpecialisation::createARAFactory<SolfaDocumentController>();
}

#endif
