/*  Cadenza — Copyright (C) 2026 Vakajank-cy. GNU AGPL v3. */
#pragma once
#include "Common.h"

namespace cadenza
{
// How the timeline is shown: zoom, scroll, grid snapping. Shared by the ruler,
// the track lanes and the playhead so they always line up.
class ViewState : public ChangeBroadcaster
{
public:
    ViewState (te::Edit& e, te::SelectionManager& s) : edit (e), selection (s) {}

    te::Edit& edit;
    te::SelectionManager& selection;

    double pixelsPerSecond = 48.0;
    te::TimePosition viewStart = 0s;
    int trackHeight = Theme::defaultTrackH;

    enum class Snap { off, bar, beat, half, quarter };
    Snap snap = Snap::quarter;

    std::function<void (te::MidiClip&)> openEditor;      // double-click a MIDI clip
    std::function<void (te::AudioTrack&)> showInstrument;

    int timeToX (te::TimePosition t) const     { return roundToInt ((t - viewStart).inSeconds() * pixelsPerSecond); }
    te::TimePosition xToTime (double x) const  { return viewStart + te::TimeDuration::fromSeconds (x / pixelsPerSecond); }
    double durationToPixels (te::TimeDuration d) const { return d.inSeconds() * pixelsPerSecond; }

    double gridBeats() const
    {
        switch (snap)
        {
            case Snap::bar:     return (double) edit.tempoSequence.getTimeSig (0)->numerator.get();
            case Snap::beat:    return 1.0;
            case Snap::half:    return 0.5;
            case Snap::quarter: return 0.25;
            case Snap::off:     break;
        }
        return 0.0;
    }

    te::TimePosition snapTime (te::TimePosition t, bool force = false) const
    {
        auto g = gridBeats();
        if (g <= 0.0 && ! force)
            return t < 0s ? 0s : t;
        if (g <= 0.0) g = 0.25;

        auto b = edit.tempoSequence.toBeats (t).inBeats();
        auto snapped = std::round (b / g) * g;
        auto r = edit.tempoSequence.toTime (te::BeatPosition::fromBeats (jmax (0.0, snapped)));
        return r;
    }

    void setZoom (double newPps, double anchorX)
    {
        auto anchorTime = xToTime (anchorX);
        pixelsPerSecond = jlimit (4.0, 2000.0, newPps);
        viewStart = anchorTime - te::TimeDuration::fromSeconds (anchorX / pixelsPerSecond);
        if (viewStart < 0s) viewStart = 0s;
        sendChangeMessage();
    }

    void scrollBy (double pixels)
    {
        viewStart = viewStart + te::TimeDuration::fromSeconds (pixels / pixelsPerSecond);
        if (viewStart < 0s) viewStart = 0s;
        sendChangeMessage();
    }

    void ensureVisible (te::TimePosition t, int width)
    {
        auto x = timeToX (t);
        if (x < 0 || x > width - 40)
        {
            viewStart = t - te::TimeDuration::fromSeconds ((double) width * 0.1 / pixelsPerSecond);
            if (viewStart < 0s) viewStart = 0s;
            sendChangeMessage();
        }
    }
};
} // namespace cadenza
