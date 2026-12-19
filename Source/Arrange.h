/*  Cadenza — Copyright (C) 2026 Vakajank-cy. GNU AGPL v3.
    The arrange window: ruler, track headers, lanes with clips, playhead.
    The waveform and recording drawing is adapted from the Tracktion Engine examples (GPLv3). */
#pragma once
#include "Common.h"
#include "ViewState.h"
#include "Session.h"
#include "Loops.h"
#include "ClipTools.h"
#include "EditTools.h"

namespace cadenza
{
//==============================================================================
// Bars and beats along the top. Click to move the playhead, drag in the top
// strip to set the loop (cycle) range like in Logic.
class Ruler : public Component, private ChangeListener, private Timer
{
public:
    explicit Ruler (ViewState& v) : vs (v)
    {
        vs.addChangeListener (this);
        startTimerHz (10);
    }
    ~Ruler() override { vs.removeChangeListener (this); }

    void paint (Graphics& g) override
    {
        g.fillAll (Theme::panel);
        auto& ts = vs.edit.tempoSequence;
        auto& transport = vs.edit.getTransport();

        // loop strip
        auto strip = getLocalBounds().removeFromTop (10);
        g.setColour (Theme::bg);
        g.fillRect (strip);
        auto loop = transport.getLoopRange();
        if (loop.getLength() > 0s)
        {
            auto x1 = vs.timeToX (loop.getStart()), x2 = vs.timeToX (loop.getEnd());
            g.setColour (Theme::loop.withAlpha (transport.looping ? 0.9f : 0.35f));
            g.fillRoundedRectangle (Rectangle<int> (x1, strip.getY() + 1, x2 - x1, strip.getHeight() - 2).toFloat(), 3.0f);
        }

        const int beatsPerBar = jmax (1, ts.getTimeSig (0)->numerator.get());
        const double pxPerBeat = vs.durationToPixels (ts.toTime (te::BeatPosition::fromBeats (1.0)) - ts.toTime (te::BeatPosition()));
        int barStep = 1;
        while (pxPerBeat * beatsPerBar * barStep < 56.0) barStep *= 2;

        const auto startBeat = jmax (0.0, std::floor (ts.toBeats (vs.viewStart).inBeats()));
        const auto endBeat = ts.toBeats (vs.xToTime (getWidth())).inBeats() + 1;

        g.setFont (FontOptions (11.5f));
        for (double b = startBeat - std::fmod (startBeat, beatsPerBar); b <= endBeat; b += 1.0)
        {
            const int bar = (int) (b / beatsPerBar);
            const bool isBar = std::fmod (b, beatsPerBar) == 0.0;
            const int x = vs.timeToX (ts.toTime (te::BeatPosition::fromBeats (b)));

            if (isBar && bar % barStep == 0)
            {
                g.setColour (Theme::textDim);
                g.drawVerticalLine (x, 12.0f, (float) getHeight());
                g.drawText (String (bar + 1), x + 4, 11, 40, getHeight() - 12, Justification::centredLeft);
            }
            else if (pxPerBeat > 14.0)
            {
                g.setColour (Theme::textFaint);
                g.drawVerticalLine (x, (float) getHeight() - 6.0f, (float) getHeight());
            }
        }

        // song markers (Intro, Verse, Chorus...)
        markerHits.clear();
        g.setFont (FontOptions (10.5f, Font::bold));
        for (auto* mk : tools::markers (vs.edit))
        {
            const int x = vs.timeToX (mk->getPosition().getStart());
            const int w = jmax (30, (int) (mk->getName().length() * 6.6f) + 14);
            Rectangle<int> tag (x, 12, w, 13);
            if (tag.getRight() < 0 || tag.getX() > getWidth()) continue;
            auto c = tools::markerColour (mk->getName());
            g.setColour (c.withAlpha (0.9f));
            g.fillRoundedRectangle (tag.toFloat(), 3.0f);
            g.fillRect (x, 12, 2, getHeight() - 12);
            g.setColour (Colours::black.withAlpha (0.85f));
            g.drawText (mk->getName(), tag.reduced (5, 0), Justification::centredLeft, true);
            markerHits.push_back ({ tag, mk });
        }

        // playhead marker
        auto px = (float) vs.timeToX (transport.getPosition());
        Path tri;
        tri.addTriangle (px - 6, (float) getHeight() - 9, px + 6, (float) getHeight() - 9, px, (float) getHeight());
        g.setColour (Theme::playhead);
        g.fillPath (tri);

        g.setColour (Colours::black.withAlpha (0.5f));
        g.drawHorizontalLine (getHeight() - 1, 0, (float) getWidth());
    }

    void mouseDown (const MouseEvent& e) override
    {
        auto& transport = vs.edit.getTransport();
        if (e.mods.isPopupMenu())
        {
            showMarkerMenu (e);
            return;
        }
        for (auto& [r, mk] : markerHits)
            if (r.contains (e.getPosition()))
            {
                if (e.getNumberOfClicks() > 1) { renameMarker (mk); return; }
                transport.setPosition (mk->getPosition().getStart());
                repaint();
                return;
            }
        if (e.y <= 11)
        {
            draggingLoop = true;
            loopAnchor = vs.snapTime (vs.xToTime (e.x), true);
            if (e.getNumberOfClicks() > 1)
            {
                transport.looping = ! transport.looping.get();
                draggingLoop = false;
            }
        }
        else
        {
            transport.setUserDragging (true);
            transport.setPosition (vs.snapTime (vs.xToTime (e.x)));
        }
        repaint();
    }

    void mouseDrag (const MouseEvent& e) override
    {
        auto& transport = vs.edit.getTransport();
        if (draggingLoop)
        {
            auto t = vs.snapTime (vs.xToTime (e.x), true);
            if (t != loopAnchor)
            {
                transport.setLoopRange ({ jmin (t, loopAnchor), jmax (t, loopAnchor) });
                transport.looping = true;
            }
        }
        else
        {
            transport.setPosition (vs.xToTime (jmax (0, e.x)));
        }
        repaint();
    }

    void mouseUp (const MouseEvent&) override
    {
        draggingLoop = false;
        vs.edit.getTransport().setUserDragging (false);
    }

private:
    ViewState& vs;
    bool draggingLoop = false;
    te::TimePosition loopAnchor;
    std::vector<std::pair<Rectangle<int>, te::Clip*>> markerHits;

    void showMarkerMenu (const MouseEvent& e)
    {
        te::Clip* hit = nullptr;
        for (auto& [r, mk] : markerHits)
            if (r.contains (e.getPosition())) hit = mk;
        PopupMenu m;
        if (hit != nullptr)
        {
            m.addItem (TRANS ("Rename Marker..."), [this, hit] { renameMarker (hit); });
            m.addItem (TRANS ("Delete Marker"), [this, hit] { vs.edit.getUndoManager().beginNewTransaction(); hit->removeFromParent(); repaint(); });
        }
        else
        {
            const auto at = vs.snapTime (vs.xToTime (e.x), true);
            PopupMenu add;
            for (auto* name : { "Intro", "Verse", "Pre-Chorus", "Chorus", "Bridge", "Drop", "Outro" })
                add.addItem (TRANS (name), [this, at, n = String (name)] { vs.edit.getUndoManager().beginNewTransaction(); tools::addMarker (vs.edit, TRANS (n), at); repaint(); });
            add.addSeparator();
            add.addItem (TRANS ("Other..."), [this, at]
            {
                auto* w = new AlertWindow (TRANS ("New marker"), {}, MessageBoxIconType::NoIcon);
                w->addTextEditor ("name", TRANS ("Section"));
                w->addButton (TRANS ("OK"), 1, KeyPress (KeyPress::returnKey));
                w->addButton (TRANS ("Cancel"), 0, KeyPress (KeyPress::escapeKey));
                w->enterModalState (true, ModalCallbackFunction::create ([this, w, at] (int r)
                {
                    if (r == 1 && w->getTextEditorContents ("name").isNotEmpty())
                    {
                        vs.edit.getUndoManager().beginNewTransaction();
                        tools::addMarker (vs.edit, w->getTextEditorContents ("name"), at);
                        repaint();
                    }
                }), true);
            });
            m.addSubMenu (TRANS ("Add Marker Here"), add);
        }
        m.showMenuAsync ({});
    }

    void renameMarker (te::Clip* mk)
    {
        auto* w = new AlertWindow (TRANS ("Rename marker"), {}, MessageBoxIconType::NoIcon);
        w->addTextEditor ("name", mk->getName());
        w->addButton (TRANS ("OK"), 1, KeyPress (KeyPress::returnKey));
        w->addButton (TRANS ("Cancel"), 0, KeyPress (KeyPress::escapeKey));
        w->enterModalState (true, ModalCallbackFunction::create ([this, w, c = te::Clip::Ptr (mk)] (int r)
        {
            if (r == 1) { c->setName (w->getTextEditorContents ("name")); repaint(); }
        }), true);
    }

    void changeListenerCallback (ChangeBroadcaster*) override { repaint(); }
    void timerCallback() override { repaint(); }
};

//==============================================================================
class ClipComponent : public Component
{
public:
    ClipComponent (ViewState& v, te::Clip::Ptr c) : vs (v), clip (c)
    {
        if (auto wac = dynamic_cast<te::WaveAudioClip*> (clip.get()))
        {
            te::AudioFile af (wac->getPlaybackFile());
            if (af.isValid() || af.getFile().existsAsFile())
                thumb = std::make_unique<te::SmartThumbnail> (vs.edit.engine, af, *this, &vs.edit);
        }
        setRepaintsOnMouseActivity (true);
    }

    te::Clip& getClip()   { return *clip; }

    void paint (Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (0.5f, 1.0f);
        auto colour = colourFor (*clip);
        const bool selected = vs.selection.isSelected (clip.get());
        const bool muted = clip->isMuted();

        g.setColour (colour.withAlpha (muted ? 0.15f : 0.32f));
        g.fillRoundedRectangle (r, 4.0f);

        auto title = r.removeFromTop (15.0f);
        g.setColour (colour.withAlpha (muted ? 0.35f : 0.85f));
        g.fillRoundedRectangle (title.withHeight (title.getHeight() + 4), 4.0f);
        g.setColour (Colours::black.withAlpha (0.8f));
        g.setFont (FontOptions (11.0f, Font::bold));
        g.drawText (clip->getName(), title.reduced (5, 0), Justification::centredLeft, true);

        auto body = r.reduced (1.0f, 2.0f).toNearestInt();
        if (auto mc = dynamic_cast<te::MidiClip*> (clip.get()))
            drawNotes (g, *mc, body, colour.brighter (0.6f));
        else if (thumb != nullptr)
            drawWave (g, body, colour.brighter (0.5f));

        if (auto* ac = dynamic_cast<te::AudioClipBase*> (clip.get()))
        {
            const float w = (float) getWidth(), h = (float) getHeight();
            const auto len = clip->getPosition().getLength().inSeconds();
            auto fade = [&] (double secs, bool atStart)
            {
                if (secs <= 0.0 || len <= 0.0) return;
                const float fw = (float) jmin (1.0, secs / len) * w;
                Path p;
                if (atStart) { p.startNewSubPath (0, 16); p.lineTo (fw, 16); p.lineTo (0, h); }
                else         { p.startNewSubPath (w, 16); p.lineTo (w - fw, 16); p.lineTo (w, h); }
                p.closeSubPath();
                g.setColour (Colours::black.withAlpha (0.35f));
                g.fillPath (p);
                g.setColour (Colours::white.withAlpha (0.7f));
                g.drawLine (atStart ? 0.0f : w, h, atStart ? fw : w - fw, 16.0f, 1.2f);
            };
            fade (ac->getFadeIn().inSeconds(), true);
            fade (ac->getFadeOut().inSeconds(), false);
            String tags;
            if (ac->getIsReversed()) tags << TRANS ("reversed") << "  ";
            if (std::abs (ac->getPitchChange()) > 0.01f) tags << (ac->getPitchChange() > 0 ? "+" : "") << String (ac->getPitchChange(), 0) << " st  ";
            if (std::abs (ac->getGainDB()) > 0.01f) tags << (ac->getGainDB() > 0 ? "+" : "") << String (ac->getGainDB(), 0) << " dB";
            if (tags.isNotEmpty())
            {
                g.setColour (Colours::black.withAlpha (0.75f));
                g.setFont (FontOptions (10.0f, Font::bold));
                g.drawText (tags.trim(), getLocalBounds().removeFromTop (15).reduced (5, 0), Justification::centredRight, true);
            }
        }

        g.setColour (selected ? Colours::white : colour.withAlpha (0.9f));
        g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.5f, 1.0f), 4.0f, selected ? 2.0f : 1.0f);

        if (isMouseOver() && ! isMouseButtonDown())
        {
            g.setColour (Colours::white.withAlpha (0.25f));
            g.fillRect (0, 0, edgeSize / 2, getHeight());
            g.fillRect (getWidth() - edgeSize / 2, 0, edgeSize / 2, getHeight());
        }
    }

    void mouseMove (const MouseEvent& e) override
    {
        setMouseCursor (nearEdge (e.x) != 0 ? MouseCursor::LeftRightResizeCursor : MouseCursor::NormalCursor);
    }

    void mouseDown (const MouseEvent& e) override
    {
        if (e.mods.isPopupMenu())
        {
            if (! vs.selection.isSelected (clip.get()))
                vs.selection.selectOnly (clip.get());
            showMenu();
            return;
        }

        if (e.mods.isShiftDown() || e.mods.isCommandDown())
            vs.selection.addToSelection (clip.get());
        else if (! vs.selection.isSelected (clip.get()))
            vs.selection.selectOnly (clip.get());

        vs.edit.getUndoManager().beginNewTransaction();
        dragMode = nearEdge (e.x);
        startPos = clip->getPosition();
        dragStarted = false;
        lastOwner = nullptr;
    }

    void mouseDrag (const MouseEvent& e) override
    {
        if (e.mods.isPopupMenu())
            return;

        if (! dragStarted && e.getDistanceFromDragStart() < 3)
            return;
        dragStarted = true;

        auto delta = te::TimeDuration::fromSeconds (e.getDistanceFromDragStartX() / vs.pixelsPerSecond);

        if (dragMode == 0)
        {
            // Alt-drag makes a copy, like most DAWs
            if (e.mods.isAltDown() && ! copied)
            {
                copied = true;
                if (auto c = te::duplicateClip (*clip))
                    c->setPosition (startPos);
            }

            auto newStart = vs.snapTime (startPos.getStart() + delta);
            clip->setStart (newStart, false, true);

            // dragging up/down moves the clip to another track
            if (auto lane = getParentComponent())
                if (auto container = lane->getParentComponent())
                {
                    auto p = container->getLocalPoint (this, e.getPosition());
                    for (auto* child : container->getChildren())
                        if (child != lane && child->getBounds().contains (p) && child->getProperties()["lane"])
                            if (auto t = dynamic_cast<te::ClipTrack*> (te::findTrackForID (vs.edit, te::EditItemID::fromVar (child->getProperties()["trackID"]))))
                                if (dynamic_cast<te::MidiClip*> (clip.get()) == nullptr || isInstrument (*t))
                                {
                                    clip->moveTo (*t);
                                    return;
                                }
                }
        }
        else if (dragMode > 0)
        {
            auto newEnd = vs.snapTime (startPos.getEnd() + delta);
            if (newEnd > startPos.getStart() + 0.02s)
            {
                auto pos = startPos;
                pos.time = pos.time.withEnd (newEnd);
                clip->setPosition (pos);
            }
        }
        else
        {
            auto newStart = vs.snapTime (startPos.getStart() + delta);
            auto minStart = startPos.getStart() - startPos.offset;     // can't go before the audio begins
            if (dynamic_cast<te::MidiClip*> (clip.get()) == nullptr)
                newStart = jmax (newStart, minStart);
            if (newStart < startPos.getEnd() - 0.02s)
            {
                auto pos = startPos;
                pos.time = { newStart, startPos.getEnd() };
                pos.offset = startPos.offset + (newStart - startPos.getStart());
                if (pos.offset < 0s) pos.offset = 0s;
                clip->setPosition (pos);
            }
        }
    }

    void mouseUp (const MouseEvent&) override { copied = false; }

    void mouseDoubleClick (const MouseEvent&) override
    {
        if (auto mc = dynamic_cast<te::MidiClip*> (clip.get()))
            if (vs.openEditor) vs.openEditor (*mc);
    }

private:
    ViewState& vs;
    te::Clip::Ptr clip;
    std::unique_ptr<te::SmartThumbnail> thumb;
    static constexpr int edgeSize = 8;
    int dragMode = 0;
    bool dragStarted = false, copied = false;
    te::ClipPosition startPos;
    void* lastOwner = nullptr;

    int nearEdge (int x) const
    {
        if (getWidth() < edgeSize * 3) return 0;
        if (x < edgeSize) return -1;
        if (x > getWidth() - edgeSize) return 1;
        return 0;
    }

    void drawNotes (Graphics& g, te::MidiClip& mc, Rectangle<int> area, Colour c)
    {
        auto& seq = mc.getSequence();
        auto range = seq.getNoteNumberRange();
        int lo = range.getStart() - 2, hi = range.getEnd() + 2;
        if (hi - lo < 12) { auto mid = (lo + hi) / 2; lo = mid - 6; hi = mid + 6; }

        const auto noteH = jmax (1.5f, (float) area.getHeight() / (float) (hi - lo));
        g.setColour (c);

        for (auto n : seq.getNotes())
        {
            auto s = mc.getTimeOfContentBeat (n->getStartBeat());
            auto e = mc.getTimeOfContentBeat (n->getEndBeat());
            if (e < mc.getPosition().getStart() || s > mc.getPosition().getEnd())
                continue;

            auto x1 = (float) (vs.timeToX (s) - getX());
            auto x2 = (float) (vs.timeToX (jmin (e, mc.getPosition().getEnd())) - getX());
            auto y = (float) area.getBottom() - (float) (n->getNoteNumber() - lo) * noteH;
            g.fillRoundedRectangle (x1, y - noteH, jmax (2.0f, x2 - x1 - 1.0f), jmax (2.0f, noteH - 0.5f), 1.0f);
        }
    }

    void drawWave (Graphics& g, Rectangle<int> area, Colour c)
    {
        auto* ac = dynamic_cast<te::AudioClipBase*> (clip.get());
        if (ac == nullptr)
            return;

        if (thumb->isGeneratingProxy())
        {
            g.setColour (Theme::textDim);
            g.drawText (TRANS ("Loading..."), area, Justification::centred);
            return;
        }

        auto pos = ac->getPosition();
        auto speed = ac->getSpeedRatio();
        te::TimeRange src { te::TimePosition() + pos.offset * speed,
                            te::TimePosition() + (pos.offset + pos.getLength()) * speed };
        g.setColour (c);
        thumb->drawChannels (g, area, src, jlimit (0.1f, 4.0f, ac->getGain()));
    }

    void showMenu()
    {
        PopupMenu m;
        auto* mc = dynamic_cast<te::MidiClip*> (clip.get());
        if (mc != nullptr)
            m.addItem (TRANS ("Open in Piano Roll"), [this, mc] { if (vs.openEditor) vs.openEditor (*mc); });
        m.addItem (TRANS ("Rename..."), [this]
        {
            auto* w = new AlertWindow ("Rename clip", {}, MessageBoxIconType::NoIcon);
            w->addTextEditor ("name", clip->getName());
            w->addButton (TRANS ("OK"), 1, KeyPress (KeyPress::returnKey));
            w->addButton (TRANS ("Cancel"), 0, KeyPress (KeyPress::escapeKey));
            w->enterModalState (true, ModalCallbackFunction::create ([w, c = clip] (int r)
            {
                if (r == 1) c->setName (w->getTextEditorContents ("name"));
            }), true);
        });
        m.addItem (TRANS ("Split at Playhead"), [this]
        {
            auto t = vs.edit.getTransport().getPosition();
            if (clip->getPosition().time.contains (t))
                if (auto ct = dynamic_cast<te::ClipTrack*> (clip->getTrack()))
                    ct->splitClip (*clip, t);
        });
        m.addItem (TRANS ("Duplicate"), [this]
        {
            if (auto c = te::duplicateClip (*clip))
                c->setStart (clip->getPosition().getEnd(), false, true);
        });
        m.addItem (clip->isMuted() ? TRANS ("Unmute") : TRANS ("Mute"), [this] { clip->setMuted (! clip->isMuted()); repaint(); });

        // 1.3
        auto& umAll = vs.edit.getUndoManager();
        m.addItem (TRANS ("Copy"), [this] { edittools::copyClips (vs.edit, selectedOrThis()); });
        m.addItem (TRANS ("Cut"), [this, &umAll]
        {
            auto sel = selectedOrThis();
            if (! edittools::copyClips (vs.edit, sel)) return;
            umAll.beginNewTransaction ("Cut");
            vs.selection.deselectAll();
            for (auto c : sel) c->removeFromParent();
        });
        PopupMenu rep;
        for (int n : { 1, 3, 7, 15 })
            rep.addItem ("x" + String (n + 1), [this, n, &umAll] { umAll.beginNewTransaction ("Repeat"); edittools::repeatClip (*clip, n); });
        m.addSubMenu (TRANS ("Repeat"), rep);
        m.addItem (TRANS ("Set Cycle to This Region"), [this]
        {
            auto& t = vs.edit.getTransport();
            t.setLoopRange (clip->getPosition().time);
            t.looping = true;
        });
        PopupMenu col;
        col.addItem (TRANS ("Track Colour"), true, (int) clip->state.getProperty (clipColourID, -1) < 0,
                     [this, &umAll] { umAll.beginNewTransaction(); clip->state.removeProperty (clipColourID, &umAll); repaint(); });
        for (int i = 0; i < Theme::numTrackColours; ++i)
            col.addColouredItem (1000 + i, TRANS ("Colour") + " " + String (i + 1), Theme::trackColour (i), true,
                                 (int) clip->state.getProperty (clipColourID, -1) == i);
        m.addSubMenu (TRANS ("Region Colour"), col);
        if (auto* ac = dynamic_cast<te::AudioClipBase*> (clip.get()))
        {
            auto& um = vs.edit.getUndoManager();
            const double lenSecs = clip->getPosition().getLength().inSeconds();
            PopupMenu fin, fout, gain;
            for (double secs : { 0.0, 0.05, 0.25, 0.5, 1.0, 2.0, 4.0 })
            {
                if (secs > lenSecs) break;
                const auto label = secs == 0.0 ? TRANS ("Off") : String (secs) + " s";
                fin.addItem (label, true, std::abs (ac->getFadeIn().inSeconds() - secs) < 1e-3,
                             [this, ac, secs, &um] { um.beginNewTransaction(); ac->setFadeIn (te::TimeDuration::fromSeconds (secs)); repaint(); });
                fout.addItem (label, true, std::abs (ac->getFadeOut().inSeconds() - secs) < 1e-3,
                              [this, ac, secs, &um] { um.beginNewTransaction(); ac->setFadeOut (te::TimeDuration::fromSeconds (secs)); repaint(); });
            }
            for (float db : { 6.0f, 3.0f, 0.0f, -3.0f, -6.0f, -12.0f })
                gain.addItem ((db > 0 ? "+" : "") + String (db, 0) + " dB", true, std::abs (ac->getGainDB() - db) < 0.01f,
                              [this, ac, db, &um] { um.beginNewTransaction(); ac->setGainDB (db); repaint(); });
            m.addSeparator();
            m.addSubMenu (TRANS ("Fade In"), fin);
            m.addSubMenu (TRANS ("Fade Out"), fout);
            m.addSubMenu (TRANS ("Gain"), gain);
            m.addItem (TRANS ("Reverse"), true, ac->getIsReversed(), [this, ac, &um] { um.beginNewTransaction(); ac->setIsReversed (! ac->getIsReversed()); repaint(); });
            m.addItem (TRANS ("Normalize"), [this, ac, &um]
            {
                um.beginNewTransaction ("Normalize");
                if (! edittools::normalize (*ac))
                    AlertWindow::showMessageBoxAsync (MessageBoxIconType::InfoIcon, TRANS ("Normalize"), TRANS ("This region is silent."));
                repaint();
            });
            PopupMenu pitch;
            for (int st : { 12, 7, 5, 2, 1, 0, -1, -2, -5, -7, -12 })
                pitch.addItem ((st > 0 ? "+" : "") + String (st) + (st == 0 ? "" : " " + TRANS ("semitones")), true, std::abs (ac->getPitchChange() - (float) st) < 0.01f,
                               [this, ac, st, &um] { um.beginNewTransaction ("Pitch"); edittools::setAudioPitch (*ac, (float) st); repaint(); });
            m.addSubMenu (TRANS ("Pitch (keeps the speed)"), pitch);
        }
        if (mc != nullptr)
        {
            auto& um = vs.edit.getUndoManager();
            PopupMenu tr;
            for (auto [label, semis] : { std::pair { "+12 (octave up)", 12 }, { "+1", 1 }, { "-1", -1 }, { "-12 (octave down)", -12 } })
                tr.addItem (TRANS (label), [this, mc, semis = semis, &um] { um.beginNewTransaction(); tools::transpose (*mc, semis); repaint(); });
            m.addSubMenu (TRANS ("Transpose"), tr);
            m.addItem (TRANS ("Humanize"), [this, mc, &um] { um.beginNewTransaction(); tools::humanize (*mc); repaint(); });
            PopupMenu q;
            for (auto [name, beats] : { std::pair { "1/4", 1.0 }, { "1/8", 0.5 }, { "1/16", 0.25 } })
                q.addItem (name, [mc, beats = beats]
                {
                    for (auto n : mc->getSequence().getNotes())
                    {
                        auto s = std::round (n->getStartBeat().inBeats() / beats) * beats;
                        n->setStartAndLength (te::BeatPosition::fromBeats (s), n->getLengthBeats(), &mc->edit.getUndoManager());
                    }
                });
            m.addSubMenu (TRANS ("Quantize"), q);
            m.addSubMenu (TRANS ("Note Tools"), tools::noteToolsMenu (mc, {}, -1, 0, [this] { repaint(); }));
            Array<te::MidiClip*> midiSel;
            for (auto c : vs.selection.getItemsOfType<te::MidiClip>()) midiSel.add (c);
            if (midiSel.size() > 1)
                m.addItem (TRANS ("Merge Selected Regions"), [this, midiSel, &um]
                {
                    um.beginNewTransaction ("Merge regions");
                    if (auto merged = edittools::mergeMidiClips (midiSel)) vs.selection.selectOnly (merged);
                    else AlertWindow::showMessageBoxAsync (MessageBoxIconType::InfoIcon, TRANS ("Merge"), TRANS ("Only regions on the same track can be merged."));
                });
        }
        m.addSeparator();
        m.addItem (TRANS ("Delete"), [c = clip] { c->removeFromParent(); });
        m.showMenuAsync ({}, [this] (int r)
        {
            if (r >= 1000 && r < 1000 + Theme::numTrackColours)
            {
                auto& um = vs.edit.getUndoManager();
                um.beginNewTransaction ("Region colour");
                for (auto c : selectedOrThis()) c->state.setProperty (clipColourID, r - 1000, &um);
                if (auto p = getParentComponent()) p->repaint();
                repaint();
            }
        });
    }

    Array<te::Clip*> selectedOrThis()
    {
        Array<te::Clip*> sel;
        for (auto c : vs.selection.getItemsOfType<te::Clip>()) sel.add (c);
        if (! sel.contains (clip.get())) sel = { clip.get() };
        return sel;
    }
};

//==============================================================================
// Red box that grows while recording.
class RecordingClipComponent : public Component, private Timer
{
public:
    RecordingClipComponent (te::Track::Ptr t, ViewState& v) : track (t), vs (v)
    {
        startTimerHz (15);
        setInterceptsMouseClicks (false, false);
    }

    void paint (Graphics& g) override
    {
        g.setColour (Theme::record.withAlpha (0.3f));
        g.fillRoundedRectangle (getLocalBounds().toFloat().reduced (0.5f, 1.0f), 4.0f);
        g.setColour (Theme::record);
        g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.5f, 1.0f), 4.0f, 1.5f);
        g.setFont (FontOptions (11.0f, Font::bold));
        g.drawText (TRANS ("Recording"), getLocalBounds().reduced (6, 2), Justification::topLeft);
    }

private:
    te::Track::Ptr track;
    ViewState& vs;

    void timerCallback() override
    {
        auto& edit = track->edit;
        if (auto epc = edit.getTransport().getCurrentPlaybackContext())
        {
            auto t1 = edit.getTransport().getTimeWhenStarted();
            auto t2 = jmax (t1, epc->getUnloopedPosition());
            if (epc->isLooping())
            {
                auto lt = epc->getLoopTimes();
                if (t2 >= lt.getEnd()) { t1 = jmin (t1, lt.getStart()); t2 = lt.getEnd(); }
            }
            if (auto p = getParentComponent())
            {
                auto x1 = vs.timeToX (t1), x2 = vs.timeToX (t2);
                setBounds (x1, 0, jmax (2, x2 - x1), p->getHeight());
                return;
            }
        }
        setBounds ({});
    }
};

//==============================================================================
// One horizontal lane holding a track's clips. Double-click on an instrument
// track to make a new MIDI region; drop audio files to import them.
class TrackLane : public Component,
                  public FileDragAndDropTarget,
                  public DragAndDropTarget,
                  private ValueTree::Listener,
                  private ChangeListener,
                  private FlaggedAsyncUpdater
{
public:
    TrackLane (ViewState& v, te::AudioTrack::Ptr t) : vs (v), track (t)
    {
        getProperties().set ("lane", true);
        getProperties().set ("trackID", track->itemID.toVar());
        track->state.addListener (this);
        vs.edit.getTransport().addChangeListener (this);
        vs.selection.addChangeListener (this);
        vs.addChangeListener (this);
        markAndUpdate (updateClips);
    }

    ~TrackLane() override
    {
        track->state.removeListener (this);
        vs.edit.getTransport().removeChangeListener (this);
        vs.selection.removeChangeListener (this);
        vs.removeChangeListener (this);
    }

    te::AudioTrack& getTrack() { return *track; }

    void paint (Graphics& g) override
    {
        const bool sel = vs.selection.isSelected (track.get());
        g.fillAll (sel ? Theme::laneAlt.brighter (0.04f) : Theme::lane);

        auto& ts = vs.edit.tempoSequence;
        const int beatsPerBar = jmax (1, ts.getTimeSig (0)->numerator.get());
        const auto startBeat = jmax (0.0, std::floor (ts.toBeats (vs.viewStart).inBeats()));
        const auto endBeat = ts.toBeats (vs.xToTime (getWidth())).inBeats() + 1;
        const double pxPerBeat = vs.durationToPixels (ts.toTime (te::BeatPosition::fromBeats (1.0)) - ts.toTime (te::BeatPosition()));

        for (double b = startBeat; b <= endBeat; b += 1.0)
        {
            const bool isBar = std::fmod (b, beatsPerBar) == 0.0;
            if (! isBar && pxPerBeat < 12.0) continue;
            g.setColour (isBar ? Theme::gridBar : Theme::grid);
            g.drawVerticalLine (vs.timeToX (ts.toTime (te::BeatPosition::fromBeats (b))), 0, (float) getHeight());
        }

        if (dropHover)
        {
            g.setColour (Theme::accent.withAlpha (0.25f));
            g.fillAll();
        }

        g.setColour (Colours::black.withAlpha (0.45f));
        g.drawHorizontalLine (getHeight() - 1, 0, (float) getWidth());

        if (clips.isEmpty() && isInstrument (*track) && getWidth() > 300)
        {
            g.setColour (Theme::textFaint);
            g.setFont (FontOptions (12.0f));
            g.drawText (TRANS ("Double-click to add a MIDI region"), getLocalBounds().withLeft (vs.timeToX (0s) + 12),
                        Justification::centredLeft);
        }
    }

    void resized() override
    {
        for (auto* cc : clips)
        {
            auto pos = cc->getClip().getPosition();
            auto x1 = vs.timeToX (pos.getStart()), x2 = vs.timeToX (pos.getEnd());
            cc->setBounds (x1, 0, jmax (4, x2 - x1), getHeight() - 1);
        }
    }

    void mouseDown (const MouseEvent& e) override
    {
        if (e.mods.isPopupMenu())
        {
            PopupMenu m;
            auto at = vs.snapTime (vs.xToTime (e.x));
            if (isInstrument (*track))
                m.addItem (TRANS ("New MIDI Region"), [this, at] { createMidiClip (at); });
            m.addItem (TRANS ("Paste"), ! edittools::RegionClipboard::get().isEmpty(), false, [this, at]
            {
                vs.edit.getUndoManager().beginNewTransaction ("Paste");
                auto made = edittools::pasteClips (vs.edit, *track, at);
                vs.selection.deselectAll();
                for (auto c : made) vs.selection.addToSelection (c);
            });
            const auto bar = edittools::barStart (vs.edit, vs.xToTime (e.x));
            m.addItem (TRANS ("Insert a Bar Here"), [this, bar]
            {
                vs.edit.getUndoManager().beginNewTransaction ("Insert bar");
                edittools::insertTime (vs.edit, bar, edittools::barLength (vs.edit, bar));
            });
            m.addItem (TRANS ("Delete This Bar"), [this, bar]
            {
                vs.edit.getUndoManager().beginNewTransaction ("Delete bar");
                edittools::deleteTime (vs.edit, { bar, bar + edittools::barLength (vs.edit, bar) });
            });
            m.addSeparator();
            m.addItem (TRANS ("Import Audio File..."), [this, at]
            {
                chooser = std::make_unique<FileChooser> ("Import audio", File::getSpecialLocation (File::userMusicDirectory),
                                                         vs.edit.engine.getAudioFileFormatManager().readFormatManager.getWildcardForAllFormats());
                chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles,
                                      [this, at] (const FileChooser& fc) { if (fc.getResult().existsAsFile()) importFile (fc.getResult(), at); });
            });
            m.showMenuAsync ({});
            return;
        }

        vs.selection.selectOnly (track.get());
        vs.edit.getTransport().setPosition (vs.snapTime (vs.xToTime (e.x)));
    }

    void mouseDoubleClick (const MouseEvent& e) override
    {
        if (isInstrument (*track))
            createMidiClip (vs.snapTime (vs.xToTime (e.x)) );
    }

    bool isInterestedInFileDrag (const StringArray& files) override
    {
        for (auto& f : files)
            if (isAudio (File (f)) || File (f).hasFileExtension ("mid;midi"))
                return true;
        return false;
    }

    void fileDragEnter (const StringArray&, int, int) override { dropHover = true; repaint(); }
    void fileDragExit (const StringArray&) override            { dropHover = false; repaint(); }

    void filesDropped (const StringArray& files, int x, int) override
    {
        dropHover = false;
        auto at = vs.snapTime (vs.xToTime (x));
        for (auto& f : files)
            at = importFile (File (f), at);
        repaint();
    }

    // drops from the Library panel: built-in loops and files
    bool isInterestedInDragSource (const SourceDetails& d) override
    {
        auto desc = d.description.toString();
        return desc.startsWith ("cadenza-loop:") || desc == "cadenza-file";
    }
    void itemDragEnter (const SourceDetails&) override { dropHover = true; repaint(); }
    void itemDragExit (const SourceDetails&) override  { dropHover = false; repaint(); }
    void itemDropped (const SourceDetails& d) override
    {
        dropHover = false;
        repaint();
        auto at = vs.snapTime (vs.xToTime (d.localPosition.x), true);
        auto desc = d.description.toString();
        if (desc.startsWith ("cadenza-loop:"))
        {
            if (auto* loop = LoopLibrary::find (desc.fromFirstOccurrenceOf (":", false, false)))
            {
                te::AudioTrack* target = track.get();
                const bool fits = loop->kind == TrackKind::drums ? getKind (*track) == TrackKind::drums : getKind (*track) == TrackKind::synth;
                if (! fits && onNeedTrack)
                    target = onNeedTrack (*loop);
                if (target != nullptr)
                    if (auto mc = LoopLibrary::insert (*loop, *target, at))
                        vs.selection.selectOnly (mc);
            }
        }
        else if (auto* tree = dynamic_cast<FileTreeComponent*> (d.sourceComponent.get()))
        {
            for (int i = 0; i < tree->getNumSelectedFiles(); ++i)
                at = importFile (tree->getSelectedFile (i), at);
        }
    }

    std::function<te::AudioTrack* (const Loop&)> onNeedTrack;

    te::TimePosition importFile (const File& f, te::TimePosition at)
    {
        vs.edit.getUndoManager().beginNewTransaction();

        if (f.hasFileExtension ("mid;midi"))
        {
            juce::MidiFile mf;
            FileInputStream in (f);
            if (in.openedOk() && mf.readFrom (in))
            {
                mf.convertTimestampTicksToSeconds();
                te::TimeDuration len;
                juce::MidiMessageSequence all;
                for (int i = 0; i < mf.getNumTracks(); ++i)
                    all.addSequence (*mf.getTrack (i), 0.0);
                all.updateMatchedPairs();
                len = te::TimeDuration::fromSeconds (jmax (1.0, all.getEndTime()));

                if (auto mc = track->insertMIDIClip (f.getFileNameWithoutExtension(), { at, at + len }, nullptr))
                {
                    mc->mergeInMidiSequence (all, te::MidiList::NoteAutomationType::none);
                    return at + len;
                }
            }
            return at;
        }

        te::AudioFile af (vs.edit.engine, f);
        if (! af.isValid())
            return at;

        auto len = te::TimeDuration::fromSeconds (af.getLength());
        if (auto c = track->insertWaveClip (f.getFileNameWithoutExtension(), f, { { at, at + len }, {} }, false))
        {
            vs.selection.selectOnly (c.get());
            return at + len;
        }
        return at;
    }

private:
    ViewState& vs;
    te::AudioTrack::Ptr track;
    OwnedArray<ClipComponent> clips;
    std::unique_ptr<RecordingClipComponent> recordingClip;
    std::unique_ptr<FileChooser> chooser;
    bool updateClips = false, updatePositions = false, updateRecording = false, dropHover = false;

    static bool isAudio (const File& f) { return f.hasFileExtension ("wav;aif;aiff;flac;ogg;mp3;m4a"); }

    void createMidiClip (te::TimePosition at)
    {
        auto& ts = vs.edit.tempoSequence;
        auto start = ts.toTime (te::BeatPosition::fromBeats (std::floor (ts.toBeats (at).inBeats() / 4.0) * 4.0));
        auto end = ts.toTime (ts.toBeats (start) + te::BeatDuration::fromBeats (4.0 * ts.getTimeSig (0)->numerator.get() / 4.0 * 4.0));
        vs.edit.getUndoManager().beginNewTransaction();
        if (auto mc = track->insertMIDIClip (track->getName(), { start, end }, &vs.selection))
            if (vs.openEditor) vs.openEditor (*mc);
    }

    void valueTreePropertyChanged (ValueTree& v, const Identifier& i) override
    {
        if (te::Clip::isClipState (v) && (i == te::IDs::start || i == te::IDs::length || i == te::IDs::offset))
            markAndUpdate (updatePositions);
        else if (te::Clip::isClipState (v) || v.hasType (te::IDs::NOTE))
            repaintClips();
    }
    void valueTreeChildAdded (ValueTree&, ValueTree& c) override
    {
        if (te::Clip::isClipState (c)) markAndUpdate (updateClips);
        else repaintClips();
    }
    void valueTreeChildRemoved (ValueTree&, ValueTree& c, int) override
    {
        if (te::Clip::isClipState (c)) markAndUpdate (updateClips);
        else repaintClips();
    }
    void valueTreeChildOrderChanged (ValueTree&, int, int) override { markAndUpdate (updatePositions); }

    void repaintClips() { for (auto c : clips) c->repaint(); }

    void changeListenerCallback (ChangeBroadcaster* b) override
    {
        if (b == &vs.edit.getTransport()) markAndUpdate (updateRecording);
        else if (b == &vs) { resized(); repaint(); }
        else { repaint(); repaintClips(); }
    }

    void handleAsyncUpdate() override
    {
        if (compareAndReset (updateClips))
        {
            clips.clear();
            for (auto c : track->getClips())
                addAndMakeVisible (clips.add (new ClipComponent (vs, c)));
            resized();
            repaint();
        }
        if (compareAndReset (updatePositions))
            resized();
        if (compareAndReset (updateRecording))
        {
            bool needed = false;
            if (vs.edit.getTransport().isRecording())
                for (auto in : vs.edit.getAllInputDevices())
                    if (in->isRecordingActive (track->itemID))
                        needed = true;

            if (needed && recordingClip == nullptr)
                addAndMakeVisible (*(recordingClip = std::make_unique<RecordingClipComponent> (track, vs)));
            else if (! needed)
                recordingClip.reset();
        }
    }
};


//==============================================================================
// Automation: which parameter a track shows is stored on the track as "plugin item ID|param ID".
inline const Identifier autoParamID ("cadenzaAuto");

inline Array<te::AutomatableParameter*> automatableParamsFor (te::AudioTrack& t)
{
    Array<te::AutomatableParameter*> list;
    if (auto vp = t.getVolumePlugin())
    {
        list.add (vp->volParam.get());
        list.add (vp->panParam.get());
    }
    for (auto p : t.pluginList.getPlugins())
        if (! dynamic_cast<te::VolumeAndPanPlugin*> (p) && ! dynamic_cast<te::LevelMeterPlugin*> (p))
            for (auto ap : p->getAutomatableParameters())
                list.add (ap);
    return list;
}

inline String keyFor (te::AutomatableParameter& p)
{
    auto* plugin = p.getPlugin();
    return (plugin ? plugin->itemID.toString() : String()) + "|" + p.paramID;
}

inline String labelFor (te::AutomatableParameter& p)
{
    if (auto* plugin = p.getPlugin())
    {
        if (dynamic_cast<te::VolumeAndPanPlugin*> (plugin))
            return p.paramID.containsIgnoreCase ("pan") ? TRANS ("Pan") : TRANS ("Volume");
        return displayName (*plugin) + ": " + p.getParameterName();
    }
    return p.getParameterName();
}

inline te::AutomatableParameter* shownParam (te::AudioTrack& t)
{
    auto key = t.state.getProperty (autoParamID).toString();
    if (key.isEmpty()) return nullptr;
    for (auto p : automatableParamsFor (t))
        if (keyFor (*p) == key) return p;
    return nullptr;
}

// The lane under a track where you draw the curve: click to add a point, drag to move it,
// double-click a point to delete it, right-click for more.
class AutomationLane : public Component, private ChangeListener, private Timer
{
public:
    AutomationLane (ViewState& v, te::AudioTrack::Ptr t) : vs (v), track (t)
    {
        vs.addChangeListener (this);
        startTimerHz (10);
    }
    ~AutomationLane() override { vs.removeChangeListener (this); }

    void paint (Graphics& g) override
    {
        g.fillAll (Theme::bg.brighter (0.02f));
        g.setColour (Colours::black.withAlpha (0.5f));
        g.drawHorizontalLine (getHeight() - 1, 0, (float) getWidth());

        auto* p = shownParam (*track);
        if (p == nullptr) return;
        auto& curve = p->getCurve();
        auto colour = colourFor (*track);

        Path path;
        const int n = curve.getNumPoints();
        if (n == 0)
        {
            auto y = valueToY (*p, p->getCurrentValue());
            g.setColour (colour.withAlpha (0.45f));
            g.drawHorizontalLine ((int) y, 0, (float) getWidth());
            g.setColour (Theme::textFaint);
            g.setFont (FontOptions (11.5f));
            g.drawText (TRANS ("Click to add automation points for ") + labelFor (*p), getLocalBounds().reduced (10, 2), Justification::topLeft);
            return;
        }

        path.startNewSubPath (0, valueToY (*p, curve.getPointValue (0)));
        for (int i = 0; i < n; ++i)
            path.lineTo ((float) vs.timeToX (curve.getPointTime (i)), valueToY (*p, curve.getPointValue (i)));
        path.lineTo ((float) getWidth(), valueToY (*p, curve.getPointValue (n - 1)));

        Path fill (path);
        fill.lineTo ((float) getWidth(), (float) getHeight());
        fill.lineTo (0, (float) getHeight());
        fill.closeSubPath();
        g.setColour (colour.withAlpha (0.12f));
        g.fillPath (fill);
        g.setColour (colour);
        g.strokePath (path, PathStrokeType (1.8f));

        for (int i = 0; i < n; ++i)
        {
            auto pt = Point<float> ((float) vs.timeToX (curve.getPointTime (i)), valueToY (*p, curve.getPointValue (i)));
            g.setColour (i == dragIndex ? Colours::white : colour);
            g.fillEllipse (Rectangle<float> (8, 8).withCentre (pt));
            g.setColour (Colours::black);
            g.drawEllipse (Rectangle<float> (8, 8).withCentre (pt), 1.0f);
        }

        if (dragIndex >= 0 && dragIndex < n)
        {
            g.setColour (Theme::text);
            g.setFont (FontOptions (11.0f, Font::bold));
            auto x = vs.timeToX (curve.getPointTime (dragIndex));
            g.drawText (p->valueToString (curve.getPointValue (dragIndex)) + " " + p->getLabel(), x + 8, 2, 120, 14, Justification::left);
        }
    }

    void mouseDown (const MouseEvent& e) override
    {
        auto* p = shownParam (*track);
        if (p == nullptr) return;
        auto& curve = p->getCurve();
        auto um = &vs.edit.getUndoManager();
        um->beginNewTransaction();

        if (e.mods.isPopupMenu())
        {
            PopupMenu m;
            m.addItem (TRANS ("Clear all points"), [p, um] { p->getCurve().clear (um); });
            m.addItem (TRANS ("Hide automation"), [this] { track->state.setProperty (autoParamID, {}, nullptr); });
            m.showMenuAsync ({});
            return;
        }

        dragIndex = pointAt (e.position);
        if (dragIndex < 0)
            dragIndex = curve.addPoint (vs.snapTime (vs.xToTime (e.x)), yToValue (*p, (float) e.y), 0.0f, um);
        repaint();
    }

    void mouseDrag (const MouseEvent& e) override
    {
        auto* p = shownParam (*track);
        if (p == nullptr || dragIndex < 0) return;
        auto t = vs.snapTime (vs.xToTime (jmax (0, e.x)));
        dragIndex = p->getCurve().movePoint (*p, dragIndex, t, yToValue (*p, (float) e.y), false, &vs.edit.getUndoManager());
        repaint();
    }

    void mouseUp (const MouseEvent&) override { dragIndex = -1; repaint(); }

    void mouseDoubleClick (const MouseEvent& e) override
    {
        auto* p = shownParam (*track);
        if (p == nullptr) return;
        auto i = pointAt (e.position);
        if (i >= 0) p->getCurve().removePoint (i, &vs.edit.getUndoManager());
        dragIndex = -1;
        repaint();
    }

private:
    ViewState& vs;
    te::AudioTrack::Ptr track;
    int dragIndex = -1;

    float valueToY (te::AutomatableParameter& p, float v) const
    {
        auto r = p.getValueRange();
        auto norm = r.getLength() > 0 ? (v - r.getStart()) / r.getLength() : 0.0f;
        return 4.0f + (1.0f - jlimit (0.0f, 1.0f, norm)) * (float) (getHeight() - 8);
    }

    float yToValue (te::AutomatableParameter& p, float y) const
    {
        auto r = p.getValueRange();
        auto norm = 1.0f - jlimit (0.0f, 1.0f, (y - 4.0f) / (float) jmax (1, getHeight() - 8));
        return r.getStart() + norm * r.getLength();
    }

    int pointAt (Point<float> pos)
    {
        auto* p = shownParam (*track);
        if (p == nullptr) return -1;
        auto& curve = p->getCurve();
        for (int i = 0; i < curve.getNumPoints(); ++i)
            if (Point<float> ((float) vs.timeToX (curve.getPointTime (i)), valueToY (*p, curve.getPointValue (i))).getDistanceFrom (pos) < 7.0f)
                return i;
        return -1;
    }

    void changeListenerCallback (ChangeBroadcaster*) override { repaint(); }
    void timerCallback() override { repaint(); }
};

//==============================================================================
// Left side of each track: colour, name, mute/solo/record, volume.
class TrackHeader : public Component,
                    private ValueTree::Listener,
                    private ChangeListener,
                    private Timer
{
public:
    TrackHeader (ViewState& v, Session& s, te::AudioTrack::Ptr t) : vs (v), session (s), track (t)
    {
        name.setText (track->getName(), dontSendNotification);
        name.setFont (FontOptions (13.5f, Font::bold));
        name.setEditable (false, true);
        name.onTextChange = [this] { track->setName (name.getText()); };
        name.setInterceptsMouseClicks (false, true);
        addAndMakeVisible (name);

        for (auto* b : { &mute, &solo, &arm, &inst, &autoButton })
            addAndMakeVisible (b);
        autoButton.setColour (TextButton::buttonOnColourId, Theme::accent2.darker (0.3f));
        autoButton.setTooltip (TRANS ("Show automation (A)"));
        autoButton.onClick = [this] { toggleAutomation (*track); };
        addChildComponent (paramBox);
        paramBox.onChange = [this]
        {
            auto params = automatableParamsFor (*track);
            auto i = paramBox.getSelectedItemIndex();
            if (isPositiveAndBelow (i, params.size()))
                track->state.setProperty (autoParamID, keyFor (*params[i]), nullptr);
        };
        mute.setColour (TextButton::buttonOnColourId, Theme::mute);
        solo.setColour (TextButton::buttonOnColourId, Theme::solo);
        arm.setColour (TextButton::buttonOnColourId, Theme::record);
        mute.setTooltip (TRANS ("Mute"));  solo.setTooltip (TRANS ("Solo"));  arm.setTooltip (TRANS ("Record enable"));

        mute.onClick = [this] { const bool m = ! track->isMuted (false); forGroup (*track, [m] (te::AudioTrack& t) { t.setMute (m); }); };
        solo.onClick = [this] { const bool so = ! track->isSolo (false); forGroup (*track, [so] (te::AudioTrack& t) { t.setSolo (so); }); };
        arm.onClick  = [this] { session.setArmed (*track, ! Helpers::isTrackArmed (*track)); refresh(); };

        const auto kind = getKind (*track);
        inst.setButtonText (kind == TrackKind::drums ? TRANS ("Drum Kit") : kind == TrackKind::synth ? TRANS ("Synth")
                            : kind == TrackKind::bus ? TRANS ("Effect") : TRANS ("Audio In"));
        inst.onClick = [this]
        {
            if (isBus (*track))
            {
                for (auto p : track->pluginList.getPlugins())
                    if (! dynamic_cast<te::AuxReturnPlugin*> (p) && ! dynamic_cast<te::VolumeAndPanPlugin*> (p)
                        && ! dynamic_cast<te::LevelMeterPlugin*> (p))
                    { p->showWindowExplicitly(); return; }
                return;
            }
            if (vs.showInstrument) vs.showInstrument (*track);
        };
        arm.setVisible (kind != TrackKind::bus);

        volume.setSliderStyle (Slider::LinearHorizontal);
        volume.setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
        volume.setRange (-60.0, 6.0, 0.1);
        volume.setSkewFactorFromMidPoint (-12.0);
        volume.setDoubleClickReturnValue (true, 0.0);
        volume.setColour (Slider::trackColourId, colourFor (*track).withAlpha (0.8f));
        volume.onValueChange = [this]
        {
            if (auto vp = track->getVolumePlugin())
            {
                const float delta = (float) volume.getValue() - vp->getVolumeDb();
                forGroup (*track, [delta] (te::AudioTrack& t)
                {
                    if (auto v = t.getVolumePlugin()) v->setVolumeDb (jlimit (-60.0f, 6.0f, v->getVolumeDb() + delta));
                });
            }
        };
        volume.setPopupDisplayEnabled (true, true, nullptr);
        volume.textFromValueFunction = [] (double d) { return d <= -59.9 ? String ("-inf dB") : String (d, 1) + " dB"; };
        addAndMakeVisible (volume);

        track->state.addListener (this);
        vs.selection.addChangeListener (this);
        refresh();
        startTimerHz (4);
    }

    ~TrackHeader() override
    {
        track->state.removeListener (this);
        vs.selection.removeChangeListener (this);
    }

    void paint (Graphics& g) override
    {
        const bool sel = vs.selection.isSelected (track.get());
        g.fillAll (sel ? Theme::panelHi : Theme::panel);
        auto c = colourFor (*track);
        g.setColour (c);
        g.fillRect (0, 0, 5, getHeight());

        // little icon for the kind of track
        auto icon = Rectangle<float> (14, 10, 22, 22);
        g.setColour (c.withAlpha (0.2f));
        g.fillRoundedRectangle (icon, 5);
        g.setColour (c);
        g.setFont (FontOptions (13.0f, Font::bold));
        auto kind = getKind (*track);
        g.drawText (kind == TrackKind::drums ? "D" : kind == TrackKind::synth ? "S" : kind == TrackKind::bus ? "B" : "A", icon, Justification::centred);
        if (auto grp = groupOf (*track); grp > 0)
        {
            g.setColour (Theme::textDim);
            g.setFont (FontOptions (10.0f, Font::bold));
            g.drawText (TRANS ("G") + String (grp), icon.translated (0, 24).toNearestInt(), Justification::centred);
        }

        if (paramBox.isVisible())
        {
            g.setColour (Theme::bg.brighter (0.03f));
            g.fillRect (getLocalBounds().removeFromBottom (autoH).withTrimmedLeft (5));
            g.setColour (Theme::textFaint);
            g.setFont (FontOptions (10.0f, Font::bold));
            g.drawText (TRANS ("AUTO"), 12, getHeight() - autoH, 30, autoH, Justification::centred);
        }
        g.setColour (Colours::black.withAlpha (0.5f));
        g.drawHorizontalLine (getHeight() - 1, 0, (float) getWidth());
        g.drawVerticalLine (getWidth() - 1, 0, (float) getHeight());
    }

    static void toggleAutomation (te::AudioTrack& t)
    {
        if (t.state.getProperty (autoParamID).toString().isNotEmpty())
            t.state.setProperty (autoParamID, {}, nullptr);
        else if (auto params = automatableParamsFor (t); ! params.isEmpty())
            t.state.setProperty (autoParamID, keyFor (*params[0]), nullptr);
    }

    void resized() override
    {
        auto all = getLocalBounds();
        if (paramBox.isVisible())
        {
            auto autoRow = all.removeFromBottom (autoH);
            paramBox.setBounds (autoRow.reduced (8, 10).withTrimmedLeft (38));
        }
        auto r = all.reduced (8, 7).withTrimmedLeft (34);
        name.setBounds (r.removeFromTop (22));
        r.removeFromTop (4);
        auto row = r.removeFromTop (20);
        for (auto* b : { &mute, &solo, &arm, &autoButton })
        {
            b->setBounds (row.removeFromLeft (24));
            row.removeFromLeft (4);
        }
        inst.setBounds (row.removeFromLeft (jmin (80, row.getWidth())));
        r.removeFromTop (3);
        if (r.getHeight() >= 12)
            volume.setBounds (r.removeFromTop (16).withTrimmedRight (4));
    }

    void mouseDown (const MouseEvent& e) override
    {
        if (e.mods.isPopupMenu())
        {
            PopupMenu m;
            m.addItem (TRANS ("Rename"), [this] { name.showEditor(); });
            PopupMenu colours;
            for (int i = 0; i < Theme::numTrackColours; ++i)
                colours.addColouredItem (100 + i, TRANS ("Colour") + " " + String (i + 1), Theme::trackColour (i), true,
                                         (int) track->state.getProperty (colourIndexID, 0) == i, nullptr);
            m.addSubMenu (TRANS ("Colour"), colours);
            // 1.3
            auto& um = vs.edit.getUndoManager();
            m.addItem (TRANS ("Duplicate Track"), [this, &um] { um.beginNewTransaction ("Duplicate track"); if (auto t = edittools::duplicateTrack (*track)) vs.selection.selectOnly (t); });
            m.addItem (TRANS ("Move Up"), te::getAudioTracks (vs.edit).getFirst() != track.get(), false,
                       [this, &um] { um.beginNewTransaction ("Move track"); edittools::moveTrack (*track, true); });
            m.addItem (TRANS ("Move Down"), te::getAudioTracks (vs.edit).getLast() != track.get(), false,
                       [this, &um] { um.beginNewTransaction ("Move track"); edittools::moveTrack (*track, false); });
            m.addItem (TRANS ("Select All Regions on This Track"), [this]
            {
                vs.selection.deselectAll();
                for (auto c : track->getClips()) vs.selection.addToSelection (c);
            });
            m.addItem (TRANS ("Reset Volume and Pan"), [this, &um] { um.beginNewTransaction(); edittools::resetVolumeAndPan (*track); });
            m.addSeparator();
            if (vs.selection.getItemsOfType<te::AudioTrack>().size() > 1)
                m.addItem (TRANS ("Group Selected Tracks"), [this] { session.groupSelectedTracks(); });
            if (groupOf (*track) > 0)
                m.addItem (TRANS ("Remove from Group"), [this] { track->state.setProperty (groupID, 0, &vs.edit.getUndoManager()); });
            m.addItem (TRANS ("Delete Track"), [this, t = track] { vs.selection.deselectAll(); t->edit.deleteTrack (t.get()); });
            if (! vs.selection.isSelected (track.get())) vs.selection.selectOnly (track.get());
            m.showMenuAsync ({}, [this] (int r)
            {
                if (r >= 100 && r < 100 + Theme::numTrackColours)
                {
                    track->state.setProperty (colourIndexID, r - 100, nullptr);
                    track->setColour (Theme::trackColour (r - 100));
                    if (auto p = getParentComponent()) p->repaint();
                }
            });
            return;
        }
        if (e.mods.isShiftDown() || e.mods.isCommandDown())
            vs.selection.addToSelection (track.get());
        else
            vs.selection.selectOnly (track.get());
    }

    void mouseDoubleClick (const MouseEvent&) override { name.showEditor(); }

private:
    ViewState& vs;
    Session& session;
    te::AudioTrack::Ptr track;
    Label name;
    TextButton mute { "M" }, solo { "S" }, arm { "R" }, inst, autoButton { "A" };
    Slider volume;
    ComboBox paramBox;

public:
    static constexpr int autoH = 64;
private:

    void refresh()
    {
        mute.setToggleState (track->isMuted (false), dontSendNotification);
        solo.setToggleState (track->isSolo (false), dontSendNotification);
        arm.setToggleState (Helpers::isTrackArmed (*track), dontSendNotification);
        if (auto vp = track->getVolumePlugin())
            if (! volume.isMouseButtonDown())
                volume.setValue (vp->getVolumeDb(), dontSendNotification);
        if (! name.isBeingEdited())
            name.setText (track->getName(), dontSendNotification);
        if (isInstrument (*track))
            for (auto p : track->pluginList.getPlugins())
                if (p->isSynth())
                {
                    auto n = displayName (*p).replace ("Cadenza ", "");
                    if (auto preset = p->state.getProperty ("cadenzaPreset").toString(); preset.isNotEmpty()) n = preset;
                    if (inst.getButtonText() != n) inst.setButtonText (n);
                    break;
                }

        auto* shown = shownParam (*track);
        autoButton.setToggleState (shown != nullptr, dontSendNotification);
        if ((shown != nullptr) != paramBox.isVisible())
        {
            paramBox.setVisible (shown != nullptr);
            resized();
        }
        if (shown != nullptr)
        {
            auto params = automatableParamsFor (*track);
            StringArray names;
            for (auto p : params) names.add (labelFor (*p) + (p->hasAutomationPoints() ? "  *" : ""));
            if (names.size() != paramBox.getNumItems() || paramBox.getItemText (0) != names[0] || itemsDirty)
            {
                paramBox.clear (dontSendNotification);
                paramBox.addItemList (names, 1);
                itemsDirty = false;
            }
            paramBox.setSelectedItemIndex (params.indexOf (shown), dontSendNotification);
        }
        repaint();
    }
    bool itemsDirty = true;

    void timerCallback() override { refresh(); }
    void valueTreePropertyChanged (ValueTree&, const Identifier&) override { refresh(); }
    void changeListenerCallback (ChangeBroadcaster*) override { repaint(); }
};

//==============================================================================
class Playhead : public Component, private Timer
{
public:
    explicit Playhead (ViewState& v) : vs (v)
    {
        setInterceptsMouseClicks (false, false);
        startTimerHz (30);
    }

    void paint (Graphics& g) override
    {
        auto loop = vs.edit.getTransport().getLoopRange();
        if (vs.edit.getTransport().looping && loop.getLength() > 0s)
        {
            auto x1 = vs.timeToX (loop.getStart()), x2 = vs.timeToX (loop.getEnd());
            g.setColour (Theme::loop.withAlpha (0.06f));
            g.fillRect (x1, 0, x2 - x1, getHeight());
        }
        g.setColour (vs.edit.getTransport().isRecording() ? Theme::record : Theme::playhead);
        g.fillRect (x - 1, 0, 2, getHeight());
    }

    std::function<void (te::TimePosition)> onPlayingPosition;

private:
    ViewState& vs;
    int x = 0;

    void timerCallback() override
    {
        auto& tr = vs.edit.getTransport();
        if (tr.isPlaying() && onPlayingPosition)
            onPlayingPosition (tr.getPosition());

        auto nx = vs.timeToX (tr.getPosition());
        if (nx != x) { x = nx; repaint(); }
        else if (tr.looping) repaint();
    }
};

//==============================================================================
// The whole arrange area: ruler, track headers + lanes (scroll vertically),
// horizontal scroll bar, zoom with Ctrl/Cmd + mouse wheel.
class ArrangeView : public Component,
                    private ValueTree::Listener,
                    private FlaggedAsyncUpdater,
                    private ChangeListener,
                    private ScrollBar::Listener
{
public:
    ArrangeView (Session& s, ViewState& v) : session (s), vs (v), ruler (v), playhead (v)
    {
        addAndMakeVisible (ruler);
        addAndMakeVisible (viewport);
        viewport.setViewedComponent (&content, false);
        viewport.setScrollBarsShown (true, false);
        viewport.setScrollBarThickness (10);
        addAndMakeVisible (playhead);
        addAndMakeVisible (hScroll);
        hScroll.setAutoHide (false);
        hScroll.addListener (this);

        addAndMakeVisible (addTrackButton);
        addTrackButton.setTooltip (TRANS ("Add a track"));
        addTrackButton.onClick = [this]
        {
            PopupMenu m;
            PopupMenu inst, synths;
            for (auto& name : getSampledInstrumentNames())
                inst.addItem (name, [this, name] { session.addTrack (TrackKind::synth, {}, name); });
            for (auto& name : getSynthPresetNames())
                synths.addItem (name, [this, name] { session.addTrack (TrackKind::synth, name, name); });
            inst.addSubMenu (TRANS ("Synthesizer"), synths);
            m.addSubMenu (TRANS ("Software Instrument"), inst);
            m.addItem (TRANS ("Drum Machine"), [this] { session.addTrack (TrackKind::drums); });
            m.addItem (TRANS ("Audio (Microphone / Guitar)"), [this] { session.addTrack (TrackKind::audio); });
            m.addSeparator();
            m.addItem (TRANS ("FX Bus - Reverb"), [this] { session.addBus ("Reverb"); });
            m.addItem (TRANS ("FX Bus - Delay"), [this] { session.addBus ("Delay"); });
            m.showMenuAsync (PopupMenu::Options().withTargetComponent (addTrackButton));
        };

        playhead.onPlayingPosition = [this] (te::TimePosition t)
        {
            if (followPlayhead)
                vs.ensureVisible (t, playhead.getWidth());
        };

        vs.edit.state.addListener (this);
        vs.addChangeListener (this);
        markAndUpdate (updateTracks);
    }

    ~ArrangeView() override
    {
        vs.edit.state.removeListener (this);
        vs.removeChangeListener (this);
    }

    bool followPlayhead = true;

    void paint (Graphics& g) override
    {
        g.fillAll (Theme::bg);
        g.setColour (Theme::panel);
        g.fillRect (0, 0, Theme::headerWidth, Theme::rulerHeight);
        g.setColour (Theme::textDim);
        g.setFont (FontOptions (11.0f, Font::bold));
        g.drawText (TRANS ("TRACKS"), 12, 0, 100, Theme::rulerHeight, Justification::centredLeft);
    }

    void resized() override
    {
        auto r = getLocalBounds();
        auto top = r.removeFromTop (Theme::rulerHeight);
        addTrackButton.setBounds (top.removeFromLeft (Theme::headerWidth).removeFromRight (34).reduced (4));
        ruler.setBounds (top);
        hScroll.setBounds (r.removeFromBottom (12).withTrimmedLeft (Theme::headerWidth));
        viewport.setBounds (r);
        layoutContent();
        playhead.setBounds (r.withTrimmedLeft (Theme::headerWidth).withTrimmedRight (viewport.getScrollBarThickness()));
        updateScrollBar();
    }

    void mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w) override
    {
        auto x = getLocalPoint (e.eventComponent, e.position).x - (float) Theme::headerWidth;

        if (e.mods.isCommandDown() || e.mods.isCtrlDown())
            vs.setZoom (vs.pixelsPerSecond * (w.deltaY > 0 ? 1.15 : 1.0 / 1.15), x);
        else if (e.mods.isShiftDown() || std::abs (w.deltaX) > std::abs (w.deltaY))
            vs.scrollBy (-(w.deltaX != 0 ? w.deltaX : w.deltaY) * 400.0);
        else
            viewport.mouseWheelMove (e.getEventRelativeTo (&viewport), w);
    }

    void zoomToFit()
    {
        auto len = vs.edit.getLength();
        if (len < 8s) len = 30s;
        vs.viewStart = 0s;
        vs.pixelsPerSecond = jmax (4.0, (double) (playhead.getWidth() - 40) / (len.inSeconds() + 2.0));
        vs.sendChangeMessage();
    }

private:
    Session& session;
    ViewState& vs;
    Ruler ruler;
    Viewport viewport;
    Component content;
    Playhead playhead;
    ScrollBar hScroll { false };
    TextButton addTrackButton { "+" };
    OwnedArray<TrackHeader> headers;
    OwnedArray<TrackLane> lanes;
    OwnedArray<AutomationLane> autoLanes;
    bool updateTracks = false, updateLayout = false;

    void layoutContent()
    {
        const int w = viewport.getMaximumVisibleWidth();
        const int h = vs.trackHeight;
        int y = 0;
        for (int i = 0; i < headers.size(); ++i)
        {
            const bool showAuto = shownParam (lanes[i]->getTrack()) != nullptr;
            const int extra = showAuto ? TrackHeader::autoH : 0;
            headers[i]->setBounds (0, y, Theme::headerWidth, h + extra);
            lanes[i]->setBounds (Theme::headerWidth, y, w - Theme::headerWidth, h);
            autoLanes[i]->setVisible (showAuto);
            autoLanes[i]->setBounds (Theme::headerWidth, y + h, w - Theme::headerWidth, extra);
            y += h + extra;
        }
        content.setSize (w, jmax (viewport.getHeight(), y + 60));
    }

    void updateScrollBar()
    {
        auto len = jmax (vs.edit.getLength().inSeconds() + 30.0, vs.xToTime (playhead.getWidth()).inSeconds() + 1.0);
        hScroll.setRangeLimits (0.0, len, dontSendNotification);
        hScroll.setCurrentRange (vs.viewStart.inSeconds(), playhead.getWidth() / vs.pixelsPerSecond, dontSendNotification);
    }

    void scrollBarMoved (ScrollBar*, double start) override
    {
        vs.viewStart = te::TimePosition::fromSeconds (start);
        vs.sendChangeMessage();
    }

    void changeListenerCallback (ChangeBroadcaster*) override
    {
        updateScrollBar();
        ruler.repaint();
        playhead.repaint();
    }

    void valueTreePropertyChanged (ValueTree& v, const Identifier& i) override
    {
        if (i == autoParamID && te::TrackList::isTrack (v)) markAndUpdate (updateLayout);
    }
    void valueTreeChildAdded (ValueTree&, ValueTree& c) override       { if (te::TrackList::isTrack (c)) markAndUpdate (updateTracks); }
    void valueTreeChildRemoved (ValueTree&, ValueTree& c, int) override { if (te::TrackList::isTrack (c)) markAndUpdate (updateTracks); }
    void valueTreeChildOrderChanged (ValueTree&, int, int) override     { markAndUpdate (updateTracks); }

    void handleAsyncUpdate() override
    {
        if (compareAndReset (updateLayout) && ! updateTracks)
        {
            layoutContent();
            return;
        }
        if (! compareAndReset (updateTracks))
            return;

        headers.clear();
        lanes.clear();
        autoLanes.clear();
        for (auto t : te::getAudioTracks (vs.edit))
        {
            content.addAndMakeVisible (headers.add (new TrackHeader (vs, session, t)));
            auto* lane = lanes.add (new TrackLane (vs, t));
            lane->onNeedTrack = [this] (const Loop& l) { return session.addTrack (l.kind, l.kind == TrackKind::drums ? "Drums" : l.instrument, l.instrument); };
            content.addAndMakeVisible (lane);
            content.addChildComponent (autoLanes.add (new AutomationLane (vs, t)));
        }
        layoutContent();
        updateScrollBar();
    }
};
} // namespace cadenza
