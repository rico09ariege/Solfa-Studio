// Solfa Studio — test d'intégration : couper / recoller des notes (fin de mot qui tombe),
// puis déplacer une note du chœur (verrou) et vérifier que le chœur se recompose autour
// SPDX-License-Identifier: AGPL-3.0-or-later
#include "Session.h"
#include "PianoRoll.h"
#include "PluginEditor.h"
#include "PluginProcessor.h"
#include "Shortcuts.h"
#include <thread>
#include <mutex>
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

// Geste de souris simulé sur un composant (clic, glisser, relâcher)
static void gesture (juce::Component& c, juce::Point<float> from, juce::Point<float> to, juce::ModifierKeys extra = {})
{
    auto src = juce::Desktop::getInstance().getMainMouseSource();
    const auto t = juce::Time::getCurrentTime();
    const auto mods = extra.withFlags (juce::ModifierKeys::leftButtonModifier);
    auto ev = [&] (juce::Point<float> p, bool dragged)
    {
        return juce::MouseEvent (src, p, mods, juce::MouseInputSource::defaultPressure, 0.0f, 0.0f, 0.0f, 0.0f,
                                 &c, &c, t, from, t, 1, dragged);
    };
    c.mouseDown (ev (from, false));
    if (to != from) { c.mouseDrag (ev ((from + to) * 0.5f, true)); c.mouseDrag (ev (to, true)); }
    c.mouseUp (juce::MouseEvent (src, to, extra, juce::MouseInputSource::defaultPressure, 0.0f, 0.0f, 0.0f, 0.0f,
                                 &c, &c, t, from, t, 1, to != from));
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

    // 7. Chœur : déplacer une note à la main (verrou)
    s.keyAuto = false; s.keyTonic = 0; s.keyMinor = false; // Do majeur
    s.setChoirStyle (1);                                   // pop : voix composée
    s.setChoirMask (Session::choirThirdUp);
    check (waitReady (s), "chœur calculé");
    const auto free = s.getChoirLines();
    check (free.lines.size() == 1 && free.lines[0].size() == 2, "une voix de chœur, une note par note chantée");
    if (free.lines.size() != 1 || free.lines[0].size() != 2) return 1;
    std::printf ("  chœur libre : %d %d\n", free.lines[0][0], free.lines[0][1]);
    const int want = free.lines[0][1] != 67 ? 67 : 71;     // Sol (ou Si) au-dessus du Mi
    check (! s.setChoirLock (0, 9, want), "verrou refusé sur une note qui n'existe pas");
    check (! s.setChoirLock (7, 1, want), "verrou refusé sur une voix qui n'existe pas");
    check (s.setChoirLock (0, 1, want), "note du chœur déplacée et verrouillée");
    check (waitReady (s), "chœur recalculé");
    auto locked = s.getChoirLines();
    check (locked.lines.size() == 1 && locked.lines[0][1] == want, "la note verrouillée garde la hauteur choisie");
    check (! s.setChoirLock (0, 1, want), "le même verrou deux fois : rien ne change");
    auto outC = dir.getChildFile ("choeur.flac");
    check (s.exportChoir (outC, err), "export du chœur");
    const float sung = pitchBetween (outC, 1.0, 1.5);
    std::printf ("  chœur rendu sur la note verrouillée : %.2f (voulu %d)\n", sung, want);
    check (std::abs (sung - (float) want) < 0.4f, "le chœur chante bien la note choisie à la main");

    // sauvegarde / rechargement du verrou
    {
        Session s3;
        s3.setProcessingSampleRate (sr);
        s3.restoreState (s.toState());
        check (waitReady (s3), "projet avec verrou rechargé");
        check (s3.getChoirLocks().size() == 1, "le verrou est rechargé avec le projet");
        const auto l3 = s3.getChoirLines();
        check (l3.lines.size() == 1 && l3.lines[0].size() == 2 && l3.lines[0][1] == want, "après rechargement, le chœur chante la même note");
    }
    // projet abîmé : verrous invalides ignorés
    {
        auto bad = s.toState();
        juce::ValueTree c1 ("CHOIRLOCK"); c1.setProperty ("v", 9, nullptr); c1.setProperty ("t", 1.0, nullptr); c1.setProperty ("p", 60, nullptr);
        juce::ValueTree c2 ("CHOIRLOCK"); c2.setProperty ("v", 0, nullptr); c2.setProperty ("t", "nan", nullptr); c2.setProperty ("p", 60, nullptr);
        juce::ValueTree c3 ("CHOIRLOCK"); c3.setProperty ("v", 0, nullptr); c3.setProperty ("t", 0.3, nullptr); c3.setProperty ("p", 900, nullptr);
        bad.appendChild (c1, nullptr); bad.appendChild (c2, nullptr); bad.appendChild (c3, nullptr);
        auto xml = bad.createXml();
        Session s4;
        s4.setProcessingSampleRate (sr);
        s4.restoreState (juce::ValueTree::fromXml (*xml)); // comme dans le DAW : relu depuis du XML
        check (waitReady (s4), "projet abîmé rechargé sans planter");
        check (s4.getChoirLocks().size() == 1, "seul le verrou valide est gardé (relu depuis le XML)");
    }

    // annuler / rétablir / libérer
    s.getUndoManager().undo();
    waitReady (s);
    check (s.getChoirLocks().empty() && s.getChoirLines().lines[0] == free.lines[0], "annuler : la note redevient libre, le chœur d'origine revient");
    s.getUndoManager().redo();
    waitReady (s);
    check (s.getChoirLocks().size() == 1 && s.getChoirLines().lines[0][1] == want, "rétablir : la note est de nouveau verrouillée");

    // une coupe garde le verrou sur la partie qui contient le milieu de l'ancienne note
    check (s.splitNote (1, (int64_t) (1.66 * sr), err), "coupe de la note verrouillée");
    waitReady (s);
    const auto per = Session::locksPerNote (s.getChoirLocks(), s.getNotes(), s.getSampleRate());
    check (per[0].size() == 3 && per[0][1] == want && per[0][2] < 0, "après la coupe, le verrou reste sur la partie tenue");
    if (auto snap = juce::SystemStats::getEnvironmentVariable ("SOLFA_SNAPSHOT", {}); snap.isNotEmpty())
    {
        // Image du piano-roll avec la note du chœur verrouillée (vérification visuelle, hors CI)
        s.setChoirMask (Session::choirThirdUp | Session::choirThirdDown);
        waitReady (s);
        PianoRoll roll (s);
        roll.setSize (1000, 460);
        for (int k = 0; k < 120; ++k) { roll.refresh(); roll.tick (1.0f / 60.0f); }
        roll.fitAll (false);
        for (int k = 0; k < 60; ++k) roll.tick (1.0f / 60.0f);
        const auto img = roll.createComponentSnapshot (roll.getLocalBounds(), true, 2.0f);
        juce::File out (snap);
        out.deleteFile();
        juce::FileOutputStream os (out);
        juce::PNGImageFormat().writeImageToStream (img, os);
        std::printf ("  image : %s\n", out.getFullPathName().toRawUTF8());
    }
    check (s.clearChoirLocks (-1) == 1 && s.getChoirLocks().empty(), "tout libérer");
    waitReady (s);

    // 8. Notes MIDI retouchées à la main
    {
        const auto calc = s.getMidiNotes();
        check (! s.isMidiEdited() && calc.size() == s.getNotes().size(), "MIDI : une note par note chantée au départ");
        auto m = calc;
        m[0].pitch += 2;                                           // déplacer
        auto cutB = m[1]; const double mid = (m[1].start + m[1].end) * 0.5; m[1].end = mid; cutB.start = mid;
        m.push_back (cutB);                                        // couper
        m.erase (m.begin());                                       // effacer la première
        Session::MidiNote created; created.start = 1.9; created.end = 1.95; created.pitch = 72; m.push_back (created); // créer
        check (s.setMidiNotes (m, "test"), "MIDI : retouches acceptées");
        auto got = s.getMidiNotes();
        check (s.isMidiEdited() && got.size() == calc.size() + 1, "MIDI : couper + effacer + créer");
        bool sorted = true;
        for (size_t i = 1; i < got.size(); ++i) sorted = sorted && got[i - 1].start <= got[i].start;
        check (sorted, "MIDI : notes rangées dans le temps");
        // refus : note trop courte, valeur absurde
        auto bad = got; bad[0].end = bad[0].start + 0.001;
        check (! s.setMidiNotes (bad, "x") && s.getMidiNotes().size() == got.size(), "MIDI : note de 1 ms refusée");
        bad = got; bad[0].pitch = 300;
        check (! s.setMidiNotes (bad, "x"), "MIDI : hauteur hors clavier refusée");
        bad = got; bad[0].start = std::nan ("");
        check (! s.setMidiNotes (bad, "x"), "MIDI : valeur non numérique refusée");
        // export relu
        auto mf = dir.getChildFile ("retouche.mid");
        check (s.exportMidi (mf, err), "MIDI : export");
        {
            juce::FileInputStream in (mf);
            juce::MidiFile file;
            const bool readOk = in.openedOk() && file.readFrom (in);
            int ons = 0; bool has72 = false;
            if (readOk)
                for (int t = 0; t < file.getNumTracks(); ++t)
                    for (auto* ev : *file.getTrack (t))
                        if (ev->message.isNoteOn()) { ++ons; has72 = has72 || ev->message.getNoteNumber() == 72; }
            check (readOk && ons == (int) got.size() && has72, "MIDI : le fichier exporté contient les notes retouchées");
        }
        // sauvegarde / rechargement (comme dans le DAW : XML)
        {
            auto xml = s.toState().createXml();
            Session s5; s5.setProcessingSampleRate (sr);
            s5.restoreState (juce::ValueTree::fromXml (*xml));
            check (waitReady (s5), "MIDI : projet rechargé");
            const auto r = s5.getMidiNotes();
            bool same = s5.isMidiEdited() && r.size() == got.size();
            for (size_t i = 0; same && i < r.size(); ++i) same = r[i].pitch == got[i].pitch && std::abs (r[i].start - got[i].start) < 1.0e-6;
            check (same, "MIDI : retouches rechargées avec le projet");
            // liste abîmée : ignorée en entier
            auto st = s.toState();
            auto mt = st.getChildWithName ("MIDI");
            if (mt.getNumChildren() > 0) mt.getChild (0).setProperty ("p", 999, nullptr);
            Session s6; s6.setProcessingSampleRate (sr);
            s6.restoreState (juce::ValueTree::fromXml (*st.createXml()));
            check (waitReady (s6) && ! s6.isMidiEdited(), "MIDI : liste abîmée ignorée, notes recalculées");
        }
        s.getUndoManager().undo();
        check (! s.isMidiEdited() && s.getMidiNotes().size() == calc.size(), "MIDI : annuler revient au calcul depuis la voix");
        s.getUndoManager().redo();
        check (s.isMidiEdited(), "MIDI : rétablir");
        s.resetMidiNotes();
        check (! s.isMidiEdited(), "MIDI : recalculer depuis la voix");
    }

    // 9. Raccourcis
    {
        auto f = dir.getChildFile ("raccourcis.settings");
        f.deleteFile();
        {
            Shortcuts sc (f);
            Action a;
            check (sc.find (juce::KeyPress ('1'), a) && a == Action::modeEditor, "raccourcis : 1 → mode Éditeur");
            check (sc.find (juce::KeyPress ('&'), a) && a == Action::modeEditor, "raccourcis : & (AZERTY) → mode Éditeur");
            check (sc.find (juce::KeyPress ('1', juce::ModifierKeys::shiftModifier, 0), a) && a == Action::modeEditor, "raccourcis : Maj + 1 marche aussi");
            check (sc.find (juce::KeyPress ('z', juce::ModifierKeys::ctrlModifier, 0), a) && a == Action::undo, "raccourcis : Ctrl + z → annuler");
            const auto lost = sc.set (Action::fitAll, juce::KeyPress ('V'));
            check (lost == Action::midiMove && ! sc.get (Action::midiMove).isValid(), "raccourcis : une touche reprise est retirée à l'autre action");
            check (sc.set (Action::play, juce::KeyPress (juce::KeyPress::escapeKey)) == Action::count && sc.get (Action::play).isValid(),
                   "raccourcis : touche réservée refusée");
        }
        {
            Shortcuts sc (f);
            Action a;
            check (sc.find (juce::KeyPress ('V'), a) && a == Action::fitAll, "raccourcis : enregistrés et relus");
            sc.resetAll();
            check (sc.find (juce::KeyPress ('V'), a) && a == Action::midiMove, "raccourcis : valeurs d'origine");
        }
        // fichier modifié à la main : valeurs absurdes ignorées, doublons retirés
        f.replaceWithText ("<?xml version=\"1.0\"?><PROPERTIES><VALUE name=\"key.play\" val=\"#&lt;script&gt;\"/>"
                           "<VALUE name=\"key.fitAll\" val=\"1\"/><VALUE name=\"key.undo\" val=\"" + juce::String::repeatedString ("x", 5000) + "\"/></PROPERTIES>");
        {
            Shortcuts sc (f);
            Action a;
            check (sc.find (juce::KeyPress ('1'), a), "raccourcis : la touche 1 reste attribuée une seule fois");
            int n1 = 0;
            for (int i = 0; i < Shortcuts::numActions; ++i) n1 += Shortcuts::same (sc.get ((Action) i), juce::KeyPress ('1')) ? 1 : 0;
            check (n1 == 1, "raccourcis : pas de doublon après un fichier abîmé");
        }
        f.deleteFile();
    }

    // 10. Outils MIDI à la souris (gestes simulés dans le piano-roll)
    {
        s.resetMidiNotes();
        PianoRoll roll (s);
        roll.setSize (1000, 460);
        roll.setMode (2);
        for (int k = 0; k < 90; ++k) { roll.refresh(); roll.tick (1.0f / 60.0f); }
        roll.fitAll (false);
        for (int k = 0; k < 30; ++k) roll.tick (1.0f / 60.0f);
        auto m0 = roll.devMidi();
        check (m0.size() == s.getNotes().size(), "souris MIDI : notes affichées");
        if (m0.size() >= 2)
        {
            // Déplacer : la 1re note monte de 2 demi-tons
            roll.setMidiTool (PianoRoll::MidiTool::move);
            const auto a = roll.devPoint ((m0[0].start + m0[0].end) * 0.5, (float) m0[0].pitch);
            gesture (roll, a, roll.devPoint ((m0[0].start + m0[0].end) * 0.5, (float) m0[0].pitch + 2.0f));
            auto m1 = s.getMidiNotes();
            check (s.isMidiEdited() && m1[0].pitch == m0[0].pitch + 2 && std::abs (m1[0].start - m0[0].start) < 0.02,
                   "souris MIDI : Déplacer monte la note de 2 demi-tons");
            // Couper la 2e note en son milieu
            roll.setMidiTool (PianoRoll::MidiTool::cut);
            const double cm = (m1[1].start + m1[1].end) * 0.5;
            const auto pc = roll.devPoint (cm, (float) m1[1].pitch);
            gesture (roll, pc, pc);
            auto m2 = s.getMidiNotes();
            check (m2.size() == m1.size() + 1 && std::abs (m2[1].end - cm) < 0.02 && std::abs (m2[2].start - cm) < 0.02,
                   "souris MIDI : Couper sépare la note en deux");
            // Effacer la 1re note
            roll.setMidiTool (PianoRoll::MidiTool::erase);
            const auto pe = roll.devPoint ((m2[0].start + m2[0].end) * 0.5, (float) m2[0].pitch);
            gesture (roll, pe, pe);
            auto m3 = s.getMidiNotes();
            check (m3.size() == m2.size() - 1 && m3[0].start > m2[0].start, "souris MIDI : Effacer retire la note");
            // Créer une note dans le vide (entre les deux notes chantées, en haut)
            roll.setMidiTool (PianoRoll::MidiTool::draw);
            const auto p0 = roll.devPoint (0.6, 66.0f), p1 = roll.devPoint (0.75, 66.0f);
            gesture (roll, p0, p1);
            auto m4 = s.getMidiNotes();
            bool found = false;
            for (auto& n : m4) found = found || (n.pitch == 66 && std::abs (n.start - 0.6) < 0.02 && std::abs (n.end - 0.75) < 0.02);
            check (m4.size() == m3.size() + 1 && found, "souris MIDI : Créer dessine une note de 0,60 à 0,75 s");
            // Tout s'annule pas à pas
            for (int u = 0; u < 4; ++u) s.getUndoManager().undo();
            check (! s.isMidiEdited(), "souris MIDI : 4 annulations reviennent au départ");
        }
    }

    // 11. Écoute du MIDI avec le synthé
    {
        s.resetMidiNotes();
        s.setMidiInstrument (1); // basse : une octave plus bas
        s.setMidiShort (false);
        s.midiWithVoice = false;  // on n'entend que le MIDI
        s.setMidiSynthOn (true);
        bool ready = false;
        for (int k = 0; k < 400 && ! (ready = s.isMidiSynthReady()); ++k) juce::Thread::sleep (10);
        check (ready, "synthé : son du MIDI préparé");
        const auto mn = s.getMidiNotes();
        // on lit 0,5 s au milieu de la 2e note
        const double t0 = mn.size() > 1 ? mn[1].start + 0.15 : 1.0;
        s.listenEdited = true;
        s.playhead = (int64_t) (t0 * sr);
        s.playing = true;
        juce::AudioBuffer<float> buf (2, (int) (0.5 * sr));
        std::vector<float> got;
        for (int off = 0; off < buf.getNumSamples(); off += 512)
        {
            juce::AudioBuffer<float> blk (2, 512);
            s.renderPlayback (blk, 512);
            for (int i = 0; i < 512; ++i) got.push_back (blk.getSample (0, i));
        }
        s.playing = false;
        AnalyzerSettings as;
        auto fr = PitchAnalyzer::analyze (got.data(), (int64_t) got.size(), sr, as);
        auto nn = NoteSegmenter::segment (fr, sr, as.hopSamples);
        const int want = mn.size() > 1 ? mn[1].pitch - 12 : -1;
        std::printf ("  synthé (basse) : %s (attendu %d) · MIDI :", nn.empty() ? "rien" : std::to_string (nn[0].pitchCenter).c_str(), want);
        for (auto& m : mn) std::printf (" [%.2f-%.2f %d]", m.start, m.end, m.pitch);
        std::printf (" · lu à %.2f s · notes trouvées :", t0);
        for (auto& n : nn) std::printf (" [%.2f-%.2f %.2f]", n.start / sr, n.end / sr, n.pitchCenter);
        std::printf ("\n");
        check (! nn.empty() && std::abs (nn[0].pitchCenter - (float) want) < 0.4f, "synthé : la lecture joue la note MIDI à la basse (une octave plus bas)");
        // réglages d'écoute rechargés avec le projet
        Session s7; s7.setProcessingSampleRate (sr);
        s7.restoreState (juce::ValueTree::fromXml (*s.toState().createXml()));
        check (s7.midiSynthOn.load() && s7.getMidiInstrument() == 1 && ! s7.midiWithVoice.load(), "synthé : réglages enregistrés avec le projet");
        waitReady (s7);
        s.setMidiSynthOn (false);
        s.midiWithVoice = true;
    }

    // 12. Sélection par rectangle (gestes simulés) dans les trois modes
    {
        s.setChoirMask (Session::choirThirdUp | Session::choirThirdDown);
        s.setChoirStyle (1);
        waitReady (s);
        PianoRoll roll (s);
        roll.setSize (1000, 460);
        for (int k = 0; k < 90; ++k) { roll.refresh(); roll.tick (1.0f / 60.0f); }
        roll.fitAll (false);
        for (int k = 0; k < 40; ++k) roll.tick (1.0f / 60.0f);
        const auto ns = s.getNotes();
        // un rectangle qui couvre tout, du coin haut-gauche au coin bas-droit de la zone des notes
        const auto a = roll.devPoint (0.02, 90.0f), b = roll.devPoint (ns.back().end / sr + 0.05, 40.0f);
        const auto ga = juce::Point<float> (a.x, (float) PianoRoll::rulerHeight + 2.0f), gb = juce::Point<float> (b.x, 455.0f);
        roll.setMode (0);
        for (int k = 0; k < 5; ++k) roll.tick (1.0f / 60.0f);
        gesture (roll, ga, gb);
        check ((int) roll.getSelection().size() == (int) ns.size(), "rectangle (éditeur) : toutes les notes de la voix choisies");
        roll.setMode (2);
        for (int k = 0; k < 5; ++k) { roll.refresh(); roll.tick (1.0f / 60.0f); }
        gesture (roll, ga, gb);
        check (roll.getMidiSelectionSize() == (int) s.getMidiNotes().size(), "rectangle (MIDI) : toutes les notes MIDI choisies");
        roll.setMode (1);
        for (int k = 0; k < 40; ++k) { roll.refresh(); roll.tick (1.0f / 60.0f); }
        gesture (roll, ga, gb);
        const int nGhost = roll.getChoirSelectionSize();
        check (nGhost == 2 * (int) ns.size(), (std::string ("rectangle (chœur) : les notes des 2 voix choisies (") + std::to_string (nGhost) + ")").c_str());
        // glisser l'une d'elles d'un ton vers le haut : toutes suivent, une seule annulation
        const auto lines = s.getChoirLines();
        if (! lines.lines.empty() && ! lines.lines[0].empty())
        {
            const auto p0 = roll.devPoint ((ns[0].start + ns[0].end) * 0.5 / sr, (float) lines.lines[0][0]);
            gesture (roll, p0, roll.devPoint ((ns[0].start + ns[0].end) * 0.5 / sr, (float) lines.lines[0][0] + 2.0f));
            const auto locks = s.getChoirLocks();
            check ((int) locks.size() == nGhost, (std::string ("chœur : les ") + std::to_string (nGhost) + " notes choisies déplacées ensemble (verrous : " + std::to_string (locks.size()) + ")").c_str());
            waitReady (s);
            const auto moved = s.getChoirLines();
            bool up2 = moved.lines.size() == lines.lines.size();
            for (size_t v = 0; up2 && v < moved.lines.size(); ++v)
                for (size_t i = 0; up2 && i < moved.lines[v].size(); ++i)
                    up2 = moved.lines[v][i] == lines.lines[v][i] + 2;
            check (up2, "chœur : chaque note choisie monte d'un ton");
            s.getUndoManager().undo();
            check (s.getChoirLocks().empty(), "chœur : une seule annulation remet tout");
            s.getUndoManager().redo();
            roll.releaseSelectedChoir();
            check (s.getChoirLocks().empty(), "chœur : Suppr libère toutes les notes choisies");
        }
        // Alt + glisser dans le vide : la vue bouge, la sélection ne change pas
        roll.setMode (0);
        for (int k = 0; k < 5; ++k) roll.tick (1.0f / 60.0f);
        const auto before = roll.devPoint (1.0, 60.0f);
        const auto selBefore = roll.getSelection();
        const auto from = roll.devPoint (0.68, 70.0f); // dans le vide, entre les deux notes chantées
        gesture (roll, from, from + juce::Point<float> (-150.0f, 80.0f), juce::ModifierKeys::altModifier); // vers la gauche et le bas
        for (int k = 0; k < 60; ++k) roll.tick (1.0f / 60.0f);
        const auto after = roll.devPoint (1.0, 60.0f);
        check (std::abs (after.x - before.x) > 60.0f || std::abs (after.y - before.y) > 30.0f, "Alt + glisser : déplace la vue");
        check (roll.getSelection() == selBefore, "Alt + glisser : la sélection ne change pas");
    }

    // 12 bis. Curseur de lecture calé sur le son (faux moteur audio : un bloc de 480 toutes les 10 ms)
    {
        PianoRoll roll (s);
        roll.setSize (1000, 460);
        for (int k = 0; k < 30; ++k) { roll.refresh(); roll.tick (1.0f / 60.0f); }
        const int N = 480;
        std::atomic<bool> stop { false };
        std::mutex refLock;            // la référence (position, heure) est lue d'un bloc
        int64_t lastEnd = 0;
        double lastT = 0.0;
        s.loop = true;
        s.playhead = 0;
        s.playing = true;
        std::thread audio ([&]
        {
            juce::AudioBuffer<float> blk (2, N);
            auto next = juce::Time::getMillisecondCounterHiRes();
            while (! stop.load())
            {
                // référence indépendante : position et heure notées par le « moteur » avant le calcul du bloc
                const int64_t startPos = s.playhead.load();
                const double tStart = juce::Time::getMillisecondCounterHiRes();
                s.renderPlayback (blk, N);
                {
                    std::lock_guard<std::mutex> l (refLock);
                    lastT = tStart;
                    lastEnd = startPos + N;
                }
                next += 1000.0 * N / sr;
                const double wait = next - juce::Time::getMillisecondCounterHiRes();
                if (wait > 0) juce::Thread::sleep ((int) wait);
            }
        });
        double maxErr = 0.0, prev = -1.0, oldErr = 0.0, oldT = 0.0;
        int64_t oldPh = -1;
        int backwards = 0, samples = 0;
        juce::Thread::sleep (100);
        for (int f = 0; f < 90; ++f)
        {
            juce::Thread::sleep (16);
            roll.tick (1.0f / 60.0f);
            const double shown = roll.devPlayhead();
            // position réellement en train de sortir : début du dernier bloc + temps écoulé depuis son départ
            const double now = juce::Time::getMillisecondCounterHiRes();
            double heard;
            {
                std::lock_guard<std::mutex> l (refLock);
                heard = (double) (lastEnd - N) / sr + (now - lastT) * 0.001;
            }
            // ancienne méthode (v0.9) pour comparer : repartir de l'instant où l'écran voit la nouvelle position
            const int64_t ph = s.playhead.load();
            if (ph != oldPh) { oldPh = ph; oldT = now * 0.001; }
            const double oldShown = (double) oldPh / sr + std::min (now * 0.001 - oldT, 0.12);
            if (heard > 0.05 && std::abs (shown - heard) < 1.0)
            {
                maxErr = std::max (maxErr, std::abs (shown - heard));
                oldErr = std::max (oldErr, std::abs (oldShown - heard));
                ++samples;
            }
            if (prev >= 0.0 && shown < prev - 1.0e-4 && prev - shown < 0.5) ++backwards; // (un retour en boucle est permis)
            prev = shown;
        }
        stop = true;
        audio.join();
        s.playing = false;
        s.loop = false;
        std::printf ("  curseur : écart maximal %.1f ms sur %d images (ancienne méthode : %.1f ms, sans compter le temps de dessin)\n", maxErr * 1000.0, samples, oldErr * 1000.0);
        check (samples > 50 && maxErr < 0.012, "curseur de lecture : moins de 12 ms d'écart avec le son");
        check (backwards == 0, "curseur de lecture : ne recule jamais (pas de tremblement)");
    }

    // Mesure : durée d'un dessin complet du piano-roll (même moteur de dessin logiciel que sous Windows)
    if (juce::SystemStats::getEnvironmentVariable ("SOLFA_PAINT_BENCH", {}).isNotEmpty())
    {
        Session sb;
        sb.setProcessingSampleRate (48000.0);
        const juce::File bf (juce::SystemStats::getEnvironmentVariable ("SOLFA_PAINT_BENCH", {}));
        juce::String e2;
        if (bf.existsAsFile()) { sb.loadFile (bf, e2); waitReady (sb); }
        Session& sx = bf.existsAsFile() ? sb : s;
        std::printf ("  banc d'essai : %d notes\n", (int) sx.getNotes().size());
        PianoRoll roll (sx);
        roll.setSize (1600, 960);
        for (int k = 0; k < 90; ++k) { roll.refresh(); roll.tick (1.0f / 60.0f); }
        roll.fitAll (false);
        const bool quick = juce::SystemStats::getEnvironmentVariable ("SOLFA_PAINT_QUICK", {}).isNotEmpty();
        for (int m : quick ? std::vector<int> { 0 } : std::vector<int> { 1, 2, 0, 1, 2, 0 }) // 2 passages : le 1er échauffe les caches
        {
            roll.setMode (m);
            for (int k = 0; k < 60; ++k) roll.tick (1.0f / 60.0f);
            juce::Image img (juce::Image::ARGB, 1600, 960, true);
            auto t0 = juce::Time::getMillisecondCounterHiRes();
            for (int k = 0; k < 20; ++k) { juce::Graphics g (img); roll.paintEntireComponent (g, true); }
            const double full = (juce::Time::getMillisecondCounterHiRes() - t0) / 20.0;
            // pendant la lecture : seule la bande du curseur (19 px) est redessinée
            t0 = juce::Time::getMillisecondCounterHiRes();
            for (int k = 0; k < 20; ++k)
            {
                juce::Graphics g (img);
                g.reduceClipRegion (700 + k * 3, 0, 19, 960);
                roll.paintEntireComponent (g, true);
            }
            const double strip = (juce::Time::getMillisecondCounterHiRes() - t0) / 20.0;
            std::printf ("  dessin du piano-roll (mode %d) : tout %.1f ms · bande du curseur %.2f ms\n", m, full, strip);
        }
    }

    // 13. Fenêtre : les quatre modes de travail
    {
        SolfaProcessor proc;
        auto& ps = proc.getSession();
        ps.setProcessingSampleRate (sr);
        check (ps.loadFile (wav, err), "fenêtre : chargement");
        waitReady (ps);
        std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
        check (ed != nullptr, "fenêtre créée");
        for (int m : { 1, 2, 3, 0, 3, 1 })
        {
            ed->keyPressed (juce::KeyPress ('1' + m));
            check (ps.uiMode.load() == m, (std::string ("touche ") + std::to_string (m + 1) + " : mode " + std::to_string (m)).c_str());
        }
        ed->setSize (980, 600); // taille minimale : rien ne doit planter
        for (int m = 0; m < 4; ++m) { ed->keyPressed (juce::KeyPress ('1' + m)); ed->createComponentSnapshot (ed->getLocalBounds()); }
        // outils MIDI au clavier, plein écran
        auto* sed = dynamic_cast<SolfaEditor*> (ed.get());
        check (sed != nullptr, "fenêtre Solfa");
        ed->keyPressed (juce::KeyPress ('D'));
        check (ps.uiMode.load() == 2, "touche D : passe en mode MIDI (outil Créer)");
        const int w0 = ed->getWidth(), h0 = ed->getHeight();
        ed->keyPressed (juce::KeyPress (juce::KeyPress::F11Key));
        const int wf = ed->getWidth();
        ed->keyPressed (juce::KeyPress (juce::KeyPress::F11Key));
        check (wf >= w0 && ed->getWidth() == w0 && ed->getHeight() == h0, "plein écran puis retour à la taille d'avant");
        ed->keyPressed (juce::KeyPress ('2'));
        juce::MemoryBlock mb;
        proc.getStateInformation (mb);
        SolfaProcessor proc2;
        proc2.setStateInformation (mb.getData(), (int) mb.getSize());
        check (proc2.getSession().uiMode.load() == 1, "le mode choisi est enregistré avec le projet");
        ed.reset();
    }

    std::printf ("\n%s (%d échec%s)\n", failures == 0 ? "TOUS LES TESTS PASSENT" : "DES TESTS ÉCHOUENT", failures, failures > 1 ? "s" : "");
    return failures == 0 ? 0 : 1;
}
