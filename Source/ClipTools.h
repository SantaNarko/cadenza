#pragma once
// Cadenza 1.2: small editing tools shared by the arrange view, the piano roll and the self test.
#include "Common.h"

namespace cadenza::tools
{
// ---- MIDI regions
inline int transpose (te::MidiClip& mc, int semitones)
{
    auto* um = &mc.edit.getUndoManager();
    int moved = 0;
    for (auto n : mc.getSequence().getNotes())
    {
        const int p = n->getNoteNumber() + semitones;
        if (p < 0 || p > 127) continue;
        n->setNoteNumber (p, um);
        ++moved;
    }
    return moved;
}

/** Moves notes a little off the grid and varies their velocity, so a part sounds less mechanical. */
inline void humanize (te::MidiClip& mc, double timingBeats = 0.02, int velocity = 12, int64 seed = 0)
{
    auto* um = &mc.edit.getUndoManager();
    Random r (seed != 0 ? seed : Time::currentTimeMillis());
    for (auto n : mc.getSequence().getNotes())
    {
        const double s = jmax (0.0, n->getStartBeat().inBeats() + (r.nextDouble() * 2.0 - 1.0) * timingBeats);
        n->setStartAndLength (te::BeatPosition::fromBeats (s), n->getLengthBeats(), um);
        n->setVelocity (jlimit (1, 127, n->getVelocity() + r.nextInt ({ -velocity, velocity + 1 })), um);
    }
}

// ---- scales for the piano roll
struct Scale { const char* name; int mask; };   // bit n = semitone n above the root is in the scale
inline const std::vector<Scale>& scales()
{
    static const std::vector<Scale> s {
        { "Major",            0b101010110101 },
        { "Minor",            0b010110101101 },
        { "Pentatonic major", 0b001010010101 },
        { "Pentatonic minor", 0b010010101001 },
        { "Blues",            0b010011101001 },
        { "Dorian",           0b011010101101 },
        { "Harmonic minor",   0b100110101101 },
    };
    return s;
}
inline bool inScale (int note, int root, int mask) { return (mask >> (((note - root) % 12 + 12) % 12)) & 1; }

// ---- song markers (Intro, Verse, Chorus...) on the edit's marker track
inline te::MarkerTrack* markerTrack (te::Edit& e, bool create)
{
    if (create) e.ensureMarkerTrack();
    return e.getMarkerTrack();
}

inline Array<te::Clip*> markers (te::Edit& e)
{
    Array<te::Clip*> out;
    if (auto mt = markerTrack (e, false))
        for (auto c : mt->getClips())
            out.add (c);
    std::sort (out.begin(), out.end(), [] (auto* a, auto* b) { return a->getPosition().getStart() < b->getPosition().getStart(); });
    return out;
}

inline te::Clip* addMarker (te::Edit& e, const String& name, te::TimePosition at)
{
    auto mt = markerTrack (e, true);
    if (mt == nullptr) return nullptr;
    auto& ts = e.tempoSequence;
    auto end = ts.toTime (ts.toBeats (at) + te::BeatDuration::fromBeats (4.0));
    return mt->insertNewClip (te::TrackItem::Type::marker, name, te::TimeRange (at, end), nullptr);
}

inline Colour markerColour (const String& name)
{
    auto n = name.toLowerCase();
    if (n.contains ("chorus") || n.contains ("priedain")) return Colour (0xffff6b8a);
    if (n.contains ("verse") || n.contains ("posm")) return Colour (0xff5b9cff);
    if (n.contains ("bridge") || n.contains ("tilt")) return Colour (0xffb67cff);
    if (n.contains ("drop")) return Colour (0xffffb547);
    if (n.contains ("intro") || n.contains ("outro") || n.contains ("pabaig")) return Colour (0xff2fd39a);
    return Colour (0xffc8ccd6);
}
} // namespace cadenza::tools
