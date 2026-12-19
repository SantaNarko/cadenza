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
        // 1.3
        { "Phrygian",         0b010110101011 },
        { "Lydian",           0b101011010101 },
        { "Mixolydian",       0b011010110101 },
        { "Locrian",          0b010101101011 },
        { "Melodic minor",    0b101010101101 },
        { "Whole tone",       0b010101010101 },
        { "Chromatic",        0b111111111111 },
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

//==============================================================================
// 1.3: more note tools. They work on the notes given (the selection), or on every
// note in the region when the list is empty.
using Notes = Array<te::MidiNote*>;

inline Notes notesOr (te::MidiClip& mc, Notes notes)
{
    if (notes.isEmpty()) notes = mc.getSequence().getNotes();
    std::sort (notes.begin(), notes.end(), [] (auto* a, auto* b)
    {
        return a->getStartBeat() != b->getStartBeat() ? a->getStartBeat() < b->getStartBeat() : a->getNoteNumber() < b->getNoteNumber();
    });
    return notes;
}

inline double regionLengthBeats (te::MidiClip& mc)  { return mc.getContentBeatAtTime (mc.getPosition().getEnd()).inBeats(); }

inline void setNote (te::MidiNote& n, double start, double length, juce::UndoManager* um)
{
    n.setStartAndLength (te::BeatPosition::fromBeats (jmax (0.0, start)), te::BeatDuration::fromBeats (jmax (1.0 / 64.0, length)), um);
}

/** Every note lasts until the next one starts. */
inline void legato (te::MidiClip& mc, Notes sel = {})
{
    auto* um = &mc.edit.getUndoManager();
    auto notes = notesOr (mc, sel);
    for (int i = 0; i < notes.size(); ++i)
    {
        const double s = notes[i]->getStartBeat().inBeats();
        double next = -1.0;
        for (int j = i + 1; j < notes.size(); ++j)
            if (notes[j]->getStartBeat().inBeats() > s + 1e-6) { next = notes[j]->getStartBeat().inBeats(); break; }
        if (next < 0) next = jmax (s + notes[i]->getLengthBeats().inBeats(), regionLengthBeats (mc));
        setNote (*notes[i], s, next - s, um);
    }
}

/** Plays the part backwards (the last note comes first). */
inline void reverseNotes (te::MidiClip& mc, Notes sel = {})
{
    auto* um = &mc.edit.getUndoManager();
    auto notes = notesOr (mc, sel);
    if (notes.isEmpty()) return;
    double lo = 1e9, hi = 0;
    for (auto n : notes) { lo = jmin (lo, n->getStartBeat().inBeats()); hi = jmax (hi, n->getEndBeat().inBeats()); }
    for (auto n : notes)
        setNote (*n, lo + (hi - n->getEndBeat().inBeats()), n->getLengthBeats().inBeats(), um);
}

/** Mirrors the pitches upside down (high notes become low). */
inline void invert (te::MidiClip& mc, Notes sel = {})
{
    auto* um = &mc.edit.getUndoManager();
    auto notes = notesOr (mc, sel);
    int lo = 127, hi = 0;
    for (auto n : notes) { lo = jmin (lo, n->getNoteNumber()); hi = jmax (hi, n->getNoteNumber()); }
    for (auto n : notes) n->setNoteNumber (jlimit (0, 127, lo + hi - n->getNoteNumber()), um);
}

/** factor 0.5 = double speed, 2 = half speed. */
inline void stretch (te::MidiClip& mc, double factor, Notes sel = {})
{
    auto* um = &mc.edit.getUndoManager();
    auto notes = notesOr (mc, sel);
    if (notes.isEmpty()) return;
    const double origin = notes.getFirst()->getStartBeat().inBeats();
    for (auto n : notes)
        setNote (*n, origin + (n->getStartBeat().inBeats() - origin) * factor, n->getLengthBeats().inBeats() * factor, um);
}

inline void setVelocity (te::MidiClip& mc, int velocity, Notes sel = {})
{
    auto* um = &mc.edit.getUndoManager();
    for (auto n : notesOr (mc, sel)) n->setVelocity (jlimit (1, 127, velocity), um);
}

/** Scales velocities, e.g. 1.2 = louder, 0.8 = softer. */
inline void scaleVelocity (te::MidiClip& mc, double factor, Notes sel = {})
{
    auto* um = &mc.edit.getUndoManager();
    for (auto n : notesOr (mc, sel)) n->setVelocity (jlimit (1, 127, roundToInt (n->getVelocity() * factor)), um);
}

/** Crescendo (from < to) or decrescendo (from > to) over the notes. */
inline void velocityRamp (te::MidiClip& mc, int from, int to, Notes sel = {})
{
    auto* um = &mc.edit.getUndoManager();
    auto notes = notesOr (mc, sel);
    if (notes.isEmpty()) return;
    const double a = notes.getFirst()->getStartBeat().inBeats(), b = notes.getLast()->getStartBeat().inBeats();
    for (auto n : notes)
    {
        const double t = b > a ? (n->getStartBeat().inBeats() - a) / (b - a) : 1.0;
        n->setVelocity (jlimit (1, 127, roundToInt (from + (to - from) * t)), um);
    }
}

/** Adds notes above each note, making chords. e.g. { 4, 7 } = major triad. */
inline int addChord (te::MidiClip& mc, const std::vector<int>& intervals, Notes sel = {})
{
    auto* um = &mc.edit.getUndoManager();
    int added = 0;
    auto notes = notesOr (mc, sel);
    for (auto n : notes)
        for (auto iv : intervals)
            if (const int p = n->getNoteNumber() + iv; p >= 0 && p <= 127)
            {
                mc.getSequence().addNote (p, n->getStartBeat(), n->getLengthBeats(), n->getVelocity(), 0, um);
                ++added;
            }
    return added;
}

/** Adds a triad that fits the scale above each note (or a major/minor triad when there is no scale). */
inline int addScaleChord (te::MidiClip& mc, int root, int mask, Notes sel = {})
{
    auto* um = &mc.edit.getUndoManager();
    int added = 0;
    for (auto n : notesOr (mc, sel))
    {
        auto nextInScale = [&] (int p, int steps)
        {
            while (steps > 0 && p < 127) { ++p; if (root < 0 || inScale (p, root, mask)) --steps; }
            return p;
        };
        const int base = n->getNoteNumber();
        const int third = root < 0 ? base + 4 : nextInScale (base, 2);
        const int fifth = root < 0 ? base + 7 : nextInScale (third, 2);
        for (int p : { third, fifth })
            if (p <= 127) { mc.getSequence().addNote (p, n->getStartBeat(), n->getLengthBeats(), n->getVelocity(), 0, um); ++added; }
    }
    return added;
}

/** Groups notes that start together into chords. */
inline std::vector<Notes> chordsOf (const Notes& sorted)
{
    std::vector<Notes> groups;
    for (auto n : sorted)
    {
        if (groups.empty() || std::abs (groups.back().getFirst()->getStartBeat().inBeats() - n->getStartBeat().inBeats()) > 1e-3)
            groups.push_back ({});
        groups.back().add (n);
    }
    return groups;
}

/** Turns chords into broken chords that go up (mode 0), down (1) or up and down (2). */
inline int arpeggiate (te::MidiClip& mc, double stepBeats, int mode = 0, Notes sel = {})
{
    auto* um = &mc.edit.getUndoManager();
    int made = 0;
    for (auto& chord : chordsOf (notesOr (mc, sel)))
    {
        if (chord.size() < 2) continue;
        std::vector<int> pitches;
        for (auto n : chord) pitches.push_back (n->getNoteNumber());
        std::sort (pitches.begin(), pitches.end());
        std::vector<int> order = pitches;
        if (mode == 1) std::reverse (order.begin(), order.end());
        if (mode == 2) for (int i = (int) pitches.size() - 2; i > 0; --i) order.push_back (pitches[(size_t) i]);

        const double start = chord.getFirst()->getStartBeat().inBeats();
        double end = start;
        int vel = 0;
        for (auto n : chord) { end = jmax (end, n->getEndBeat().inBeats()); vel = jmax (vel, n->getVelocity()); }
        for (int i = chord.size(); --i >= 0;) mc.getSequence().removeNote (*chord[i], um);

        int i = 0;
        for (double b = start; b < end - 1e-6; b += stepBeats, ++i)
        {
            mc.getSequence().addNote (order[(size_t) i % order.size()], te::BeatPosition::fromBeats (b),
                                      te::BeatDuration::fromBeats (jmin (stepBeats, end - b)), vel, 0, um);
            ++made;
        }
    }
    return made;
}

/** Makes chords sound strummed like a guitar: each higher note starts a little later. */
inline void strum (te::MidiClip& mc, double beatsPerNote = 0.03, bool down = true, Notes sel = {})
{
    auto* um = &mc.edit.getUndoManager();
    for (auto& chord : chordsOf (notesOr (mc, sel)))
    {
        std::sort (chord.begin(), chord.end(), [down] (auto* a, auto* b) { return down ? a->getNoteNumber() < b->getNoteNumber() : a->getNoteNumber() > b->getNoteNumber(); });
        for (int i = 0; i < chord.size(); ++i)
        {
            auto n = chord[i];
            const double s = n->getStartBeat().inBeats(), off = i * beatsPerNote;
            setNote (*n, s + off, n->getLengthBeats().inBeats() - off, um);
        }
    }
}

/** Moves every note that is outside the scale to the nearest note in it. */
inline int snapToScale (te::MidiClip& mc, int root, int mask, Notes sel = {})
{
    if (root < 0 || mask == 0) return 0;
    auto* um = &mc.edit.getUndoManager();
    int moved = 0;
    for (auto n : notesOr (mc, sel))
    {
        const int p = n->getNoteNumber();
        if (inScale (p, root, mask)) continue;
        for (int d = 1; d < 12; ++d)
        {
            if (p - d >= 0 && inScale (p - d, root, mask)) { n->setNoteNumber (p - d, um); ++moved; break; }
            if (p + d <= 127 && inScale (p + d, root, mask)) { n->setNoteNumber (p + d, um); ++moved; break; }
        }
    }
    return moved;
}

/** Removes notes that are exactly on top of another note (same pitch and start). */
inline int removeDuplicates (te::MidiClip& mc)
{
    auto* um = &mc.edit.getUndoManager();
    auto notes = notesOr (mc, {});
    Notes doomed;
    for (int i = 1; i < notes.size(); ++i)
        for (int j = i; --j >= 0;)
        {
            if (std::abs (notes[j]->getStartBeat().inBeats() - notes[i]->getStartBeat().inBeats()) > 1e-3) break;
            if (notes[j]->getNoteNumber() == notes[i]->getNoteNumber() && ! doomed.contains (notes[j])) { doomed.add (notes[i]); break; }
        }
    for (auto n : doomed) mc.getSequence().removeNote (*n, um);
    return doomed.size();
}

inline void fixedLength (te::MidiClip& mc, double beats, Notes sel = {})
{
    auto* um = &mc.edit.getUndoManager();
    for (auto n : notesOr (mc, sel)) setNote (*n, n->getStartBeat().inBeats(), beats, um);
}

/** Rounds note ends to the grid (keeps at least one grid step). */
inline void quantizeEnds (te::MidiClip& mc, double grid, Notes sel = {})
{
    if (grid <= 0) return;
    auto* um = &mc.edit.getUndoManager();
    for (auto n : notesOr (mc, sel))
    {
        const double s = n->getStartBeat().inBeats();
        const double e = jmax (s + grid, std::round (n->getEndBeat().inBeats() / grid) * grid);
        setNote (*n, s, e - s, um);
    }
}

/** Swing: every second grid step is pushed later. amount 0..1 of half a step (0.33 = triplet feel). */
inline int swing (te::MidiClip& mc, double grid, double amount, Notes sel = {})
{
    if (grid <= 0) return 0;
    auto* um = &mc.edit.getUndoManager();
    int moved = 0;
    for (auto n : notesOr (mc, sel))
    {
        const double s = n->getStartBeat().inBeats();
        const double steps = std::round (s / grid);
        if (std::abs (s - steps * grid) > grid * 0.1 || ((int64) steps) % 2 == 0) continue;
        setNote (*n, steps * grid + amount * grid, n->getLengthBeats().inBeats(), um);
        ++moved;
    }
    return moved;
}

/** Writes a simple random melody in the scale over the whole region (C major when no scale is set). */
inline int generateMelody (te::MidiClip& mc, int root, int mask, int64 seed = 0, int centre = 67)
{
    if (root < 0 || mask == 0) { root = 0; mask = scales()[0].mask; }
    auto* um = &mc.edit.getUndoManager();
    Random r (seed != 0 ? seed : Time::currentTimeMillis());
    std::vector<int> pool;
    for (int p = centre - 9; p <= centre + 9; ++p) if (inScale (p, root, mask)) pool.push_back (p);
    if (pool.empty()) return 0;
    const double len = regionLengthBeats (mc);
    int idx = (int) pool.size() / 2, made = 0;
    static const double rhythms[] = { 0.5, 0.5, 1.0, 0.25, 0.5, 1.5, 2.0 };
    for (double b = 0; b < len - 1e-6;)
    {
        double d = rhythms[r.nextInt ((int) std::size (rhythms))];
        if (b + d > len) d = len - b;
        if (r.nextFloat() > 0.15f)   // some rests
        {
            mc.getSequence().addNote (pool[(size_t) idx], te::BeatPosition::fromBeats (b), te::BeatDuration::fromBeats (d * 0.95),
                                      80 + r.nextInt (35), 0, um);
            ++made;
        }
        idx = jlimit (0, (int) pool.size() - 1, idx + r.nextInt ({ -2, 3 }));
        b += d;
    }
    return made;
}

/** Rounds note starts to the grid. */
inline void quantize (te::MidiClip& mc, double grid, Notes sel = {})
{
    if (grid <= 0) return;
    auto* um = &mc.edit.getUndoManager();
    for (auto n : notesOr (mc, sel))
        n->setStartAndLength (te::BeatPosition::fromBeats (std::round (n->getStartBeat().inBeats() / grid) * grid), n->getLengthBeats(), um);
}

//==============================================================================
/** The "Tools" menu shared by the piano roll and the region right-click menu.
    Works on `sel` (or every note when empty). root/mask is the scale shown in the piano roll (root -1 = none). */
inline PopupMenu noteToolsMenu (te::MidiClip::Ptr mc, Notes sel, int root, int mask, std::function<void()> done = {})
{
    auto run = [mc, done] (const String& what, std::function<void (te::MidiClip&)> fn)
    {
        return [mc, done, what, fn]
        {
            if (mc == nullptr) return;
            mc->edit.getUndoManager().beginNewTransaction (what);
            fn (*mc);
            if (done) done();
        };
    };
    // the selection is kept as note states, so it is still valid when the menu item is chosen
    Array<ValueTree> selStates;
    for (auto n : sel) selStates.add (n->state);
    auto notes = [selStates] (te::MidiClip& c)
    {
        Notes r;
        for (auto n : c.getSequence().getNotes()) if (selStates.contains (n->state)) r.add (n);
        return r;
    };

    PopupMenu m;
    m.addSectionHeader (sel.isEmpty() ? TRANS ("All notes in the region") : TRANS ("Selected notes") + " (" + String (sel.size()) + ")");
    m.addItem (TRANS ("Legato (notes last until the next one)"), run ("Legato", [notes] (auto& c) { legato (c, notes (c)); }));
    m.addItem (TRANS ("Reverse"), run ("Reverse", [notes] (auto& c) { reverseNotes (c, notes (c)); }));
    m.addItem (TRANS ("Invert (upside down)"), run ("Invert", [notes] (auto& c) { invert (c, notes (c)); }));
    m.addItem (TRANS ("Double Speed"), run ("Double speed", [notes] (auto& c) { stretch (c, 0.5, notes (c)); }));
    m.addItem (TRANS ("Half Speed"), run ("Half speed", [notes] (auto& c) { stretch (c, 2.0, notes (c)); }));
    m.addSeparator();

    PopupMenu vel;
    for (int v : { 40, 64, 80, 100, 127 })
        vel.addItem (TRANS ("Set to") + " " + String (v), run ("Velocity", [notes, v] (auto& c) { setVelocity (c, v, notes (c)); }));
    vel.addSeparator();
    vel.addItem (TRANS ("Louder (+20%)"), run ("Louder", [notes] (auto& c) { scaleVelocity (c, 1.2, notes (c)); }));
    vel.addItem (TRANS ("Softer (-20%)"), run ("Softer", [notes] (auto& c) { scaleVelocity (c, 0.8, notes (c)); }));
    vel.addItem (TRANS ("Crescendo (get louder)"), run ("Crescendo", [notes] (auto& c) { velocityRamp (c, 50, 120, notes (c)); }));
    vel.addItem (TRANS ("Decrescendo (get softer)"), run ("Decrescendo", [notes] (auto& c) { velocityRamp (c, 120, 50, notes (c)); }));
    m.addSubMenu (TRANS ("Velocity"), vel);

    PopupMenu ch;
    ch.addItem (TRANS ("Triad in the Scale"), run ("Chords", [notes, root, mask] (auto& c) { addScaleChord (c, root, mask, notes (c)); }));
    for (auto [label, ivs] : { std::pair<const char*, std::vector<int>> { "Major Triad", { 4, 7 } }, { "Minor Triad", { 3, 7 } },
                               { "Seventh Chord", { 4, 7, 10 } }, { "Power Chord (5th)", { 7, 12 } }, { "Octave", { 12 } } })
        ch.addItem (TRANS (label), run ("Chords", [notes, ivs = ivs] (auto& c) { addChord (c, ivs, notes (c)); }));
    m.addSubMenu (TRANS ("Make Chords"), ch);

    PopupMenu arp;
    for (auto [label, step, mode] : { std::tuple { "Up, 1/8", 0.5, 0 }, { "Up, 1/16", 0.25, 0 }, { "Down, 1/16", 0.25, 1 }, { "Up and Down, 1/16", 0.25, 2 } })
        arp.addItem (TRANS (label), run ("Arpeggiate", [notes, step = step, mode = mode] (auto& c) { arpeggiate (c, step, mode, notes (c)); }));
    m.addSubMenu (TRANS ("Arpeggiate Chords"), arp);

    PopupMenu st;
    st.addItem (TRANS ("Down Strum"), run ("Strum", [notes] (auto& c) { strum (c, 0.03, true, notes (c)); }));
    st.addItem (TRANS ("Up Strum"), run ("Strum", [notes] (auto& c) { strum (c, 0.03, false, notes (c)); }));
    st.addItem (TRANS ("Slow Strum"), run ("Strum", [notes] (auto& c) { strum (c, 0.08, true, notes (c)); }));
    m.addSubMenu (TRANS ("Strum Chords"), st);
    m.addSeparator();

    PopupMenu len;
    for (auto [label, beats] : { std::pair { "1/16", 0.25 }, { "1/8", 0.5 }, { "1/4", 1.0 }, { "1/2", 2.0 }, { "1 bar", 4.0 } })
        len.addItem (TRANS (label), run ("Note length", [notes, beats = beats] (auto& c) { fixedLength (c, beats, notes (c)); }));
    m.addSubMenu (TRANS ("Set Note Length"), len);

    PopupMenu q;
    for (auto [label, beats] : { std::pair { "1/4", 1.0 }, { "1/8", 0.5 }, { "1/16", 0.25 }, { "1/32", 0.125 } })
        q.addItem (TRANS ("Starts to") + " " + label, run ("Quantize", [notes, beats = beats] (auto& c) { quantize (c, beats, notes (c)); }));
    q.addSeparator();
    for (auto [label, beats] : { std::pair { "1/8", 0.5 }, { "1/16", 0.25 } })
        q.addItem (TRANS ("Ends to") + " " + label, run ("Quantize ends", [notes, beats = beats] (auto& c) { quantizeEnds (c, beats, notes (c)); }));
    m.addSubMenu (TRANS ("Quantize"), q);

    PopupMenu sw;
    for (auto [label, grid, amount] : { std::tuple { "1/8 - light", 0.5, 0.2 }, { "1/8 - triplet feel", 0.5, 0.33 }, { "1/8 - heavy", 0.5, 0.5 },
                                        { "1/16 - light", 0.25, 0.2 }, { "1/16 - triplet feel", 0.25, 0.33 }, { "1/16 - heavy", 0.25, 0.5 } })
        sw.addItem (TRANS (label), run ("Swing", [notes, grid = grid, amount = amount] (auto& c) { swing (c, grid, amount, notes (c)); }));
    m.addSubMenu (TRANS ("Swing"), sw);

    m.addItem (TRANS ("Snap Notes to the Scale"), root >= 0, false, run ("Snap to scale", [notes, root, mask] (auto& c) { snapToScale (c, root, mask, notes (c)); }));
    m.addItem (TRANS ("Humanize"), run ("Humanize", [] (auto& c) { humanize (c); }));
    m.addItem (TRANS ("Remove Duplicate Notes"), run ("Remove duplicates", [] (auto& c) { removeDuplicates (c); }));
    m.addSeparator();
    m.addItem (TRANS ("Generate a Melody") + (root >= 0 ? String() : " (" + TRANS ("C major") + ")"),
               run ("Generate melody", [root, mask] (auto& c) { generateMelody (c, root, mask); }));
    return m;
}
} // namespace cadenza::tools
