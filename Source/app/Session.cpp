// SPDX-License-Identifier: AGPL-3.0-or-later
#include "Session.h"

#include "NoteSegmenter.h"
#include "PitchAnalyzer.h"

#include <cmath>

namespace solfa
{

static constexpr double kMaxSeconds = 30.0 * 60.0;              // 30 minutes max
static constexpr juce::int64 kMaxFileBytes = 2LL * 1024 * 1024 * 1024; // 2 Go
static constexpr float kMaxShift = 24.0f;                        // ± 2 octaves

//==============================================================================
class Session::ShiftAction : public juce::UndoableAction
{
public:
    ShiftAction (Session& s, std::vector<int> idx, std::vector<float> before, std::vector<float> after)
        : session (s), indices (std::move (idx)), oldShifts (std::move (before)), newShifts (std::move (after)) {}

    bool perform() override { session.setShifts (indices, newShifts, false); return true; }
    bool undo() override { session.setShifts (indices, oldShifts, false); return true; }
    int getSizeInUnits() override { return (int) indices.size() * 8 + 16; }

private:
    Session& session;
    std::vector<int> indices;
    std::vector<float> oldShifts, newShifts;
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
                    pendingEdits.push_back ({ (double) n.start / oldSr, n.shift });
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
    if (indices.size() != newShifts.size() || indices.empty())
        return;

    if (undoable)
    {
        std::vector<float> before;
        {
            std::lock_guard<std::mutex> l (dataMutex);
            for (int i : indices)
                before.push_back (i >= 0 && i < (int) notes.size() ? notes[(size_t) i].shift : 0.0f);
        }
        undo.beginNewTransaction (name);
        undo.perform (new ShiftAction (*this, indices, before, newShifts));
        return;
    }

    {
        std::lock_guard<std::mutex> l (dataMutex);
        for (size_t k = 0; k < indices.size(); ++k)
        {
            const int i = indices[k];
            const float v = newShifts[k];
            if (i >= 0 && i < (int) notes.size() && std::isfinite (v))
                notes[(size_t) i].shift = juce::jlimit (-kMaxShift, kMaxShift, v);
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
            wait (60); // regroupe les petites retouches successives (glisser)
            renderRequested = false;
            doRender();
        }
    }
}

void Session::doLoad (const juce::File& f)
{
    auto fail = [this] (const juce::String& msg)
    {
        std::lock_guard<std::mutex> l (dataMutex);
        lastError = msg;
        state = State::error;
    };

    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (f));
    if (reader == nullptr)                              return fail (juce::String::fromUTF8 ("ce fichier audio n'a pas pu être lu."));
    if (reader->sampleRate < 8000 || reader->sampleRate > 384000) return fail (juce::String::fromUTF8 ("fréquence d'échantillonnage non prise en charge."));
    if (reader->lengthInSamples <= 0)                    return fail ("fichier audio vide.");
    if ((double) reader->lengthInSamples / reader->sampleRate > kMaxSeconds) return fail ("fichier trop long (30 minutes maximum).");

    const int chans = (int) juce::jlimit (1u, 2u, reader->numChannels);
    const auto inLen = (int) reader->lengthInSamples;
    juce::AudioBuffer<float> raw (chans, inLen);
    if (! reader->read (&raw, 0, inLen, 0, true, chans > 1))
        return fail ("lecture du fichier interrompue.");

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
        return ! threadShouldExit() && ! loadRequested.load();
    });
    if (threadShouldExit() || loadRequested.load())
        return;
    auto newNotes = NoteSegmenter::segment (newFrames, outSr, as.hopSamples);

    {
        std::lock_guard<std::mutex> l (dataMutex);
        // Réapplique les éditions sauvegardées (projet DAW ou changement de fréquence)
        for (auto& e : pendingEdits)
        {
            const auto target = (int64_t) (e.first * outSr);
            for (auto& n : newNotes)
                if (std::abs (n.start - target) < (int64_t) (0.03 * outSr))
                {
                    n.shift = juce::jlimit (-kMaxShift, kMaxShift, e.second);
                    break;
                }
        }
        pendingEdits.clear();
        frames = std::move (newFrames);
        notes = std::move (newNotes);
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
    playhead = 0;
    ++notesVersion;
    progress = 1.0f;
    state = State::ready;
    doRender();
}

void Session::doRender()
{
    std::shared_ptr<AudioData> src;
    std::vector<Note> snapshot;
    {
        std::lock_guard<std::mutex> l (dataMutex);
        src = original;
        snapshot = notes;
    }
    if (src == nullptr)
        return;

    auto out = std::make_shared<AudioData>();
    Renderer::renderAll (*src, snapshot, *out);

    std::shared_ptr<const AudioData> old;
    {
        const juce::SpinLock::ScopedLockType sl (playLock);
        old = std::move (playEdited);
        playEdited = std::move (out);
    }
    // `old` est libéré ici, hors du verrou et hors du thread audio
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
    const int outCh = buffer.getNumChannels();
    for (int i = 0; i < numSamples; ++i)
    {
        if (pos >= len)
        {
            if (loop.load()) pos = 0;
            else { playing = false; break; }
        }
        for (int c = 0; c < outCh; ++c)
        {
            const auto& ch = d->channels[(size_t) std::min (c, d->numChannels() - 1)];
            buffer.setSample (c, i, ch[(size_t) pos]);
        }
        ++pos;
    }
    playhead = pos;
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
}

void Session::renderHostPlayback (juce::AudioBuffer<float>& buffer, int numSamples, int64_t hostPos) noexcept
{
    playhead = hostPos + numSamples;
    const juce::SpinLock::ScopedTryLockType sl (playLock);
    if (! sl.isLocked())
        return;
    const AudioData* d = listenEdited.load() ? playEdited.get() : playOriginal.get();
    if (d == nullptr) return;
    const int64_t len = d->length(), start = contentStart.load();
    const int outCh = buffer.getNumChannels();
    for (int i = 0; i < numSamples; ++i)
    {
        const int64_t p = hostPos + i;
        if (p < start || p >= len) continue; // hors du passage capturé : la piste passe telle quelle
        for (int c = 0; c < outCh; ++c)
            buffer.setSample (c, i, d->channels[(size_t) std::min (c, d->numChannels() - 1)][(size_t) p]);
    }
}

//==============================================================================
bool Session::exportTo (const juce::File& dest, const juce::String& format, juce::String& err)
{
    std::shared_ptr<const AudioData> d;
    {
        const juce::SpinLock::ScopedLockType sl (playLock);
        d = playEdited;
    }
    if (d == nullptr) { err = juce::String::fromUTF8 ("Rien à exporter : charge d'abord un fichier."); return false; }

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

    std::vector<const float*> ptrs;
    for (auto& c : d->channels) ptrs.push_back (c.data());
    const bool ok = writer->writeFromFloatArrays (ptrs.data(), (int) ptrs.size(), (int) d->length());
    writer.reset();
    if (! ok) err = juce::String::fromUTF8 ("L'écriture a échoué (disque plein ?).");
    return ok;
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
    const double sr = sampleRate.load();
    for (auto& n : notes)
    {
        if (! n.isEdited()) continue;
        juce::ValueTree e ("EDIT");
        e.setProperty ("t", (double) n.start / sr, nullptr);
        e.setProperty ("shift", n.shift, nullptr);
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
        for (const auto& e : t)
        {
            if (! e.hasType ("EDIT") || pendingEdits.size() > 100000) continue;
            const double tt = (double) e.getProperty ("t", -1.0);
            const float sh = (float) (double) e.getProperty ("shift", 0.0);
            if (std::isfinite (tt) && tt >= 0.0 && tt < kMaxSeconds && std::isfinite (sh))
                pendingEdits.push_back ({ tt, juce::jlimit (-kMaxShift, kMaxShift, sh) });
        }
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
