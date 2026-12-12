// Solfa Studio — test d'intégration : simule un DAW qui joue une piste à travers le plugin
// SPDX-License-Identifier: AGPL-3.0-or-later
#include "PluginProcessor.h"
#include <cmath>
#include <cstdio>

struct FakePlayHead : juce::AudioPlayHead
{
    bool playing = false;
    juce::int64 pos = 0;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo p;
        p.setIsPlaying (playing);
        p.setTimeInSamples (pos);
        p.setBpm (120.0);
        return p;
    }
};

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    const double sr = argc > 1 ? std::atof (argv[1]) : 44100.0;
    const double startSec = argc > 2 ? std::atof (argv[2]) : 0.0;
    const int block = 512;

    SolfaProcessor proc;
    FakePlayHead ph;
    proc.setPlayHead (&ph);
    proc.setPlayConfigDetails (2, 2, sr, block);
    proc.prepareToPlay (sr, block);
    auto& s = proc.getSession();
    std::printf ("capture armée : %d\n", (int) s.isCaptureArmed());

    juce::AudioBuffer<float> buf (2, block);
    juce::MidiBuffer midi;
    // DAW à l'arrêt quelques blocs (curseur à startSec)
    ph.pos = (juce::int64) (startSec * sr);
    for (int i = 0; i < 20; ++i) { buf.clear(); proc.processBlock (buf, midi); juce::Thread::sleep (5); }
    juce::Thread::sleep (300);

    // Lecture : 6 notes chantées (Do Ré Mi Fa Sol La), 0,5 s chacune, en temps réel
    ph.playing = true;
    const double notes[] = { 60, 62, 64, 65, 67, 69 };
    const int total = (int) (3.2 * sr);
    double phase = 0.0;
    for (int n0 = 0; n0 < total; n0 += block)
    {
        for (int i = 0; i < block; ++i)
        {
            const double t = (n0 + i) / sr;
            const int k = std::min (5, (int) (t / 0.5));
            const double f = 440.0 * std::pow (2.0, (notes[k] - 69) / 12.0);
            phase += 2 * juce::MathConstants<double>::pi * f / sr;
            const double local = std::fmod (t, 0.5);
            const double env = (local < 0.45 && t < 3.0) ? std::min (1.0, local / 0.02) : 0.0;
            float v = 0;
            for (int h = 1; h <= 8; ++h) v += (float) (std::sin (h * phase) / h);
            buf.setSample (0, i, 0.2f * (float) env * v);
            buf.setSample (1, i, 0.2f * (float) env * v);
        }
        proc.processBlock (buf, midi);
        ph.pos += block;
        juce::Thread::sleep ((int) (1000.0 * block / sr * 0.5)); // ~2x temps réel
    }
    // Arrêt
    ph.playing = false;
    for (int i = 0; i < 10; ++i) { buf.clear(); proc.processBlock (buf, midi); juce::Thread::sleep (10); }

    for (int w = 0; w < 100 && s.getState() != solfa::Session::State::ready; ++w)
        juce::Thread::sleep (100);
    const auto notesFound = s.getNotes();
    std::printf ("état : %s · capturé %.2f s · %d notes\n", s.getStatusText().toRawUTF8(), s.getLength() / sr, (int) notesFound.size());
    for (auto& n : notesFound) std::printf ("  note %.2f s  midi %.2f\n", n.start / sr, n.pitchCenter);
    proc.releaseResources();
    return notesFound.size() == 6 ? 0 : 1;
}
