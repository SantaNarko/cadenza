/*  Cadenza — Copyright (C) 2026 Vakajank-cy. GNU AGPL v3. */
#pragma once
#include "Common.h"
#include "Session.h"
#include "ViewState.h"

namespace cadenza
{
// A round transport button that draws its own icon.
class IconButton : public Button
{
public:
    enum class Icon { toStart, play, stop, record, cycle, metronome, mixer, editor, keyboard, follow, library };

    IconButton (Icon i, String tip) : Button (tip), icon (i) { setTooltip (tip); }
    Colour onColour = Theme::accent;

    void paintButton (Graphics& g, bool over, bool down) override
    {
        auto r = getLocalBounds().toFloat().reduced (1.5f);
        const bool on = getToggleState();
        g.setColour (on ? onColour.withAlpha (0.9f) : Theme::panelHi.brighter (over ? 0.08f : 0.0f).brighter (down ? 0.1f : 0.0f));
        g.fillRoundedRectangle (r, 7.0f);

        auto c = r.getCentre();
        auto s = jmin (r.getWidth(), r.getHeight()) * 0.22f;
        g.setColour (on ? Colours::white : (icon == Icon::record ? Theme::record : Theme::text));
        Path p;
        switch (icon)
        {
            case Icon::play:
                if (on) { p.addRectangle (c.x - s, c.y - s, s * 0.7f, s * 2); p.addRectangle (c.x + s * 0.3f, c.y - s, s * 0.7f, s * 2); }
                else p.addTriangle (c.x - s * 0.8f, c.y - s * 1.1f, c.x - s * 0.8f, c.y + s * 1.1f, c.x + s * 1.2f, c.y);
                break;
            case Icon::stop:     p.addRectangle (c.x - s * 0.9f, c.y - s * 0.9f, s * 1.8f, s * 1.8f); break;
            case Icon::record:   p.addEllipse (c.x - s, c.y - s, s * 2, s * 2); break;
            case Icon::toStart:
                p.addRectangle (c.x - s * 1.2f, c.y - s, s * 0.35f, s * 2);
                p.addTriangle (c.x + s, c.y - s, c.x + s, c.y + s, c.x - s * 0.7f, c.y);
                break;
            case Icon::cycle:
            {
                Path arc; arc.addCentredArc (c.x, c.y, s * 1.1f, s * 0.8f, 0, 0.6f, MathConstants<float>::twoPi - 0.2f, true);
                g.strokePath (arc, PathStrokeType (1.8f));
                p.addTriangle (c.x + s * 0.7f, c.y - s * 1.2f, c.x + s * 1.3f, c.y - s * 0.6f, c.x + s * 0.4f, c.y - s * 0.4f);
                break;
            }
            case Icon::metronome:
                p.addTriangle (c.x - s, c.y + s * 1.1f, c.x + s, c.y + s * 1.1f, c.x, c.y - s * 1.2f);
                g.fillPath (p); p.clear();
                g.setColour (on ? onColour : Theme::panelHi);
                g.drawLine (c.x, c.y + s * 0.6f, c.x + s * 0.9f, c.y - s * 0.9f, 1.8f);
                break;
            case Icon::mixer:
                for (int i = 0; i < 3; ++i)
                {
                    auto x = c.x - s + (float) i * s;
                    g.drawLine (x, c.y - s * 1.1f, x, c.y + s * 1.1f, 1.4f);
                    p.addRectangle (x - 2.5f, c.y + (i == 1 ? -s * 0.5f : s * 0.3f), 5.0f, 3.0f);
                }
                break;
            case Icon::editor:
                for (int i = 0; i < 3; ++i)
                    p.addRoundedRectangle (c.x - s + (float) (i % 2) * s * 0.6f, c.y - s + (float) i * s * 0.75f, s * 1.2f, s * 0.45f, 1.0f);
                break;
            case Icon::keyboard:
                g.drawRoundedRectangle (c.x - s * 1.3f, c.y - s * 0.8f, s * 2.6f, s * 1.6f, 2.0f, 1.4f);
                for (int i = 1; i < 4; ++i)
                    p.addRectangle (c.x - s * 1.3f + (float) i * s * 0.65f - 1.0f, c.y - s * 0.8f, 2.0f, s * 0.9f);
                break;
            case Icon::library:
                for (int i = 0; i < 3; ++i)
                    p.addRoundedRectangle (c.x - s * 1.1f + (float) i * s * 0.8f, c.y - s * 1.1f + (i == 2 ? s * 0.25f : 0.0f), s * 0.55f, s * (i == 2 ? 1.95f : 2.2f), 1.0f);
                break;
            case Icon::follow:
                p.addTriangle (c.x - s, c.y - s, c.x - s, c.y + s, c.x + s * 0.2f, c.y);
                p.addRectangle (c.x + s * 0.4f, c.y - s, 2.0f, s * 2.0f);
                break;
        }
        g.fillPath (p);
    }

private:
    Icon icon;
};

//==============================================================================
// The "LCD" in the middle: position in bars/beats and time, tempo, signature.
class Display : public Component, private Timer
{
public:
    Display (te::Edit& e) : edit (e)
    {
        bpm.setSliderStyle (Slider::LinearBarVertical);
        bpm.setRange (30.0, 300.0, 0.1);
        bpm.setTextBoxStyle (Slider::TextBoxBelow, false, 70, 20);
        bpm.setColour (Slider::trackColourId, Colours::transparentBlack);
        bpm.setColour (Slider::textBoxTextColourId, Theme::text);
        bpm.setMouseDragSensitivity (400);
        bpm.setTooltip (TRANS ("Tempo - drag up/down or double-click to type"));
        bpm.onValueChange = [this] { edit.tempoSequence.getTempo (0)->setBpm (bpm.getValue()); };
        addAndMakeVisible (bpm);

        sig.addItemList ({ "4/4", "3/4", "2/4", "5/4", "6/8", "7/8", "12/8" }, 1);
        sig.onChange = [this] { edit.tempoSequence.getTimeSig (0)->setStringTimeSig (sig.getText()); };
        sig.setTooltip (TRANS ("Time signature"));
        addAndMakeVisible (sig);

        tap.setTooltip (TRANS ("Tap tempo - click in time with the music"));
        tap.onClick = [this] { tapTempo(); };
        addAndMakeVisible (tap);

        startTimerHz (25);
        timerCallback();
    }

    void paint (Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour (Colour (0xff0e0e10));
        g.fillRoundedRectangle (r, 8.0f);
        g.setColour (Theme::grid);
        g.drawRoundedRectangle (r.reduced (0.5f), 8.0f, 1.0f);

        auto area = getLocalBounds().reduced (12, 4);
        auto pos = area.removeFromLeft (120);
        g.setColour (Theme::accent2);
        g.setFont (FontOptions (Font::getDefaultMonospacedFontName(), 22.0f, Font::bold));
        g.drawText (barsBeats, pos.removeFromTop (28), Justification::centredLeft);
        g.setColour (Theme::textDim);
        g.setFont (FontOptions (Font::getDefaultMonospacedFontName(), 12.5f, Font::plain));
        g.drawText (time, pos, Justification::centredLeft);

        g.setFont (FontOptions (9.5f, Font::bold));
        g.setColour (Theme::textFaint);
        g.drawText (TRANS ("BPM"), bpm.getBounds().withY (4).withHeight (10), Justification::centred);
        g.drawText (TRANS ("TIME"), sig.getBounds().withY (4).withHeight (10), Justification::centred);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (8, 4);
        r.removeFromLeft (124);
        sig.setBounds (r.removeFromRight (70).withTrimmedTop (14).withSizeKeepingCentre (70, 24));
        r.removeFromRight (6);
        tap.setBounds (r.removeFromRight (38).withTrimmedTop (14).withSizeKeepingCentre (38, 22));
        r.removeFromRight (2);
        bpm.setBounds (r.removeFromRight (70).withTrimmedTop (12));
    }

private:
    te::Edit& edit;
    Slider bpm;
    ComboBox sig;
    TextButton tap { "TAP" };
    std::vector<double> taps;
    String barsBeats, time;

    // average of the last few taps; a pause of 2 seconds starts again
    void tapTempo()
    {
        const double now = Time::getMillisecondCounterHiRes();
        if (! taps.empty() && now - taps.back() > 2000.0) taps.clear();
        taps.push_back (now);
        if (taps.size() > 8) taps.erase (taps.begin());
        if (taps.size() < 2) return;
        const double avg = (taps.back() - taps.front()) / (double) (taps.size() - 1);
        const double newBpm = jlimit (30.0, 300.0, std::round (600000.0 / avg) / 10.0);
        if (taps.size() == 2) edit.getUndoManager().beginNewTransaction (TRANS ("Tap tempo"));
        edit.tempoSequence.getTempo (0)->setBpm (newBpm);
        bpm.setValue (newBpm, dontSendNotification);
    }

    void timerCallback() override
    {
        auto p = edit.getTransport().getPosition();
        auto bb = Helpers::formatBarsBeats (edit, p);
        auto tm = Helpers::formatTime (p);
        if (bb != barsBeats || tm != time) { barsBeats = bb; time = tm; repaint(); }

        if (! bpm.isMouseButtonDown() && ! bpm.isMouseOverOrDragging())
            bpm.setValue (edit.tempoSequence.getTempo (0)->getBpm(), dontSendNotification);
        auto ts = edit.tempoSequence.getTimeSig (0);
        auto s = String (ts->numerator.get()) + "/" + String (ts->denominator.get());
        if (sig.getText() != s) sig.setText (s, dontSendNotification);
    }
};

//==============================================================================
class TransportBar : public Component, private Timer
{
public:
    TransportBar (Session& s, ViewState& v) : session (s), vs (v), display (*s.getEdit())
    {
        auto& edit = *session.getEdit();
        for (auto* b : { &toStart, &play, &stop, &record, &cycle, &metronome, &library, &mixer, &editor, &keys, &follow })
            addAndMakeVisible (b);
        addAndMakeVisible (display);

        record.onColour = Theme::record;
        cycle.onColour = Theme::loop;
        metronome.onColour = Theme::accent2.darker (0.3f);

        toStart.onClick = [this] { session.getEdit()->getTransport().setPosition (0s); };
        play.onClick = [this] { togglePlay(); };
        stop.onClick = [this] { auto& t = session.getEdit()->getTransport(); if (t.isPlaying()) t.stop (false, false); else t.setPosition (0s); };
        record.onClick = [this] { toggleRecord(); };
        cycle.onClick = [this]
        {
            auto& t = session.getEdit()->getTransport();
            if (t.getLoopRange().getLength() <= 0s)
                t.setLoopRange ({ 0s, session.getEdit()->tempoSequence.toTime (te::BeatPosition::fromBeats (16.0)) });
            t.looping = ! t.looping.get();
        };
        metronome.onClick = [this] { auto& e = *session.getEdit(); e.clickTrackEnabled = ! e.clickTrackEnabled.get(); };
        mixer.setClickingTogglesState (false);
        library.setClickingTogglesState (false);
        editor.setClickingTogglesState (false);
        follow.setToggleState (true, dontSendNotification);
        follow.setClickingTogglesState (true);

        snap.addItemList ({ TRANS ("Snap: Off"), TRANS ("Snap: Bar"), TRANS ("Snap: Beat"), TRANS ("Snap: 1/8"), TRANS ("Snap: 1/16") }, 1);
        snap.setSelectedId (5, dontSendNotification);
        snap.onChange = [this] { vs.snap = (ViewState::Snap) (snap.getSelectedId() - 1); };
        addAndMakeVisible (snap);

        master.setSliderStyle (Slider::LinearHorizontal);
        master.setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
        master.setRange (-60.0, 6.0, 0.1);
        master.setSkewFactorFromMidPoint (-12.0);
        master.setDoubleClickReturnValue (true, 0.0);
        master.setTooltip (TRANS ("Master volume"));
        master.onValueChange = [this] { if (auto mv = session.getEdit()->getMasterVolumePlugin()) mv->setVolumeDb ((float) master.getValue()); };
        addAndMakeVisible (master);
        ignoreUnused (edit);
        startTimerHz (10);
    }

    IconButton library { IconButton::Icon::library, TRANS ("Library: loops and files (Y)") },
               mixer { IconButton::Icon::mixer, TRANS ("Mixer (X)") }, editor { IconButton::Icon::editor, TRANS ("Piano Roll (E)") },
               keys { IconButton::Icon::keyboard, TRANS ("Musical typing keyboard (K)") },
               follow { IconButton::Icon::follow, TRANS ("Follow playhead") };

    void togglePlay()
    {
        auto& t = session.getEdit()->getTransport();
        if (t.isPlaying()) t.stop (false, false);
        else t.play (false);
    }

    void toggleRecord()
    {
        auto& edit = *session.getEdit();
        auto& t = edit.getTransport();
        if (t.isRecording())
        {
            t.stop (true, false);
            return;
        }

        // nothing armed? arm the selected track so Record "just works"
        bool anyArmed = false;
        for (auto at : te::getAudioTracks (edit))
            anyArmed = anyArmed || Helpers::isTrackArmed (*at);
        if (! anyArmed)
            if (auto at = session.selectedTrack())
                session.setArmed (*at, true);

        t.record (false);
    }

    void paint (Graphics& g) override
    {
        g.fillAll (Theme::panel);
        g.setColour (Colours::black.withAlpha (0.5f));
        g.drawHorizontalLine (getHeight() - 1, 0, (float) getWidth());

        // logo
        g.setColour (Theme::accent);
        g.setFont (FontOptions (19.0f, Font::bold));
        g.drawText (TRANS ("Cadenza"), 16, 0, 110, getHeight(), Justification::centredLeft);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (10, 9);
        r.removeFromLeft (100);
        const int bs = r.getHeight();
        for (auto* b : { &library, &mixer, &editor, &keys })
        {
            b->setBounds (r.removeFromLeft (bs));
            r.removeFromLeft (5);
        }

        auto right = r.removeFromRight (290);
        snap.setBounds (right.removeFromLeft (120).withSizeKeepingCentre (120, 28));
        right.removeFromLeft (10);
        follow.setBounds (right.removeFromLeft (bs));
        right.removeFromLeft (10);
        master.setBounds (right);

        auto centre = r.withSizeKeepingCentre (jmin (r.getWidth(), 6 * (bs + 5) + 330), r.getHeight());
        for (auto* b : { &toStart, &stop, &play, &record, &cycle, &metronome })
        {
            b->setBounds (centre.removeFromLeft (bs));
            centre.removeFromLeft (5);
        }
        centre.removeFromLeft (10);
        display.setBounds (centre);
    }

private:
    Session& session;
    ViewState& vs;
    IconButton toStart { IconButton::Icon::toStart, TRANS ("Go to beginning (Return)") }, play { IconButton::Icon::play, TRANS ("Play / Pause (Space)") },
               stop { IconButton::Icon::stop, TRANS ("Stop") }, record { IconButton::Icon::record, TRANS ("Record (R)") },
               cycle { IconButton::Icon::cycle, TRANS ("Cycle / loop (C)") }, metronome { IconButton::Icon::metronome, TRANS ("Metronome (M)") };
    Display display;
    ComboBox snap;
    Slider master;

    void timerCallback() override
    {
        auto& e = *session.getEdit();
        auto& t = e.getTransport();
        play.setToggleState (t.isPlaying(), dontSendNotification);
        record.setToggleState (t.isRecording(), dontSendNotification);
        cycle.setToggleState (t.looping.get(), dontSendNotification);
        metronome.setToggleState (e.clickTrackEnabled.get(), dontSendNotification);
        if (snap.getSelectedId() != (int) vs.snap + 1) snap.setSelectedId ((int) vs.snap + 1, dontSendNotification);
        if (! master.isMouseButtonDown())
            if (auto mv = e.getMasterVolumePlugin())
                master.setValue (mv->getVolumeDb(), dontSendNotification);
    }
};
} // namespace cadenza
