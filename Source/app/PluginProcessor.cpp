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
