// SPDX-License-Identifier: AGPL-3.0-or-later
#include "Session.h"

#include "NoteSegmenter.h"
#include "PitchAnalyzer.h"
#include "Scale.h"
#include "Choir.h"
#include "Harmonizer.h"
#include "MidiSynth.h"

#include <signalsmith-stretch/signalsmith-stretch.h>

#include <cmath>

namespace solfa
{

static constexpr double kMaxSeconds = 30.0 * 60.0;              // 30 minutes max
static constexpr juce::int64 kMaxFileBytes = 2LL * 1024 * 1024 * 1024; // 2 Go
static constexpr float kMaxShift = 24.0f;                        // ± 2 octaves

//==============================================================================
struct Session::Realtime
{
    double sr = 48000.0;
    int maxBlock = 512;
    signalsmith::stretch::SignalsmithStretch<float> stretch;
    std::vector<std::vector<float>> in, out;
    std::vector<float*> inPtr, outPtr;

    // Aperçu de note (état du thread audio)
    int seenRequest = 0;
    bool active = false, stopping = false;
    int64_t pos = 0, segStart = 0, segEnd = 0;
    float gain = 0.0f, shift = 0.0f;

    // Piano de référence
    struct Voice { int midi = -1; bool on = false, releasing = false; double t = 0.0, relT = 0.0; double phase[10] {}; double inc[10] {}; float amp[10] {}; float decay[10] {}; };
    std::array<Voice, 8> voices;
    juce::AbstractFifo fifo { 64 };
    std::array<int, 64> events {};
    juce::Random rng;

    void prepare (double rate, int block)
    {
        sr = rate;
        maxBlock = std::max (64, block);
        stretch.presetCheaper (2, (float) rate);
        const int need = std::max (maxBlock, stretch.inputLatency() + 64);
        in.assign (2, std::vector<float> ((size_t) need));
        out.assign (2, std::vector<float> ((size_t) need));
        inPtr = { in[0].data(), in[1].data() };
        outPtr = { out[0].data(), out[1].data() };
        active = false;
    }

    void startVoice (int midi)
    {
        Voice* v = &voices[0];
        for (auto& c : voices) if (! c.on) { v = &c; break; }
        *v = Voice{};
        v->midi = midi;
        v->on = true;
        const double f = 440.0 * std::pow (2.0, (midi - 69) / 12.0);
        const double B = 0.00035; // légère inharmonicité, comme une vraie corde de piano
        for (int k = 0; k < 10; ++k)
        {
            const double n = k + 1;
            const double fk = n * f * std::sqrt (1.0 + B * n * n);
            v->inc[k] = fk < sr * 0.45 ? 2.0 * juce::MathConstants<double>::pi * fk / sr : 0.0;
            v->amp[k] = (float) (std::pow (n, -1.15) * (k == 0 ? 1.0 : 0.85));
            v->decay[k] = (float) (0.9 + 0.45 * n + f / 900.0);
            v->phase[k] = rng.nextDouble() * 0.2;
        }
    }
};


//==============================================================================
class Session::ShiftAction : public juce::UndoableAction
{
public:
    ShiftAction (Session& s, std::vector<int> idx, std::vector<EditValues> before, std::vector<EditValues> after)
        : session (s), indices (std::move (idx)), oldV (std::move (before)), newV (std::move (after)) {}

    bool perform() override { session.applyEdits (indices, newV, false, {}); return true; }
    bool undo() override { session.applyEdits (indices, oldV, false, {}); return true; }
    int getSizeInUnits() override { return (int) indices.size() * 32 + 16; }

private:
    Session& session;
    std::vector<int> indices;
    std::vector<EditValues> oldV, newV;
};

// Remplace toute la liste de notes (découpe / recollage) — annulable
class Session::LayoutAction : public juce::UndoableAction
{
public:
    LayoutAction (Session& s, std::vector<Note> before, std::vector<Note> after)
        : session (s), oldN (std::move (before)), newN (std::move (after)) {}

    bool perform() override { session.setNotesLayout (newN); return true; }
    bool undo() override { session.setNotesLayout (oldN); return true; }
    int getSizeInUnits() override { return (int) ((oldN.size() + newN.size()) * sizeof (Note)) + 16; }

private:
    Session& session;
    std::vector<Note> oldN, newN;
};

// Verrous du chœur (notes déplacées à la main) — annulable
class Session::ChoirLockAction : public juce::UndoableAction
{
public:
    ChoirLockAction (Session& s, std::vector<ChoirLock> before, std::vector<ChoirLock> after)
        : session (s), oldL (std::move (before)), newL (std::move (after)) {}

    bool perform() override { session.setChoirLocksNow (newL); return true; }
    bool undo() override { session.setChoirLocksNow (oldL); return true; }
    int getSizeInUnits() override { return (int) ((oldL.size() + newL.size()) * sizeof (ChoirLock)) + 16; }

private:
    Session& session;
    std::vector<ChoirLock> oldL, newL;
};

// Notes MIDI retouchées à la main — annulable
class Session::MidiAction : public juce::UndoableAction
{
public:
    MidiAction (Session& s, std::vector<MidiNote> before, bool wasEdited, std::vector<MidiNote> after, bool isEdited)
        : session (s), oldN (std::move (before)), newN (std::move (after)), oldE (wasEdited), newE (isEdited) {}

    bool perform() override { session.setMidiNow (newN, newE); return true; }
    bool undo() override { session.setMidiNow (oldN, oldE); return true; }
    int getSizeInUnits() override { return (int) ((oldN.size() + newN.size()) * sizeof (MidiNote)) + 16; }

private:
    Session& session;
    std::vector<MidiNote> oldN, newN;
    bool oldE, newE;
};

//==============================================================================
Session::Session() : juce::Thread ("Solfa worker")
{
    formats.registerBasicFormats();
    startThread (juce::Thread::Priority::normal);
}

Session::~Session()
{
    captureArmed = false;
    signalThreadShouldExit();
    notify();
    stopThread (4000);
}

void Session::setProcessingSampleRate (double sr)
{
    if (sr < 8000.0 || sr > 384000.0 || std::abs (sr - sampleRate.load()) < 0.5)
        return;
    const double oldSr = sampleRate.load();
    sampleRate = sr;
    // Le fichier est rééchantillonné à la fréquence du moteur audio : on recharge.
    const auto f = getFile();
    if (f.existsAsFile())
    {
        {
            std::lock_guard<std::mutex> l (dataMutex);
            if (state.load() == State::ready) // sinon : on garde les éditions en attente
                pendingEdits.clear();
            for (auto& n : notes)
                if (n.isEdited())
                    pendingEdits.push_back ({ (double) n.start / oldSr, n.shift, n.driftFlatten, n.vibrato, n.transition });
            if (layoutEdited.load())
            {
                pendingLayout.clear();
                for (auto& n : notes) pendingLayout.push_back ({ (double) n.start / oldSr, (double) n.end / oldSr });
            }
            if (state.load() == State::ready) pendingChoirLocks = choirLocks; // en secondes : indépendant de la fréquence
            if (state.load() == State::ready && midiEdited.load()) { pendingMidi = midiNotes; pendingMidiEdited = true; }
        }
        juce::String err;
        loadFile (f, err, true);
    }
}

bool Session::loadFile (const juce::File& file, juce::String& err, bool keepContentInfo)
{
    if (! file.existsAsFile())                                  { err = "Fichier introuvable."; return false; }
    if (file.getSize() <= 0 || file.getSize() > kMaxFileBytes)  { err = "Fichier vide ou trop gros (2 Go maximum)."; return false; }
    if (! file.hasFileExtension ("wav;aif;aiff;flac;ogg;mp3"))  { err = "Format non pris en charge (WAV, AIFF, FLAC, OGG, MP3)."; return false; }

    {
        std::lock_guard<std::mutex> l (dataMutex);
        pendingFile = file;
    }
    armCapture (false);
    if (! keepContentInfo)
    {
        contentStart = 0;
        fromCapture = false;
    }
    state = State::loading;
    progress = 0.0f;
    loadRequested = true;
    notify();
    return true;
}

juce::File Session::getFile() const
{
    std::lock_guard<std::mutex> l (dataMutex);
    return currentFile;
}

std::vector<Note> Session::getNotes() const
{
    std::lock_guard<std::mutex> l (dataMutex);
    return notes;
}

std::vector<PitchFrame> Session::getFrames() const
{
    std::lock_guard<std::mutex> l (dataMutex);
    return frames;
}

juce::String Session::getStatusText() const
{
    switch (state.load())
    {
        case State::empty:     return "Aucun fichier";
        case State::loading:   return juce::String::fromUTF8 ("Chargement…");
        case State::analysing: return juce::String::fromUTF8 ("Analyse des notes… ") + juce::String (juce::roundToInt (progress.load() * 100.0f)) + " %";
        case State::ready:     return juce::String::fromUTF8 ("Analyse terminée");
        case State::error:     { std::lock_guard<std::mutex> l (dataMutex); return "Erreur : " + lastError; }
    }
    return {};
}

//==============================================================================
void Session::setShifts (const std::vector<int>& indices, const std::vector<float>& newShifts,
                         bool undoable, const juce::String& name)
{
    setEdits (indices, newShifts, {}, undoable, name);
}

void Session::setEdits (const std::vector<int>& indices, const std::vector<float>& newShifts,
                        const std::vector<float>& newFlattens, bool undoable, const juce::String& name)
{
    if (indices.size() != newShifts.size() || indices.empty())
        return;
    std::vector<EditValues> v (indices.size());
    for (size_t k = 0; k < indices.size(); ++k)
    {
        v[k].shift = newShifts[k];
        if (newFlattens.size() == indices.size()) v[k].flatten = newFlattens[k];
    }
    applyEdits (indices, v, undoable, name);
}

void Session::applyEdits (const std::vector<int>& indices, const std::vector<EditValues>& values,
                          bool undoable, const juce::String& name, bool newTransaction)
{
    if (indices.size() != values.size() || indices.empty())
        return;

    if (undoable)
    {
        std::vector<EditValues> before (indices.size());
        {
            std::lock_guard<std::mutex> l (dataMutex);
            for (size_t k = 0; k < indices.size(); ++k)
            {
                const int i = indices[k];
                if (i < 0 || i >= (int) notes.size()) continue;
                const auto& n = notes[(size_t) i];
                before[k] = { n.shift, n.driftFlatten, n.vibrato, n.transition };
            }
        }
        if (newTransaction || ! undo.canUndo())
            undo.beginNewTransaction (name);
        undo.perform (new ShiftAction (*this, indices, before, values));
        return;
    }

    {
        std::lock_guard<std::mutex> l (dataMutex);
        for (size_t k = 0; k < indices.size(); ++k)
        {
            const int i = indices[k];
            if (i < 0 || i >= (int) notes.size()) continue;
            auto& n = notes[(size_t) i];
            const auto& v = values[k];
            if (std::isfinite (v.shift))      n.shift = juce::jlimit (-kMaxShift, kMaxShift, v.shift);
            if (std::isfinite (v.flatten))    n.driftFlatten = juce::jlimit (0.0f, 1.0f, v.flatten);
            if (std::isfinite (v.vibrato))    n.vibrato = juce::jlimit (0.0f, 2.0f, v.vibrato);
            if (std::isfinite (v.transition)) n.transition = juce::jlimit (0.0f, 1.0f, v.transition);
        }
    }
    ++notesVersion;
    renderRequested = true;
    notify();
}

//==============================================================================
void Session::run()
{
    while (! threadShouldExit())
    {
        wait (100);
        if (threadShouldExit())
            break;

        if (readerRequested.exchange (false))
        {
            std::unique_ptr<juce::AudioFormatReader> r;
            juce::String name;
            uintptr_t id = 0;
            {
                std::lock_guard<std::mutex> l (dataMutex);
                r = std::move (pendingReader);
                name = pendingReaderName;
                id = pendingReaderId;
                araName = name;
            }
            {
                // L'ancien audio ne doit jamais être joué à la place du nouvel objet
                const juce::SpinLock::ScopedLockType sl (playLock);
                playOriginal.reset();
                playEdited.reset();
                playChoir.reset();
                playMidi.reset();
            }
            araSourceId = id;
            doLoadReader (std::move (r), juce::File());
        }

        if (loadRequested.exchange (false))
        {
            juce::File f;
            {
                std::lock_guard<std::mutex> l (dataMutex);
                f = pendingFile;
            }
            doLoad (f);
        }

        if (captureArmed.load())
            ensureCaptureBlocks();

        if (captureFinishRequested.exchange (false))
            finishCapture();

        if (renderRequested.exchange (false))
        {
            renderBusy = true;
            wait (60); // regroupe les petites retouches successives (glisser)
            renderRequested = false;
            doRender();
            renderBusy = false;
            if (! midiEdited.load()) midiRenderRequested = true; // le MIDI calculé suit la voix
        }

        if (midiRenderRequested.exchange (false))
            doRenderMidi();
    }
}

void Session::doLoad (const juce::File& f)
{
    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (f));
    if (reader == nullptr)
    {
        std::lock_guard<std::mutex> l (dataMutex);
        lastError = juce::String::fromUTF8 ("ce fichier audio n'a pas pu être lu.");
        state = State::error;
        return;
    }
    araSourceId = 0;
    doLoadReader (std::move (reader), f);
}

void Session::loadFromReader (std::unique_ptr<juce::AudioFormatReader> reader, const juce::String& name, uintptr_t sourceId)
{
    if (reader == nullptr) return;
    {
        std::lock_guard<std::mutex> l (dataMutex);
        // Nouvel objet du DAW : les retouches de l'ancien ne s'appliquent pas
        if (araSourceId.load() != 0 && araSourceId.load() != sourceId)
        {
            pendingEdits.clear();
            pendingLayout.clear();
            pendingChoirLocks.clear();
            pendingMidi.clear();
            pendingMidiEdited = false;
        }
        pendingReader = std::move (reader);
        pendingReaderName = name;
        pendingReaderId = sourceId;
    }
    armCapture (false);
    contentStart = 0;
    fromCapture = false;
    state = State::loading;
    progress = 0.0f;
    readerRequested = true;
    notify();
}

juce::String Session::getDisplayName() const
{
    std::lock_guard<std::mutex> l (dataMutex);
    if (araSourceId.load() != 0) return araName;
    if (fromCapture.load()) return juce::String::fromUTF8 ("Piste capturée");
    return currentFile.getFileName();
}

void Session::doLoadReader (std::unique_ptr<juce::AudioFormatReader> reader, const juce::File& f)
{
    auto fail = [this] (const juce::String& msg)
    {
        std::lock_guard<std::mutex> l (dataMutex);
        lastError = msg;
        state = State::error;
    };
    if (reader == nullptr)                              return fail (juce::String::fromUTF8 ("audio illisible."));
    if (reader->sampleRate < 8000 || reader->sampleRate > 384000) return fail (juce::String::fromUTF8 ("fréquence d'échantillonnage non prise en charge."));
    if (reader->lengthInSamples <= 0)                    return fail ("fichier audio vide.");
    if ((double) reader->lengthInSamples / reader->sampleRate > kMaxSeconds) return fail ("fichier trop long (30 minutes maximum).");

    const int chans = (int) juce::jlimit (1u, 2u, reader->numChannels);
    const auto inLen = (int) reader->lengthInSamples;
    juce::AudioBuffer<float> raw (chans, inLen);
    if (! reader->read (&raw, 0, inLen, 0, true, chans > 1))
        return fail (juce::String::fromUTF8 ("lecture de l'audio interrompue."));

    // Rééchantillonnage vers la fréquence du moteur audio
    const double outSr = sampleRate.load();
    const double ratio = reader->sampleRate / outSr;
    const int outLen = (int) std::ceil (inLen / ratio);
    auto data = std::make_shared<AudioData>();
    data->sampleRate = outSr;
    data->channels.assign ((size_t) chans, std::vector<float> ((size_t) outLen, 0.0f));
    for (int c = 0; c < chans; ++c)
    {
        if (std::abs (ratio - 1.0) < 1.0e-9)
        {
            std::copy (raw.getReadPointer (c), raw.getReadPointer (c) + inLen, data->channels[(size_t) c].begin());
        }
        else
        {
            juce::WindowedSincInterpolator interp;
            interp.process (ratio, raw.getReadPointer (c), data->channels[(size_t) c].data(), outLen, inLen, 0);
        }
    }

    // L'audio d'origine est jouable tout de suite, pendant l'analyse
    length = outLen;
    {
        const juce::SpinLock::ScopedLockType sl (playLock);
        playOriginal = data;
        playEdited = data;
        playChoir.reset();
    }

    // Analyse sur le mélange mono
    state = State::analysing;
    std::vector<float> mono ((size_t) outLen, 0.0f);
    for (int c = 0; c < chans; ++c)
        for (int i = 0; i < outLen; ++i)
            mono[(size_t) i] += data->channels[(size_t) c][(size_t) i] / (float) chans;

    AnalyzerSettings as;
    as.hopSamples = juce::roundToInt (256.0 * outSr / 48000.0);
    auto newFrames = PitchAnalyzer::analyze (mono.data(), outLen, outSr, as, [this] (float p)
    {
        progress = p;
        return ! threadShouldExit() && ! loadRequested.load() && ! readerRequested.load();
    });
    if (threadShouldExit() || loadRequested.load() || readerRequested.load())
        return;
    auto newNotes = NoteSegmenter::segment (newFrames, outSr, as.hopSamples);

    {
        std::lock_guard<std::mutex> l (dataMutex);
        // Découpage fait à la main (notes coupées / recollées) : on le reprend tel quel
        layoutEdited = false;
        if (! pendingLayout.empty())
        {
            std::vector<Note> rebuilt;
            const int64_t len = (int64_t) newFrames.size() * as.hopSamples + as.hopSamples;
            for (const auto& [s0, s1] : pendingLayout)
            {
                const auto a = (int64_t) std::llround (s0 * outSr), b = (int64_t) std::llround (s1 * outSr);
                if (a < 0 || b <= a || a > len) continue;
                auto n = noteFromFrames (newFrames, as.hopSamples, a, b, Note{});
                if (n.pitchCenter > 0.0f) rebuilt.push_back (n);
            }
            if (! rebuilt.empty()) { newNotes = std::move (rebuilt); layoutEdited = true; }
            pendingLayout.clear();
        }
        // Réapplique les éditions sauvegardées (projet DAW ou changement de fréquence)
        for (auto& e : pendingEdits)
        {
            const auto target = (int64_t) (e.t * outSr);
            for (auto& n : newNotes)
                if (std::abs (n.start - target) < (int64_t) (0.03 * outSr))
                {
                    n.shift = juce::jlimit (-kMaxShift, kMaxShift, e.shift);
                    n.driftFlatten = juce::jlimit (0.0f, 1.0f, e.flatten);
                    n.vibrato = juce::jlimit (0.0f, 2.0f, e.vibrato);
                    n.transition = juce::jlimit (0.0f, 1.0f, e.transition);
                    break;
                }
        }
        pendingEdits.clear();
        const auto ranked = rankKeys (newNotes);
        const Key k = ranked.empty() ? Key() : ranked.front();
        detectedTonic = k.tonic;
        detectedMinor = k.minor;
        detectedConfidence = ranked.empty() ? 1.0f : k.confidence;
        for (size_t a = 0; a < 2; ++a)
        {
            altTonic[a] = a + 1 < ranked.size() ? ranked[a + 1].tonic : -1;
            altMinor[a] = a + 1 < ranked.size() && ranked[a + 1].minor;
        }
        if (keyAuto.load()) { keyTonic = k.tonic; keyMinor = k.minor; }
        // Zone chantée (+1 s de marge) : sans sélection, la lecture de Solfa reste dedans
        // au lieu de traverser le silence d'une piste capturée ou d'un long objet
        if (! newNotes.empty())
        {
            const int64_t pad = (int64_t) sampleRate.load();
            voiceStart = std::max<int64_t> (0, newNotes.front().start - pad);
            voiceEnd = newNotes.back().end + pad;
        }
        else
        {
            voiceStart = 0;
            voiceEnd = -1;
        }
        frames = std::move (newFrames);
        notes = std::move (newNotes);
        // Verrous du chœur : ceux du projet rechargé, sinon aucun (nouvelle prise)
        choirLocks = std::move (pendingChoirLocks);
        pendingChoirLocks.clear();
        ++choirLocksVersion;
        // Notes MIDI retouchées : celles du projet rechargé, sinon calculées depuis la voix
        midiNotes = std::move (pendingMidi);
        pendingMidi.clear();
        midiEdited = pendingMidiEdited.load() && ! midiNotes.empty();
        pendingMidiEdited = false;
        ++midiVersion;
        ++analysisId;
        hop = as.hopSamples;
        currentFile = f;
        original = data;
    }
    length = outLen;
    undo.clearUndoHistory();

    {
        const juce::SpinLock::ScopedLockType sl (playLock);
        playOriginal = data;
        playEdited = data;
    }
    playhead = voiceStart.load();
    ++notesVersion;
    progress = 1.0f;
    state = State::ready;
    doRender();
}

void Session::doRender()
{
    std::shared_ptr<AudioData> src;
    std::vector<Note> snapshot;
    std::vector<PitchFrame> frameSnap;
    {
        std::lock_guard<std::mutex> l (dataMutex);
        src = original;
        snapshot = notes;
        frameSnap = frames;
    }
    if (src == nullptr)
        return;

    auto out = std::make_shared<AudioData>();
    Renderer::renderAll (*src, snapshot, *out, &frameSnap);

    std::shared_ptr<const AudioData> old;
    {
        const juce::SpinLock::ScopedLockType sl (playLock);
        old = std::move (playEdited);
        playEdited = std::move (out);
    }
    old.reset(); // libéré ici, hors du verrou et hors du thread audio

    // ---- Chœur ----------------------------------------------------------------
    const int mask = choirMask.load();
    std::shared_ptr<AudioData> choir;
    std::array<int, 4> newBits { 0, 0, 0, 0 };
    if (mask != 0 && ! snapshot.empty())
    {
        choirBusy = true;
        std::vector<ChoirVoice> voices;
        std::array<int, 4> bits { 0, 0, 0, 0 };
        Key key; key.tonic = keyTonic.load(); key.minor = keyMinor.load();
        const int style = choirStyle.load();
        // Lignes composées sur toute la phrase (ou transposition note à note en style classique)
        std::vector<std::vector<int>> locks;
        {
            std::lock_guard<std::mutex> l (dataMutex);
            locks = locksPerNote (choirLocks, snapshot, src->sampleRate);
        }
        auto lines = computeChoirLines (snapshot, src->sampleRate, key, mask, style, locks);
        auto add = [&] (int bit, int deg, float formant, float delay)
        {
            ChoirVoice v; v.degrees = deg; v.formantSemis = formant; v.delayMs = delay; v.gain = 1.0f;
            if (voices.size() < lines.size()) v.targets = lines[voices.size()];
            bits[voices.size()] = bit;
            voices.push_back (v);
        };
        if (mask & choirThirdUp)   add (0,  2,  0.8f, 16.0f);
        if (mask & choirFifthUp)   add (1,  4, -0.6f, 24.0f);
        if (mask & choirThirdDown) add (2, -2, -1.0f, 20.0f);
        if (mask & choirOctaveUp)  add (3,  7,  1.5f, 12.0f);
        newBits = bits;
        {
            std::lock_guard<std::mutex> l (dataMutex);
            lastChoirLines = { lines, mask, snapshot.size(), style };
        }
        ++choirLinesVersion;
        choir = std::make_shared<AudioData>();
        renderChoir (*src, snapshot, frameSnap, key, voices, *choir,
                     [this] { return renderRequested.load() || threadShouldExit(); });
        choirBusy = false;
        if (renderRequested.load()) return; // une nouvelle retouche arrive : on recommencera
    }
    {
        const juce::SpinLock::ScopedLockType sl (playLock);
        old = std::move (playChoir);
        playChoir = std::move (choir);
        choirChanBit = newBits;
    }
}

void Session::setChoirStyle (int style)
{
    choirStyle = juce::jlimit (0, 2, style);
    requestRender();
}

Session::ChoirLines Session::getChoirLines() const
{
    std::lock_guard<std::mutex> l (dataMutex);
    return lastChoirLines;
}

std::vector<std::vector<int>> Session::computeChoirLines (const std::vector<Note>& notes, double sampleRate,
                                                          const Key& key, int mask, int style,
                                                          const std::vector<std::vector<int>>& locks)
{
    std::vector<LeadNote> lead;
    lead.reserve (notes.size());
    const double sr = sampleRate > 0.0 ? sampleRate : 48000.0;
    for (const auto& n : notes)
        lead.push_back ({ (int) std::lround (n.editedPitch()), (double) n.start / sr, (double) n.end / sr, n.level });
    return harmonizeChoir (lead, key, mask & 15, (HarmonyStyle) juce::jlimit (0, 2, style), locks);
}

std::vector<std::vector<int>> Session::locksPerNote (const std::vector<ChoirLock>& locks, const std::vector<Note>& notes,
                                                     double sampleRate)
{
    std::vector<std::vector<int>> out (4, std::vector<int> (notes.size(), -1));
    if (notes.empty() || locks.empty()) return out;
    const double sr = sampleRate > 0.0 ? sampleRate : 48000.0;
    for (const auto& k : locks)
    {
        if (k.voice < 0 || k.voice > 3 || k.pitch < 0 || k.pitch > 127 || ! std::isfinite (k.at)) continue;
        const auto t = (int64_t) std::llround (k.at * sr);
        // note qui contient cet instant (les notes sont triées dans le temps)
        auto it = std::upper_bound (notes.begin(), notes.end(), t, [] (int64_t v, const Note& n) { return v < n.start; });
        if (it == notes.begin()) continue;
        --it;
        if (t >= it->end) continue; // la note a disparu (coupe, nouvelle analyse) : verrou en sommeil
        out[(size_t) k.voice][(size_t) (it - notes.begin())] = k.pitch;
    }
    return out;
}

std::vector<Session::ChoirLock> Session::getChoirLocks() const
{
    std::lock_guard<std::mutex> l (dataMutex);
    return choirLocks;
}

void Session::setChoirLocksNow (std::vector<ChoirLock> locks)
{
    {
        std::lock_guard<std::mutex> l (dataMutex);
        choirLocks = std::move (locks);
    }
    ++choirLocksVersion;
    requestRender();
}

bool Session::setChoirLock (int voice, int noteIndex, int pitch)
{
    return setChoirLocks ({ { voice, noteIndex, pitch } }) > 0;
}

int Session::setChoirLocks (const std::vector<ChoirEdit>& edits)
{
    if (edits.empty() || edits.size() > kMaxChoirLocks) return 0;
    std::vector<ChoirLock> before, after;
    int changed = 0;
    bool anyLock = false;
    {
        std::lock_guard<std::mutex> l (dataMutex);
        const double sr = sampleRate.load();
        before = choirLocks;
        after = choirLocks;
        for (const auto& e : edits)
        {
            if (e.voice < 0 || e.voice > 3 || e.note < 0 || e.note >= (int) notes.size()) continue;
            const auto& n = notes[(size_t) e.note];
            // un seul verrou par note et par voix : on retire ceux qui tombent dans cette note
            after.erase (std::remove_if (after.begin(), after.end(), [&] (const ChoirLock& k)
                         {
                             const auto t = (int64_t) std::llround (k.at * sr);
                             return k.voice == e.voice && t >= n.start && t < n.end;
                         }), after.end());
            if (e.pitch >= 0)
            {
                // la voix reste à deux octaves au plus de la mélodie, dans une tessiture humaine
                const int lead = (int) std::lround (n.editedPitch());
                const int p = juce::jlimit (std::max (24, lead - 24), std::min (108, lead + 24), e.pitch);
                if (after.size() >= kMaxChoirLocks) break;
                after.push_back ({ e.voice, (double) (n.start + n.end) * 0.5 / sr, p });
                anyLock = true;
            }
            ++changed;
        }
        if (after.size() == before.size())
        {
            bool same = true;
            for (size_t i = 0; i < after.size() && same; ++i)
                same = after[i].voice == before[i].voice && after[i].pitch == before[i].pitch && after[i].at == before[i].at;
            if (same) return 0;
        }
    }
    if (changed == 0) return 0;
    const bool many = edits.size() > 1;
    undo.beginNewTransaction (anyLock ? juce::String::fromUTF8 (many ? "Déplacer des notes du chœur" : "Déplacer une note du chœur")
                                      : juce::String::fromUTF8 (many ? "Libérer des notes du chœur" : "Libérer une note du chœur"));
    undo.perform (new ChoirLockAction (*this, std::move (before), std::move (after)));
    return changed;
}

std::vector<Session::MidiNote> Session::midiFromNotes (const std::vector<Note>& notes, double sampleRate, bool edited)
{
    std::vector<MidiNote> out;
    const double sr = sampleRate > 0.0 ? sampleRate : 48000.0;
    out.reserve (notes.size());
    for (const auto& n : notes)
    {
        MidiNote m;
        m.start = (double) n.start / sr;
        m.end = (double) n.end / sr;
        m.pitch = juce::jlimit (0, 127, (int) std::lround (edited ? n.editedPitch() : n.pitchCenter));
        m.velocity = juce::jlimit (30, 120, juce::roundToInt (40.0f + 80.0f * std::sqrt (std::min (1.0f, std::max (0.0f, n.level) * 4.0f))));
        out.push_back (m);
    }
    return out;
}

bool Session::sanitizeMidi (std::vector<MidiNote>& v)
{
    if (v.size() > kMaxMidiNotes) return false;
    for (auto& m : v)
    {
        if (! std::isfinite (m.start) || ! std::isfinite (m.end)) return false;
        m.start = juce::jlimit (0.0, kMaxSeconds, m.start);
        m.end = juce::jlimit (0.0, kMaxSeconds, m.end);
        if (m.end - m.start < 0.01) return false;
        if (m.pitch < 0 || m.pitch > 127) return false;
        m.velocity = juce::jlimit (1, 127, m.velocity);
    }
    std::stable_sort (v.begin(), v.end(), [] (const MidiNote& a, const MidiNote& b) { return a.start < b.start; });
    return true;
}

std::vector<Session::MidiNote> Session::getMidiNotes() const
{
    std::lock_guard<std::mutex> l (dataMutex);
    if (midiEdited.load()) return midiNotes;
    return midiFromNotes (notes, sampleRate.load(), listenEdited.load());
}

void Session::setMidiNow (std::vector<MidiNote> v, bool edited)
{
    {
        std::lock_guard<std::mutex> l (dataMutex);
        midiNotes = std::move (v);
        midiEdited = edited;
    }
    ++midiVersion;
    midiSynthReady = false;
    midiRenderRequested = true;
    notify();
}

bool Session::setMidiNotes (std::vector<MidiNote> v, const juce::String& actionName)
{
    if (! sanitizeMidi (v)) return false;
    const bool wasEdited = midiEdited.load();
    std::vector<MidiNote> oldList;
    {
        std::lock_guard<std::mutex> l (dataMutex);
        oldList = midiNotes;
    }
    undo.beginNewTransaction (actionName);
    undo.perform (new MidiAction (*this, wasEdited ? std::move (oldList) : std::vector<MidiNote>(), wasEdited, std::move (v), true));
    return true;
}

void Session::resetMidiNotes()
{
    if (! midiEdited.load()) return;
    std::vector<MidiNote> oldList;
    {
        std::lock_guard<std::mutex> l (dataMutex);
        oldList = midiNotes;
    }
    undo.beginNewTransaction (juce::String::fromUTF8 ("Recalculer le MIDI depuis la voix"));
    undo.perform (new MidiAction (*this, std::move (oldList), true, {}, false));
}

void Session::setMidiInstrument (int instrument)
{
    instrument = juce::jlimit (0, kNumInstruments - 1, instrument);
    if (instrument == midiInstrument.load()) return;
    midiInstrument = instrument;
    midiSynthReady = false;
    midiRenderRequested = true;
    notify();
}

void Session::setMidiShort (bool shortNotes)
{
    if (shortNotes == midiShort.load()) return;
    midiShort = shortNotes;
    midiSynthReady = false;
    midiRenderRequested = true;
    notify();
}

void Session::setMidiSynthOn (bool on)
{
    midiSynthOn = on;
    if (on) { midiRenderRequested = true; notify(); }
}

void Session::doRenderMidi()
{
    if (! midiSynthOn.load()) return; // rendu seulement quand on veut l'entendre
    std::shared_ptr<const AudioData> ref;
    {
        const juce::SpinLock::ScopedLockType sl (playLock);
        ref = playOriginal;
    }
    if (ref == nullptr || ref->length() == 0) return;
    const auto midi = getMidiNotes();
    std::vector<SynthNote> sn;
    sn.reserve (midi.size());
    for (const auto& m : midi) sn.push_back ({ m.start, m.end, m.pitch, m.velocity });
    auto out = std::make_shared<AudioData>();
    out->sampleRate = ref->sampleRate;
    out->channels.resize (1);
    renderMidiPreview (sn, ref->sampleRate, ref->length(), (Instrument) midiInstrument.load(), midiShort.load(),
                       out->channels[0],
                       +[] (void* ctx) { auto* self = static_cast<Session*> (ctx); return self->threadShouldExit() || self->midiRenderRequested.load(); },
                       this);
    if (midiRenderRequested.load() || threadShouldExit()) return; // une nouvelle retouche arrive : on recommencera
    std::shared_ptr<const AudioData> old;
    {
        const juce::SpinLock::ScopedLockType sl (playLock);
        old = std::move (playMidi);
        playMidi = std::move (out);
    }
    midiSynthReady = true;
}

int Session::clearChoirLocks (int voice)
{
    std::vector<ChoirLock> before, after;
    {
        std::lock_guard<std::mutex> l (dataMutex);
        before = choirLocks;
        for (const auto& k : choirLocks)
            if (voice >= 0 && k.voice != voice) after.push_back (k);
    }
    const int removed = (int) (before.size() - after.size());
    if (removed == 0) return 0;
    undo.beginNewTransaction (juce::String::fromUTF8 ("Libérer les notes du chœur"));
    undo.perform (new ChoirLockAction (*this, std::move (before), std::move (after)));
    return removed;
}

void Session::setChoirMask (int mask)
{
    choirMask = juce::jlimit (0, 15, mask);
    requestRender();
}

//==============================================================================
//==============================================================================
// Écoute directe
//==============================================================================
void Session::prepareRealtime (double sr, int maxBlock)
{
    auto r = std::make_unique<Realtime>();
    r->prepare (sr, maxBlock);
    rt = std::move (r); // appelé quand l'audio est arrêté (prepareToPlay)
}

void Session::startNotePreview (int noteIndex, float shift)
{
    std::lock_guard<std::mutex> l (dataMutex);
    if (noteIndex < 0 || noteIndex >= (int) notes.size())
        return;
    previewSegStart = notes[(size_t) noteIndex].start;
    previewSegEnd = notes[(size_t) noteIndex].end;
    previewShift = shift;
    previewStop = false;
    ++previewRequest;
}

void Session::pianoNoteOn (int midi) noexcept
{
    if (rt == nullptr) return;
    int s1, n1, s2, n2;
    rt->fifo.prepareToWrite (1, s1, n1, s2, n2);
    if (n1 > 0) { rt->events[(size_t) s1] = midi; rt->fifo.finishedWrite (1); }
}

void Session::pianoNoteOff (int midi) noexcept
{
    pianoNoteOn (-midi - 1);
}

void Session::renderExtras (juce::AudioBuffer<float>& buffer, int numSamples) noexcept
{
    auto* r = rt.get();
    if (r == nullptr || numSamples <= 0)
        return;
    const int outCh = buffer.getNumChannels();
    const double sr = r->sr;

    // ---- Piano -------------------------------------------------------------
    int s1, n1, s2, n2;
    const int ready = r->fifo.getNumReady();
    r->fifo.prepareToRead (ready, s1, n1, s2, n2);
    auto handle = [r] (int e)
    {
        if (e >= 0) r->startVoice (e);
        else for (auto& v : r->voices) if (v.on && v.midi == -e - 1 && ! v.releasing) v.releasing = true;
    };
    for (int i = 0; i < n1; ++i) handle (r->events[(size_t) (s1 + i)]);
    for (int i = 0; i < n2; ++i) handle (r->events[(size_t) (s2 + i)]);
    r->fifo.finishedRead (n1 + n2);

    for (auto& v : r->voices)
    {
        if (! v.on) continue;
        for (int i = 0; i < numSamples; ++i)
        {
            const double att = std::min (1.0, v.t / 0.004);
            double s = 0.0;
            for (int k = 0; k < 10; ++k)
            {
                if (v.inc[k] <= 0.0) continue;
                s += v.amp[k] * std::exp (-v.t * v.decay[k]) * std::sin (v.phase[k]);
                v.phase[k] += v.inc[k];
            }
            // petit choc du marteau
            if (v.t < 0.006) s += (r->rng.nextFloat() * 2.0f - 1.0f) * 0.15 * (1.0 - v.t / 0.006);
            double g = att * 0.16;
            if (v.releasing) { g *= std::exp (-v.relT / 0.09); v.relT += 1.0 / sr; }
            const float out = (float) (s * g);
            for (int c = 0; c < outCh; ++c) buffer.addSample (c, i, out);
            v.t += 1.0 / sr;
        }
        if (v.t > 6.0 || (v.releasing && v.relT > 0.6)) v.on = false;
    }

    // ---- Aperçu d'une note (avec transposition en temps réel) ---------------
    const int req = previewRequest.load();
    if (req != r->seenRequest)
    {
        r->seenRequest = req;
        r->segStart = previewSegStart.load();
        r->segEnd = previewSegEnd.load();
        r->pos = r->segStart;
        r->shift = previewShift.load();
        r->gain = 0.0f;
        r->stopping = false;
        r->active = r->segEnd > r->segStart + 64;
        r->stretch.reset();
    }
    if (! r->active)
        return;
    if (previewStop.exchange (false))
        r->stopping = true;

    const juce::SpinLock::ScopedTryLockType sl (playLock);
    if (! sl.isLocked() || playOriginal == nullptr || numSamples > (int) r->in[0].size())
        return;
    const AudioData& d = *playOriginal;
    const int64_t len = d.length();
    if (r->segEnd > len) { r->active = false; return; }

    for (int i = 0; i < numSamples; ++i)
    {
        for (int c = 0; c < 2; ++c)
            r->in[(size_t) c][(size_t) i] = d.channels[(size_t) std::min (c, d.numChannels() - 1)][(size_t) r->pos];
        if (++r->pos >= r->segEnd) r->pos = r->segStart; // la note tourne en boucle tant qu'on la tient
    }
    const float targetShift = listenEdited.load() ? previewShift.load() : 0.0f;
    r->shift += (targetShift - r->shift) * 0.5f;
    r->stretch.setTransposeSemitones (r->shift);
    r->stretch.process (r->inPtr.data(), numSamples, r->outPtr.data(), numSamples);

    const float step = 1.0f / (float) (0.03 * sr);
    for (int i = 0; i < numSamples; ++i)
    {
        r->gain = r->stopping ? std::max (0.0f, r->gain - step) : std::min (1.0f, r->gain + step);
        for (int c = 0; c < outCh; ++c)
            buffer.addSample (c, i, r->out[(size_t) std::min (c, 1)][(size_t) i] * r->gain);
    }
    if (r->stopping && r->gain <= 0.0f)
        r->active = false;
}

//==============================================================================
bool Session::renderPlayback (juce::AudioBuffer<float>& buffer, int numSamples)
{
    const juce::SpinLock::ScopedTryLockType sl (playLock);
    if (! sl.isLocked())
        return false;

    const AudioData* d = listenEdited.load() ? playEdited.get() : playOriginal.get();
    if (d == nullptr || d->length() == 0)
        return false;

    buffer.clear();
    if (! playing.load())
        return true;

    const int64_t len = d->length();
    int64_t pos = playhead.load();
    const bool ranged = hasRange();
    const bool voiced = voiceEnd.load() > voiceStart.load();
    const int64_t loopStart = ranged ? rangeStart.load() : (voiced ? std::min (len, voiceStart.load()) : 0);
    const int64_t loopEnd = ranged ? std::min (len, rangeEnd.load()) : (voiced ? std::min (len, voiceEnd.load()) : len);
    if (pos < loopStart || pos >= loopEnd)
        pos = loopStart; // la lecture reste dans la zone sélectionnée (ou dans la zone chantée)
    const AudioData* choir = playChoir.get();
    const bool choirOn = choir != nullptr && choirListen.load() && listenEdited.load();
    float cgl[4] {}, cgr[4] {};
    if (choirOn)
        for (int k = 0; k < std::min (4, choir->numChannels()); ++k)
        {
            const int b = choirChanBit[(size_t) k];
            const float g = choirLevel.load() * voiceGain[(size_t) b].load(), p = voicePan[(size_t) b].load();
            cgl[k] = g * std::sqrt (0.5f * (1.0f - p));
            cgr[k] = g * std::sqrt (0.5f * (1.0f + p));
        }
    // Écoute du MIDI : le synthé, avec ou sans la voix
    const AudioData* midiAudio = playMidi.get();
    const bool midiOn = midiSynthOn.load() && midiAudio != nullptr && midiAudio->numChannels() > 0;
    const float voiceGainNow = midiOn && ! midiWithVoice.load() ? 0.0f : 1.0f;
    const float midiGain = juce::jlimit (0.0f, 1.5f, midiLevel.load());
    const int outCh = buffer.getNumChannels();
    for (int i = 0; i < numSamples; ++i)
    {
        if (pos >= loopEnd)
        {
            if (loop.load() || ranged) pos = loopStart;
            else { playing = false; break; }
        }
        for (int c = 0; c < outCh; ++c)
        {
            const auto& ch = d->channels[(size_t) std::min (c, d->numChannels() - 1)];
            float v = ch[(size_t) pos] * voiceGainNow;
            if (midiOn && pos < midiAudio->length())
                v += midiAudio->channels[0][(size_t) pos] * midiGain;
            if (choirOn && voiceGainNow > 0.0f && pos < choir->length()) // « MIDI seul » : ni voix ni chœur
                for (int k = 0; k < choir->numChannels(); ++k)
                    v += choir->channels[(size_t) k][(size_t) pos] * (c == 0 ? cgl[k] : cgr[k]);
            buffer.setSample (c, i, v);
        }
        ++pos;
    }
    if (playing.load()) notePlayhead (pos, numSamples);
    else { playhead = pos; playheadStamp = 0.0; } // fin de lecture : le curseur s'arrête net
    return true;
}

//==============================================================================
// Capture depuis le DAW
//==============================================================================
void Session::armCapture (bool shouldArm)
{
    if (shouldArm == captureArmed.load())
        return;
    if (shouldArm)
    {
        capBlockLen = juce::roundToInt (sampleRate.load() * 5.0);
        capMin = -1;
        capMax = -1;
        captureActive = false;
        captureArmed = true;
    }
    else
    {
        captureArmed = false;
        captureActive = false;
    }
    notify();
}

double Session::getCapturedSeconds() const noexcept
{
    const auto a = capMin.load(), b = capMax.load();
    return (a < 0 || b <= a) ? 0.0 : (double) (b - a) / sampleRate.load();
}

void Session::ensureCaptureBlocks()
{
    // Prépare la mémoire autour du curseur du DAW et de la fin de la capture (≈ 35 s d'avance)
    auto prepare = [this] (int64_t pos)
    {
        const int b0 = (int) juce::jlimit<int64_t> (0, kMaxCaptureBlocks - 1, pos / capBlockLen);
        for (int b = std::max (0, b0 - 1); b <= std::min (kMaxCaptureBlocks - 1, b0 + 7); ++b)
        {
            if (capBlocks[(size_t) b].load (std::memory_order_acquire) != nullptr)
                continue;
            if ((int) capStorage.size() < kMaxCaptureBlocks)
                capStorage.resize ((size_t) kMaxCaptureBlocks);
            capStorage[(size_t) b].reset (new float[(size_t) capBlockLen * 2]());
            capBlocks[(size_t) b].store (capStorage[(size_t) b].get(), std::memory_order_release);
        }
    };
    prepare (std::max<int64_t> (0, hostPosHint.load()));
    if (capMax.load() >= 0)
        prepare (capMax.load());
}

void Session::captureInput (const juce::AudioBuffer<float>& in, int numSamples, int64_t hostPos) noexcept
{
    if (! captureArmed.load() || hostPos < 0 || numSamples <= 0 || in.getNumChannels() == 0)
        return;
    ++audioInCapture;
    captureActive = true;
    lastCaptureEmpty = false;
    const int len = capBlockLen;
    const int chans = in.getNumChannels();
    for (int i = 0; i < numSamples; ++i)
    {
        const int64_t idx = hostPos + i;
        const auto b = idx / len;
        if (b >= kMaxCaptureBlocks) break;
        float* block = capBlocks[(size_t) b].load (std::memory_order_acquire);
        if (block == nullptr) continue; // mémoire pas encore prête : échantillon perdu (rare)
        const auto off = (size_t) (idx - b * len);
        block[off] = in.getSample (0, i);
        block[(size_t) len + off] = in.getSample (std::min (1, chans - 1), i);
    }
    const int64_t end = hostPos + numSamples;
    if (capMin.load() < 0 || hostPos < capMin.load()) capMin = hostPos;
    if (end > capMax.load()) capMax = end;
    --audioInCapture;
}

void Session::freeCaptureBlocks()
{
    for (auto& b : capBlocks)
        b.store (nullptr, std::memory_order_release);
    while (audioInCapture.load() > 0)
        juce::Thread::sleep (1);
    capStorage.clear();
}

void Session::finishCapture()
{
    const int64_t a = capMin.load(), b = capMax.load();
    captureArmed = false;
    captureActive = false;
    juce::Thread::sleep (20); // laisse le bloc audio en cours se terminer

    const double sr = sampleRate.load();
    if (a < 0 || b - a < (int64_t) (0.3 * sr))
    {
        freeCaptureBlocks();
        captureArmed = true; // trop court : on reste prêt à capturer
        capMin = -1; capMax = -1;
        return;
    }
    if ((double) b / sr > kMaxSeconds)
    {
        freeCaptureBlocks();
        std::lock_guard<std::mutex> l (dataMutex);
        lastError = juce::String::fromUTF8 ("capture trop longue (30 minutes maximum depuis le début du projet).");
        state = State::error;
        return;
    }

    state = State::loading;
    progress = 0.0f;

    // Assemble l'audio capturé (silence avant le début de la capture)
    juce::AudioBuffer<float> buf (2, (int) b);
    buf.clear();
    const int len = capBlockLen;
    for (int64_t blk = a / len; blk <= (b - 1) / len && blk < kMaxCaptureBlocks; ++blk)
    {
        const float* block = capBlocks[(size_t) blk].load (std::memory_order_acquire);
        if (block == nullptr) continue;
        const int64_t s0 = std::max (a, blk * len), s1 = std::min (b, (blk + 1) * len);
        for (int c = 0; c < 2; ++c)
            buf.copyFrom (c, (int) s0, block + (size_t) c * (size_t) len + (size_t) (s0 - blk * len), (int) (s1 - s0));
    }
    freeCaptureBlocks();

    // Sauvegarde dans Documents/Solfa Studio/Captures (rechargée avec le projet)
    auto dir = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
                   .getChildFile ("Solfa Studio").getChildFile ("Captures");
    dir.createDirectory();
    auto file = dir.getNonexistentChildFile ("Capture " + juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H-%M-%S"), ".flac");
    bool written = false;
    {
        juce::FlacAudioFormat flac;
        if (auto out = file.createOutputStream())
        {
            auto* raw = out.release();
            if (std::unique_ptr<juce::AudioFormatWriter> w { flac.createWriterFor (raw, sr, 2, 24, {}, 0) })
                written = w->writeFromAudioSampleBuffer (buf, 0, buf.getNumSamples());
            else
                delete raw;
        }
    }
    if (! written)
    {
        std::lock_guard<std::mutex> l (dataMutex);
        lastError = juce::String::fromUTF8 ("impossible d'enregistrer la capture dans Documents/Solfa Studio.");
        state = State::error;
        return;
    }

    contentStart = a;
    fromCapture = true;
    doLoad (file);

    // Capture sans aucune note (silence, passage instrumental…) : on se remet en attente
    if (state.load() == State::ready && getNotes().empty())
    {
        lastCaptureEmpty = true;
        armCapture (true);
    }
}

void Session::renderHostPlayback (juce::AudioBuffer<float>& buffer, int numSamples, int64_t hostPos) noexcept
{
    notePlayhead (hostPos + numSamples, numSamples);
    const juce::SpinLock::ScopedTryLockType sl (playLock);
    if (! sl.isLocked())
        return;
    const AudioData* d = listenEdited.load() ? playEdited.get() : playOriginal.get();
    if (d == nullptr) return;
    const int64_t len = d->length(), start = contentStart.load();
    const int outCh = buffer.getNumChannels();
    const AudioData* choir = playChoir.get();
    const bool choirOn = choir != nullptr && choirListen.load() && listenEdited.load();
    float cgl[4] {}, cgr[4] {};
    if (choirOn)
        for (int k = 0; k < std::min (4, choir->numChannels()); ++k)
        {
            const int b = choirChanBit[(size_t) k];
            const float g = choirLevel.load() * voiceGain[(size_t) b].load(), p = voicePan[(size_t) b].load();
            cgl[k] = g * std::sqrt (0.5f * (1.0f - p));
            cgr[k] = g * std::sqrt (0.5f * (1.0f + p));
        }
    for (int i = 0; i < numSamples; ++i)
    {
        const int64_t p = hostPos + i;
        if (p < start || p >= len) continue; // hors du passage capturé : la piste passe telle quelle
        for (int c = 0; c < outCh; ++c)
        {
            float v = d->channels[(size_t) std::min (c, d->numChannels() - 1)][(size_t) p];
            if (choirOn && p < choir->length())
                for (int k = 0; k < choir->numChannels(); ++k)
                    v += choir->channels[(size_t) k][(size_t) p] * (c == 0 ? cgl[k] : cgr[k]);
            buffer.setSample (c, i, v);
        }
    }
}

bool Session::renderSourceRange (juce::AudioBuffer<float>& buffer, int startInBuffer, int numSamples, int64_t sourceStart) noexcept
{
    const juce::SpinLock::ScopedTryLockType sl (playLock);
    if (! sl.isLocked())
        return false;
    const AudioData* d = listenEdited.load() ? playEdited.get() : playOriginal.get();
    if (d == nullptr) return false;
    const AudioData* choir = playChoir.get();
    const bool choirOn = choir != nullptr && choirListen.load() && listenEdited.load();
    float cgl[4] {}, cgr[4] {};
    if (choirOn)
        for (int k = 0; k < std::min (4, choir->numChannels()); ++k)
        {
            const int b = choirChanBit[(size_t) k];
            const float g = choirLevel.load() * voiceGain[(size_t) b].load(), p = voicePan[(size_t) b].load();
            cgl[k] = g * std::sqrt (0.5f * (1.0f - p));
            cgr[k] = g * std::sqrt (0.5f * (1.0f + p));
        }
    const int64_t len = d->length();
    const int outCh = buffer.getNumChannels();
    for (int i = 0; i < numSamples; ++i)
    {
        const int64_t p = sourceStart + i;
        for (int c = 0; c < outCh; ++c)
        {
            float v = 0.0f;
            if (p >= 0 && p < len)
            {
                v = d->channels[(size_t) std::min (c, d->numChannels() - 1)][(size_t) p];
                if (choirOn && p < choir->length())
                    for (int k = 0; k < choir->numChannels(); ++k)
                        v += choir->channels[(size_t) k][(size_t) p] * (c == 0 ? cgl[k] : cgr[k]);
            }
            buffer.setSample (c, startInBuffer + i, v);
        }
    }
    notePlayhead (sourceStart + numSamples, numSamples);
    return true;
}

//==============================================================================
Note Session::noteFromFrames (const std::vector<PitchFrame>& frames, int hopSamples, int64_t start, int64_t end, const Note& editsFrom)
{
    Note n = editsFrom; // retouches (décalage, dérive, vibrato, transition) conservées
    n.start = start;
    n.end = end;
    int f0 = -1, f1 = -1;
    for (int t = 0; t < (int) frames.size(); ++t)
    {
        const int64_t c = frames[(size_t) t].sample;
        if (c + hopSamples / 2 <= start || c - hopSamples / 2 >= end) continue;
        if (f0 < 0) f0 = t;
        f1 = t;
    }
    if (f0 < 0) { n.firstFrame = n.lastFrame = 0; n.pitchCenter = 0.0f; return n; }
    n.firstFrame = f0;
    n.lastFrame = f1;
    n.pitchCenter = NoteSegmenter::robustCenter (frames, f0, f1);
    double lv = 0.0;
    for (int t = f0; t <= f1; ++t) lv += frames[(size_t) t].rms;
    n.level = (float) (lv / (f1 - f0 + 1));
    return n;
}

void Session::setNotesLayout (std::vector<Note> newNotes)
{
    {
        std::lock_guard<std::mutex> l (dataMutex);
        notes = std::move (newNotes);
    }
    layoutEdited = true;
    ++notesVersion;
    renderRequested = true;
    notify();
}

bool Session::splitNote (int index, int64_t at, juce::String& why)
{
    if (state.load() != State::ready) { why = juce::String::fromUTF8 ("Analyse en cours."); return false; }
    std::vector<Note> before;
    std::vector<PitchFrame> fr;
    {
        std::lock_guard<std::mutex> l (dataMutex);
        before = notes;
        fr = frames;
    }
    if (index < 0 || index >= (int) before.size()) { why = "Note introuvable."; return false; }
    const auto& n = before[(size_t) index];
    const double sr = sampleRate.load();
    const auto minLen = (int64_t) (0.04 * sr); // 40 ms : en dessous, la note n'a plus de sens
    if (at - n.start < minLen || n.end - at < minLen)
    {
        why = juce::String::fromUTF8 ("Trop près du bord de la note pour couper (40 ms minimum de chaque côté).");
        return false;
    }
    auto a = noteFromFrames (fr, hop, n.start, at, n);
    auto b = noteFromFrames (fr, hop, at, n.end, n);
    if (a.pitchCenter <= 0.0f || b.pitchCenter <= 0.0f)
    {
        why = juce::String::fromUTF8 ("Pas de hauteur chantée d'un côté de la coupe.");
        return false;
    }
    // La partie B garde exactement la même hauteur corrigée qu'avant la coupe :
    // même décalage, donc rien ne bouge à l'écoute.
    auto after = before;
    after[(size_t) index] = a;
    after.insert (after.begin() + index + 1, b);
    undo.beginNewTransaction (juce::String::fromUTF8 ("Couper la note"));
    undo.perform (new LayoutAction (*this, std::move (before), std::move (after)));
    return true;
}

bool Session::mergeWithNext (int index, juce::String& why)
{
    if (state.load() != State::ready) { why = juce::String::fromUTF8 ("Analyse en cours."); return false; }
    std::vector<Note> before;
    std::vector<PitchFrame> fr;
    {
        std::lock_guard<std::mutex> l (dataMutex);
        before = notes;
        fr = frames;
    }
    if (index < 0 || index + 1 >= (int) before.size()) { why = juce::String::fromUTF8 ("Pas de note suivante à recoller."); return false; }
    const auto& a = before[(size_t) index];
    const auto& b = before[(size_t) index + 1];
    if ((double) (b.start - a.end) / sampleRate.load() > 0.12)
    {
        why = juce::String::fromUTF8 ("Les deux notes sont séparées par un silence : rien à recoller.");
        return false;
    }
    // La note recollée prend les retouches de la plus longue des deux
    const Note& ref = (a.end - a.start) >= (b.end - b.start) ? a : b;
    auto m = noteFromFrames (fr, hop, a.start, b.end, ref);
    if (m.pitchCenter <= 0.0f) { why = juce::String::fromUTF8 ("Impossible de recoller ces notes."); return false; }
    // la hauteur corrigée de la plus longue est gardée
    m.shift = juce::jlimit (-kMaxShift, kMaxShift, ref.editedPitch() - m.pitchCenter);
    if (! ref.isEdited()) m.shift = 0.0f;
    auto after = before;
    after[(size_t) index] = m;
    after.erase (after.begin() + index + 1);
    undo.beginNewTransaction (juce::String::fromUTF8 ("Recoller les notes"));
    undo.perform (new LayoutAction (*this, std::move (before), std::move (after)));
    return true;
}

//==============================================================================
bool Session::exportTo (const juce::File& dest, const juce::String& format, juce::String& err, bool selectionOnly)
{
    std::shared_ptr<const AudioData> d;
    {
        const juce::SpinLock::ScopedLockType sl (playLock);
        d = playEdited;
    }
    if (d == nullptr) { err = juce::String::fromUTF8 ("Rien à exporter : charge d'abord un fichier."); return false; }
    return writeAudio (*d, 1.0f, dest, format, err, selectionOnly);
}

bool Session::exportChoir (const juce::File& dest, juce::String& err, bool selectionOnly)
{
    std::shared_ptr<const AudioData> d;
    {
        const juce::SpinLock::ScopedLockType sl (playLock);
        d = playChoir;
    }
    if (d == nullptr) { err = juce::String::fromUTF8 ("Choisis d'abord au moins une voix de chœur."); return false; }
    std::vector<float> gains, pans;
    for (int k = 0; k < d->numChannels() && k < 4; ++k)
    {
        const int b = choirChanBit[(size_t) k];
        gains.push_back (voiceGain[(size_t) b].load());
        pans.push_back (voicePan[(size_t) b].load());
    }
    AudioData stereo;
    mixChoir (*d, gains, pans, stereo);
    return writeAudio (stereo, choirLevel.load(), dest, "flac", err, selectionOnly);
}

bool Session::writeAudio (const AudioData& src, float gain, const juce::File& dest, const juce::String& format,
                          juce::String& err, bool selectionOnly)
{
    const AudioData* d = &src;
    std::unique_ptr<juce::AudioFormat> fmt;
    int bits = 24;
    int quality = 0;
    if (format == "wav")       fmt = std::make_unique<juce::WavAudioFormat>();
    else if (format == "aiff") fmt = std::make_unique<juce::AiffAudioFormat>();
    else if (format == "flac") fmt = std::make_unique<juce::FlacAudioFormat>();
    else if (format == "ogg")  { fmt = std::make_unique<juce::OggVorbisAudioFormat>(); bits = 16; quality = 8; }
    else { err = "Format d'export inconnu."; return false; }

    dest.deleteFile();
    std::unique_ptr<juce::FileOutputStream> stream (dest.createOutputStream());
    if (stream == nullptr) { err = juce::String::fromUTF8 ("Impossible d'écrire ici (droits du dossier ?)."); return false; }

    std::unique_ptr<juce::AudioFormatWriter> writer (fmt->createWriterFor (stream.get(), d->sampleRate,
        (unsigned int) d->numChannels(), bits, {}, quality));
    if (writer == nullptr) { err = juce::String::fromUTF8 ("Ce format refuse ces réglages."); return false; }
    stream.release(); // le writer possède désormais le flux

    const bool ranged = selectionOnly && hasRange();
    const int64_t a = ranged ? rangeStart.load() : 0, b = ranged ? std::min (d->length(), rangeEnd.load()) : d->length();
    const int64_t total = ranged ? b : d->length(); // pas de silence inutile après la zone
    const int C = d->numChannels();
    constexpr int chunk = 65536;
    std::vector<std::vector<float>> tmp ((size_t) C, std::vector<float> ((size_t) chunk));
    std::vector<const float*> ptrs ((size_t) C);
    bool ok = true;
    for (int64_t pos = 0; pos < total && ok; pos += chunk)
    {
        const int n = (int) std::min<int64_t> (chunk, total - pos);
        for (int c = 0; c < C; ++c)
        {
            for (int i = 0; i < n; ++i)
            {
                const int64_t p = pos + i;
                tmp[(size_t) c][(size_t) i] = (p >= a && p < b) ? d->channels[(size_t) c][(size_t) p] * gain : 0.0f;
            }
            ptrs[(size_t) c] = tmp[(size_t) c].data();
        }
        ok = writer->writeFromFloatArrays (ptrs.data(), C, n);
    }
    writer.reset();
    if (! ok) err = juce::String::fromUTF8 ("L'écriture a échoué (disque plein ?).");
    return ok;
}

juce::File Session::exportsFolder()
{
    auto dir = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
                   .getChildFile ("Solfa Studio").getChildFile ("Exports");
    dir.createDirectory();
    return dir;
}

bool Session::exportMidi (const juce::File& dest, juce::String& err, bool selectionOnly)
{
    const auto midi = getMidiNotes();
    if (midi.empty()) { err = juce::String::fromUTF8 ("Aucune note à exporter."); return false; }
    const double sr = sampleRate.load();
    const double bpm = juce::jlimit (20.0, 400.0, hostBpm.load());
    constexpr int ppq = 960;
    const double ticksPerSecond = ppq * bpm / 60.0;
    const bool ranged = selectionOnly && hasRange();
    const double r0 = (double) rangeStart.load() / sr, r1 = (double) rangeEnd.load() / sr;

    juce::MidiMessageSequence seq;
    seq.addEvent (juce::MidiMessage::tempoMetaEvent (juce::roundToInt (60000000.0 / bpm)), 0.0);
    seq.addEvent (juce::MidiMessage::textMetaEvent (3, "Solfa Studio"), 0.0);
    for (const auto& n : midi)
    {
        if (ranged && (n.end <= r0 || n.start >= r1)) continue;
        const int key = juce::jlimit (0, 127, n.pitch);
        const double t0 = n.start * ticksPerSecond, t1 = n.end * ticksPerSecond;
        seq.addEvent (juce::MidiMessage::noteOn (1, key, (juce::uint8) juce::jlimit (1, 127, n.velocity)), t0);
        seq.addEvent (juce::MidiMessage::noteOff (1, key), std::max (t0 + 1.0, t1 - 1.0));
    }
    seq.updateMatchedPairs();
    juce::MidiFile mf;
    mf.setTicksPerQuarterNote (ppq);
    mf.addTrack (seq);
    dest.deleteFile();
    juce::FileOutputStream out (dest);
    if (! out.openedOk() || ! mf.writeTo (out)) { err = juce::String::fromUTF8 ("Impossible d'écrire le fichier MIDI."); return false; }
    return true;
}

//==============================================================================
juce::ValueTree Session::toState() const
{
    juce::ValueTree t ("SOLFA");
    t.setProperty ("version", 1, nullptr);
    std::lock_guard<std::mutex> l (dataMutex);
    t.setProperty ("file", currentFile.getFullPathName(), nullptr);
    t.setProperty ("contentStart", (double) contentStart.load() / sampleRate.load(), nullptr);
    t.setProperty ("fromCapture", fromCapture.load(), nullptr);
    t.setProperty ("ara", araSourceId.load() != 0, nullptr);
    t.setProperty ("keyTonic", keyTonic.load(), nullptr);
    t.setProperty ("keyMinor", keyMinor.load(), nullptr);
    t.setProperty ("keyAuto", keyAuto.load(), nullptr);
    t.setProperty ("uiMode", uiMode.load(), nullptr);
    t.setProperty ("midiSynth", midiSynthOn.load(), nullptr);
    t.setProperty ("midiInstrument", midiInstrument.load(), nullptr);
    t.setProperty ("midiShort", midiShort.load(), nullptr);
    t.setProperty ("midiWithVoice", midiWithVoice.load(), nullptr);
    t.setProperty ("midiLevel", midiLevel.load(), nullptr);
    t.setProperty ("choirMask", choirMask.load(), nullptr);
    t.setProperty ("choirStyle", choirStyle.load(), nullptr);
    t.setProperty ("choirLevel", choirLevel.load(), nullptr);
    for (int k = 0; k < 4; ++k)
    {
        t.setProperty ("voiceGain" + juce::String (k), voiceGain[(size_t) k].load(), nullptr);
        t.setProperty ("voicePan" + juce::String (k), voicePan[(size_t) k].load(), nullptr);
    }
    const double sr = sampleRate.load();
    if (layoutEdited.load())
    {
        juce::ValueTree lay ("LAYOUT");
        for (auto& n : notes)
        {
            juce::ValueTree nn ("NOTE");
            nn.setProperty ("s", (double) n.start / sr, nullptr);
            nn.setProperty ("e", (double) n.end / sr, nullptr);
            lay.appendChild (nn, nullptr);
        }
        t.appendChild (lay, nullptr);
    }
    if (midiEdited.load())
    {
        juce::ValueTree mt ("MIDI");
        for (const auto& m : midiNotes)
        {
            juce::ValueTree nn ("N");
            nn.setProperty ("s", m.start, nullptr);
            nn.setProperty ("e", m.end, nullptr);
            nn.setProperty ("p", m.pitch, nullptr);
            nn.setProperty ("v", m.velocity, nullptr);
            mt.appendChild (nn, nullptr);
        }
        t.appendChild (mt, nullptr);
    }
    for (const auto& k : choirLocks)
    {
        juce::ValueTree c ("CHOIRLOCK");
        c.setProperty ("v", k.voice, nullptr);
        c.setProperty ("t", k.at, nullptr);
        c.setProperty ("p", k.pitch, nullptr);
        t.appendChild (c, nullptr);
    }
    for (auto& n : notes)
    {
        if (! n.isEdited()) continue;
        juce::ValueTree e ("EDIT");
        e.setProperty ("t", (double) n.start / sr, nullptr);
        e.setProperty ("shift", n.shift, nullptr);
        e.setProperty ("flatten", n.driftFlatten, nullptr);
        e.setProperty ("vibrato", n.vibrato, nullptr);
        e.setProperty ("transition", n.transition, nullptr);
        t.appendChild (e, nullptr);
    }
    return t;
}

void Session::restoreState (const juce::ValueTree& t)
{
    if (! t.hasType ("SOLFA"))
        return;
    const juce::File f (t.getProperty ("file").toString());
    {
        std::lock_guard<std::mutex> l (dataMutex);
        pendingEdits.clear();
        pendingLayout.clear();
        const auto lay = t.getChildWithName ("LAYOUT");
        double last = -1.0;
        for (const auto& nn : lay)
        {
            if (! nn.hasType ("NOTE") || pendingLayout.size() >= 100000) break;
            const double s0 = (double) nn.getProperty ("s", -1.0), s1 = (double) nn.getProperty ("e", -1.0);
            // valeurs vérifiées : finies, dans l'ordre, sans chevauchement, durée raisonnable
            if (! std::isfinite (s0) || ! std::isfinite (s1) || s0 < 0.0 || s1 <= s0 || s1 > kMaxSeconds || s0 < last - 1.0e-6)
            { pendingLayout.clear(); break; }
            pendingLayout.push_back ({ s0, s1 });
            last = s1;
        }
        // Notes MIDI retouchées : tout ou rien (une liste abîmée est ignorée)
        pendingMidi.clear();
        pendingMidiEdited = false;
        if (const auto mt = t.getChildWithName ("MIDI"); mt.isValid())
        {
            std::vector<MidiNote> v;
            bool okList = mt.getNumChildren() <= (int) kMaxMidiNotes;
            for (const auto& nn : mt)
            {
                if (! okList) break;
                if (! nn.hasType ("N")) { okList = false; break; }
                const double s0 = (double) nn.getProperty ("s", -1.0), s1 = (double) nn.getProperty ("e", -1.0);
                const double pd = (double) nn.getProperty ("p", -1.0), vd = (double) nn.getProperty ("v", 96.0);
                if (! std::isfinite (s0) || ! std::isfinite (s1) || ! std::isfinite (pd) || ! std::isfinite (vd) || s0 < 0.0 || s1 > kMaxSeconds
                    || pd < 0.0 || pd > 127.0 || pd != std::floor (pd)) { okList = false; break; }
                v.push_back ({ s0, s1, (int) pd, (int) juce::jlimit (1.0, 127.0, vd) });
            }
            if (okList && ! v.empty() && sanitizeMidi (v)) { pendingMidi = std::move (v); pendingMidiEdited = true; }
        }
        pendingChoirLocks.clear();
        for (const auto& c : t)
        {
            if (! c.hasType ("CHOIRLOCK") || pendingChoirLocks.size() >= kMaxChoirLocks) continue;
            // le projet est relu depuis du XML : valeurs en texte, converties puis vérifiées
            const double vd = (double) c.getProperty ("v", -1.0), pd = (double) c.getProperty ("p", -1.0);
            const double tt = (double) c.getProperty ("t", -1.0);
            if (! std::isfinite (vd) || ! std::isfinite (pd) || vd != std::floor (vd) || pd != std::floor (pd)) continue;
            const int v = (int) juce::jlimit (-1.0, 4.0, vd), p = (int) juce::jlimit (-1.0, 128.0, pd);
            // valeurs vérifiées : voix 0..3, instant fini dans la durée maximale, hauteur MIDI valide
            if (v < 0 || v > 3 || p < 0 || p > 127 || ! std::isfinite (tt) || tt < 0.0 || tt > kMaxSeconds) continue;
            pendingChoirLocks.push_back ({ v, tt, p });
        }
        for (const auto& e : t)
        {
            if (! e.hasType ("EDIT") || pendingEdits.size() > 100000) continue;
            const double tt = (double) e.getProperty ("t", -1.0);
            const float sh = (float) (double) e.getProperty ("shift", 0.0);
            const float fl = (float) (double) e.getProperty ("flatten", 0.0);
            const float vb = (float) (double) e.getProperty ("vibrato", 1.0);
            const float tr = (float) (double) e.getProperty ("transition", 0.5);
            if (std::isfinite (tt) && tt >= 0.0 && tt < kMaxSeconds && std::isfinite (sh) && std::isfinite (fl)
                && std::isfinite (vb) && std::isfinite (tr))
                pendingEdits.push_back ({ tt, juce::jlimit (-kMaxShift, kMaxShift, sh), juce::jlimit (0.0f, 1.0f, fl),
                                          juce::jlimit (0.0f, 2.0f, vb), juce::jlimit (0.0f, 1.0f, tr) });
        }
    }
    keyAuto = (bool) t.getProperty ("keyAuto", true);
    keyTonic = juce::jlimit (-1, 11, (int) t.getProperty ("keyTonic", -1));
    keyMinor = (bool) t.getProperty ("keyMinor", false);
    uiMode = juce::jlimit (0, 3, (int) t.getProperty ("uiMode", 0));
    midiSynthOn = (bool) t.getProperty ("midiSynth", false);
    midiInstrument = juce::jlimit (0, kNumInstruments - 1, (int) t.getProperty ("midiInstrument", 0));
    midiShort = (bool) t.getProperty ("midiShort", false);
    midiWithVoice = (bool) t.getProperty ("midiWithVoice", true);
    {
        const double lv = (double) t.getProperty ("midiLevel", 0.8);
        midiLevel = std::isfinite (lv) ? (float) juce::jlimit (0.0, 1.5, lv) : 0.8f;
    }
    midiSynthReady = false;
    choirMask = juce::jlimit (0, 15, (int) t.getProperty ("choirMask", 0));
    // Projet d'avant le moteur d'harmonie : on garde le son d'origine (classique)
    choirStyle = juce::jlimit (0, 2, (int) t.getProperty ("choirStyle", 0));
    const float cl = (float) (double) t.getProperty ("choirLevel", 1.0);
    choirLevel = std::isfinite (cl) ? juce::jlimit (0.0f, 2.0f, cl) : 1.0f;
    for (int k = 0; k < 4; ++k)
    {
        const float vg = (float) (double) t.getProperty ("voiceGain" + juce::String (k), 1.0);
        const float vp = (float) (double) t.getProperty ("voicePan" + juce::String (k), (double) voicePan[(size_t) k].load());
        if (std::isfinite (vg)) voiceGain[(size_t) k] = juce::jlimit (0.0f, 2.0f, vg);
        if (std::isfinite (vp)) voicePan[(size_t) k] = juce::jlimit (-1.0f, 1.0f, vp);
    }
    const double cs = (double) t.getProperty ("contentStart", 0.0);
    contentStart = (std::isfinite (cs) && cs >= 0.0 && cs < kMaxSeconds) ? (int64_t) (cs * sampleRate.load()) : 0;
    fromCapture = (bool) t.getProperty ("fromCapture", false);
    juce::String err;
    if (juce::File::isAbsolutePath (f.getFullPathName()) && f.existsAsFile())
    {
        armCapture (false);
        loadFile (f, err, true);
    }
}

} // namespace solfa
