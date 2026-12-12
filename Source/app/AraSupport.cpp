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

void SolfaPlaybackRenderer::render (juce::AudioBuffer<float>& buffer, solfa::Session& ownSession,
                                    const juce::AudioPlayHead::PositionInfo& pos) noexcept
{
    const int n = buffer.getNumSamples();
    buffer.clear();
    if (! pos.getIsPlaying())
        return;

    const auto t0 = pos.getTimeInSamples().orFallback (0);
    const auto block = juce::Range<juce::int64>::withStartAndLength (t0, n);
    auto* doc = SolfaDocumentController::from (getDocumentController());

    for (auto* region : getPlaybackRegions())
    {
        auto* source = region->getAudioModification()->getAudioSource();
        if (source == nullptr)
            continue;
        const auto id = reinterpret_cast<uintptr_t> (source);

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
        const int len = (int) r.getLength();
        const bool done = doc != nullptr && doc->withMaster (id, [&] (solfa::Session& m)
        {
            m.renderSourceRange (view, 0, len, (int64_t) sourcePos);
        });
        if (! done && ownSession.getAraSourceId() == id)
            ownSession.renderSourceRange (view, 0, len, (int64_t) sourcePos);
    }
}

void SolfaDocumentController::setMaster (uintptr_t sourceId, solfa::Session* s)
{
    const juce::SpinLock::ScopedLockType sl (mastersLock);
    for (auto it = masters.begin(); it != masters.end();)
        it = (it->second == s && it->first != sourceId) ? masters.erase (it) : std::next (it);
    masters[sourceId] = s;
}

void SolfaDocumentController::removeMaster (solfa::Session* s)
{
    const juce::SpinLock::ScopedLockType sl (mastersLock);
    for (auto it = masters.begin(); it != masters.end();)
        it = (it->second == s) ? masters.erase (it) : std::next (it);
}

bool SolfaDocumentController::hasMaster (uintptr_t sourceId)
{
    const juce::SpinLock::ScopedLockType sl (mastersLock);
    return masters.count (sourceId) > 0;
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
