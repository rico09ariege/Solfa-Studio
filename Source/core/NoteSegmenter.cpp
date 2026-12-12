// SPDX-License-Identifier: AGPL-3.0-or-later
#include "NoteSegmenter.h"
#include "NoteTracker.h"

#include <algorithm>
#include <cmath>

namespace solfa
{

static float median (std::vector<float> v)
{
    if (v.empty())
        return 0.0f;
    const size_t m = v.size() / 2;
    std::nth_element (v.begin(), v.begin() + (long) m, v.end());
    return v[m];
}

float NoteSegmenter::robustCenter (const std::vector<PitchFrame>& frames, int first, int last)
{
    std::vector<float> vals;
    const int n = last - first + 1;
    const int trim = n >= 10 ? n / 5 : 0; // ignore 20 % au début et à la fin
    for (int i = first + trim; i <= last - trim; ++i)
        if (frames[(size_t) i].voiced)
            vals.push_back (frames[(size_t) i].midi);
    if (vals.empty())
        for (int i = first; i <= last; ++i)
            if (frames[(size_t) i].voiced)
                vals.push_back (frames[(size_t) i].midi);
    return median (vals);
}

std::vector<Note> NoteSegmenter::segment (const std::vector<PitchFrame>& frames,
                                          double sampleRate, int hop,
                                          const SegmenterSettings& s)
{
    if (s.hmmTracker)
    {
        NoteTrackerSettings ts;
        ts.minNoteSeconds = std::max (s.minNoteSeconds, 0.05);
        return NoteTracker::track (frames, sampleRate, hop, ts);
    }
    return segmentSimple (frames, sampleRate, hop, s);
}

std::vector<Note> NoteSegmenter::segmentSimple (const std::vector<PitchFrame>& framesIn,
                                                double sampleRate, int hop,
                                                const SegmenterSettings& s)
{
    std::vector<Note> notes;
    if (framesIn.empty() || sampleRate <= 0.0 || hop <= 0)
        return notes;

    // Lissage médian (5 trames) de la hauteur des trames voisées
    std::vector<PitchFrame> fr = framesIn;
    for (size_t i = 0; i < fr.size(); ++i)
    {
        if (! framesIn[i].voiced)
            continue;
        std::vector<float> w;
        for (long k = (long) i - 2; k <= (long) i + 2; ++k)
            if (k >= 0 && k < (long) framesIn.size() && framesIn[(size_t) k].voiced)
                w.push_back (framesIn[(size_t) k].midi);
        fr[i].midi = median (w);
    }

    const int minFrames = std::max (2, (int) std::ceil (s.minNoteSeconds * sampleRate / hop));
    const float onsetRatio = std::pow (10.0f, s.onsetDb / 20.0f);

    int start = -1, lastVoiced = -1, gap = 0, outside = 0;
    std::vector<float> recent;

    auto close = [&] (int endFrame)
    {
        if (start >= 0 && endFrame - start + 1 >= minFrames)
        {
            Note n;
            n.firstFrame = start;
            n.lastFrame = endFrame;
            n.start = std::max<int64_t> (0, fr[(size_t) start].sample - hop / 2);
            n.end = fr[(size_t) endFrame].sample + hop / 2;
            n.pitchCenter = robustCenter (fr, start, endFrame);
            double lv = 0.0;
            for (int i = start; i <= endFrame; ++i)
                lv += fr[(size_t) i].rms;
            n.level = (float) (lv / (endFrame - start + 1));
            notes.push_back (n);
        }
        start = -1;
        recent.clear();
        outside = 0;
    };

    for (int i = 0; i < (int) fr.size(); ++i)
    {
        const auto& f = fr[(size_t) i];
        if (! f.voiced)
        {
            if (start >= 0 && ++gap > s.maxGapFrames)
            {
                close (lastVoiced);
                gap = 0;
            }
            continue;
        }
        gap = 0;

        if (start < 0)
        {
            start = i;
            lastVoiced = i;
            recent = { f.midi };
            continue;
        }

        const float ref = median (recent);
        const bool far = std::abs (f.midi - ref) > s.splitSemitones;
        outside = far ? outside + 1 : 0;

        // Nouvelle attaque sur la même hauteur (notes répétées)
        const bool onset = i >= 2 && fr[(size_t) i - 2].rms > 0.0f
                           && f.rms > fr[(size_t) i - 2].rms * onsetRatio
                           && i - start >= minFrames;

        if (outside >= s.splitHoldFrames || onset)
        {
            const int cut = onset ? i - 1 : i - outside;
            close (cut);
            start = onset ? i : cut + 1;
            recent.clear();
            for (int k = start; k <= i; ++k)
                if (fr[(size_t) k].voiced)
                    recent.push_back (fr[(size_t) k].midi);
            outside = 0;
            lastVoiced = i;
            continue;
        }

        if (! far)
        {
            recent.push_back (f.midi);
            if (recent.size() > 40)
                recent.erase (recent.begin());
        }
        lastVoiced = i;
    }
    if (start >= 0)
        close (lastVoiced);

    // Éviter les chevauchements
    for (size_t i = 1; i < notes.size(); ++i)
        notes[i].start = std::max (notes[i].start, notes[i - 1].end);

    return notes;
}

} // namespace solfa
