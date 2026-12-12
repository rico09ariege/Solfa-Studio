// SPDX-License-Identifier: AGPL-3.0-or-later
#include "PluginProcessor.h"
#include "PluginEditor.h"

SolfaProcessor::BusesProperties SolfaProcessor::makeBuses()
{
    // Logiciel autonome : pas d'entrée micro (pas de risque de larsen).
    // Plugin : entrée stéréo, qui traverse tant qu'aucun fichier n'est chargé.
    auto b = BusesProperties().withOutput ("Sortie", juce::AudioChannelSet::stereo(), true);
    if (juce::PluginHostType::getPluginLoadedAs() != juce::AudioProcessor::wrapperType_Standalone)
        b = b.withInput (juce::String::fromUTF8 ("Entrée"), juce::AudioChannelSet::stereo(), true);
    return b;
}

SolfaProcessor::SolfaProcessor() : AudioProcessor (makeBuses())
{
    // Dans un DAW, Solfa est prêt à capturer la piste dès son insertion
    if (juce::PluginHostType::getPluginLoadedAs() != wrapperType_Standalone)
        session.armCapture (true);
}

bool SolfaProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
    return layouts.getMainInputChannelSet().isDisabled() || layouts.getMainInputChannelSet() == out;
}

void SolfaProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    session.setProcessingSampleRate (sampleRate);
    session.prepareRealtime (sampleRate, samplesPerBlock);
   #if JucePlugin_Enable_ARA
    prepareToPlayForARA (sampleRate, samplesPerBlock, getMainBusNumOutputChannels(), getProcessingPrecision());
    if (isBoundToARA())
    {
        session.armCapture (false); // en ARA, pas besoin de capture
        syncAra();
        startTimer (400); // suit les changements d'objet dans le DAW
    }
   #endif
}

void SolfaProcessor::releaseResources()
{
   #if JucePlugin_Enable_ARA
    releaseResourcesForARA();
   #endif
}

double SolfaProcessor::getTailLengthSeconds() const
{
    double tail = 0.0;
   #if JucePlugin_Enable_ARA
    getTailLengthSecondsForARA (tail);
   #endif
    return tail;
}

bool SolfaProcessor::isUsingAra() const noexcept
{
   #if JucePlugin_Enable_ARA
    return isBoundToARA() && isPlaybackRenderer();
   #else
    return false;
   #endif
}

juce::String SolfaProcessor::araStatus() const
{
   #if JucePlugin_Enable_ARA
    if (isUsingAra())           return {};
    if (isBoundToARA())         return juce::String::fromUTF8 ("ARA branché sans lecture");
    if (solfaAraFactoryRequests() > 0) return juce::String::fromUTF8 ("ARA vu par le DAW, non branché");
    return juce::String::fromUTF8 ("ARA non proposé par le DAW");
   #else
    return "ARA absent de cette version";
   #endif
}

void SolfaProcessor::syncAra()
{
   #if JucePlugin_Enable_ARA
    if (! juce::MessageManager::existsAndIsCurrentThread() || ! isUsingAra())
        return;
    auto* renderer = getPlaybackRenderer<SolfaPlaybackRenderer>();
    if (renderer == nullptr)
        return;
    // Le premier objet audio branché sur Solfa (Solfa travaille sur une voix à la fois)
    for (auto* region : renderer->getPlaybackRegions())
    {
        auto* source = region->getAudioModification()->getAudioSource();
        if (source == nullptr || ! source->isSampleAccessEnabled())
            continue;
        const auto id = reinterpret_cast<uintptr_t> (source);
        // Début de la source sur la timeline : les fichiers glissés vers le DAW tombent pile
        const double sr = getSampleRate() > 0.0 ? getSampleRate() : session.getSampleRate();
        const double t0 = region->getStartInPlaybackTime() - region->getStartInAudioModificationTime();
        if (std::isfinite (t0) && sr > 0.0)
            session.setContentStart ((int64_t) std::llround (t0 * sr));
        if (id == session.getAraSourceId())
            return;
        juce::String name = juce::String::fromUTF8 (source->getName() != nullptr ? source->getName() : "");
        if (name.isEmpty()) name = juce::String::fromUTF8 ("Objet du DAW");
        const auto keepStart = session.getContentStart();
        session.loadFromReader (std::make_unique<juce::ARAAudioSourceReader> (source), name, id);
        session.setContentStart (keepStart);
        return;
    }
   #endif
}

void SolfaProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    const bool ready = session.getState() == solfa::Session::State::ready;

    if (isStandalone())
    {
        if (! ready || ! session.renderPlayback (buffer, n))
            buffer.clear(); // logiciel autonome : jamais de retour micro vers les enceintes
        session.renderExtras (buffer, n); // aperçu de note + piano de référence
        return;
    }

   #if JucePlugin_Enable_ARA
    // ---- Extension ARA : Solfa joue lui-même l'objet audio du DAW -----------
    if (isUsingAra())
    {
        if (auto* renderer = getPlaybackRenderer<SolfaPlaybackRenderer>())
        {
            juce::AudioPlayHead::PositionInfo info;
            if (auto* ph = getPlayHead())
                if (auto p = ph->getPosition())
                    info = *p;
            if (auto bpm = info.getBpm())
                session.hostBpm = *bpm;
            if (info.getIsPlaying())
                session.playing = false;
            renderer->render (buffer, session, info);
            // DAW à l'arrêt : le bouton Lecture de Solfa reste utilisable
            if (! info.getIsPlaying() && session.playing.load() && session.getState() == solfa::Session::State::ready)
                session.renderPlayback (buffer, n);
        }
        else
        {
            buffer.clear();
        }
        session.renderExtras (buffer, n);
        return;
    }
   #endif

    // ---- Plugin : position et état du transport du DAW ---------------------
    bool hostPlaying = false;
    int64_t hostPos = -1;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            hostPlaying = pos->getIsPlaying() || pos->getIsRecording();
            if (auto t = pos->getTimeInSamples())
                hostPos = *t;
            if (auto bpm = pos->getBpm())
                session.hostBpm = *bpm;
        }
    if (hostPos >= 0)
        session.noteHostPosition (hostPos);

    // ---- Capture : la piste traverse le plugin et Solfa l'enregistre --------
    if (session.isCaptureArmed())
    {
        if (hostPlaying && hostPos >= 0)
            session.captureInput (buffer, n, hostPos);
        else if (session.isCapturing())
            session.requestCaptureFinish(); // lecture arrêtée : on lance l'analyse
        hostWasPlaying = hostPlaying;
        return;
    }

    if (! ready)
    {
        session.renderExtras (buffer, n);
        return; // rien de chargé : la piste passe telle quelle
    }

    // ---- Lecture calée sur le projet ---------------------------------------
    if (followHost.load() && hostPlaying && hostPos >= 0)
    {
        session.playing = false; // la lecture interne cède la place au DAW
        session.renderHostPlayback (buffer, n, hostPos);
        hostWasPlaying = true;
        return;
    }
    if (hostWasPlaying && ! hostPlaying && hostPos >= 0)
        session.playhead = hostPos; // à l'arrêt, la tête de lecture reste où le DAW s'est arrêté
    hostWasPlaying = hostPlaying;

    // ---- Lecture interne (bouton Lecture de Solfa) --------------------------
    if (session.playing.load())
        session.renderPlayback (buffer, n);
    session.renderExtras (buffer, n);
}

juce::AudioProcessorEditor* SolfaProcessor::createEditor()
{
    return new SolfaEditor (*this);
}

void SolfaProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto tree = session.toState();
    tree.setProperty ("followHost", followHost.load(), nullptr);
    if (auto xml = tree.createXml())
        copyXmlToBinary (*xml, dest);
}

void SolfaProcessor::setStateInformation (const void* data, int size)
{
    if (data == nullptr || size <= 0 || size > 16 * 1024 * 1024)
        return; // état absent ou démesuré : ignoré
    if (auto xml = getXmlFromBinary (data, size))
    {
        auto tree = juce::ValueTree::fromXml (*xml);
        followHost = (bool) tree.getProperty ("followHost", true);
        session.restoreState (tree);
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new SolfaProcessor();
}
