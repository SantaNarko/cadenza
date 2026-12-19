/*  Cadenza — Copyright (C) 2026 Vakajank-cy. GNU AGPL v3.
    Built-in MIDI loops: drum beats, bass lines, chord progressions and arpeggios.
    They are written here as notes, so they follow the song's tempo and key-free of any copyright. */
#pragma once
#include "Common.h"

namespace cadenza
{
struct LoopNote { int note; double start, length; int velocity; };

struct Loop
{
    String id, name, category;   // category: Drums, Bass, Chords, Melody
    double lengthBeats = 16.0;
    std::vector<LoopNote> notes;
    TrackKind kind = TrackKind::synth;
    String instrument;           // suggested instrument for a new track
};

namespace LoopLibrary
{
    inline void drums (std::vector<LoopNote>& v, int bars, const std::function<void (int step, std::vector<LoopNote>&)>& fn)
    {
        for (int st = 0; st < bars * 16; ++st)
            fn (st, v);
    }

    inline void hit (std::vector<LoopNote>& v, int note, int step, int vel = 100) { v.push_back ({ note, step * 0.25, 0.25, vel }); }

    // chord progression helper: each chord lasts `beats`
    inline void chords (std::vector<LoopNote>& v, const std::vector<std::vector<int>>& prog, double beats, bool stabs)
    {
        double t = 0;
        for (auto& c : prog)
        {
            for (auto n : c)
            {
                if (stabs)
                    for (double s = 0; s < beats; s += 1.0)
                        v.push_back ({ n, t + s + 0.5, 0.4, 90 });
                else
                    v.push_back ({ n, t, beats - 0.05, 90 });
            }
            t += beats;
        }
    }

    inline const std::vector<Loop>& all()
    {
        static std::vector<Loop> loops = []
        {
            std::vector<Loop> L;
            auto add = [&L] (String id, String name, String cat, double len, TrackKind k, String inst, std::vector<LoopNote> n)
            {
                L.push_back ({ id, name, cat, len, std::move (n), k, inst });
            };

            // ---- Drums (GM notes: 36 kick, 38 snare, 39 clap, 42 closed hat, 46 open hat, 49 crash, 51 ride, 70 shaker)
            std::vector<LoopNote> v;
            drums (v, 2, [] (int s, auto& n) { int q = s % 16; if (q % 4 == 0) hit (n, 36, s, 115); if (q == 4 || q == 12) hit (n, 39, s, 110);
                                               if (q % 4 == 2) hit (n, 46, s, 85); if (q % 2 == 1) hit (n, 42, s, 70); });
            add ("d-house", "House Beat", "Drums", 8, TrackKind::drums, {}, v); v.clear();

            drums (v, 2, [] (int s, auto& n) { int q = s % 16; if (q == 0 || q == 7 || q == 10) hit (n, 36, s, 115); if (q == 4 || q == 12) hit (n, 38, s, 120);
                                               if (q % 2 == 0) hit (n, 42, s, q % 4 == 0 ? 100 : 70); });
            add ("d-hiphop", "Hip-Hop Beat", "Drums", 8, TrackKind::drums, {}, v); v.clear();

            drums (v, 2, [] (int s, auto& n) { int q = s % 16; if (q == 0 || q == 8 || q == 10) hit (n, 36, s, 115); if (q == 4 || q == 12) hit (n, 38, s, 120);
                                               if (q % 2 == 0) hit (n, 42, s, 90); if (s == 0) hit (n, 49, s, 110); });
            add ("d-rock", "Rock Beat", "Drums", 8, TrackKind::drums, {}, v); v.clear();

            drums (v, 2, [] (int s, auto& n) { int q = s % 16; if (q == 0 || q == 6 || q == 11 || (s >= 16 && q == 14)) hit (n, 36, s, 120);
                                               if (q == 8) hit (n, 39, s, 120); hit (n, 42, s, q % 2 ? 65 : 100); });
            add ("d-trap", "Trap Beat", "Drums", 8, TrackKind::drums, {}, v); v.clear();

            drums (v, 2, [] (int s, auto& n) { int q = s % 16; if (q == 0 || q == 10) hit (n, 36, s, 115); if (q == 4 || q == 12 || q == 15) hit (n, 38, s, q == 15 ? 80 : 115);
                                               if (q % 2 == 0) hit (n, 51, s, 80); });
            add ("d-funk", "Funk Groove", "Drums", 8, TrackKind::drums, {}, v); v.clear();

            drums (v, 2, [] (int s, auto& n) { int q = s % 16; if (q % 4 == 0) hit (n, 36, s, 110); if (q == 3 || q == 6 || q == 11 || q == 14) hit (n, 38, s, 105);
                                               if (q % 2 == 0) hit (n, 70, s, 70); });
            add ("d-reggaeton", "Reggaeton (Dembow)", "Drums", 8, TrackKind::drums, {}, v); v.clear();

            drums (v, 1, [] (int s, auto& n) { if (s % 4 == 0) hit (n, 36, s, 110); hit (n, 42, s, s % 2 ? 60 : 85); if (s == 4 || s == 12) hit (n, 39, s, 105); });
            add ("d-simple", "Simple Pop Beat", "Drums", 4, TrackKind::drums, {}, v); v.clear();

            // ---- Bass (C minor / A minor friendly lines)
            v = { {36,0,0.9,110},{36,1,0.4,90},{39,1.5,0.4,90},{43,2,0.9,105},{41,3,0.9,100},
                  {32,4,0.9,110},{32,5,0.4,90},{36,5.5,0.4,90},{39,6,0.9,105},{38,7,0.9,100} };
            add ("b-groove", "Groovy Bass (Cm)", "Bass", 8, TrackKind::synth, "Deep Bass", v); v.clear();

            for (int b = 0; b < 4; ++b) { int root[] = { 33, 29, 36, 31 }; for (int i = 0; i < 8; ++i) v.push_back ({ root[b] + (i % 4 == 3 ? 12 : 0), b * 4 + i * 0.5, 0.4, i % 2 ? 85 : 110 }); }
            add ("b-pop", "Driving Bass (Am-F-C-G)", "Bass", 16, TrackKind::synth, "Electric Bass", v); v.clear();

            for (int b = 0; b < 4; ++b) { int root[] = { 33, 29, 36, 31 }; v.push_back ({ root[b], b * 4.0, 3.8, 115 }); }
            add ("b-sub", "Long Sub Bass (Am-F-C-G)", "Bass", 16, TrackKind::synth, "Sub Bass", v); v.clear();

            // ---- Chords
            chords (v, { {57,60,64}, {53,57,60}, {55,60,64}, {55,59,62} }, 4, false);
            add ("c-pop", "Pop Chords (Am-F-C-G)", "Chords", 16, TrackKind::synth, "Piano", v); v.clear();

            chords (v, { {60,64,67}, {55,59,62}, {57,60,64}, {53,57,60} }, 4, false);
            add ("c-axis", "Happy Chords (C-G-Am-F)", "Chords", 16, TrackKind::synth, "Piano", v); v.clear();

            chords (v, { {62,65,69,72}, {55,59,62,65}, {60,64,67,71}, {60,64,67,71} }, 4, false);
            add ("c-jazz", "Jazz ii-V-I (Dm7-G7-Cmaj7)", "Chords", 16, TrackKind::synth, "Soft Keys", v); v.clear();

            chords (v, { {57,60,64}, {53,57,60}, {55,60,64}, {55,59,62} }, 4, true);
            add ("c-stabs", "Offbeat Stabs (Am-F-C-G)", "Chords", 16, TrackKind::synth, "Pluck", v); v.clear();

            chords (v, { {48,55,60,64}, {45,52,57,60}, {41,48,53,57}, {43,50,55,59} }, 8, false);
            add ("c-pad", "Slow Pad (C-Am-F-G)", "Chords", 32, TrackKind::synth, "Warm Pad", v); v.clear();

            chords (v, { {57,60,64}, {55,59,62}, {53,57,60}, {52,56,59} }, 4, false);
            add ("c-strings", "Epic Strings (Am-G-F-E)", "Chords", 16, TrackKind::synth, "Strings", v); v.clear();

            // ---- Melody / arps
            { int arp[] = { 57, 60, 64, 69, 64, 60 }; for (int i = 0; i < 32; ++i) v.push_back ({ arp[i % 6] + (i >= 16 ? -4 : 0), i * 0.5, 0.45, 95 }); }
            add ("m-arp", "Arpeggio (Am-F)", "Melody", 16, TrackKind::synth, "Harp", v); v.clear();

            { int mel[] = { 72, 74, 76, 79, 76, 74, 72, 69 }; double len[] = { 1, 0.5, 0.5, 2, 1, 1, 1.5, 0.5 }; double t = 0;
              for (int r = 0; r < 2; ++r) for (int i = 0; i < 8; ++i) { v.push_back ({ mel[i], t, len[i] - 0.05, 100 }); t += len[i]; } }
            add ("m-lead", "Catchy Lead", "Melody", 16, TrackKind::synth, "Bright Lead", v); v.clear();

            { for (int i = 0; i < 16; ++i) v.push_back ({ (i % 4 == 0) ? 45 : 57 + ((i * 7) % 12), i * 1.0, 0.9, 90 }); }
            add ("m-guitar", "Guitar Picking (Am)", "Melody", 16, TrackKind::synth, "Acoustic Guitar", v); v.clear();
            return L;
        }();
        return loops;
    }

    inline const Loop* find (const String& id)
    {
        for (auto& l : all())
            if (l.id == id) return &l;
        return nullptr;
    }

    // Puts a loop on a track as a new MIDI region starting at `at`.
    inline te::MidiClip* insert (const Loop& loop, te::AudioTrack& track, te::TimePosition at)
    {
        auto& edit = track.edit;
        auto& ts = edit.tempoSequence;
        auto startBeat = ts.toBeats (at);
        auto end = ts.toTime (startBeat + te::BeatDuration::fromBeats (loop.lengthBeats));
        auto um = &edit.getUndoManager();
        um->beginNewTransaction();
        auto mc = track.insertMIDIClip (loop.name, { at, end }, nullptr);
        if (mc == nullptr) return nullptr;
        for (auto& n : loop.notes)
            mc->getSequence().addNote (n.note, te::BeatPosition::fromBeats (n.start), te::BeatDuration::fromBeats (n.length), n.velocity, 0, um);
        return mc.get();
    }
}
} // namespace cadenza
