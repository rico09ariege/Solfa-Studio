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
        loadFile (f, err);
    }
}

bool Session::loadFile (const juce::File& file, juce::String& err)
{
    if (! file.existsAsFile())                                  { err = "Fichier introuvable."; return false; }
    if (file.getSize() <= 0 || file.getSize() > kMaxFileBytes)  { err = "Fichier vide ou trop gros (2 Go maximum)."; return false; }
    if (! file.hasFileExtension ("wav;aif;aiff;flac;ogg;mp3"))  { err = "Format non pris en charge (WAV, AIFF, FLAC, OGG, MP3)."; return false; }

    {
        std::lock_guard<std::mutex> l (dataMutex);
        pendingFile = file;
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
    juce::String err;
    if (juce::File::isAbsolutePath (f.getFullPathName()) && f.existsAsFile())
        loadFile (f, err);
}

} // namespace solfa
