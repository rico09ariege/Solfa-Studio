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
}

bool SolfaProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
    return layouts.getMainInputChannelSet().isDisabled() || layouts.getMainInputChannelSet() == out;
}

void SolfaProcessor::prepareToPlay (double sampleRate, int)
{
    session.setProcessingSampleRate (sampleRate);
}

void SolfaProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();

    // Synchronisation avec le transport du DAW
    if (! isStandalone() && followHost.load())
    {
        if (auto* ph = getPlayHead())
        {
            if (auto pos = ph->getPosition())
            {
                const bool hostPlaying = pos->getIsPlaying();
                if (hostPlaying)
                {
                    if (auto t = pos->getTimeInSamples())
                        session.playhead = juce::jmax<juce::int64> (0, *t);
                    session.playing = true;
                    session.loop = false;
                }
                else if (hostWasPlaying)
                {
                    session.playing = false;
                }
                hostWasPlaying = hostPlaying;
            }
        }
    }

    const bool fileLoaded = session.getState() == solfa::Session::State::ready;
    if (fileLoaded)
    {
        // Le fichier remplace l'entrée : si le verrou est pris, on rend du silence (jamais de clic)
        if (! session.renderPlayback (buffer, n))
            buffer.clear();
    }
    else if (isStandalone())
    {
        buffer.clear(); // logiciel autonome : jamais de retour micro vers les enceintes
    }
    // Sinon (plugin) : l'entrée traverse le plugin sans modification.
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
