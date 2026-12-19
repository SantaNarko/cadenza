/*  Cadenza — Copyright (C) 2026 Vakajank-cy. GNU AGPL v3.
    The welcome guide shown the first time Cadenza starts (and from Help > Welcome Guide). */
#pragma once
#include "Common.h"

namespace cadenza
{
class WelcomeGuide : public Component
{
public:
    WelcomeGuide()
    {
        for (auto* b : { &back, &next, &skip })
            addAndMakeVisible (b);
        next.setColour (TextButton::buttonColourId, Theme::accent);
        back.onClick = [this] { page = jmax (0, page - 1); update(); };
        next.onClick = [this]
        {
            if (page == (int) pages().size() - 1) { if (onClose) onClose(); return; }
            ++page;
            update();
        };
        skip.onClick = [this] { if (onClose) onClose(); };
        update();
    }

    std::function<void()> onClose;

    void paint (Graphics& g) override
    {
        g.fillAll (Colours::black.withAlpha (0.55f));
        auto card = cardBounds().toFloat();
        g.setColour (Theme::panel);
        g.fillRoundedRectangle (card, 16.0f);
        g.setColour (Theme::accent.withAlpha (0.6f));
        g.drawRoundedRectangle (card.reduced (0.5f), 16.0f, 1.0f);

        auto& p = pages()[(size_t) page];
        auto r = card.reduced (36.0f, 30.0f);

        // step dots
        auto dots = r.removeFromTop (12.0f);
        for (int i = 0; i < (int) pages().size(); ++i)
        {
            g.setColour (i == page ? Theme::accent : Theme::grid);
            g.fillEllipse (dots.getX() + (float) i * 18.0f, dots.getY(), 9.0f, 9.0f);
        }
        r.removeFromTop (18.0f);

        g.setColour (Theme::accent);
        g.setFont (FontOptions (13.0f, Font::bold));
        g.drawText (p.kicker, r.removeFromTop (20.0f), Justification::centredLeft);
        g.setColour (Theme::text);
        g.setFont (FontOptions (26.0f, Font::bold));
        g.drawText (p.title, r.removeFromTop (40.0f), Justification::centredLeft);
        r.removeFromTop (10.0f);

        AttributedString text;
        text.setLineSpacing (5.0f);
        text.append (p.body, FontOptions (15.5f), Theme::textDim);
        text.draw (g, r.withTrimmedBottom (60.0f));
    }

    void resized() override
    {
        auto card = cardBounds().reduced (36, 26);
        auto row = card.removeFromBottom (36);
        next.setBounds (row.removeFromRight (190));
        row.removeFromRight (8);
        back.setBounds (row.removeFromRight (100));
        skip.setBounds (row.removeFromLeft (150));
    }

    void mouseDown (const MouseEvent&) override {}   // block clicks to the app behind

    bool keyPressed (const KeyPress& k) override
    {
        if (k == KeyPress::escapeKey) { if (onClose) onClose(); return true; }
        if (k == KeyPress::rightKey || k == KeyPress::returnKey) { next.triggerClick(); return true; }
        if (k == KeyPress::leftKey) { back.triggerClick(); return true; }
        return true;
    }

private:
    struct Page { String kicker, title, body; };
    int page = 0;
    TextButton back { TRANS ("Back") }, next, skip { TRANS ("Skip the tour") };

    static const std::vector<Page>& pages()
    {
        static const std::vector<Page> p {
            { TRANS ("WELCOME"), TRANS ("Welcome to Cadenza"),
              TRANS ("Cadenza is a free music studio. You can record, write music with virtual instruments, mix and export your songs.\n\n"
                     "We opened a demo song for you. Press Space to listen to it, and press Space again to stop.") },
            { TRANS ("STEP 1"), TRANS ("Tracks and regions"),
              TRANS ("Every row is a track: drums, an instrument or audio. The coloured blocks are regions.\n\n"
                     "Drag a region to move it, drag its edge to make it shorter or longer, and Alt-drag to copy it. "
                     "Press + at the top of the track list to add a track.") },
            { TRANS ("STEP 2"), TRANS ("Loops: music in seconds"),
              TRANS ("Press Y (or the Library button) to open the loops. There are beats, bass lines, chords and melodies.\n\n"
                     "Drag a loop onto a track, or double-click it. Loops always follow your song's tempo.") },
            { TRANS ("STEP 3"), TRANS ("Write your own notes"),
              TRANS ("Double-click a region to open the piano roll: click to add a note, drag to move it, right-click to delete it.\n\n"
                     "On drum tracks, use the Step Sequencer: click the squares to make a beat. "
                     "Press K to play notes with your computer keyboard (A, S, D, F...).") },
            { TRANS ("STEP 4"), TRANS ("Record"),
              TRANS ("Press R on a track to arm it, then press the red Record button (or the R key).\n\n"
                     "Audio tracks record your microphone or guitar; instrument tracks record your MIDI keyboard. "
                     "Turn on the metronome with M.") },
            { TRANS ("STEP 5"), TRANS ("Mix and share"),
              TRANS ("Press X for the mixer: faders, pan, effects (EQ, reverb, delay...) and sends to the reverb bus. "
                     "Press A to draw automation, like a fade-out.\n\n"
                     "When the song is ready, press Ctrl+B (Cmd+B on a Mac) to export it as MP3 or WAV. Have fun!") }
        };
        return p;
    }

    Rectangle<int> cardBounds() const
    {
        return getLocalBounds().withSizeKeepingCentre (jmin (620, getWidth() - 40), jmin (420, getHeight() - 40));
    }

    void update()
    {
        back.setEnabled (page > 0);
        next.setButtonText (page == (int) pages().size() - 1 ? TRANS ("Let's make music") : TRANS ("Next"));
        repaint();
    }
};
} // namespace cadenza
