// Solfa Studio — tests automatiques du coeur audio
// On fabrique une « voix » de synthèse dont on connaît la vérité exacte,
// puis on vérifie l'analyse et la correction.
// SPDX-License-Identifier: AGPL-3.0-or-later
#include "NoteSegmenter.h"
#include "PitchAnalyzer.h"
#include "Renderer.h"
#include "Scale.h"
#include "Choir.h"
#include "Harmonizer.h"
#include "MidiSynth.h"
#include "HarmonyExamples.h"
#include "SegmentationCases.h"

#include <chrono>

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

        // Prise réelle (« le livre », Rico) : Ré Mi Ré Mi Fa(tenu) Ré# Mi Do# La.
        // L'ancienne détection donnait La majeur (Fa tenu hors gamme) : attendu Ré mineur.
        {
            const double t[][2] = { {1.07,1.87},{1.90,2.61},{2.61,3.09},{3.09,3.92},{3.92,5.11},{5.52,5.98},{5.98,6.57},{6.57,6.86},{6.86,8.00} };
            const float pc[] = { 49.90f, 51.75f, 49.55f, 52.19f, 52.83f, 51.34f, 51.86f, 49.33f, 45.49f };
            std::vector<Note> take;
            for (int i = 0; i < 9; ++i)
            {
                Note n; n.start = (int64_t) (t[i][0] * 48000); n.end = (int64_t) (t[i][1] * 48000); n.pitchCenter = pc[i]; n.level = 0.5f;
                take.push_back (n);
            }
            const auto ranked = rankKeys (take);
            std::printf ("    classement :");
            for (size_t i = 0; i < 4 && i < ranked.size(); ++i) std::printf (" %s (+%.3f)", keyName (ranked[i]).c_str(), ranked[i].confidence);
            std::printf ("\n");
            // Extrait court qui finit sur La : La mineur et Ré mineur se valent (les deux contiennent le Fa tenu).
            // Exigé : La majeur n'est plus choisi, Ré mineur est proposé, et l'hésitation est signalée.
            bool dmInTop = false;
            for (size_t i = 0; i < 3 && i < ranked.size(); ++i) dmInTop = dmInTop || (ranked[i].tonic == 2 && ranked[i].minor);
            check (! ranked.empty() && ! (ranked[0].tonic == 9 && ! ranked[0].minor), "prise « le livre » : La majeur n'est plus choisi (" + (ranked.empty() ? std::string ("?") : keyName (ranked[0])) + ")");
            check (! ranked.empty() && inScale (5, ranked[0]), "prise « le livre » : la gamme choisie contient le Fa tenu");
            check (dmInTop, "prise « le livre » : Ré mineur fait partie des 3 propositions");
            check (! ranked.empty() && ranked[0].confidence < kKeyUncertain, "prise « le livre » : tonalité signalée comme incertaine");
            check (ranked.size() == 24, "24 tonalités classées");
        }
        // Les mélodies d'exemple de l'harmonisation : tonalité retrouvée
        {
            using namespace solfa::harmonytest;
            for (const auto& ex : examples())
            {
                std::vector<Note> nn2;
                for (const auto& l : ex.notes) { Note n; n.start = (int64_t) (l.start * 48000); n.end = (int64_t) (l.end * 48000); n.pitchCenter = (float) l.pitch; n.level = 0.5f; nn2.push_back (n); }
                const auto k = detectKey (nn2);
                check (k == ex.key, ex.name + " : tonalité détectée " + keyName (k));
            }
        }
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

        // Moteur d'harmonie : le son produit chante exactement les hauteurs composées
        if (nn.size() == 5)
        {
            std::vector<LeadNote> lead;
            for (const auto& n : nn) lead.push_back ({ (int) std::lround (n.editedPitch()), n.start / sr, n.end / sr, n.level });
            const auto lines = harmonizeChoir (lead, solMaj, 0b0001, HarmonyStyle::pop);
            ChoirVoice smart = third;
            smart.targets = lines[0];
            AudioData sc;
            renderChoir (s1, nn, fr, solMaj, { smart }, sc);
            auto sn = NoteSegmenter::segment (PitchAnalyzer::analyze (sc.channels[0].data(), (int64_t) sc.channels[0].size(), sr, as), sr, as.hopSamples);
            // deux notes composées identiques d'affilée peuvent se fondre en une : on compare trame à trame
            bool ok = ! sn.empty();
            std::string got;
            for (const auto& n : sn)
            {
                const double mid = 0.5 * (double) (n.start + n.end);
                int k = 0;
                while (k + 1 < (int) nn.size() && (double) nn[(size_t) k].end < mid) ++k;
                ok = ok && std::abs (n.pitchCenter - (float) lines[0][(size_t) k]) < 0.15f;
                got += std::to_string ((int) std::lround (n.pitchCenter)) + " ";
            }
            std::string want;
            for (int p : lines[0]) want += std::to_string (p) + " ";
            check (ok, "chœur composé rendu aux bonnes hauteurs (voulu " + want + "/ entendu " + got + ")");
        }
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



    // ---- Découpage des notes : cas difficiles (suivi par modèle de Markov) -----
    std::printf ("\n[Découpage des notes]\n");
    {
        int okOld = 0, okNew = 0, total = 0;
        for (double rate : { 44100.0, 48000.0 })
            for (const auto& c : segcases::cases())
            {
                const auto x = segcases::synthCurve (c.total, rate, c.fn, c.noiseDb);
                AnalyzerSettings a2;
                const auto fr = PitchAnalyzer::analyze (x.data(), (int64_t) x.size(), rate, a2);
                SegmenterSettings simple; simple.hmmTracker = false;
                const auto oldN = NoteSegmenter::segment (fr, rate, a2.hopSamples, simple);
                const auto newN = NoteSegmenter::segment (fr, rate, a2.hopSamples);
                auto good = [&] (const std::vector<Note>& v)
                {
                    if (v.size() != c.truth.size()) return false;
                    for (size_t i = 0; i < v.size(); ++i) if (std::abs (v[i].pitchCenter - c.truth[i]) > 0.3f) return false;
                    return true;
                };
                const bool gn = good (newN);
                okOld += good (oldN) ? 1 : 0; okNew += gn ? 1 : 0; ++total;
                std::string got;
                for (const auto& nt : newN) { char b[16]; std::snprintf (b, sizeof b, "%.2f ", nt.pitchCenter); got += b; }
                check (gn, c.name + " à " + std::to_string ((int) rate) + " Hz : " + std::to_string (newN.size()) + " note(s) [" + got
                           + "] pour " + std::to_string (c.truth.size()) + " attendue(s)");
                check (NoteSegmenter::segment (fr, rate, a2.hopSamples).size() == newN.size(), c.name + " : résultat stable");
            }
        std::printf ("    bilan : ancienne méthode %d/%d · suivi par modèle de Markov %d/%d\n", okOld, total, okNew, total);
        check (okNew > okOld, "le nouveau découpage fait mieux que l'ancien sur les cas difficiles");
    }

    // ---- Harmonisation : voix composées ---------------------------------------
    std::printf ("\n[Harmonisation]\n");
    {
        using namespace solfa::harmonytest;
        int copiesClassic = 0, copiesSmart = 0, heldClassic = 0, heldSmart = 0, contraryClassic = 0, contrarySmart = 0;
        for (const auto& ex : examples())
        {
            const auto classic = harmonizeChoir (ex.notes, ex.key, 0b1111, HarmonyStyle::classic);
            // Non-régression : le style classique reste la transposition d'avant, note pour note
            bool same = true;
            static const int degs[4] = { 2, 4, -2, 7 };
            for (int v = 0; v < 4; ++v)
                for (size_t i = 0; i < ex.notes.size(); ++i)
                    same = same && classic[(size_t) v][i] == transposeInScale (ex.notes[i].pitch, ex.key, degs[v]);
            check (same, ex.name + " : style classique identique à l'ancien moteur");

            for (auto style : { HarmonyStyle::pop, HarmonyStyle::choral })
            {
                const std::string tag = ex.name + (style == HarmonyStyle::pop ? " [pop]" : " [choral]");
                const auto lines = harmonizeChoir (ex.notes, ex.key, 0b1111, style);
                const auto again = harmonizeChoir (ex.notes, ex.key, 0b1111, style);
                check (lines == again, tag + " : résultat stable d'un calcul à l'autre");
                check (lines.size() == 4, tag + " : 4 voix");

                bool inKey = true, ranges = true, order = true, octave = true, leaps = true;
                for (size_t i = 0; i < ex.notes.size(); ++i)
                {
                    const int L = ex.notes[i].pitch;
                    for (int v = 0; v < 3; ++v)
                    {
                        const int h = lines[(size_t) v][i];
                        inKey = inKey && inScale (((h % 12) + 12) % 12, ex.key);
                        const auto r = choirRole (v);
                        ranges = ranges && h - L >= r.minInterval && h - L <= r.maxInterval && h >= 36 && h <= 84;
                    }
                    // pas de croisement : tierce ↓ < mélodie < tierce ↑ < quinte ↑, sans unisson
                    order = order && lines[2][i] < L && L < lines[0][i] && lines[0][i] < lines[1][i];
                    octave = octave && lines[3][i] == L + 12;
                    if (i > 0 && ex.notes[i].start - ex.notes[i - 1].end <= 0.5)
                        for (int v = 0; v < 3; ++v)
                            leaps = leaps && std::abs (lines[(size_t) v][i] - lines[(size_t) v][i - 1]) <= 7;
                }
                check (inKey, tag + " : toutes les notes dans la gamme");
                check (ranges, tag + " : tessiture et écarts à la mélodie respectés");
                check (order, tag + " : aucune voix ne croise la mélodie ni une autre voix");
                check (octave, tag + " : la doublure d'octave reste exacte");
                check (leaps, tag + " : pas de saut de plus d'une quinte dans une phrase");

                for (int v : { 0, 2 })
                {
                    const auto mS = measure (ex.notes, lines[(size_t) v], v == 0);
                    const auto mC = measure (ex.notes, classic[(size_t) v], v == 0);
                    check (mS.longDissonances <= 1, tag + " : pas de dissonance tenue (" + std::to_string (mS.longDissonances) + ")");
                    check (mS.parallelPerfect == 0, tag + " : pas de quintes ni d'octaves parallèles");
                    if (style == HarmonyStyle::pop)
                    {
                        copiesClassic += mC.exactParallel; copiesSmart += mS.exactParallel;
                        heldClassic += mC.held; heldSmart += mS.held;
                        contraryClassic += mC.contrary; contrarySmart += mS.contrary;
                    }
                }

                // Optimisation globale : la ligne choisie ne coûte pas plus que la transposition
                const auto w = HarmonyWeights::forStyle (style);
                const auto chords = inferChords (ex.notes, ex.key, w);
                const auto up = harmonizeVoice (ex.notes, ex.key, chords, choirRole (0), style, w);
                const float cBest = scoreVoiceLine (ex.notes, ex.key, chords, choirRole (0), w, up);
                const float cClassic = scoreVoiceLine (ex.notes, ex.key, chords, choirRole (0), w, classic[0]);
                check (cBest <= cClassic + 1.0e-3f, tag + " : la ligne choisie (" + std::to_string (cBest)
                                                     + ") coûte moins que la transposition (" + std::to_string (cClassic) + ")");
            }

            // Cohérence harmonique : accord de tonique en fin de phrase, notes longues dans l'accord
            const auto chords = inferChords (ex.notes, ex.key, HarmonyWeights::forStyle (HarmonyStyle::pop));
            check (chords.back() == 0, ex.name + " : la phrase se termine sur l'accord de tonique");
            int longN = 0, longIn = 0;
            for (size_t i = 0; i < ex.notes.size(); ++i)
                if (ex.notes[i].end - ex.notes[i].start >= 0.9) // blanches et plus : les noires d'une gamme peuvent être des notes de passage
                {
                    ++longN;
                    const auto t = chordPitchClasses (chords[i], ex.key);
                    if (std::find (t.begin(), t.end(), ex.notes[i].pitch % 12) != t.end()) ++longIn;
                }
            check (longN > 0 && longIn == longN, ex.name + " : notes longues dans l'accord déduit (" + std::to_string (longIn) + "/" + std::to_string (longN) + ")");
        }
        std::printf ("    bilan pop vs classique : copies du mouvement %d → %d · notes tenues %d → %d · mouvements contraires %d → %d\n",
                     copiesClassic, copiesSmart, heldClassic, heldSmart, contraryClassic, contrarySmart);
        check (copiesSmart * 2 <= copiesClassic, "la voix ne copie plus le mouvement de la mélodie (au moins 2× moins)");
        check (heldSmart > heldClassic && contrarySmart > contraryClassic, "plus de notes tenues et de mouvements contraires");

        // ---- Notes du chœur verrouillées à la main ---------------------------
        {
            int lockOk = 0, lockTotal = 0;
            for (const auto& ex : examples())
                for (auto style : { HarmonyStyle::pop, HarmonyStyle::choral })
                {
                    const std::string tag = ex.name + (style == HarmonyStyle::pop ? " [pop]" : " [choral]");
                    const size_t n = ex.notes.size(), mid = n / 2;
                    const int L = ex.notes[mid].pitch;
                    const auto free = harmonizeChoir (ex.notes, ex.key, 0b1111, style);
                    std::vector<std::vector<int>> none (4, std::vector<int> (n, -1));
                    check (harmonizeChoir (ex.notes, ex.key, 0b1111, style, none) == free, tag + " : sans verrou, rien ne change");

                    // On impose à la tierce ↑ une autre note de la gamme que celle choisie par Solfa
                    int want = -1;
                    for (int d : { 3, -3, 4, -4, 1, -1, 2, -2 })
                    {
                        const int m = free[0][mid] + d;
                        if (m - L >= 2 && m - L <= 9 && m < free[1][mid] && inScale (((m % 12) + 12) % 12, ex.key)) { want = m; break; }
                    }
                    if (want < 0) continue;
                    auto locks = none;
                    locks[0][mid] = want;
                    const auto lines = harmonizeChoir (ex.notes, ex.key, 0b1111, style, locks);
                    ++lockTotal;
                    bool ok = lines[0][mid] == want;
                    check (ok, tag + " : la note verrouillée garde la hauteur choisie (" + std::to_string (want) + ")");
                    bool rest = true;
                    for (size_t i = 0; i < n; ++i)
                    {
                        const int Li = ex.notes[i].pitch;
                        rest = rest && lines[2][i] < Li && lines[0][i] < lines[1][i] && lines[3][i] == Li + 12;
                        if (i != mid) rest = rest && inScale (((lines[0][i] % 12) + 12) % 12, ex.key) && lines[0][i] > Li;
                    }
                    check (rest, tag + " : autour du verrou, les règles restent respectées (gamme, pas de croisement)");
                    bool smooth = true;
                    for (size_t i : { mid - 1, mid + 1 })
                        if (i < n && std::abs (ex.notes[std::max (i, mid)].start - ex.notes[std::min (i, mid)].end) <= 0.5)
                        {
                            // saut le plus petit permis par la mélodie (la voix reste entre +2 et +9 au-dessus)
                            const int Li = ex.notes[i].pitch;
                            const int forcedLeap = std::max ({ 0, Li + 2 - want, want - (Li + 9) });
                            smooth = smooth && std::abs (lines[0][i] - want) <= std::max (7, forcedLeap + 2);
                        }
                    if (! smooth)
                    {
                        std::printf ("    mélodie/libre/verrou :");
                        for (size_t i = 0; i < n; ++i) std::printf (" %d:%d/%d", ex.notes[i].pitch, free[0][i], lines[0][i]);
                        std::printf ("\n");
                    }
                    check (smooth, tag + " : les notes voisines rejoignent la note verrouillée sans grand saut");
                    check (lines == harmonizeChoir (ex.notes, ex.key, 0b1111, style, locks), tag + " : résultat stable avec verrou");
                    if (ok && rest && smooth) ++lockOk;

                    // Verrou sur la quinte ↑ (composée après la tierce) : la tierce passe quand même dessous
                    auto locks5 = none;
                    int low5 = -1;
                    for (int d = 4; d <= 7; ++d)
                        if (inScale (((L + d) % 12 + 12) % 12, ex.key) && L + d != free[1][mid]) { low5 = L + d; break; }
                    if (low5 >= 0)
                    {
                        locks5[1][mid] = low5;
                        const auto l5 = harmonizeChoir (ex.notes, ex.key, 0b1111, style, locks5);
                        check (l5[1][mid] == low5 && l5[0][mid] < low5, tag + " : la tierce ↑ s'écarte d'une quinte verrouillée plus bas");
                    }
                }
            check (lockTotal >= 6 && lockOk == lockTotal, "verrous respectés sur toutes les phrases (" + std::to_string (lockOk) + "/" + std::to_string (lockTotal) + ")");

            // Style classique et doublure d'octave : seule la note verrouillée change
            const auto all = examples();   // copie gardée en vie (pas de référence vers un temporaire)
            const auto& ex = all[0];
            const size_t n = ex.notes.size();
            std::vector<std::vector<int>> locks (4, std::vector<int> (n, -1));
            locks[0][2] = 69; locks[3][4] = 79;
            const auto c0 = harmonizeChoir (ex.notes, ex.key, 0b1111, HarmonyStyle::classic);
            const auto c1 = harmonizeChoir (ex.notes, ex.key, 0b1111, HarmonyStyle::classic, locks);
            bool onlyThose = true;
            for (int v = 0; v < 4; ++v)
                for (size_t i = 0; i < n; ++i)
                {
                    const bool isLock = (v == 0 && i == 2) || (v == 3 && i == 4);
                    onlyThose = onlyThose && (isLock ? c1[(size_t) v][i] == locks[(size_t) v][i] : c1[(size_t) v][i] == c0[(size_t) v][i]);
                }
            check (onlyThose, "style classique et octave : seules les notes verrouillées changent");
            // Verrous de mauvaise taille ou hors limites : ignorés sans planter
            std::vector<std::vector<int>> bad { { 1, 2 }, std::vector<int> (n, 500), {}, std::vector<int> (n + 3, 60) };
            check (harmonizeChoir (ex.notes, ex.key, 0b1111, HarmonyStyle::pop, bad) == harmonizeChoir (ex.notes, ex.key, 0b1111, HarmonyStyle::pop),
                   "verrous invalides ignorés proprement");
        }

        // Cas limites
        check (harmonizeChoir ({}, Key{}, 0b1111, HarmonyStyle::pop).size() == 4, "mélodie vide : pas de plantage");
        const auto one = harmonizeChoir ({ { 60, 0.0, 0.5, 0.5f } }, Key{}, 0b0001, HarmonyStyle::pop);
        check (one.size() == 1 && one[0].size() == 1 && one[0][0] - 60 >= 2 && one[0][0] - 60 <= 9, "une seule note, gamme chromatique");
        Key doMaj; doMaj.tonic = 0;
        const auto high = harmonizeChoir ({ { 82, 0.0, 0.5, 0.5f }, { 83, 0.6, 1.1, 0.5f } }, doMaj, 0b0011, HarmonyStyle::pop);
        check (high.size() == 2 && high[0].size() == 2, "mélodie très aiguë : contraintes impossibles traitées sans plantage");

        // Performance : une chanson entière (2000 notes, 4 voix)
        std::vector<LeadNote> song;
        std::mt19937 rng (7);
        int p = 62;
        for (int i = 0; i < 2000; ++i)
        {
            p = std::clamp (p + (int) (rng() % 5) - 2, 55, 74);
            song.push_back ({ p, i * 0.4, i * 0.4 + 0.35, 0.5f });
        }
        const auto t0 = std::chrono::steady_clock::now();
        const auto big = harmonizeChoir (song, doMaj, 0b1111, HarmonyStyle::choral);
        const double secs = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
        check (big.size() == 4 && big[0].size() == song.size(), "2000 notes harmonisées");
        check (secs < 3.0, "2000 notes × 4 voix en " + std::to_string (secs) + " s (< 3 s)");
    }

    // ---- Synthé d'écoute MIDI ----------------------------------------------
    std::printf ("\n-- Synthé d'écoute MIDI --\n");
    {
        static const char* names[4] = { "piano", "basse", "violon", "synthé" };
        const std::vector<SynthNote> one { { 0.10, 1.10, 57, 100 } }; // La2 pendant 1 s
        for (int k = 0; k < kNumInstruments; ++k)
        {
            const auto ins = (Instrument) k;
            std::vector<float> out;
            const auto t0 = std::chrono::steady_clock::now();
            renderMidiPreview (one, sr, (int64_t) (1.6 * sr), ins, false, out);
            const double secs = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
            bool finite = true; float peak = 0.0f;
            for (float v : out) { finite = finite && std::isfinite (v); peak = std::max (peak, std::abs (v)); }
            check (finite && peak > 0.05f && peak <= 1.0f, std::string (names[k]) + " : son présent, sans saturation (crête " + std::to_string (peak) + ")");
            auto fr = PitchAnalyzer::analyze (out.data(), (int64_t) out.size(), sr, as);
            auto nn = NoteSegmenter::segment (fr, sr, as.hopSamples);
            const int want = 57 + instrumentTranspose (ins);
            const bool okPitch = ! nn.empty() && std::abs (nn[0].pitchCenter - (float) want) < 0.3f;
            check (okPitch, std::string (names[k]) + " : joue la bonne note (" + (nn.empty() ? std::string ("rien") : std::to_string (nn[0].pitchCenter)) + ", attendu " + std::to_string (want) + ")");
            check (secs < 0.5, std::string (names[k]) + " : 1 s de note rendue en " + std::to_string (secs) + " s");
            // avant la note : silence
            float pre = 0.0f;
            for (int i = 0; i < (int) (0.09 * sr); ++i) pre = std::max (pre, std::abs (out[(size_t) i]));
            check (pre == 0.0f, std::string (names[k]) + " : silence avant la note");
        }
        // notes courtes : rien ne sonne après 0,15 s + relâchement
        std::vector<float> lg, sh;
        renderMidiPreview (one, sr, (int64_t) (1.6 * sr), Instrument::synth, false, lg);
        renderMidiPreview (one, sr, (int64_t) (1.6 * sr), Instrument::synth, true, sh);
        auto rms = [&] (const std::vector<float>& v, double a, double b)
        {
            double e = 0; int n = 0;
            for (int i = (int) (a * sr); i < (int) (b * sr) && i < (int) v.size(); ++i) { e += v[(size_t) i] * v[(size_t) i]; ++n; }
            return n > 0 ? std::sqrt (e / n) : 0.0;
        };
        check (rms (sh, 0.6, 1.0) < 1.0e-4 && rms (lg, 0.6, 1.0) > 0.01, "notes courtes : coupées vite ; notes longues : tenues");
        // entrées absurdes : ignorées sans planter
        std::vector<SynthNote> bad { { std::nan (""), 1.0, 60, 90 }, { 0.5, 0.2, 60, 90 }, { -1.0, 0.3, 60, 90 }, { 0.2, 0.4, 500, 900 } };
        std::vector<float> bo;
        renderMidiPreview (bad, sr, (int64_t) sr, Instrument::piano, false, bo);
        bool fin = true; for (float v : bo) fin = fin && std::isfinite (v);
        check (bo.size() == (size_t) sr && fin, "notes absurdes ignorées sans planter");
        renderMidiPreview (one, 0.0, 1000, Instrument::piano, false, bo);
        check (bo.size() == 1000, "fréquence d'échantillonnage absurde : silence, pas de plantage");
    }

    std::printf ("\n%s (%d échec%s)\n", failures == 0 ? "TOUS LES TESTS PASSENT" : "DES TESTS ECHOUENT", failures, failures > 1 ? "s" : "");
    return failures == 0 ? 0 : 1;
}
