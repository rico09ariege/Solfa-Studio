// Solfa Studio — test d'intégration : couper / recoller des notes (fin de mot qui tombe)
// SPDX-License-Identifier: AGPL-3.0-or-later
#include "Session.h"
#include "PitchAnalyzer.h"
#include "NoteSegmenter.h"
#include <cmath>
#include <cstdio>

using namespace solfa;

static int failures = 0;
static void check (bool ok, const char* what)
{
    std::printf ("%s %s\n", ok ? "[OK]   " : "[ECHEC]", what);
    if (! ok) ++failures;
}

static bool waitReady (Session& s, int ms = 20000)
{
    for (int w = 0; w < ms / 50; ++w)
    {
        if (s.getState() == Session::State::ready && ! s.isRendering()) return true;
        juce::Thread::sleep (50);
    }
    return false;
}

// Hauteur médiane chantée entre t0 et t1 dans un fichier
static float pitchBetween (const juce::File& f, double t0, double t1)
{
    juce::AudioFormatManager fm; fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));
    if (r == nullptr) return 0.0f;
    juce::AudioBuffer<float> b (1, (int) r->lengthInSamples);
    r->read (&b, 0, (int) r->lengthInSamples, 0, true, false);
    AnalyzerSettings as;
    const auto fr = PitchAnalyzer::analyze (b.getReadPointer (0), b.getNumSamples(), r->sampleRate, as);
    std::vector<float> v;
    for (auto& x : fr)
    {
        const double t = (double) x.sample / r->sampleRate;
        if (x.voiced && t >= t0 && t <= t1) v.push_back (x.midi);
    }
    if (v.empty()) return 0.0f;
    std::nth_element (v.begin(), v.begin() + (long) (v.size() / 2), v.end());
    return v[v.size() / 2];
}

int main()
{
    juce::ScopedJuceInitialiser_GUI init;
    const double sr = 44100.0;

    // Une prise : Do (0,6 s), puis Mi tenu qui glisse vers le Ré en fin de mot (dernières 160 ms)
    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("solfa-edit-test");
    dir.createDirectory();
    auto wav = dir.getChildFile ("prise.wav");
    {
        const int n = (int) (2.0 * sr);
        juce::AudioBuffer<float> b (1, n);
        double phase = 0.0;
        for (int i = 0; i < n; ++i)
        {
            const double t = i / sr;
            double m = 0.0, a = 0.0;
            if (t >= 0.1 && t < 0.55) { m = 60.0; a = 1.0; }
            else if (t >= 0.8 && t < 1.8)
            {
                a = 1.0;
                m = 64.0 + 0.15 * std::sin (2 * juce::MathConstants<double>::pi * 5.5 * t);
                if (t > 1.64) m = 64.0 - 2.0 * (t - 1.64) / 0.16; // la voix glisse jusqu'au Ré : inflexion de fin de mot
            }
            const double f = 440.0 * std::pow (2.0, (m - 69.0) / 12.0);
            phase += 2 * juce::MathConstants<double>::pi * f / sr;
            float v = 0.0f;
            for (int h = 1; h <= 10; ++h) v += (float) (std::sin (h * phase) / h);
            b.setSample (0, i, (float) (0.2 * a) * v);
        }
        wav.deleteFile();
        juce::WavAudioFormat fmt;
        std::unique_ptr<juce::AudioFormatWriter> w (fmt.createWriterFor (new juce::FileOutputStream (wav), sr, 1, 24, {}, 0));
        w->writeFromAudioSampleBuffer (b, 0, n);
    }

    Session s;
    s.setProcessingSampleRate (sr);
    juce::String err;
    check (s.loadFile (wav, err), "chargement de la prise");
    check (waitReady (s), "analyse terminée");
    auto notes = s.getNotes();
    std::printf ("  %d notes :", (int) notes.size());
    for (auto& n : notes) std::printf (" [%.2f-%.2f s %.2f]", n.start / sr, n.end / sr, n.pitchCenter);
    std::printf ("\n");
    check (notes.size() == 2, "deux notes (la chute de fin est rattachée au Mi)");
    if (notes.size() != 2) return 1;

    // 1. Couper la fin du mot
    const auto cut = (int64_t) (1.66 * sr);
    check (! s.splitNote (1, notes[1].start + 100, err), "coupe refusée trop près du bord");
    check (s.splitNote (1, cut, err), "coupe du Mi à 1,66 s");
    waitReady (s);
    notes = s.getNotes();
    check (notes.size() == 3, "trois notes après la coupe");
    if (notes.size() == 3)
    {
        std::printf ("  après coupe : Mi %.2f · fin %.2f\n", notes[1].pitchCenter, notes[2].pitchCenter);
        check (std::abs (notes[1].pitchCenter - 64.0f) < 0.3f, "la partie tenue reste un Mi");
        check (notes[2].pitchCenter > 62.0f && notes[2].pitchCenter < 63.6f, "la fin du mot est la partie qui descend");
        check (notes[1].end == notes[2].start, "les deux parties se touchent exactement");
        check (s.isLayoutEdited(), "découpage marqué comme modifié (il sera sauvegardé)");
    }

    // 2. Sans retouche, le son ne change pas
    auto out0 = dir.getChildFile ("sans_retouche.wav");
    check (s.exportTo (out0, "wav", err), "export sans retouche");
    const float tail0 = pitchBetween (out0, 1.70, 1.78), tailOrig = pitchBetween (wav, 1.70, 1.78);
    check (std::abs (tail0 - tailOrig) < 0.1f, "la fin sonne exactement comme l'original");

    // 3. On remonte seulement la fin du mot : Ré → Mi
    s.setShifts ({ 2 }, { 2.0f }, true);
    check (waitReady (s), "rendu après retouche");
    auto out1 = dir.getChildFile ("fin_remontee.wav");
    check (s.exportTo (out1, "wav", err), "export avec la fin remontée");
    const float body = pitchBetween (out1, 1.0, 1.5), tail = pitchBetween (out1, 1.70, 1.78);
    std::printf ("  rendu : corps %.2f · fin %.2f\n", body, tail);
    check (std::abs (body - 64.0f) < 0.3f, "le corps de la note n'a pas bougé");
    check (std::abs ((tail - tail0) - 2.0f) < 0.3f, "la fin du mot est remontée d'un ton, toute seule");

    // 4. Sauvegarde / rechargement : la coupe et la retouche reviennent
    const auto state = s.toState();
    {
        Session s2;
        s2.setProcessingSampleRate (sr);
        s2.restoreState (state);
        check (waitReady (s2), "projet rechargé");
        auto n2 = s2.getNotes();
        check (n2.size() == 3, "la coupe est rechargée avec le projet");
        check (n2.size() == 3 && std::abs (n2[2].shift - 2.0f) < 1.0e-4f, "la retouche de la fin est rechargée");
    }

    // 5. Annuler : la retouche, puis la coupe
    s.getUndoManager().undo();
    waitReady (s);
    check (std::abs (s.getNotes()[2].shift) < 1.0e-6f, "annulation de la retouche");
    s.getUndoManager().undo();
    waitReady (s);
    check (s.getNotes().size() == 2, "annulation de la coupe");
    s.getUndoManager().redo();
    waitReady (s);
    check (s.getNotes().size() == 3, "rétablir la coupe");

    // 6. Recoller
    check (! s.mergeWithNext (0, err), "recollage refusé à travers un silence");
    check (s.mergeWithNext (1, err), "recollage de la fin avec le Mi");
    waitReady (s);
    check (s.getNotes().size() == 2, "deux notes après recollage");

    std::printf ("\n%s (%d échec%s)\n", failures == 0 ? "TOUS LES TESTS PASSENT" : "DES TESTS ÉCHOUENT", failures, failures > 1 ? "s" : "");
    return failures == 0 ? 0 : 1;
}
