/*  Cadenza — Copyright (C) 2026 Vakajank-cy. GNU AGPL v3.
    Piano roll: draw, move, resize and delete notes; velocity lane; drum names. */
#pragma once
#include "Common.h"
#include "ClipTools.h"
#include "Instruments.h"
#include "EditTools.h"

namespace cadenza
{
class NoteEditor : public Component, private Timer, private ValueTree::Listener
{
public:
    NoteEditor (te::MidiClip& c) : clip (&c)
    {
        clip->state.addListener (this);
        startTimerHz (30);
        setWantsKeyboardFocus (true);
        isDrums = clip->getTrack() != nullptr && getKind (*clip->getTrack()) == TrackKind::drums;
        topNote = isDrums ? 53 : 84;

        // scroll to the notes that are already there
        auto& seq = clip->getSequence();
        if (seq.getNumNotes() > 0)
            topNote = jlimit (20, 127, seq.getNoteNumberRange().getEnd() + 6);
    }

    ~NoteEditor() override
    {
        if (clip != nullptr) clip->state.removeListener (this);
    }

    double gridBeats = 0.25;
    int scaleRoot = -1, scaleMask = 0;   // -1 = no scale shown
    std::function<void()> onChanged;

    te::MidiClip* getClip() { return clip.get(); }

    void paint (Graphics& g) override
    {
        g.fillAll (Theme::lane);
        if (clip == nullptr) return;

        auto grid = gridArea();
        auto keys = getLocalBounds().removeFromLeft (keyW).withTrimmedBottom (velH);

        // rows
        for (int n = bottomNote(); n <= topNote; ++n)
        {
            auto y = noteToY (n);
            const bool black = MidiMessage::isMidiNoteBlack (n);
            const bool inKit = ! isDrums || drumNameForNote (n).isNotEmpty();
            g.setColour (black ? Theme::bg : Theme::lane.brighter (inKit ? 0.03f : 0.0f));
            g.fillRect (grid.getX(), y, grid.getWidth(), rowH);
            if (scaleRoot >= 0 && ! isDrums)
            {
                if (tools::inScale (n, scaleRoot, scaleMask))
                {
                    g.setColour (Theme::accent.withAlpha (n % 12 == scaleRoot ? 0.16f : 0.08f));
                    g.fillRect (grid.getX(), y, grid.getWidth(), rowH);
                }
                else
                {
                    g.setColour (Colours::black.withAlpha (0.22f));
                    g.fillRect (grid.getX(), y, grid.getWidth(), rowH);
                }
            }
            if (n % 12 == 0) { g.setColour (Theme::gridBar); g.drawHorizontalLine (y + rowH - 1, (float) grid.getX(), (float) grid.getRight()); }
        }

        // beat lines
        const int beatsPerBar = jmax (1, clip->edit.tempoSequence.getTimeSig (0)->numerator.get());
        const double lenBeats = clipLengthBeats();
        for (double b = std::floor (viewBeat / gridBeats) * gridBeats; ; b += gridBeats)
        {
            auto x = beatToX (b);
            if (x > grid.getRight()) break;
            const bool bar = std::fmod (b, (double) beatsPerBar) < 1e-6;
            const bool beat = std::fmod (b, 1.0) < 1e-6;
            g.setColour (bar ? Theme::gridBar.brighter (0.2f) : beat ? Theme::gridBar : Theme::grid);
            g.drawVerticalLine (x, (float) grid.getY(), (float) grid.getBottom() + velH);
            if (bar)
            {
                g.setColour (Theme::textDim);
                g.setFont (FontOptions (10.5f));
                g.drawText (String ((int) (b / beatsPerBar) + 1), x + 3, grid.getY(), 30, 12, Justification::left);
            }
        }

        // outside the region
        g.setColour (Colours::black.withAlpha (0.35f));
        auto endX = beatToX (lenBeats);
        if (endX < grid.getRight())
            g.fillRect (Rectangle<int> (endX, grid.getY(), grid.getRight() - endX, grid.getHeight() + velH));

        // notes
        auto colour = clip->getTrack() != nullptr ? colourFor (*clip->getTrack()) : Theme::accent;
        for (auto n : clip->getSequence().getNotes())
        {
            auto r = noteRect (*n);
            if (! r.intersects (grid)) continue;
            const bool sel = selected.contains (n->state);
            auto c = colour.withMultipliedBrightness (0.6f + 0.5f * (float) n->getVelocity() / 127.0f);
            g.setColour (sel ? c.brighter (0.5f) : c);
            g.fillRoundedRectangle (r.toFloat().reduced (0.5f), 2.5f);
            g.setColour (sel ? Colours::white : Colours::black.withAlpha (0.5f));
            g.drawRoundedRectangle (r.toFloat().reduced (0.5f), 2.5f, sel ? 1.5f : 1.0f);
            if (r.getWidth() > 26 && rowH >= 12)
            {
                g.setColour (Colours::black.withAlpha (0.7f));
                g.setFont (FontOptions (9.5f));
                g.drawText (MidiMessage::getMidiNoteName (n->getNoteNumber(), true, true, 4), r.reduced (3, 0), Justification::centredLeft);
            }
        }

        // rubber-band selection
        if (drag.mode == DragMode::marquee)
        {
            g.setColour (Theme::accent.withAlpha (0.18f));
            g.fillRect (drag.box);
            g.setColour (Theme::accent);
            g.drawRect (drag.box, 1);
        }

        // velocity lane
        auto vel = Rectangle<int> (grid.getX(), getHeight() - velH, grid.getWidth(), velH);
        g.setColour (Theme::panel);
        g.fillRect (vel);
        g.setColour (Theme::grid);
        g.drawHorizontalLine (vel.getY(), (float) vel.getX(), (float) vel.getRight());
        for (auto n : clip->getSequence().getNotes())
        {
            auto x = beatToX (n->getStartBeat().inBeats());
            if (x < vel.getX() - 4 || x > vel.getRight()) continue;
            auto h = (int) ((velH - 8) * n->getVelocity() / 127.0f);
            g.setColour (selected.contains (n->state) ? Colours::white : colour);
            g.fillRect (x, vel.getBottom() - h - 2, 4, h);
        }
        g.setColour (Theme::textFaint);
        g.setFont (FontOptions (10.0f));
        g.drawText (TRANS ("Velocity"), getLocalBounds().removeFromBottom (velH).removeFromLeft (keyW), Justification::centred);

        // playhead
        auto& tr = clip->edit.getTransport();
        auto pb = clip->getContentBeatAtTime (tr.getPosition()).inBeats();
        auto px = beatToX (pb);
        if (px >= grid.getX())
        {
            g.setColour (Theme::playhead);
            g.fillRect (px - 1, 0, 2, getHeight());
        }

        // keyboard
        for (int n = bottomNote(); n <= topNote; ++n)
        {
            auto y = noteToY (n);
            const bool black = MidiMessage::isMidiNoteBlack (n);
            auto key = Rectangle<int> (keys.getX(), y, keyW, rowH);
            g.setColour (n == heldKey ? Theme::accent : black ? Colour (0xff2a2a2e) : Colour (0xffd8d8de));
            g.fillRect (key.withTrimmedRight (black ? 18 : 0));
            g.setColour (Colours::black.withAlpha (0.35f));
            g.drawHorizontalLine (y + rowH - 1, (float) key.getX(), (float) key.getRight());

            String label;
            if (isDrums) label = drumNameForNote (n);
            else if (n % 12 == 0) label = MidiMessage::getMidiNoteName (n, true, true, 4);

            if (label.isNotEmpty() && rowH >= 9)
            {
                g.setColour (isDrums ? Theme::text : Colours::black.withAlpha (0.75f));
                if (isDrums) { g.setColour (Theme::panelHi); g.fillRect (key); g.setColour (Theme::text); }
                g.setFont (FontOptions (jmin (11.0f, (float) rowH - 1)));
                g.drawText (label, key.reduced (5, 0), Justification::centredRight);
            }
        }
        g.setColour (Colours::black);
        g.drawVerticalLine (keyW, 0, (float) getHeight());
    }

    void mouseDown (const MouseEvent& e) override
    {
        grabKeyboardFocus();
        if (clip == nullptr) return;
        auto um = &clip->edit.getUndoManager();
        um->beginNewTransaction();
        drag = {};
        drag.start = e.getPosition();

        if (e.x < keyW && (e.mods.isCommandDown() || e.mods.isCtrlDown()))
        {
            // Ctrl/Cmd-click a key: select every note of that pitch
            const int pitch = yToNote (e.y);
            if (! e.mods.isShiftDown()) selected.clear();
            for (auto n : clip->getSequence().getNotes())
                if (n->getNoteNumber() == pitch && ! selected.contains (n->state)) selected.add (n->state);
            repaint();
            return;
        }

        if (e.x < keyW)
        {
            heldKey = yToNote (e.y);
            preview (heldKey);
            return;
        }

        if (e.y > getHeight() - velH)
        {
            drag.mode = DragMode::velocity;
            setVelocityAt (e.getPosition());
            return;
        }

        auto* hit = noteAt (e.getPosition());
        if (e.mods.isPopupMenu() || (hit != nullptr && e.getNumberOfClicks() > 1))
        {
            if (hit != nullptr)
            {
                selected.removeFirstMatchingValue (hit->state);
                clip->getSequence().removeNote (*hit, um);
            }
            changed();
            return;
        }

        if (hit == nullptr && (e.mods.isCommandDown() || e.mods.isCtrlDown() || e.mods.isAltDown()))
        {
            // Ctrl/Cmd (or Alt) + drag on an empty spot: rubber-band selection
            if (! e.mods.isShiftDown()) selected.clear();
            drag.mode = DragMode::marquee;
            drag.box = { e.x, e.y, 0, 0 };
            drag.before = selected;
            repaint();
            return;
        }

        if (hit == nullptr)
        {
            // add a note
            if (! e.mods.isShiftDown())
                selected.clear();
            auto beat = snap (xToBeat (e.x), true);
            auto len = lastLength > 0 ? lastLength : gridBeats;
            if (beat < 0 || beat >= clipLengthBeats()) return;
            auto note = yToNote (e.y);
            hit = clip->getSequence().addNote (note, te::BeatPosition::fromBeats (beat), te::BeatDuration::fromBeats (len),
                                               lastVelocity, 0, um);
            preview (note);
            drag.mode = DragMode::resize;
        }
        else
        {
            if (e.mods.isShiftDown() || e.mods.isCommandDown())
            {
                if (selected.contains (hit->state)) selected.removeFirstMatchingValue (hit->state);
                else selected.add (hit->state);
            }
            else if (! selected.contains (hit->state))
                selected = { hit->state };

            auto r = noteRect (*hit);
            drag.mode = (e.x > r.getRight() - 6 && r.getWidth() > 10) ? DragMode::resize : DragMode::move;
            if (drag.mode == DragMode::move) preview (hit->getNoteNumber());
        }

        if (! selected.contains (hit->state))
            selected.add (hit->state);

        drag.note = hit->state;
        drag.originals.clear();
        for (auto n : clip->getSequence().getNotes())
            if (selected.contains (n->state))
                drag.originals.push_back ({ n->state, n->getStartBeat().inBeats(), n->getLengthBeats().inBeats(), n->getNoteNumber() });
        repaint();
    }

    void mouseDrag (const MouseEvent& e) override
    {
        if (clip == nullptr) return;
        auto um = &clip->edit.getUndoManager();

        if (heldKey >= 0)
        {
            auto n = yToNote (e.y);
            if (n != heldKey) { heldKey = n; preview (n); repaint(); }
            return;
        }

        if (drag.mode == DragMode::velocity) { setVelocityAt (e.getPosition()); return; }
        if (drag.mode == DragMode::marquee)
        {
            drag.box = Rectangle<int> (drag.start, e.getPosition());
            selected = drag.before;
            for (auto n : clip->getSequence().getNotes())
                if (noteRect (*n).intersects (drag.box) && ! selected.contains (n->state))
                    selected.add (n->state);
            repaint();
            return;
        }
        if (drag.mode == DragMode::none) return;

        auto dBeats = (e.x - drag.start.x) / pxPerBeat;
        auto dNotes = -(int) std::round ((double) (e.y - drag.start.y) / rowH);

        for (auto& o : drag.originals)
            if (auto* n = findNote (o.state))
            {
                if (drag.mode == DragMode::move)
                {
                    auto s = jmax (0.0, snap (o.start + dBeats, false));
                    n->setStartAndLength (te::BeatPosition::fromBeats (s), te::BeatDuration::fromBeats (o.length), um);
                    auto newNote = jlimit (0, 127, o.note + dNotes);
                    if (newNote != n->getNoteNumber())
                    {
                        n->setNoteNumber (newNote, um);
                        if (n->state == drag.note) preview (newNote);
                    }
                }
                else
                {
                    auto end = snap (o.start + o.length + dBeats, false);
                    auto len = jmax (gridBeats > 0 ? gridBeats : 0.0625, end - o.start);
                    n->setStartAndLength (te::BeatPosition::fromBeats (o.start), te::BeatDuration::fromBeats (len), um);
                    if (n->state == drag.note) lastLength = len;
                }
            }
        repaint();
    }

    void mouseUp (const MouseEvent&) override
    {
        if (heldKey >= 0 || drag.mode != DragMode::none)
            stopPreview();
        heldKey = -1;
        drag.mode = DragMode::none;
        changed();
    }

    void mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w) override
    {
        if (e.mods.isAltDown())
        {
            // Alt + wheel: taller or shorter rows
            const int centre = yToNote (e.y);
            rowH = jlimit (6, 32, rowH + (w.deltaY > 0 ? 2 : -2));
            topNote = jlimit (visibleRows(), 127, centre + (e.y / rowH));
        }
        else if (e.mods.isCommandDown() || e.mods.isCtrlDown())
        {
            auto anchor = xToBeat (e.x);
            pxPerBeat = jlimit (12.0, 600.0, pxPerBeat * (w.deltaY > 0 ? 1.15 : 1 / 1.15));
            viewBeat = jmax (0.0, anchor - (e.x - gridArea().getX()) / pxPerBeat);
        }
        else if (e.mods.isShiftDown() || std::abs (w.deltaX) > std::abs (w.deltaY))
            viewBeat = jmax (0.0, viewBeat - (w.deltaX != 0 ? w.deltaX : w.deltaY) * 600.0 / pxPerBeat);
        else
            topNote = jlimit (visibleRows(), 127, topNote + (int) std::round (w.deltaY * 30.0));
        repaint();
    }

    bool keyPressed (const KeyPress& k) override
    {
        if (clip == nullptr) return false;
        auto um = &clip->edit.getUndoManager();

        if (k == KeyPress::deleteKey || k == KeyPress::backspaceKey)
        {
            um->beginNewTransaction();
            for (auto n : getSelectedNotes())
                clip->getSequence().removeNote (*n, um);
            selected.clear();
            changed();
            return true;
        }
        if (k == KeyPress ('a', ModifierKeys::commandModifier, 0))
        {
            selected.clear();
            for (auto n : clip->getSequence().getNotes()) selected.add (n->state);
            repaint();
            return true;
        }
        const auto cmd = ModifierKeys::commandModifier;
        if (k == KeyPress ('c', cmd, 0)) { copyNotes(); return true; }
        if (k == KeyPress ('x', cmd, 0)) { copyNotes(); um->beginNewTransaction ("Cut notes"); for (auto n : getSelectedNotes()) clip->getSequence().removeNote (*n, um); selected.clear(); changed(); return true; }
        if (k == KeyPress ('v', cmd, 0)) { pasteNotes (false); return true; }
        if (k == KeyPress ('d', cmd, 0)) { copyNotes(); pasteNotes (true); return true; }
        if (k == KeyPress::leftKey || k == KeyPress::rightKey)
        {
            // nudge by the grid (Shift: by a beat)
            um->beginNewTransaction ("Nudge notes");
            const double step = k.getModifiers().isShiftDown() ? 1.0 : (gridBeats > 0 ? gridBeats : 0.25);
            const double d = k == KeyPress::leftKey ? -step : step;
            for (auto n : getSelectedNotes())
                n->setStartAndLength (te::BeatPosition::fromBeats (jmax (0.0, n->getStartBeat().inBeats() + d)), n->getLengthBeats(), um);
            changed();
            return true;
        }
        if (k == KeyPress::escapeKey) { selected.clear(); repaint(); return true; }
        if (k == KeyPress::upKey || k == KeyPress::downKey)
        {
            um->beginNewTransaction();
            const int d = (k == KeyPress::upKey ? 1 : -1) * (k.getModifiers().isShiftDown() ? 12 : 1);
            for (auto n : getSelectedNotes()) n->setNoteNumber (jlimit (0, 127, n->getNoteNumber() + d), um);
            changed();
            return true;
        }
        return false;
    }

    void quantizeSelectedOrAll()
    {
        if (clip == nullptr || gridBeats <= 0) return;
        auto um = &clip->edit.getUndoManager();
        um->beginNewTransaction();
        auto notes = getSelectedNotes();
        if (notes.isEmpty()) notes = clip->getSequence().getNotes();
        for (auto n : notes)
            n->setStartAndLength (te::BeatPosition::fromBeats (std::round (n->getStartBeat().inBeats() / gridBeats) * gridBeats),
                                  n->getLengthBeats(), um);
        changed();
    }

    Array<te::MidiNote*> getSelectedNotes()
    {
        Array<te::MidiNote*> r;
        if (clip == nullptr) return r;
        for (auto n : clip->getSequence().getNotes())
            if (selected.contains (n->state)) r.add (n);
        return r;
    }

    // Note clipboard, shared by every piano roll (so notes can be pasted into another region).
    struct CopiedNote { int note; double start, length; int velocity; };
    static std::vector<CopiedNote>& noteClipboard() { static std::vector<CopiedNote> c; return c; }

    void copyNotes()
    {
        auto notes = getSelectedNotes();
        if (notes.isEmpty()) return;
        double first = 1e9;
        for (auto n : notes) first = jmin (first, n->getStartBeat().inBeats());
        auto& cb = noteClipboard();
        cb.clear();
        for (auto n : notes) cb.push_back ({ n->getNoteNumber(), n->getStartBeat().inBeats() - first, n->getLengthBeats().inBeats(), n->getVelocity() });
        pasteAnchor = first;
    }

    /** Pastes at the playhead (when it is inside the region), or right after the copied notes. */
    void pasteNotes (bool afterCopied)
    {
        auto& cb = noteClipboard();
        if (cb.empty() || clip == nullptr) return;
        auto um = &clip->edit.getUndoManager();
        um->beginNewTransaction (afterCopied ? "Duplicate notes" : "Paste notes");
        double span = 0;
        for (auto& n : cb) span = jmax (span, n.start + n.length);
        double at = pasteAnchor + snap (span + (gridBeats > 0 ? gridBeats * 0.49 : 0.0), false);
        const double play = clip->getContentBeatAtTime (clip->edit.getTransport().getPosition()).inBeats();
        if (! afterCopied && play >= 0 && play < clipLengthBeats()) at = snap (play, true);
        selected.clear();
        for (auto& n : cb)
            if (auto* added = clip->getSequence().addNote (n.note, te::BeatPosition::fromBeats (at + n.start), te::BeatDuration::fromBeats (n.length), n.velocity, 0, um))
                selected.add (added->state);
        pasteAnchor = at;
        changed();
    }

    void setClip (te::MidiClip* c)
    {
        if (clip != nullptr) clip->state.removeListener (this);
        clip = c;
        selected.clear();
        if (clip != nullptr) clip->state.addListener (this);
        repaint();
    }

private:
    te::MidiClip::Ptr clip;
    bool isDrums = false;
    static constexpr int keyW = 72, velH = 64;
    int rowH = 14, topNote = 84, heldKey = -1;
    double pxPerBeat = 80.0, viewBeat = 0.0, lastLength = 0.0;
    int lastVelocity = 100;
    double pasteAnchor = 0.0;
    Array<ValueTree> selected;

    enum class DragMode { none, move, resize, velocity, marquee };
    struct Orig { ValueTree state; double start, length; int note; };
    struct Drag { DragMode mode = DragMode::none; Point<int> start; ValueTree note; std::vector<Orig> originals; Rectangle<int> box; Array<ValueTree> before; } drag;

    Rectangle<int> gridArea() const    { return getLocalBounds().withTrimmedLeft (keyW).withTrimmedBottom (velH); }
    int visibleRows() const            { return jmax (1, gridArea().getHeight() / rowH); }
    int bottomNote() const             { return jmax (0, topNote - visibleRows()); }
    int noteToY (int n) const          { return (topNote - n) * rowH; }
    int yToNote (int y) const          { return jlimit (0, 127, topNote - y / rowH); }
    int beatToX (double b) const       { return gridArea().getX() + roundToInt ((b - viewBeat) * pxPerBeat); }
    double xToBeat (int x) const       { return viewBeat + (x - gridArea().getX()) / pxPerBeat; }
    double snap (double b, bool floorIt) const
    {
        if (gridBeats <= 0) return b;
        return (floorIt ? std::floor (b / gridBeats) : std::round (b / gridBeats)) * gridBeats;
    }
    double clipLengthBeats() const
    {
        return clip->getContentBeatAtTime (clip->getPosition().getEnd()).inBeats();
    }

    Rectangle<int> noteRect (te::MidiNote& n) const
    {
        auto x1 = beatToX (n.getStartBeat().inBeats());
        auto x2 = beatToX (n.getEndBeat().inBeats());
        return { x1, noteToY (n.getNoteNumber()), jmax (4, x2 - x1), rowH };
    }

    te::MidiNote* noteAt (Point<int> p)
    {
        auto& notes = clip->getSequence().getNotes();
        for (int i = notes.size(); --i >= 0;)
            if (noteRect (*notes[i]).contains (p))
                return notes[i];
        return nullptr;
    }

    te::MidiNote* findNote (const ValueTree& v)
    {
        for (auto n : clip->getSequence().getNotes())
            if (n->state == v) return n;
        return nullptr;
    }


    void setVelocityAt (Point<int> p)
    {
        auto v = jlimit (1, 127, (int) ((getHeight() - 2 - p.y) * 127.0f / (velH - 8)));
        auto um = &clip->edit.getUndoManager();
        auto sel = getSelectedNotes();
        bool any = false;
        for (auto n : clip->getSequence().getNotes())
        {
            auto x = beatToX (n->getStartBeat().inBeats());
            if (std::abs (x + 2 - p.x) <= 4 && (sel.isEmpty() || sel.contains (n)))
            {
                n->setVelocity (v, um);
                any = true;
            }
        }
        if (any) { lastVelocity = v; repaint(); }
    }

    void preview (int note)
    {
        if (auto t = dynamic_cast<te::AudioTrack*> (clip->getTrack()))
            t->playGuideNote (note, te::MidiChannel (1), lastVelocity, true, true, false);
    }

    void stopPreview()
    {
        if (clip != nullptr)
            if (auto t = dynamic_cast<te::AudioTrack*> (clip->getTrack()))
                t->turnOffGuideNotes();
    }

    void changed()
    {
        repaint();
        if (onChanged) onChanged();
    }

    void timerCallback() override
    {
        if (clip != nullptr && clip->edit.getTransport().isPlaying())
            repaint();
    }

    void resized() override
    {
        topNote = jmax (topNote, visibleRows());
    }

    void valueTreeChildAdded (ValueTree&, ValueTree&) override            { repaint(); }
    void valueTreeChildRemoved (ValueTree&, ValueTree&, int) override     { repaint(); }
    void valueTreePropertyChanged (ValueTree&, const Identifier&) override { repaint(); }
};


//==============================================================================
// Drum step sequencer: one row per drum sound, 16 steps per bar.
// Click a cell to add or remove a hit; Shift-click for an accent.
class StepGrid : public Component, private Timer, private ValueTree::Listener
{
public:
    explicit StepGrid (te::MidiClip& c) : clip (&c)
    {
        clip->state.addListener (this);
        startTimerHz (30);
    }
    ~StepGrid() override { if (clip != nullptr) clip->state.removeListener (this); }

    void paint (Graphics& g) override
    {
        g.fillAll (Theme::lane);
        if (clip == nullptr) return;
        auto& kit = drumKit();
        const int rows = (int) kit.size();
        const int steps = numSteps();
        auto colour = clip->getTrack() != nullptr ? colourFor (*clip->getTrack()) : Theme::accent;
        const float cellW = cellWidth(), cellH = cellHeight();

        // current step while playing
        auto beat = clip->getContentBeatAtTime (clip->edit.getTransport().getPosition()).inBeats();
        const int playing = clip->edit.getTransport().isPlaying() ? (int) std::floor (beat / stepBeats) : -1;

        for (int r = 0; r < rows; ++r)
        {
            // rows top to bottom: highest note first, so the kick is at the bottom like most drum machines
            const auto& sound = kit[(size_t) (rows - 1 - r)];
            auto rowArea = Rectangle<float> (0, (float) r * cellH, (float) labelW, cellH);
            g.setColour (r % 2 ? Theme::panel : Theme::panelHi);
            g.fillRect (rowArea);
            g.setColour (Theme::text);
            g.setFont (FontOptions (12.0f, Font::bold));
            g.drawText (sound.name, rowArea.reduced (10, 0), Justification::centredLeft);

            for (int st = 0; st < steps; ++st)
            {
                auto cell = Rectangle<float> ((float) labelW + (float) st * cellW, (float) r * cellH, cellW, cellH).reduced (2.0f);
                const bool beatStart = st % 4 == 0;
                auto* n = findNote (sound.note, st);
                Colour bg = (st / 4) % 2 ? Theme::bg : Theme::laneAlt.brighter (0.05f);
                if (st == playing) bg = bg.brighter (0.25f);
                g.setColour (bg);
                g.fillRoundedRectangle (cell, 3.0f);
                if (n != nullptr)
                {
                    const float v = (float) n->getVelocity() / 127.0f;
                    g.setColour (colour.withMultipliedBrightness (0.55f + 0.6f * v));
                    g.fillRoundedRectangle (cell, 3.0f);
                    if (n->getVelocity() >= 120)
                    {
                        g.setColour (Colours::white.withAlpha (0.8f));
                        g.fillEllipse (cell.withSizeKeepingCentre (5, 5));
                    }
                }
                if (beatStart)
                {
                    g.setColour (Theme::gridBar);
                    g.drawVerticalLine ((int) cell.getX() - 2, (float) r * cellH, (float) (r + 1) * cellH);
                }
            }
        }
    }

    void mouseDown (const MouseEvent& e) override
    {
        if (clip == nullptr || e.x < labelW) return;
        const int r = (int) (e.y / cellHeight());
        const int st = (int) ((e.x - labelW) / cellWidth());
        auto& kit = drumKit();
        if (r < 0 || r >= (int) kit.size() || st < 0 || st >= numSteps()) return;

        const int note = kit[(size_t) ((int) kit.size() - 1 - r)].note;
        auto um = &clip->edit.getUndoManager();
        um->beginNewTransaction();
        if (auto* n = findNote (note, st))
        {
            paintMode = 0;
            clip->getSequence().removeNote (*n, um);
        }
        else
        {
            paintMode = e.mods.isShiftDown() ? 2 : 1;
            addHit (note, st, um);
            if (auto t = dynamic_cast<te::AudioTrack*> (clip->getTrack()))
                t->playGuideNote (note, te::MidiChannel (1), 110, true, true, true);
        }
        lastCell = { r, st };
        repaint();
    }

    // drag across cells to paint (or erase) several hits
    void mouseDrag (const MouseEvent& e) override
    {
        if (clip == nullptr || e.x < labelW) return;
        const int r = (int) (e.y / cellHeight());
        const int st = (int) ((e.x - labelW) / cellWidth());
        auto& kit = drumKit();
        if (r < 0 || r >= (int) kit.size() || st < 0 || st >= numSteps() || Point<int> (r, st) == lastCell) return;
        lastCell = { r, st };
        const int note = kit[(size_t) ((int) kit.size() - 1 - r)].note;
        auto um = &clip->edit.getUndoManager();
        auto* n = findNote (note, st);
        if (paintMode == 0 && n != nullptr) clip->getSequence().removeNote (*n, um);
        else if (paintMode > 0 && n == nullptr) addHit (note, st, um);
        repaint();
    }

    void clearAll()
    {
        if (clip == nullptr) return;
        auto um = &clip->edit.getUndoManager();
        um->beginNewTransaction();
        auto notes = clip->getSequence().getNotes();
        for (int i = notes.size(); --i >= 0;)
            clip->getSequence().removeNote (*notes[i], um);
    }

    // a few starting points
    void loadPattern (const String& name)
    {
        clearAll();
        auto um = &clip->edit.getUndoManager();
        const int steps = numSteps();
        if (name == "Random")
        {
            for (auto [st, note] : edittools::randomDrumPattern (steps, 0))
                addHit (note, st, um, note == 42 ? (st % 2 ? 70 : 95) : 105);
            repaint();
            return;
        }
        for (int st = 0; st < steps; ++st)
        {
            const int s16 = st % 16;
            if (name == "Four on the Floor")
            {
                if (s16 % 4 == 0) addHit (36, st, um);
                if (s16 == 4 || s16 == 12) addHit (39, st, um);
                if (s16 % 4 == 2) addHit (46, st, um);
                if (s16 % 2 == 1) addHit (42, st, um, 80);
            }
            else if (name == "Hip-Hop")
            {
                if (s16 == 0 || s16 == 7 || s16 == 10) addHit (36, st, um);
                if (s16 == 4 || s16 == 12) addHit (38, st, um, 120);
                if (s16 % 2 == 0) addHit (42, st, um, s16 % 4 == 0 ? 100 : 75);
            }
            else if (name == "Rock")
            {
                if (s16 == 0 || s16 == 8 || s16 == 10) addHit (36, st, um);
                if (s16 == 4 || s16 == 12) addHit (38, st, um, 120);
                if (s16 % 2 == 0) addHit (42, st, um);
                if (st == 0) addHit (49, st, um);
            }
            else if (name == "Trap")
            {
                if (s16 == 0 || s16 == 6 || s16 == 11) addHit (36, st, um);
                if (s16 == 8) addHit (39, st, um, 120);
                addHit (42, st, um, s16 % 2 ? 70 : 100);
            }
            // 1.3
            else if (name == "Reggaeton")
            {
                if (s16 % 4 == 0) addHit (36, st, um);
                if (s16 == 3 || s16 == 6 || s16 == 11 || s16 == 14) addHit (38, st, um, 110);
                if (s16 % 2 == 0) addHit (42, st, um, 80);
            }
            else if (name == "Funk")
            {
                if (s16 == 0 || s16 == 3 || s16 == 10) addHit (36, st, um);
                if (s16 == 4 || s16 == 12) addHit (38, st, um, 120);
                if (s16 == 7 || s16 == 15) addHit (38, st, um, 55);   // ghost notes
                addHit (42, st, um, s16 % 2 ? 65 : 95);
            }
            else if (name == "Disco")
            {
                if (s16 % 4 == 0) addHit (36, st, um);
                if (s16 == 4 || s16 == 12) addHit (38, st, um, 115);
                if (s16 % 4 == 2) addHit (46, st, um, 100);
                else addHit (42, st, um, 70);
            }
            else if (name == "Drum & Bass")
            {
                if (s16 == 0 || s16 == 10) addHit (36, st, um);
                if (s16 == 4 || s16 == 12) addHit (38, st, um, 120);
                if (s16 % 2 == 0) addHit (51, st, um, 85);
            }
            else if (name == "Bossa Nova")
            {
                if (s16 == 0 || s16 == 3 || s16 == 8 || s16 == 11) addHit (36, st, um, 90);
                if (s16 == 0 || s16 == 3 || s16 == 6 || s16 == 10 || s16 == 13) addHit (37, st, um, 95);
                if (s16 % 2 == 0) addHit (70, st, um, 70);
            }

        }
        repaint();
    }

    void setClip (te::MidiClip* c)
    {
        if (clip != nullptr) clip->state.removeListener (this);
        clip = c;
        if (clip != nullptr) clip->state.addListener (this);
        repaint();
    }

private:
    te::MidiClip::Ptr clip;
    static constexpr int labelW = 110;
    static constexpr double stepBeats = 0.25;
    int paintMode = 1;
    Point<int> lastCell { -1, -1 };

    int numSteps() const
    {
        auto beats = clip->getContentBeatAtTime (clip->getPosition().getEnd()).inBeats();
        return jlimit (4, 128, (int) std::ceil (beats / stepBeats - 1e-6));
    }
    float cellWidth() const  { return jmax (14.0f, (float) (getWidth() - labelW) / (float) numSteps()); }
    float cellHeight() const { return (float) getHeight() / (float) drumKit().size(); }

    te::MidiNote* findNote (int note, int step) const
    {
        const double s = step * stepBeats;
        for (auto n : clip->getSequence().getNotes())
            if (n->getNoteNumber() == note && std::abs (n->getStartBeat().inBeats() - s) < stepBeats * 0.5)
                return n;
        return nullptr;
    }

    void addHit (int note, int step, juce::UndoManager* um, int velocity = -1)
    {
        if (velocity < 0) velocity = paintMode == 2 ? 127 : 100;
        clip->getSequence().addNote (note, te::BeatPosition::fromBeats (step * stepBeats),
                                     te::BeatDuration::fromBeats (stepBeats), velocity, 0, um);
    }

    void timerCallback() override { if (clip != nullptr && clip->edit.getTransport().isPlaying()) repaint(); }
    void valueTreeChildAdded (ValueTree&, ValueTree&) override            { repaint(); }
    void valueTreeChildRemoved (ValueTree&, ValueTree&, int) override     { repaint(); }
    void valueTreePropertyChanged (ValueTree&, const Identifier&) override { repaint(); }
};

//==============================================================================
// The panel at the bottom: toolbar + note editor (or step grid for drums) for one MIDI region.
class PianoRollPanel : public Component
{
public:
    PianoRollPanel()
    {
        title.setFont (FontOptions (13.0f, Font::bold));
        addAndMakeVisible (title);

        grid.addItemList ({ "1/4", "1/8", "1/16", "1/32", TRANS ("Off") }, 1);
        grid.setSelectedId (3, dontSendNotification);
        grid.onChange = [this]
        {
            static const double g[] = { 1.0, 0.5, 0.25, 0.125, 0.0 };
            if (editor != nullptr) editor->gridBeats = g[grid.getSelectedId() - 1];
        };
        addAndMakeVisible (grid);
        scale.addItem (TRANS ("No scale"), 1);
        {
            static const char* roots[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
            int id = 2;
            for (auto& sc : tools::scales())
            {
                for (int r = 0; r < 12; ++r)
                    scale.addItem (String (roots[r]) + " " + TRANS (sc.name), id++);
            }
        }
        scale.setSelectedId (1, dontSendNotification);
        scale.setTooltip (TRANS ("Highlight the notes of a scale"));
        scale.onChange = [this]
        {
            if (editor == nullptr) return;
            const int id = scale.getSelectedId();
            if (id <= 1) editor->scaleRoot = -1;
            else { editor->scaleRoot = (id - 2) % 12; editor->scaleMask = tools::scales()[(size_t) ((id - 2) / 12)].mask; }
            editor->repaint();
        };
        addAndMakeVisible (scale);
        addAndMakeVisible (quantize);
        quantize.onClick = [this] { if (editor != nullptr) editor->quantizeSelectedOrAll(); };
        addAndMakeVisible (toolsButton);
        toolsButton.setTooltip (TRANS ("Note tools: legato, chords, arpeggio, strum, swing, velocity, melody..."));
        toolsButton.onClick = [this]
        {
            if (editor == nullptr || editor->getClip() == nullptr) return;
            Component::SafePointer<NoteEditor> ed (editor.get());
            tools::noteToolsMenu (editor->getClip(), editor->getSelectedNotes(), editor->scaleRoot, editor->scaleMask,
                                  [ed] { if (ed) ed->repaint(); })
                .showMenuAsync (PopupMenu::Options().withTargetComponent (toolsButton));
        };
        addAndMakeVisible (close);
        close.onClick = [this] { if (onClose) onClose(); };

        for (auto* b : { &rollMode, &stepMode }) { addChildComponent (b); b->setClickingTogglesState (false); }
        rollMode.onClick = [this] { showSteps = false; update(); };
        stepMode.onClick = [this] { showSteps = true; update(); };
        static const StringArray patternNames { "Four on the Floor", "Hip-Hop", "Rock", "Trap", "Reggaeton", "Funk", "Disco", "Drum & Bass", "Bossa Nova" };
        patterns.addItemList (patternNames, 1);
        patterns.addSeparator();
        patterns.addItem (TRANS ("Random Beat"), 100);
        patterns.addItem (TRANS ("Clear"), 101);
        patterns.setTextWhenNothingSelected (TRANS ("Patterns..."));
        patterns.onChange = [this]
        {
            if (steps != nullptr)
            {
                const int id = patterns.getSelectedId();
                if (id == 101) steps->clearAll();
                else if (id == 100) steps->loadPattern ("Random");
                else if (id >= 1 && id <= patternNames.size()) steps->loadPattern (patternNames[id - 1]);
            }
            patterns.setSelectedId (0, dontSendNotification);
        };
        addChildComponent (patterns);
        hint.setText (TRANS ("Click: add note  -  Drag: move  -  Ctrl+drag: select  -  Ctrl+C/V: copy/paste  -  Alt+wheel: row height"),
                      dontSendNotification);
        hint.setColour (Label::textColourId, Theme::textFaint);
        hint.setFont (FontOptions (11.5f));
        addAndMakeVisible (hint);
    }

    std::function<void()> onClose;

    void setClip (te::MidiClip* c)
    {
        editor.reset();
        steps.reset();
        isDrums = false;
        if (c != nullptr)
        {
            editor = std::make_unique<NoteEditor> (*c);
            grid.onChange();
            scale.onChange();
            addChildComponent (*editor);
            isDrums = c->getTrack() != nullptr && getKind (*c->getTrack()) == TrackKind::drums;
            if (isDrums)
            {
                steps = std::make_unique<StepGrid> (*c);
                addChildComponent (*steps);
            }
            showSteps = isDrums;
            title.setText (c->getName() + (c->getTrack() ? "  -  " + c->getTrack()->getName() : String()), dontSendNotification);
        }
        update();
    }

    te::MidiClip* getClip() { return editor ? editor->getClip() : nullptr; }

    void paint (Graphics& g) override
    {
        g.fillAll (Theme::panel);
        g.setColour (Colours::black.withAlpha (0.6f));
        g.drawHorizontalLine (0, 0, (float) getWidth());
        if (editor == nullptr && steps == nullptr)
        {
            g.setColour (Theme::textDim);
            g.setFont (FontOptions (14.0f));
            g.drawText (TRANS ("Double-click a MIDI region to edit its notes - or double-click an empty spot on an instrument track to make one."),
                        getLocalBounds().withTrimmedTop (34), Justification::centred);
        }
    }

    void resized() override
    {
        auto r = getLocalBounds();
        auto bar = r.removeFromTop (34).reduced (8, 5);
        title.setBounds (bar.removeFromLeft (220));
        if (isDrums)
        {
            rollMode.setBounds (bar.removeFromLeft (90));
            bar.removeFromLeft (4);
            stepMode.setBounds (bar.removeFromLeft (110));
            bar.removeFromLeft (10);
        }
        close.setBounds (bar.removeFromRight (60));
        bar.removeFromRight (8);
        if (showSteps && isDrums)
            patterns.setBounds (bar.removeFromRight (150));
        else
        {
            quantize.setBounds (bar.removeFromRight (80));
            bar.removeFromRight (6);
            toolsButton.setBounds (bar.removeFromRight (70));
            bar.removeFromRight (6);
            grid.setBounds (bar.removeFromRight (80));
            bar.removeFromRight (6);
            scale.setBounds (bar.removeFromRight (170));
        }
        hint.setBounds (bar);
        if (editor != nullptr) editor->setBounds (r);
        if (steps != nullptr) steps->setBounds (r);
    }

    void update()
    {
        const bool st = showSteps && steps != nullptr;
        if (editor) editor->setVisible (! st);
        if (steps) steps->setVisible (st);
        rollMode.setVisible (isDrums);
        stepMode.setVisible (isDrums);
        rollMode.setToggleState (! st, dontSendNotification);
        stepMode.setToggleState (st, dontSendNotification);
        patterns.setVisible (st);
        quantize.setVisible (! st);
        toolsButton.setVisible (! st);
        grid.setVisible (! st);
        scale.setVisible (! st && ! isDrums);
        hint.setText (st ? TRANS ("Click a cell to add or remove a hit  -  Shift-click: accent  -  Drag to paint")
                         : TRANS ("Click: add note  -  Drag: move  -  Ctrl+drag: select  -  Ctrl+C/V: copy/paste  -  Alt+wheel: row height"),
                      dontSendNotification);
        resized();
        repaint();
    }

private:
    Label title, hint;
    ComboBox grid, scale;
    TextButton quantize { TRANS ("Quantize") }, toolsButton { TRANS ("Tools") }, close { TRANS ("Close") }, rollMode { TRANS ("Piano Roll") }, stepMode { TRANS ("Step Sequencer") };
    ComboBox patterns;
    std::unique_ptr<NoteEditor> editor;
    std::unique_ptr<StepGrid> steps;
    bool isDrums = false, showSteps = false;
};
} // namespace cadenza
