/*  Cadenza — Copyright (C) 2026 Vakajank-cy. GNU AGPL v3.
    1.3: editing tools that work on the whole song: copy and paste regions, insert and delete bars,
    merge and repeat regions, normalize audio, duplicate and move tracks, MIDI export, song info. */
#pragma once
#include "Common.h"
#include "ClipTools.h"

namespace cadenza::edittools
{
//==============================================================================
// Region clipboard (copy / cut / paste)
struct RegionClipboard
{
    struct Item { ValueTree state; te::TimeDuration offset; int trackOffset = 0; };
    std::vector<Item> items;
    bool isEmpty() const { return items.empty(); }

    static RegionClipboard& get() { static RegionClipboard c; return c; }
};

inline int trackIndex (te::Edit& e, te::Track* t)  { return te::getAudioTracks (e).indexOf (dynamic_cast<te::AudioTrack*> (t)); }

inline bool copyClips (te::Edit& e, const Array<te::Clip*>& clips)
{
    if (clips.isEmpty()) return false;
    auto& cb = RegionClipboard::get();
    cb.items.clear();
    auto first = clips.getFirst()->getPosition().getStart();
    int firstTrack = 1 << 30;
    for (auto c : clips)
    {
        first = jmin (first, c->getPosition().getStart());
        firstTrack = jmin (firstTrack, trackIndex (e, c->getTrack()));
    }
    for (auto c : clips)
    {
        c->flushStateToValueTree();
        cb.items.push_back ({ c->state.createCopy(), c->getPosition().getStart() - first, trackIndex (e, c->getTrack()) - firstTrack });
    }
    return true;
}

/** Pastes at `at` starting on `target` (other tracks keep their distance below it). Returns the new clips. */
inline Array<te::Clip*> pasteClips (te::Edit& e, te::AudioTrack& target, te::TimePosition at)
{
    Array<te::Clip*> made;
    auto tracks = te::getAudioTracks (e);
    const int base = tracks.indexOf (&target);
    for (auto& item : RegionClipboard::get().items)
    {
        auto* t = tracks[jlimit (0, tracks.size() - 1, base + item.trackOffset)];
        if (t == nullptr) continue;
        const bool isMidi = item.state.hasType (te::IDs::MIDICLIP);
        if (isMidi && ! isInstrument (*t)) t = &target;
        if (isMidi && ! isInstrument (*t)) continue;
        auto v = item.state.createCopy();
        te::EditItemID::remapIDs (v, nullptr, e);
        if (auto c = t->insertClipWithState (v))
        {
            c->setStart (at + item.offset, false, true);
            made.add (c);
        }
    }
    return made;
}

//==============================================================================
/** Puts copies of the region straight after it. */
inline int repeatClip (te::Clip& c, int times)
{
    te::Clip* last = &c;
    int made = 0;
    for (int i = 0; i < times; ++i)
        if (auto copy = te::duplicateClip (*last))
        {
            copy->setStart (last->getPosition().getEnd(), false, true);
            last = copy.get();
            ++made;
        }
    return made;
}

/** Joins MIDI regions on the same track into the first one. */
inline te::MidiClip* mergeMidiClips (Array<te::MidiClip*> clips)
{
    if (clips.size() < 2) return nullptr;
    std::sort (clips.begin(), clips.end(), [] (auto* a, auto* b) { return a->getPosition().getStart() < b->getPosition().getStart(); });
    auto* first = clips.getFirst();
    for (auto c : clips)
        if (c->getTrack() != first->getTrack()) return nullptr;

    auto* um = &first->edit.getUndoManager();
    auto end = first->getPosition().getEnd();
    for (auto c : clips) end = jmax (end, c->getPosition().getEnd());
    first->setEnd (end, false);

    for (int i = 1; i < clips.size(); ++i)
    {
        auto* c = clips[i];
        for (auto n : c->getSequence().getNotes())
        {
            auto s = c->getTimeOfContentBeat (n->getStartBeat());
            if (s < c->getPosition().getStart() - 0.0001s || s >= c->getPosition().getEnd()) continue;
            auto beat = first->getContentBeatAtTime (s);
            first->getSequence().addNote (n->getNoteNumber(), beat, n->getLengthBeats(), n->getVelocity(), n->getColour(), um);
        }
        c->removeFromParent();
    }
    return first;
}

/** Sets the region's gain so its loudest peak reaches `targetDb`. Returns the gain in dB, or nothing. */
inline std::optional<float> normalize (te::AudioClipBase& ac, float targetDb = -0.3f)
{
    auto file = ac.getAudioFile().getFile();
    std::unique_ptr<AudioFormatReader> r (ac.edit.engine.getAudioFileFormatManager().readFormatManager.createReaderFor (file));
    if (r == nullptr) return {};
    auto pos = ac.getPosition();
    const double speed = ac.getSpeedRatio();
    auto from = (int64) (pos.offset.inSeconds() * speed * r->sampleRate);
    auto num = (int64) (pos.getLength().inSeconds() * speed * r->sampleRate);
    num = jmin (num, r->lengthInSamples - from);
    if (num <= 0) return {};
    const int ch = (int) jmax (1u, r->numChannels);
    std::vector<Range<float>> levels ((size_t) ch);
    r->readMaxLevels (from, num, levels.data(), ch);
    float peak = 0.0f;
    for (auto& l : levels) peak = jmax (peak, std::abs (l.getStart()), std::abs (l.getEnd()));
    if (peak < 1.0e-5f) return {};
    const float db = jlimit (-30.0f, 24.0f, targetDb - Decibels::gainToDecibels (peak));
    ac.setGainDB (db);
    return db;
}

/** Changes the pitch of an audio region (in semitones) without changing its speed. */
inline void setAudioPitch (te::AudioClipBase& ac, float semitones)
{
    if (ac.getTimeStretchMode() == te::TimeStretcher::disabled)
        ac.setTimeStretchMode (te::TimeStretcher::soundtouchBetter);
    ac.setPitchChange (semitones);
}

//==============================================================================
inline Array<te::ClipTrack*> clipTracks (te::Edit& e)
{
    Array<te::ClipTrack*> out;
    for (auto t : te::getAudioTracks (e)) out.add (t);
    if (auto mt = e.getMarkerTrack()) out.add (mt);
    return out;
}

/** Moves everything at or after `at` later, making room for new bars. */
inline int insertTime (te::Edit& e, te::TimePosition at, te::TimeDuration length)
{
    int moved = 0;
    for (auto ct : clipTracks (e))
    {
        if (auto c = ct->getClips().size() > 0 ? ct : nullptr)
            for (auto clip : c->getClips())
                if (clip->getPosition().time.contains (at) && clip->getPosition().getStart() < at)
                    c->splitClip (*clip, at);
        for (auto clip : ct->getClips())
            if (clip->getPosition().getStart() >= at - 0.0001s)
            {
                clip->setStart (clip->getPosition().getStart() + length, false, true);
                ++moved;
            }
    }
    return moved;
}

/** Removes everything between `from` and `to` and pulls the rest of the song in. */
inline int deleteTime (te::Edit& e, te::TimeRange range)
{
    int changed = 0;
    for (auto ct : clipTracks (e))
    {
        for (auto edge : { range.getStart(), range.getEnd() })
            for (auto clip : ct->getClips())
                if (clip->getPosition().getStart() < edge && clip->getPosition().getEnd() > edge)
                    ct->splitClip (*clip, edge);

        for (auto clip : ct->getClips())
        {
            auto s = clip->getPosition().getStart();
            if (s >= range.getStart() - 0.0001s && clip->getPosition().getEnd() <= range.getEnd() + 0.0001s)
            {
                clip->removeFromParent();
                ++changed;
            }
        }
        for (auto clip : ct->getClips())
            if (clip->getPosition().getStart() >= range.getEnd() - 0.0001s)
            {
                clip->setStart (clip->getPosition().getStart() - range.getLength(), false, true);
                ++changed;
            }
    }
    return changed;
}

inline te::TimeDuration barLength (te::Edit& e, te::TimePosition at)
{
    auto& ts = e.tempoSequence;
    auto b = ts.toBeats (at);
    return ts.toTime (b + te::BeatDuration::fromBeats ((double) ts.getTimeSig (0)->numerator.get())) - at;
}

inline te::TimePosition barStart (te::Edit& e, te::TimePosition t)
{
    auto& ts = e.tempoSequence;
    const double bpb = jmax (1, ts.getTimeSig (0)->numerator.get());
    return ts.toTime (te::BeatPosition::fromBeats (std::floor (ts.toBeats (t).inBeats() / bpb + 1e-6) * bpb));
}

//==============================================================================
// Tracks
inline te::AudioTrack* duplicateTrack (te::AudioTrack& t)
{
    auto copy = t.edit.copyTrack (&t, te::TrackInsertPoint (t, false));
    auto* at = dynamic_cast<te::AudioTrack*> (copy.get());
    if (at != nullptr) at->setName (t.getName() + " " + TRANS ("copy"));
    return at;
}

inline bool moveTrack (te::AudioTrack& t, bool up)
{
    auto tracks = te::getAudioTracks (t.edit);
    const int i = tracks.indexOf (&t);
    auto* other = tracks[up ? i - 1 : i + 1];
    if (other == nullptr) return false;
    t.edit.moveTrack (&t, te::TrackInsertPoint (*other, up));
    return true;
}

inline void resetVolumeAndPan (te::AudioTrack& t)
{
    if (auto vp = t.getVolumePlugin()) { vp->setVolumeDb (0.0f); vp->setPan (0.0f); }
}

//==============================================================================
/** Writes every MIDI region as a standard MIDI file (one MIDI track per Cadenza track, drums on channel 10). */
inline int exportMidi (te::Edit& e, const File& out)
{
    constexpr int ppq = 960;
    auto& ts = e.tempoSequence;
    MidiFile mf;
    mf.setTicksPerQuarterNote (ppq);

    MidiMessageSequence meta;
    meta.addEvent (MidiMessage::tempoMetaEvent (roundToInt (60000000.0 / ts.getTempo (0)->getBpm())), 0);
    auto sig = ts.getTimeSig (0);
    meta.addEvent (MidiMessage::timeSignatureMetaEvent (sig->numerator.get(), sig->denominator.get()), 0);
    mf.addTrack (meta);

    int notes = 0;
    for (auto t : te::getAudioTracks (e))
    {
        if (t->isMuted (false)) continue;
        MidiMessageSequence seq;
        const int ch = getKind (*t) == TrackKind::drums ? 10 : 1;
        auto name = MidiMessage::textMetaEvent (3, t->getName());
        seq.addEvent (name, 0);
        for (auto c : t->getClips())
            if (auto mc = dynamic_cast<te::MidiClip*> (c); mc != nullptr && ! mc->isMuted())
                for (auto n : mc->getSequence().getNotes())
                {
                    auto s = mc->getTimeOfContentBeat (n->getStartBeat());
                    auto en = jmin (mc->getTimeOfContentBeat (n->getEndBeat()), mc->getPosition().getEnd());
                    if (s < mc->getPosition().getStart() - 0.0001s || s >= mc->getPosition().getEnd()) continue;
                    const double b1 = ts.toBeats (s).inBeats() * ppq, b2 = ts.toBeats (en).inBeats() * ppq;
                    seq.addEvent (MidiMessage::noteOn (ch, n->getNoteNumber(), (uint8) n->getVelocity()), b1);
                    seq.addEvent (MidiMessage::noteOff (ch, n->getNoteNumber()), jmax (b1 + 1.0, b2));
                    ++notes;
                }
        if (seq.getNumEvents() > 1)
        {
            seq.sort();
            seq.updateMatchedPairs();
            mf.addTrack (seq);
        }
    }
    if (notes == 0) return 0;
    out.deleteFile();
    FileOutputStream os (out);
    return os.openedOk() && mf.writeTo (os, 1) ? notes : 0;
}

//==============================================================================
inline String songInfo (te::Edit& e)
{
    int audio = 0, inst = 0, buses = 0, midiRegions = 0, audioRegions = 0, notes = 0, fx = 0;
    for (auto t : te::getAudioTracks (e))
    {
        if (isBus (*t)) ++buses; else if (isInstrument (*t)) ++inst; else ++audio;
        for (auto c : t->getClips())
        {
            if (auto mc = dynamic_cast<te::MidiClip*> (c)) { ++midiRegions; notes += mc->getSequence().getNumNotes(); }
            else ++audioRegions;
        }
        for (auto p : t->pluginList.getPlugins())
            if (! p->isSynth() && ! dynamic_cast<te::VolumeAndPanPlugin*> (p) && ! dynamic_cast<te::LevelMeterPlugin*> (p)
                && ! dynamic_cast<te::AuxSendPlugin*> (p) && ! dynamic_cast<te::AuxReturnPlugin*> (p))
                ++fx;
    }
    auto len = e.getLength();
    auto& ts = e.tempoSequence;
    const double bars = ts.toBeats (te::TimePosition() + len).inBeats() / jmax (1, ts.getTimeSig (0)->numerator.get());
    String s;
    s << TRANS ("Length") << ": " << Helpers::formatTime (te::TimePosition() + len).dropLastCharacters (4) << "  (" << String (bars, 1) << " " << TRANS ("bars") << ")\n"
      << TRANS ("Tempo") << ": " << String (ts.getTempo (0)->getBpm(), 1) << " BPM,  " << ts.getTimeSig (0)->getStringTimeSig() << "\n\n"
      << TRANS ("Instrument tracks") << ": " << inst << "\n"
      << TRANS ("Audio tracks") << ": " << audio << "\n"
      << TRANS ("FX buses") << ": " << buses << "\n"
      << TRANS ("MIDI regions") << ": " << midiRegions << "  (" << notes << " " << TRANS ("notes") << ")\n"
      << TRANS ("Audio regions") << ": " << audioRegions << "\n"
      << TRANS ("Effects") << ": " << fx << "\n"
      << TRANS ("Markers") << ": " << tools::markers (e).size();
    return s;
}

//==============================================================================
/** A brick-wall limiter on the master channel, so exports never clip. */
inline te::Plugin* findMasterLimiter (te::Edit& e)
{
    for (auto p : e.getMasterPluginList().getPlugins())
        if (p->state.getProperty ("cadenzaLimiter", false)) return p;
    return nullptr;
}

inline bool toggleMasterLimiter (te::Edit& e)
{
    if (auto p = findMasterLimiter (e)) { p->deleteFromParent(); return false; }
    auto p = e.getPluginCache().createNewPlugin (te::CompressorPlugin::xmlTypeName, {});
    if (p == nullptr) return false;
    p->state.setProperty ("cadenzaLimiter", true, nullptr);
    if (auto comp = dynamic_cast<te::CompressorPlugin*> (p.get()))
    {
        comp->setThreshold (Decibels::decibelsToGain (-1.0f));
        comp->setRatio (0.05f);   // about 20:1
        comp->attackMs.setParameter (1.0f, sendNotification);
        comp->releaseMs.setParameter (80.0f, sendNotification);
    }
    e.getMasterPluginList().insertPlugin (p, 0, nullptr);
    return true;
}

//==============================================================================
/** A random but musical drum pattern over `steps` sixteenth notes. */
inline std::vector<std::pair<int, int>> randomDrumPattern (int steps, int64 seed)   // (step, note), velocity is chosen by the caller
{
    Random r (seed != 0 ? seed : Time::currentTimeMillis());
    std::vector<std::pair<int, int>> hits;
    const bool sixteenthHats = r.nextBool();
    for (int st = 0; st < steps; ++st)
    {
        const int s = st % 16;
        if (s == 0 || (s % 4 == 0 && r.nextFloat() < 0.3f) || (s % 2 == 0 && r.nextFloat() < 0.15f)) hits.push_back ({ st, 36 });
        if (s == 4 || s == 12 || (s % 2 == 1 && r.nextFloat() < 0.07f)) hits.push_back ({ st, r.nextFloat() < 0.3f ? 39 : 38 });
        if (sixteenthHats ? true : s % 2 == 0) hits.push_back ({ st, (s == 14 && r.nextFloat() < 0.5f) ? 46 : 42 });
        if (st == 0 && r.nextFloat() < 0.5f) hits.push_back ({ st, 49 });
    }
    return hits;
}
} // namespace cadenza::edittools
