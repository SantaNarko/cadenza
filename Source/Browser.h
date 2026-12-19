/*  Cadenza — Copyright (C) 2026 Vakajank-cy. GNU AGPL v3.
    The Library panel: built-in loops and your own audio/MIDI files. Drag anything onto a track,
    or double-click to drop it on the selected track at the playhead. */
#pragma once
#include "Common.h"
#include "Loops.h"
#include "Session.h"

namespace cadenza
{
//==============================================================================
// Plays an audio file through the sound card, next to Tracktion, for previewing.
class PreviewPlayer : private ChangeListener
{
public:
    explicit PreviewPlayer (te::Engine& e) : engine (e)
    {
        formats.registerBasicFormats();
        player.setSource (&transport);
        engine.getDeviceManager().deviceManager.addAudioCallback (&player);
        transport.addChangeListener (this);
    }

    ~PreviewPlayer() override
    {
        transport.removeChangeListener (this);
        engine.getDeviceManager().deviceManager.removeAudioCallback (&player);
        transport.setSource (nullptr);
        player.setSource (nullptr);
    }

    void play (const File& f)
    {
        stop();
        if (auto* r = formats.createReaderFor (f))
        {
            source = std::make_unique<AudioFormatReaderSource> (r, true);
            transport.setSource (source.get(), 0, nullptr, r->sampleRate, 2);
            transport.setGain (0.8f);
            transport.start();
            current = f;
        }
    }

    void stop()
    {
        transport.stop();
        transport.setSource (nullptr);
        source.reset();
        current = File();
    }

    bool isPlaying (const File& f) const { return current == f && transport.isPlaying(); }
    std::function<void()> onStateChange;

private:
    te::Engine& engine;
    AudioFormatManager formats;
    AudioSourcePlayer player;
    AudioTransportSource transport;
    std::unique_ptr<AudioFormatReaderSource> source;
    File current;

    void changeListenerCallback (ChangeBroadcaster*) override { if (onStateChange) onStateChange(); }
};

//==============================================================================
class LibraryPanel : public Component,
                     private ListBoxModel,
                     private FileBrowserListener
{
public:
    LibraryPanel (Session& s) : session (s), preview (s.engine)
    {
        title.setText (TRANS ("Library"), dontSendNotification);
        title.setFont (FontOptions (15.0f, Font::bold));
        addAndMakeVisible (title);

        for (auto* b : { &loopsTab, &filesTab })
        {
            addAndMakeVisible (b);
            b->setClickingTogglesState (false);
        }
        loopsTab.onClick = [this] { showFiles = false; update(); };
        filesTab.onClick = [this] { showFiles = true; update(); };

        categories.addItemList ({ TRANS ("All loops"), TRANS ("Drums"), TRANS ("Bass"), TRANS ("Chords"), TRANS ("Melody") }, 1);
        categories.setSelectedId (1, dontSendNotification);
        categories.onChange = [this] { filterLoops(); };
        addAndMakeVisible (categories);

        list.setModel (this);
        list.setRowHeight (42);
        list.setColour (ListBox::backgroundColourId, Theme::bg);
        addAndMakeVisible (list);

        places.addItemList ({ TRANS ("Music"), TRANS ("Desktop"), TRANS ("Documents"), TRANS ("Downloads"), TRANS ("Cadenza songs") }, 1);
        places.setSelectedId (1, dontSendNotification);
        places.onChange = [this] { setFolder(); };
        addChildComponent (places);

        filter = std::make_unique<WildcardFileFilter> ("*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3;*.m4a;*.mid;*.midi", "*", "Audio and MIDI");
        thread.startThread (Thread::Priority::low);
        contents = std::make_unique<DirectoryContentsList> (filter.get(), thread);
        tree = std::make_unique<FileTreeComponent> (*contents);
        tree->setDragAndDropDescription ("cadenza-file");
        tree->addListener (this);
        tree->setColour (FileTreeComponent::backgroundColourId, Theme::bg);
        tree->setColour (TreeView::backgroundColourId, Theme::bg);
        addChildComponent (*tree);
        setFolder();

        addChildComponent (playButton);
        playButton.onClick = [this]
        {
            auto f = tree->getSelectedFile();
            if (preview.isPlaying (f)) preview.stop();
            else if (f.existsAsFile() && ! f.hasFileExtension ("mid;midi")) preview.play (f);
            updatePlayButton();
        };
        preview.onStateChange = [this] { updatePlayButton(); };

        hint.setFont (FontOptions (11.5f));
        hint.setColour (Label::textColourId, Theme::textFaint);
        hint.setJustificationType (Justification::topLeft);
        addAndMakeVisible (hint);

        filterLoops();
        update();
    }

    ~LibraryPanel() override
    {
        tree->removeListener (this);
        preview.stop();
    }

    void paint (Graphics& g) override
    {
        g.fillAll (Theme::panel);
        g.setColour (Colours::black.withAlpha (0.5f));
        g.drawVerticalLine (getWidth() - 1, 0, (float) getHeight());
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (10, 8).withTrimmedRight (1);
        title.setBounds (r.removeFromTop (24));
        r.removeFromTop (4);
        auto tabs = r.removeFromTop (26);
        loopsTab.setBounds (tabs.removeFromLeft (tabs.getWidth() / 2 - 2));
        filesTab.setBounds (tabs.removeFromRight (tabs.getWidth() - 4));
        r.removeFromTop (8);
        hint.setBounds (r.removeFromBottom (58));
        if (showFiles)
        {
            auto row = r.removeFromTop (26);
            playButton.setBounds (row.removeFromRight (64));
            row.removeFromRight (6);
            places.setBounds (row);
            r.removeFromTop (6);
            tree->setBounds (r);
        }
        else
        {
            categories.setBounds (r.removeFromTop (26));
            r.removeFromTop (6);
            list.setBounds (r);
        }
    }

    // Double-click: add to the selected track (or a new suitable one) at the playhead.
    void addLoopToSong (const Loop& loop)
    {
        auto* edit = session.getEdit();
        auto* t = session.selectedTrack();
        const bool fits = t != nullptr && (loop.kind == TrackKind::drums ? getKind (*t) == TrackKind::drums : getKind (*t) == TrackKind::synth);
        if (! fits)
            t = session.addTrack (loop.kind, loop.kind == TrackKind::drums ? "Drums" : loop.instrument, loop.instrument);
        if (t != nullptr)
            if (auto mc = LoopLibrary::insert (loop, *t, edit->getTransport().getPosition()))
                session.selection.selectOnly (mc);
    }

private:
    Session& session;
    PreviewPlayer preview;
    Label title, hint;
    TextButton loopsTab { TRANS ("Loops") }, filesTab { TRANS ("Files") }, playButton { TRANS ("Play") };
    ComboBox categories, places;
    ListBox list;
    TimeSliceThread thread { "Cadenza file browser" };
    std::unique_ptr<WildcardFileFilter> filter;
    std::unique_ptr<DirectoryContentsList> contents;
    std::unique_ptr<FileTreeComponent> tree;
    std::vector<const Loop*> shown;
    bool showFiles = false;

    void update()
    {
        loopsTab.setToggleState (! showFiles, dontSendNotification);
        filesTab.setToggleState (showFiles, dontSendNotification);
        list.setVisible (! showFiles);
        categories.setVisible (! showFiles);
        tree->setVisible (showFiles);
        places.setVisible (showFiles);
        playButton.setVisible (showFiles);
        hint.setText (showFiles ? TRANS ("Drag a file onto a track, or double-click it to add it at the playhead. Select an audio file and press Play to hear it.")
                                : TRANS ("Drag a loop onto a track, or double-click it to add it at the playhead. Loops follow your song's tempo."),
                      dontSendNotification);
        resized();
    }

    void filterLoops()
    {
        shown.clear();
        static const char* cats[] = { "", "Drums", "Bass", "Chords", "Melody" };
        const String cat = cats[jlimit (0, 4, categories.getSelectedId() - 1)];
        for (auto& l : LoopLibrary::all())
            if (cat.isEmpty() || l.category == cat)
                shown.push_back (&l);
        list.updateContent();
        list.repaint();
    }

    void setFolder()
    {
        File dir;
        switch (places.getSelectedId())
        {
            case 1: dir = File::getSpecialLocation (File::userMusicDirectory); break;
            case 2: dir = File::getSpecialLocation (File::userDesktopDirectory); break;
            case 3: dir = File::getSpecialLocation (File::userDocumentsDirectory); break;
            case 4: dir = File::getSpecialLocation (File::userHomeDirectory).getChildFile (TRANS ("Downloads")); break;
            default: dir = Session::songsFolder(); break;
        }
        contents->setDirectory (dir, true, true);
    }

    void updatePlayButton()
    {
        playButton.setButtonText (preview.isPlaying (tree->getSelectedFile()) ? TRANS ("Stop") : TRANS ("Play"));
    }

    // ListBoxModel (loops)
    int getNumRows() override { return (int) shown.size(); }

    void paintListBoxItem (int row, Graphics& g, int w, int h, bool selected) override
    {
        if (! isPositiveAndBelow (row, (int) shown.size())) return;
        auto& l = *shown[(size_t) row];
        auto c = l.category == "Drums" ? Theme::trackColour (0) : l.category == "Bass" ? Theme::trackColour (3)
               : l.category == "Chords" ? Theme::trackColour (1) : Theme::trackColour (2);
        g.setColour (selected ? Theme::panelHi.brighter (0.05f) : Theme::bg);
        g.fillRect (0, 0, w, h);
        g.setColour (c);
        g.fillRoundedRectangle (6.0f, 6.0f, 4.0f, (float) h - 12.0f, 2.0f);

        // tiny picture of the notes
        auto pic = Rectangle<float> ((float) w - 70.0f, 7.0f, 60.0f, (float) h - 14.0f);
        g.setColour (c.withAlpha (0.12f));
        g.fillRoundedRectangle (pic, 3.0f);
        int lo = 127, hi = 0;
        for (auto& n : l.notes) { lo = jmin (lo, n.note); hi = jmax (hi, n.note); }
        g.setColour (c.withAlpha (0.9f));
        for (auto& n : l.notes)
        {
            auto x = pic.getX() + (float) (n.start / l.lengthBeats) * pic.getWidth();
            auto y = pic.getBottom() - 3.0f - (hi > lo ? (float) (n.note - lo) / (float) (hi - lo) : 0.5f) * (pic.getHeight() - 6.0f);
            g.fillRect (x, y - 1.0f, jmax (1.5f, (float) (n.length / l.lengthBeats) * pic.getWidth()), 2.0f);
        }

        g.setColour (Theme::text);
        g.setFont (FontOptions (13.0f, Font::bold));
        g.drawText (l.name, 18, 3, w - 96, 18, Justification::centredLeft, true);
        g.setColour (Theme::textDim);
        g.setFont (FontOptions (11.0f));
        g.drawText (TRANS (l.category) + "  -  " + String ((int) (l.lengthBeats / 4)) + " " + TRANS ("bars")
                        + (l.instrument.isNotEmpty() ? "  -  " + TRANS (l.instrument) : String()),
                    18, 21, w - 96, 15, Justification::centredLeft, true);
    }

    var getDragSourceDescription (const SparseSet<int>& rows) override
    {
        if (rows.isEmpty() || ! isPositiveAndBelow (rows[0], (int) shown.size())) return {};
        return "cadenza-loop:" + shown[(size_t) rows[0]]->id;
    }

    void listBoxItemDoubleClicked (int row, const MouseEvent&) override
    {
        if (isPositiveAndBelow (row, (int) shown.size()))
            addLoopToSong (*shown[(size_t) row]);
    }

    // FileBrowserListener (files)
    void selectionChanged() override { updatePlayButton(); }
    void fileClicked (const File&, const MouseEvent&) override {}
    void browserRootChanged (const File&) override {}

    void fileDoubleClicked (const File& f) override
    {
        if (! f.existsAsFile()) return;
        auto* edit = session.getEdit();
        const bool midi = f.hasFileExtension ("mid;midi");
        auto* t = session.selectedTrack();
        if (t == nullptr || midi != isInstrument (*t) || isBus (*t))
            t = session.addTrack (midi ? TrackKind::synth : TrackKind::audio, f.getFileNameWithoutExtension(), midi ? "Piano" : String());
        if (t != nullptr && importHandler)
            importHandler (*t, f, edit->getTransport().getPosition());
    }

public:
    std::function<void (te::AudioTrack&, const File&, te::TimePosition)> importHandler;
};
} // namespace cadenza
