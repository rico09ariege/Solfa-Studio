// Solfa Studio — tests automatiques du coeur audio
// On fabrique une « voix » de synthèse dont on connaît la vérité exacte,
// puis on vérifie l'analyse et la correction.
// SPDX-License-Identifier: AGPL-3.0-or-later
#include "NoteSegmenter.h"
#include "PitchAnalyzer.h"
#include "Renderer.h"
#include "Scale.h"
#include "Choir.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <string>
#include <vector>

using namespace solfa;

static int failures = 0;
static void check (bool ok, const std::string& what)
{
    std::printf ("%s %s\n", ok ? "[OK]  " : "[ECHEC]", what.c_str());
    if (! ok)
        ++failures;
}

struct TrueNote { double start, dur; float midi; float drift = 0.0f; bool vibrato = true; };

static std::vector<float> synthVoice (const std::vector<TrueNote>& notes, double sr, double total)
{
    std::vector<float> x ((size_t) (total * sr), 0.0f);
    std::mt19937 rng (42);
    std::normal_distribution<float> noise (0.0f, 0.002f);
    const double pi = 3.14159265358979323846;
    for (const auto& n : notes)
    {
        double phase = 0.0;
        const auto s0 = (size_t) (n.start * sr), len = (size_t) (n.dur * sr);
        for (size_t i = 0; i < len && s0 + i < x.size(); ++i)
        {
            const double t = (double) i / sr;
            double cents = 0.0;
            if (t < 0.06) cents -= 40.0 * (1.0 - t / 0.06);             // attaque par en dessous
            if (t > 0.15 && n.vibrato) cents += 18.0 * std::sin (2 * pi * 5.5 * t);  // vibrato
            cents += n.drift * (2.0 * t / n.dur - 1.0);                  // dérive lente
            const double f = midiToHz (n.midi) * std::pow (2.0, cents / 1200.0);
            phase += 2 * pi * f / sr;
            double env = std::min ({ 1.0, t / 0.02, (n.dur - t) / 0.03 });
            double v = 0.0;
            for (int h = 1; h <= 24; ++h)
            {
                const double fh = f * h;
                if (fh > sr * 0.45) break;
                // enveloppe spectrale grossière façon voyelle « a » (formants 700 / 1200 Hz)
                const double g = 1.0 / h * (1.0 + 2.5 * std::exp (-std::pow ((fh - 700) / 250, 2))
                                                + 1.5 * std::exp (-std::pow ((fh - 1200) / 300, 2)));
                v += g * std::sin (h * phase);
            }
            x[s0 + i] += (float) (0.25 * env * v);
        }
    }
    for (auto& s : x) s += noise (rng);
    return x;
}

int main()
{
    const double sr = 48000.0;
    const std::vector<TrueNote> truth = {
        { 0.10, 0.60, 57.30f },  // La2 + 30 cents
        { 0.76, 0.50, 60.00f - 0.25f }, // Do3 - 25 cents
        { 1.32, 0.70, 64.05f },  // Mi3 + 5 cents
    };
    auto mono = synthVoice (truth, sr, 2.3);

    // ---- 1. Analyse -----------------------------------------------------
    AnalyzerSettings as;
    auto frames = PitchAnalyzer::analyze (mono.data(), (int64_t) mono.size(), sr, as);
    auto notes = NoteSegmenter::segment (frames, sr, as.hopSamples);

    check (notes.size() == truth.size(), "3 notes détectées (trouvé " + std::to_string (notes.size()) + ")");
    if (notes.size() != truth.size())
    {
        for (auto& n : notes) std::printf ("   note %.3f-%.3f s  midi %.2f\n", n.start / sr, n.end / sr, n.pitchCenter);
        return 1;
    }
    for (size_t i = 0; i < truth.size(); ++i)
    {
        const float errC = (notes[i].pitchCenter - truth[i].midi) * 100.0f;
        check (std::abs (errC) < 6.0f, "note " + std::to_string (i + 1) + " : erreur de hauteur "
                                          + std::to_string (errC) + " cents (< 6)");
        const double errT = std::abs (notes[i].start / sr - truth[i].start);
        check (errT < 0.03, "note " + std::to_string (i + 1) + " : début à " + std::to_string (errT * 1000) + " ms près (< 30)");
    }

    // ---- 2. Rendu sans modification = signal identique ----------------
    AudioData src;
    src.sampleRate = sr;
    src.channels = { mono, mono };
    AudioData out;
    Renderer::renderAll (src, notes, out);
    bool identical = true;
    for (size_t i = 0; i < mono.size(); ++i)
        identical &= out.channels[0][i] == mono[i];
    check (identical, "aucune modification : sortie identique bit à bit");

    // ---- 3. Correction de la note 2 de +2 demi-tons ----------------------
    notes[1].shift = 2.0f;
    Renderer::renderAll (src, notes, out);
    auto frames2 = PitchAnalyzer::analyze (out.channels[0].data(), out.length(), sr, as);
    auto notes2 = NoteSegmenter::segment (frames2, sr, as.hopSamples);
    check (notes2.size() == 3, "après correction : toujours 3 notes (trouvé " + std::to_string (notes2.size()) + ")");
    if (notes2.size() == 3)
    {
        const float e1 = (notes2[0].pitchCenter - truth[0].midi) * 100.0f;
        const float e2 = (notes2[1].pitchCenter - (truth[1].midi + 2.0f)) * 100.0f;
        const float e3 = (notes2[2].pitchCenter - truth[2].midi) * 100.0f;
        check (std::abs (e1) < 6.0f, "note 1 inchangée (" + std::to_string (e1) + " cents)");
        check (std::abs (e2) < 8.0f, "note 2 montée de 2 demi-tons (" + std::to_string (e2) + " cents d'erreur)");
        check (std::abs (e3) < 6.0f, "note 3 inchangée (" + std::to_string (e3) + " cents)");
        const double dt = std::abs ((double) (notes2[1].start - notes[1].start)) / sr * 1000.0;
        check (dt < 12.0, "note 2 reste à sa place dans le temps (" + std::to_string (dt) + " ms)");
    }

    // ---- 3b. Alignement temporel : un décalage quasi nul ne doit pas déphaser
    {
        auto n2 = notes;
        for (auto& n : n2) n.shift = 0.0f;
        n2[2].shift = 0.001f;
        AudioData o2;
        Renderer::renderAll (src, n2, o2);
        const auto a = (size_t) ((truth[2].start + 0.3) * sr);
        int bestLag = 0; double best = -1e30;
        for (int lag = -200; lag <= 200; ++lag)
        {
            double c = 0;
            for (size_t i = a; i < a + 4800; ++i) c += (double) mono[i] * o2.channels[0][(size_t) ((long) i + lag)];
            if (c > best) { best = c; bestLag = lag; }
        }
        double num = 0, den = 0;
        for (size_t i = a; i < a + 4800; ++i) { const double d = o2.channels[0][i] - mono[i]; num += d * d; den += (double) mono[i] * mono[i]; }
        const double snr = 10.0 * std::log10 (den / std::max (num, 1e-20));
        check (std::abs (bestLag) <= 1, "alignement du rendu à 1 échantillon près (décalage " + std::to_string (bestLag) + " échantillons)");
        check (snr > 20.0, "rendu quasi transparent sans changement de hauteur (" + std::to_string (snr) + " dB)");
    }

    // Les parties loin de la zone modifiée sont intactes
    const auto regions = Renderer::findRegions (notes, sr, src.length());
    bool outsideIntact = true;
    for (int64_t i = 0; i < src.length(); ++i)
    {
        bool inside = false;
        for (auto& r : regions) inside |= (i >= r.start && i < r.end);
        if (! inside) outsideIntact &= out.channels[1][(size_t) i] == mono[(size_t) i];
    }
    check (outsideIntact, "hors de la zone corrigée : audio intact bit à bit");

    // Pas d'explosion de niveau
    float peakIn = 0, peakOut = 0;
    for (size_t i = 0; i < mono.size(); ++i) { peakIn = std::max (peakIn, std::abs (mono[i])); peakOut = std::max (peakOut, std::abs (out.channels[0][i])); }
    check (peakOut < peakIn * 1.6f, "niveau maîtrisé (crête " + std::to_string (peakOut / peakIn) + "x)");

    // ---- 4. Correction fine : ramener la note 1 au tempérament -----------
    for (auto& n : notes) n.shift = 0.0f;
    notes[0].shift = (float) notes[0].nearestSemitone() - notes[0].pitchCenter;
    Renderer::renderAll (src, notes, out);
    auto notes3 = NoteSegmenter::segment (PitchAnalyzer::analyze (out.channels[0].data(), out.length(), sr, as), sr, as.hopSamples);
    if (! notes3.empty())
    {
        const float dev = notes3[0].deviationCents();
        check (std::abs (dev) < 6.0f, "note 1 corrigée au tempérament (reste " + std::to_string (dev) + " cents)");
    }

    // ---- 5. Robustesse : entrées absurdes ---------------------------------
    check (PitchAnalyzer::analyze (nullptr, 100, sr).empty(), "entrée nulle refusée proprement");
    check (PitchAnalyzer::analyze (mono.data(), 0, sr).empty(), "entrée vide refusée proprement");
    check (PitchAnalyzer::analyze (mono.data(), 1000, 1.0e9).empty(), "fréquence d'échantillonnage absurde refusée");
    std::vector<float> silence (48000, 0.0f);
    check (NoteSegmenter::segment (PitchAnalyzer::analyze (silence.data(), 48000, sr), sr, 256).empty(), "silence : aucune note");

    // ---- 6. Tonalité ------------------------------------------------------
    {
        // Sol majeur : Sol La Si Do Ré Mi Fa# Sol Ré Si Sol
        const float mel[] = { 55, 57, 59, 60, 62, 64, 66, 67, 62, 59, 55 };
        std::vector<TrueNote> tn;
        double t = 0.1;
        for (float m : mel) { tn.push_back ({ t, 0.35, m }); t += 0.42; }
        auto v = synthVoice (tn, sr, t + 0.3);
        auto nn = NoteSegmenter::segment (PitchAnalyzer::analyze (v.data(), (int64_t) v.size(), sr, as), sr, as.hopSamples);
        const auto key = detectKey (nn);
        check (key.tonic == 7 && ! key.minor, "tonalité détectée : " + keyName (key) + " (attendu Sol majeur)");
        const Key laMin { 9, true };
        check (nearestInScale (65.4f, laMin) == 65, "La mineur : 65,4 → Fa (65)");
        check (nearestInScale (66.2f, Key { 7, false }) == 66, "Sol majeur : 66,2 → Fa# (66)");
        check (nearestInScale (61.2f, Key { 0, false }) == 60 || nearestInScale (61.2f, Key { 0, false }) == 62, "Do majeur : 61,2 → Do ou Ré (jamais Do#)");
        check (inScale (8, laMin), "La mineur : la sensible Sol# est acceptée");
    }

    // ---- 7. Lissage de la dérive -----------------------------------------
    {
        std::vector<TrueNote> tn { { 0.1, 0.9, 62.0f, 30.0f, false } }; // Ré qui monte de -30 à +30 cents
        auto v = synthVoice (tn, sr, 1.2);
        auto fr = PitchAnalyzer::analyze (v.data(), (int64_t) v.size(), sr, as);
        auto nn = NoteSegmenter::segment (fr, sr, as.hopSamples);
        if (nn.size() == 1)
        {
            auto spread = [&] (const std::vector<PitchFrame>& f, const Note& n)
            {
                double s1 = 0, s2 = 0; int c = 0;
                for (int i = n.firstFrame + 8; i <= n.lastFrame - 8; ++i)
                    if (f[(size_t) i].voiced) { s1 += f[(size_t) i].midi; s2 += f[(size_t) i].midi * f[(size_t) i].midi; ++c; }
                const double m = s1 / c;
                return (float) std::sqrt (std::max (0.0, s2 / c - m * m)) * 100.0f;
            };
            const float before = spread (fr, nn[0]);
            AudioData s1; s1.sampleRate = sr; s1.channels = { v };
            nn[0].driftFlatten = 1.0f;
            AudioData o;
            Renderer::renderAll (s1, nn, o, &fr);
            auto fr2 = PitchAnalyzer::analyze (o.channels[0].data(), o.length(), sr, as);
            auto nn2 = NoteSegmenter::segment (fr2, sr, as.hopSamples);
            const float after = nn2.size() == 1 ? spread (fr2, nn2[0]) : 999.0f;
            check (after < before * 0.4f, "dérive lissée : écart " + std::to_string (before) + " → " + std::to_string (after) + " cents");
        }
        else check (false, "dérive : 1 note attendue");
    }

    // ---- 8. Chœurs --------------------------------------------------------
    {
        const Key solMaj { 7, false }, laMin { 9, true };
        check (transposeInScale (55, solMaj, 2) == 59, "Sol majeur : Sol + tierce = Si");
        check (transposeInScale (59, solMaj, 2) == 62, "Sol majeur : Si + tierce = Ré");
        check (transposeInScale (60, solMaj, 4) == 67, "Sol majeur : Do + quinte = Sol");
        check (transposeInScale (62, solMaj, -2) == 59, "Sol majeur : Ré - tierce = Si");
        check (transposeInScale (57, laMin, 2) == 60, "La mineur : La + tierce = Do");
        check (transposeInScale (68, laMin, 2) == 71, "La mineur : Sol# (sensible) + tierce = Si");
        check (transposeInScale (60, Key{}, 2) == 64 && transposeInScale (60, Key{}, 4) == 67, "chromatique : tierce majeure, quinte juste");

        const float mel[] = { 55, 57, 59, 60, 62 };
        std::vector<TrueNote> tn;
        double t = 0.1;
        for (float m : mel) { tn.push_back ({ t, 0.4, m }); t += 0.5; }
        auto v = synthVoice (tn, sr, t + 0.3);
        auto fr = PitchAnalyzer::analyze (v.data(), (int64_t) v.size(), sr, as);
        auto nn = NoteSegmenter::segment (fr, sr, as.hopSamples);
        AudioData s1; s1.sampleRate = sr; s1.channels = { v };
        AudioData choir;
        ChoirVoice third; third.degrees = 2; third.detuneCents = 0.0f; third.delayMs = 0.0f;
        renderChoir (s1, nn, fr, solMaj, { third }, choir);
        check (choir.numChannels() == 1, "une piste par voix de chœur");
        std::vector<float> mono = choir.channels[0];
        AudioData st;
        mixChoir (choir, { 1.0f }, { -1.0f }, st);
        float r = 0, l = 0;
        for (size_t i = 0; i < mono.size(); ++i) { l += std::abs (st.channels[0][i]); r += std::abs (st.channels[1][i]); }
        check (l > 0 && r < l * 1e-3f, "balance : voix placée tout à gauche");
        auto cn = NoteSegmenter::segment (PitchAnalyzer::analyze (mono.data(), (int64_t) mono.size(), sr, as), sr, as.hopSamples);
        const float expect[] = { 59, 60, 62, 64, 66 }; // Si Do Ré Mi Fa#
        bool good = cn.size() == 5;
        for (size_t i = 0; good && i < 5; ++i) good = std::abs (cn[i].pitchCenter - expect[i]) < 0.1f;
        check (good, "chœur à la tierce : Si Do Ré Mi Fa# (" + std::to_string (cn.size()) + " notes)");
    }

    // ---- 9. Vibrato et transitions ------------------------------------------
    {
        std::vector<TrueNote> tn { { 0.10, 0.80, 60.0f }, { 0.92, 0.80, 64.0f } }; // Do puis Mi, avec vibrato
        auto v = synthVoice (tn, sr, 1.9);
        auto fr = PitchAnalyzer::analyze (v.data(), (int64_t) v.size(), sr, as);
        auto nn = NoteSegmenter::segment (fr, sr, as.hopSamples);
        AudioData s1; s1.sampleRate = sr; s1.channels = { v };
        if (nn.size() == 2)
        {
            // amplitude du vibrato = écart-type de (hauteur - hauteur lente) au milieu de la note
            auto vibDepth = [&] (const std::vector<PitchFrame>& f, const Note& n)
            {
                double s2 = 0; int c = 0;
                for (int i = n.firstFrame + 40; i <= n.lastFrame - 10; ++i)
                {
                    if (! f[(size_t) i].voiced) continue;
                    const double d = f[(size_t) i].midi - Renderer::slowPitchAt (n, f, f[(size_t) i].sample, sr);
                    s2 += d * d; ++c;
                }
                return (float) std::sqrt (s2 / std::max (1, c)) * 100.0f;
            };
            auto renderAndMeasure = [&] (float vib)
            {
                auto e = nn;
                e[0].vibrato = vib;
                AudioData o;
                Renderer::renderAll (s1, e, o, &fr);
                auto f2 = PitchAnalyzer::analyze (o.channels[0].data(), o.length(), sr, as);
                auto n2 = NoteSegmenter::segment (f2, sr, as.hopSamples);
                return n2.empty() ? -1.0f : vibDepth (f2, n2[0]);
            };
            const float d1 = vibDepth (fr, nn[0]);
            const float d0 = renderAndMeasure (0.0f);
            const float d2 = renderAndMeasure (2.0f);
            check (d0 >= 0 && d0 < d1 * 0.45f, "vibrato effacé : " + std::to_string (d1) + " → " + std::to_string (d0) + " cents");
            check (d2 > d1 * 1.5f, "vibrato accentué : " + std::to_string (d1) + " → " + std::to_string (d2) + " cents");

            // Glissé : au début de la 2e note, la hauteur part du Do (60) vers le Mi (64)
            auto e = nn;
            e[1].transition = 1.0f;
            const int64_t t = e[1].start + (int64_t) (0.03 * sr);
            const float off = Renderer::expressionOffset (e, 1, fr, t, sr);
            check (off < -1.5f, "glissé : 30 ms après l'attaque, la note est encore " + std::to_string (off) + " demi-ton sous le Mi");
            const float offLate = Renderer::expressionOffset (e, 1, fr, e[1].start + (int64_t) (0.3 * sr), sr);
            check (std::abs (offLate) < 0.3f, "glissé terminé après 180 ms");
        }
        else check (false, "vibrato : 2 notes attendues (trouvé " + std::to_string (nn.size()) + ")");
    }

    std::printf ("\n%s (%d échec%s)\n", failures == 0 ? "TOUS LES TESTS PASSENT" : "DES TESTS ECHOUENT", failures, failures > 1 ? "s" : "");
    return failures == 0 ? 0 : 1;
}
