/*  Cadenza — a free, open-source music studio.
    Copyright (C) 2026 Vakajank-cy. Licensed under the GNU AGPL v3 (see LICENSE).

    Built on Tracktion Engine and JUCE. Parts of the arrange view are adapted
    from the Tracktion Engine examples (GPLv3).
*/
#pragma once

#include <JuceHeader.h>

namespace te = tracktion;
using namespace std::literals;
using namespace juce;

namespace cadenza
{
//==============================================================================
// Colours and sizes used everywhere
namespace Theme
{
    const Colour bg        { 0xff161618 };   // window background
    const Colour panel     { 0xff202023 };   // toolbars, headers
    const Colour panelHi   { 0xff2a2a2e };
    const Colour lane      { 0xff1b1b1e };   // arrange lanes
    const Colour laneAlt   { 0xff1e1e21 };
    const Colour grid      { 0xff2c2c31 };
    const Colour gridBar   { 0xff3a3a40 };
    const Colour text      { 0xffececf0 };
    const Colour textDim   { 0xff9a9aa3 };
    const Colour textFaint { 0xff5e5e66 };
    const Colour accent    { 0xff8b6cff };   // Cadenza violet
    const Colour accent2   { 0xff2ee6c5 };   // teal
    const Colour record    { 0xffff453a };
    const Colour mute      { 0xffffb020 };
    const Colour solo      { 0xff2ec7ff };
    const Colour playhead  { 0xffffffff };
    const Colour loop      { 0xff3d8bff };

    inline Colour trackColour (int index)
    {
        static const Colour palette[] = {
            Colour (0xff8b6cff), Colour (0xff2ee6c5), Colour (0xffff7a59), Colour (0xff4da3ff),
            Colour (0xffffc542), Colour (0xffff5c9a), Colour (0xff7bd389), Colour (0xffb78cff),
            // 1.3: eight more
            Colour (0xffff4d4d), Colour (0xffff9f1c), Colour (0xffd4e157), Colour (0xff26c6da),
            Colour (0xff5c6bc0), Colour (0xffec407a), Colour (0xffa1887f), Colour (0xffb0bec5)
        };
        return palette[(size_t) (index % (int) std::size (palette))];
    }

    constexpr int numTrackColours = 16;
    constexpr int headerWidth   = 230;
    constexpr int rulerHeight   = 30;
    constexpr int transportH    = 58;
    constexpr int defaultTrackH = 78;
}

//==============================================================================
// What a track is used for. Stored on the track's state so it survives saving.
enum class TrackKind { audio, synth, drums, bus };

inline const Identifier kindID ("cadenzaKind");
inline const Identifier colourIndexID ("cadenzaColour");

inline TrackKind getKind (te::Track& t)
{
    auto s = t.state.getProperty (kindID).toString();
    if (s == "synth") return TrackKind::synth;
    if (s == "drums") return TrackKind::drums;
    if (s == "bus")   return TrackKind::bus;
    return TrackKind::audio;
}

inline bool isInstrument (te::Track& t)   { auto k = getKind (t); return k == TrackKind::synth || k == TrackKind::drums; }
inline bool isBus (te::Track& t)          { return getKind (t) == TrackKind::bus; }

// Track groups: tracks with the same group number move their faders, mutes and solos together.
inline const Identifier groupID ("cadenzaGroup");
inline int groupOf (te::Track& t)         { return (int) t.state.getProperty (groupID, 0); }

template <typename Fn>
inline void forGroup (te::AudioTrack& t, Fn&& fn)
{
    const int g = groupOf (t);
    if (g == 0) { fn (t); return; }
    for (auto other : te::getAudioTracks (t.edit))
        if (groupOf (*other) == g) fn (*other);
}

inline int busNumberOf (te::Track& t)
{
    for (auto p : t.pluginList.getPlugins())
        if (auto r = dynamic_cast<te::AuxReturnPlugin*> (p))
            return r->busNumber.get();
    return -1;
}

inline Colour colourFor (te::Track& t)
{
    return Theme::trackColour ((int) t.state.getProperty (colourIndexID, 0));
}

// 1.3: a region can have its own colour (-1 or missing = the track's colour)
inline const Identifier clipColourID ("cadenzaClipColour");
inline Colour colourFor (te::Clip& c)
{
    const int i = (int) c.state.getProperty (clipColourID, -1);
    if (i >= 0) return Theme::trackColour (i);
    if (auto t = c.getTrack()) return colourFor (*t);
    return c.getColour();
}

// Friendly names for Tracktion's built-in plugins.
inline String displayName (te::Plugin& p)
{
    auto n = p.getName();
    if (dynamic_cast<te::FourOscPlugin*> (&p))    return "Cadenza Synth";
    if (dynamic_cast<te::SamplerPlugin*> (&p))
    {
        auto inst = p.state.getProperty ("cadenzaInstrument").toString();
        return inst.isEmpty() || inst == "Drum Kit" ? String ("Cadenza Drum Kit") : inst;
    }
    if (n == "4-Band Equaliser")                  return "EQ";
    if (n == "Compressor/Limiter")                return "Compressor";
    return n;
}

//==============================================================================
class FlaggedAsyncUpdater : public AsyncUpdater
{
public:
    void markAndUpdate (bool& flag)     { flag = true; triggerAsyncUpdate(); }

    bool compareAndReset (bool& flag) noexcept
    {
        if (! flag)
            return false;

        flag = false;
        return true;
    }
};

//==============================================================================
namespace Helpers
{
    inline te::AudioTrack* trackFor (te::Clip& c)   { return dynamic_cast<te::AudioTrack*> (c.getTrack()); }

    inline bool isTrackArmed (te::AudioTrack& t)
    {
        for (auto in : t.edit.getAllInputDevices())
            if (te::isOnTargetTrack (*in, t, 0))
                return in->isRecordingEnabled (t.itemID);
        return false;
    }

    inline void armTrack (te::AudioTrack& t, bool arm)
    {
        for (auto in : t.edit.getAllInputDevices())
            if (te::isOnTargetTrack (*in, t, 0))
                in->setRecordingEnabled (t.itemID, arm);
    }

    inline bool trackHasInput (te::AudioTrack& t)
    {
        for (auto in : t.edit.getAllInputDevices())
            if (te::isOnTargetTrack (*in, t, 0))
                return true;
        return false;
    }

    inline String formatBarsBeats (te::Edit& edit, te::TimePosition t)
    {
        auto bb = edit.tempoSequence.toBarsAndBeats (t);
        auto beat = bb.beats.inBeats();
        return String (bb.bars + 1) + "." + String ((int) beat + 1) + "."
                 + String ((int) (std::fmod (beat, 1.0) * 4.0) + 1);
    }

    inline String formatTime (te::TimePosition t)
    {
        auto ms = roundToInt (t.inSeconds() * 1000.0);
        return String::formatted ("%02d:%02d.%03d", ms / 60000, (ms / 1000) % 60, ms % 1000);
    }

    inline float gainToSlider (float db)   { return db <= -60.0f ? 0.0f : std::pow ((db + 60.0f) / 66.0f, 2.0f); }
}
} // namespace cadenza
