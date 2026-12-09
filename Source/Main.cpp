/*  Cadenza — a free, open-source music studio.
    Copyright (C) 2026 SantaNarko

    This program is free software: you can redistribute it and/or modify it under the
    terms of the GNU Affero General Public License as published by the Free Software
    Foundation, either version 3 of the License, or (at your option) any later version.
    It is distributed WITHOUT ANY WARRANTY. See the LICENSE file for details. */

#include "Common.h"
#include "LookAndFeel.h"
#include "Session.h"
#include "ViewState.h"
#include "Arrange.h"
#include "PianoRoll.h"
#include "Plugins.h"
#include "Mixer.h"
#include "TransportBar.h"

namespace cadenza
{
//==============================================================================
class MainComponent : public Component,
                      public MenuBarModel,
                      private ChangeListener,
                      private Timer
{
public:
    explicit MainComponent (Session& s) : session (s)
    {
        session.addChangeListener (this);
        setWantsKeyboardFocus (true);
        rebuild();
        startTimerHz (2);
    }

    ~MainComponent() override
    {
        session.removeChangeListener (this);
        clearViews();
    }

    std::function<void (String)> onTitleChanged;

    //==============================================================================
    void paint (Graphics& g) override { g.fillAll (Theme::bg); }

    void resized() override
    {
        if (transport == nullptr) return;
        auto r = getLocalBounds();
        transport->setBounds (r.removeFromTop (Theme::transportH));

        if (keyboardVisible)
            keyboard->setBounds (r.removeFromBottom (88));

        Component* bottom = mixerVisible ? (Component*) mixer.get() : editorVisible ? (Component*) pianoRoll.get() : nullptr;
        if (bottom != nullptr)
        {
            const int h = jlimit (160, jmax (160, r.getHeight() - 160), bottomHeight);
            bottom->setBounds (r.removeFromBottom (h));
            divider.setBounds (r.removeFromBottom (5));
        }
        divider.setVisible (bottom != nullptr);
        arrange->setBounds (r);
    }

    //==============================================================================
    bool keyPressed (const KeyPress& k) override
    {
        auto* edit = session.getEdit();
        if (edit == nullptr) return false;
        const auto cmd = ModifierKeys::commandModifier;
        auto& um = edit->getUndoManager();

        if (k == KeyPress::spaceKey)                     { transport->togglePlay(); return true; }
        if (k == KeyPress::returnKey)                    { edit->getTransport().setPosition (0s); return true; }
        if (k == KeyPress ('z', cmd, 0))                 { um.undo(); return true; }
        if (k == KeyPress ('z', cmd | ModifierKeys::shiftModifier, 0) || k == KeyPress ('y', cmd, 0)) { um.redo(); return true; }
        if (k == KeyPress ('s', cmd, 0))                 { save(); return true; }
        if (k == KeyPress ('s', cmd | ModifierKeys::shiftModifier, 0)) { saveAs(); return true; }
        if (k == KeyPress ('o', cmd, 0))                 { openSong(); return true; }
        if (k == KeyPress ('n', cmd, 0))                 { newSong(); return true; }
        if (k == KeyPress ('t', cmd, 0))                 { um.beginNewTransaction(); session.splitSelectedAtPlayhead(); return true; }
        if (k == KeyPress ('d', cmd, 0))                 { um.beginNewTransaction(); session.duplicateSelectedClips(); return true; }
        if (k == KeyPress ('b', cmd, 0))                 { exportSong(); return true; }
        if (k == KeyPress::deleteKey || k == KeyPress::backspaceKey) { um.beginNewTransaction(); session.deleteSelected(); return true; }

        if (k.getModifiers().isAnyModifierKeyDown())
            return false;

        switch (CharacterFunctions::toLowerCase (k.getTextCharacter()))
        {
            case 'r': transport->toggleRecord(); return true;
            case 'c': { auto& t = edit->getTransport(); if (t.getLoopRange().getLength() <= 0s) t.setLoopRange ({ 0s, edit->tempoSequence.toTime (te::BeatPosition::fromBeats (16.0)) }); t.looping = ! t.looping.get(); return true; }
            case 'm': edit->clickTrackEnabled = ! edit->clickTrackEnabled.get(); return true;
            case 'x': toggleMixer(); return true;
            case 'e': toggleEditor(); return true;
            case 'k': toggleKeyboard(); return true;
            case 'z': arrange->zoomToFit(); return true;
            default: break;
        }
        return false;
    }

    //==============================================================================
    // Menus
    StringArray getMenuBarNames() override { return { "File", "Edit", "Track", "View", "Options", "Help" }; }

    PopupMenu getMenuForIndex (int index, const String&) override
    {
        PopupMenu m;
        auto item = [&m] (const String& name, const String& shortcut, std::function<void()> fn, bool enabled = true, bool ticked = false)
        {
            PopupMenu::Item i (name);
            i.setAction (std::move (fn)).setEnabled (enabled).setTicked (ticked);
            if (shortcut.isNotEmpty()) i.shortcutKeyDescription = shortcut;
            m.addItem (i);
        };
        const String c = SystemStats::getOperatingSystemType() & SystemStats::MacOSX ? "Cmd+" : "Ctrl+";
        auto* edit = session.getEdit();

        if (index == 0)
        {
            item ("New Song", c + "N", [this] { newSong(); });
            item ("Open...", c + "O", [this] { openSong(); });
            RecentlyOpenedFilesList recent;
            recent.restoreFromString (session.engine.getPropertyStorage().getPropertiesFile().getValue ("cadenzaRecent"));
            PopupMenu r;
            for (int i = 0; i < recent.getNumFiles(); ++i)
                r.addItem (recent.getFile (i).getFileNameWithoutExtension(), [this, f = recent.getFile (i)] { openFile (f); });
            m.addSubMenu ("Open Recent", r, r.getNumItems() > 0);
            m.addSeparator();
            item ("Save", c + "S", [this] { save(); });
            item ("Save As...", c + "Shift+S", [this] { saveAs(); });
            m.addSeparator();
            item ("Import Audio or MIDI File...", {}, [this] { importFile(); });
            item ("Export Song (WAV / FLAC / OGG)...", c + "B", [this] { exportSong(); });
            item ("Export Cycle Range...", {}, [this] { exportSong (true); });
            m.addSeparator();
            item ("Quit", c + "Q", [] { JUCEApplication::getInstance()->systemRequestedQuit(); });
        }
        else if (index == 1 && edit != nullptr)
        {
            auto& um = edit->getUndoManager();
            item ("Undo " + um.getUndoDescription(), c + "Z", [&um] { um.undo(); }, um.canUndo());
            item ("Redo", c + "Shift+Z", [&um] { um.redo(); }, um.canRedo());
            m.addSeparator();
            item ("Split at Playhead", c + "T", [this, &um] { um.beginNewTransaction(); session.splitSelectedAtPlayhead(); });
            item ("Duplicate", c + "D", [this, &um] { um.beginNewTransaction(); session.duplicateSelectedClips(); });
            item ("Delete", "Del", [this, &um] { um.beginNewTransaction(); session.deleteSelected(); });
            item ("Select All Regions", {}, [this, edit]
            {
                session.selection.deselectAll();
                for (auto t : te::getAudioTracks (*edit))
                    for (auto cl : t->getClips()) session.selection.addToSelection (cl);
            });
        }
        else if (index == 2)
        {
            item ("New Software Instrument Track", {}, [this] { session.addTrack (TrackKind::synth); });
            item ("New Drum Machine Track", {}, [this] { session.addTrack (TrackKind::drums); });
            item ("New Audio Track", {}, [this] { session.addTrack (TrackKind::audio); });
            m.addSeparator();
            item ("Delete Selected Track", {}, [this]
            {
                if (auto t = session.selectedTrack()) { session.selection.deselectAll(); t->edit.deleteTrack (t); }
            }, session.selectedTrack() != nullptr);
        }
        else if (index == 3)
        {
            item ("Mixer", "X", [this] { toggleMixer(); }, true, mixerVisible);
            item ("Piano Roll", "E", [this] { toggleEditor(); }, true, editorVisible);
            item ("Musical Typing Keyboard", "K", [this] { toggleKeyboard(); }, true, keyboardVisible);
            m.addSeparator();
            item ("Zoom to Fit", "Z", [this] { arrange->zoomToFit(); });
            item ("Zoom In", c + "Wheel", [this] { vs->setZoom (vs->pixelsPerSecond * 1.4, 0); });
            item ("Zoom Out", c + "Wheel", [this] { vs->setZoom (vs->pixelsPerSecond / 1.4, 0); });
            PopupMenu h;
            for (auto [name, px] : { std::pair { "Small", 54 }, { "Medium", 78 }, { "Large", 120 } })
                h.addItem (name, true, vs->trackHeight == px, [this, px = px] { vs->trackHeight = px; arrange->resized(); });
            m.addSubMenu ("Track Height", h);
        }
        else if (index == 4)
        {
            item ("Audio & MIDI Settings...", {}, [this] { showAudioSettings(); });
            item ("Scan for Plugins (VST3/AU)...", {}, [this] { showPluginScanner (session.engine); });
            if (edit != nullptr)
            {
                item ("Metronome", "M", [edit] { edit->clickTrackEnabled = ! edit->clickTrackEnabled.get(); }, true, edit->clickTrackEnabled.get());
                item ("Count-in One Bar When Recording", {}, [edit]
                {
                    edit->setCountInMode (edit->getCountInMode() == te::Edit::CountIn::none ? te::Edit::CountIn::oneBar : te::Edit::CountIn::none);
                }, true, edit->getCountInMode() != te::Edit::CountIn::none);
            }
        }
        else if (index == 5)
        {
            item ("Keyboard Shortcuts", {}, [] { showShortcuts(); });
            item ("Cadenza on GitHub", {}, [] { URL ("https://github.com/SantaNarko/cadenza").launchInDefaultBrowser(); });
            item ("About Cadenza", {}, [] { showAbout(); });
        }
        return m;
    }

    void menuItemSelected (int, int) override {}

    //==============================================================================
    void newSong()
    {
        confirmUnsaved ([this] { session.newSong(); });
    }

    void openSong()
    {
        chooser = std::make_unique<FileChooser> ("Open a song", Session::songsFolder(), "*.cadenza;*.tracktionedit");
        chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles,
                              [this] (const FileChooser& fc) { if (fc.getResult().existsAsFile()) openFile (fc.getResult()); });
    }

    void openFile (const File& f)
    {
        confirmUnsaved ([this, f]
        {
            if (session.open (f)) addRecent (f);
            else AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, "Cadenza", "Couldn't open " + f.getFileName());
        });
    }

    void save()
    {
        if (session.isUntitled()) saveAs();
        else session.save();
    }

    void saveAs (std::function<void()> then = {})
    {
        chooser = std::make_unique<FileChooser> ("Save song as", session.getFile(), "*.cadenza");
        chooser->launchAsync (FileBrowserComponent::saveMode | FileBrowserComponent::canSelectFiles | FileBrowserComponent::warnAboutOverwriting,
                              [this, then] (const FileChooser& fc)
                              {
                                  auto f = fc.getResult();
                                  if (f == File()) return;
                                  session.saveAs (f.withFileExtension (".cadenza"));
                                  addRecent (session.getFile());
                                  if (then) then();
                              });
    }

    void exportSong (bool cycleOnly = false)
    {
        auto def = File::getSpecialLocation (File::userMusicDirectory).getChildFile (session.getTitle() + ".wav");
        chooser = std::make_unique<FileChooser> ("Export song", def, "*.wav;*.flac;*.ogg");
        chooser->launchAsync (FileBrowserComponent::saveMode | FileBrowserComponent::canSelectFiles | FileBrowserComponent::warnAboutOverwriting,
                              [this, cycleOnly] (const FileChooser& fc)
                              {
                                  auto f = fc.getResult();
                                  if (f == File()) return;
                                  if (! f.hasFileExtension ("wav;flac;ogg")) f = f.withFileExtension (".wav");
                                  if (session.exportTo (f, cycleOnly))
                                      f.revealToUser();
                                  else
                                      AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, "Export",
                                                                        "Nothing was exported - is the song empty?");
                              });
    }

    void importFile()
    {
        auto* t = session.selectedTrack();
        chooser = std::make_unique<FileChooser> ("Import", File::getSpecialLocation (File::userMusicDirectory),
                                                 session.engine.getAudioFileFormatManager().readFormatManager.getWildcardForAllFormats() + ";*.mid;*.midi");
        chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles,
                              [this, t] (const FileChooser& fc)
                              {
                                  auto f = fc.getResult();
                                  if (! f.existsAsFile()) return;
                                  const bool midi = f.hasFileExtension ("mid;midi");
                                  auto* target = t;
                                  if (target == nullptr || (midi != isInstrument (*target)))
                                      target = session.addTrack (midi ? TrackKind::synth : TrackKind::audio, f.getFileNameWithoutExtension());
                                  if (target == nullptr) return;
                                  TrackLane lane (*vs, target);
                                  lane.importFile (f, session.getEdit()->getTransport().getPosition());
                              });
    }

    // Asks to save first if the song has changes. Calls `then` unless the user cancels.
    void confirmUnsaved (std::function<void()> then)
    {
        if (! session.hasUnsavedChanges()) { then(); return; }

        auto opts = MessageBoxOptions().withIconType (MessageBoxIconType::QuestionIcon)
                        .withTitle ("Save changes?")
                        .withMessage ("Do you want to save the changes to \"" + session.getTitle() + "\"?")
                        .withButton ("Save", 1).withButton ("Don't Save", 2).withButton ("Cancel", 0);
        AlertWindow::showAsync (opts, [this, then] (int r)
        {
            if (r == 1)
            {
                if (session.isUntitled()) saveAs (then);
                else { session.save(); then(); }
            }
            else if (r == 2) then();
        });
    }

private:
    Session& session;
    te::Edit* currentEdit = nullptr;
    std::unique_ptr<ViewState> vs;
    std::unique_ptr<TransportBar> transport;
    std::unique_ptr<ArrangeView> arrange;
    std::unique_ptr<PianoRollPanel> pianoRoll;
    std::unique_ptr<MixerView> mixer;
    std::unique_ptr<MidiKeyboardComponent> keyboard;
    std::unique_ptr<FileChooser> chooser;
    bool mixerVisible = false, editorVisible = false, keyboardVisible = false;
    int bottomHeight = 380;

    struct Divider : public Component
    {
        std::function<void (int)> onDrag;
        int startH = 0;
        std::function<int()> getH;
        Divider() { setMouseCursor (MouseCursor::UpDownResizeCursor); }
        void paint (Graphics& g) override { g.fillAll (Colours::black); g.setColour (Theme::grid); g.fillRect (getWidth() / 2 - 20, 2, 40, 1); }
        void mouseDown (const MouseEvent&) override { startH = getH(); }
        void mouseDrag (const MouseEvent& e) override { onDrag (startH - e.getDistanceFromDragStartY()); }
    } divider;

    void clearViews()
    {
        keyboard.reset();
        mixer.reset();
        pianoRoll.reset();
        arrange.reset();
        transport.reset();
        vs.reset();
    }

    void rebuild()
    {
        clearViews();
        currentEdit = session.getEdit();
        if (currentEdit == nullptr) return;

        vs = std::make_unique<ViewState> (*currentEdit, session.selection);
        vs->openEditor = [this] (te::MidiClip& mc) { showEditorFor (mc); };
        vs->showInstrument = [this] (te::AudioTrack& t) { showInstrumentFor (t); };

        transport = std::make_unique<TransportBar> (session, *vs);
        transport->mixer.onClick = [this] { toggleMixer(); };
        transport->editor.onClick = [this] { toggleEditor(); };
        transport->keys.onClick = [this] { toggleKeyboard(); };
        transport->follow.onClick = [this] { arrange->followPlayhead = transport->follow.getToggleState(); };
        addAndMakeVisible (*transport);

        arrange = std::make_unique<ArrangeView> (session, *vs);
        addAndMakeVisible (*arrange);

        pianoRoll = std::make_unique<PianoRollPanel>();
        pianoRoll->onClose = [this] { editorVisible = false; updatePanels(); };
        addChildComponent (*pianoRoll);

        mixer = std::make_unique<MixerView> (session);
        addChildComponent (*mixer);

        if (auto vk = session.getVirtualKeyboard())
        {
            keyboard = std::make_unique<MidiKeyboardComponent> (vk->keyboardState, MidiKeyboardComponent::horizontalKeyboard);
            keyboard->setKeyPressBaseOctave (5);
            keyboard->setLowestVisibleKey (36);
            keyboard->setColour (MidiKeyboardComponent::keyDownOverlayColourId, Theme::accent);
            keyboard->setColour (MidiKeyboardComponent::mouseOverKeyOverlayColourId, Theme::accent.withAlpha (0.3f));
            addChildComponent (*keyboard);
        }

        addChildComponent (divider);
        divider.getH = [this] { return bottomHeight; };
        divider.onDrag = [this] (int h) { bottomHeight = h; resized(); };

        updatePanels();
        updateTitle();
        menuItemsChanged();

        // used by the screenshot checks in CI / development
        auto view = SystemStats::getEnvironmentVariable ("CADENZA_VIEW", {});
        if (view == "mixer") toggleMixer();
        if (view == "editor") Timer::callAfterDelay (300, [this] { toggleEditor(); });
        if (view == "keys") toggleKeyboard();
    }

    void updatePanels()
    {
        if (mixer) mixer->setVisible (mixerVisible);
        if (pianoRoll) pianoRoll->setVisible (! mixerVisible && editorVisible);
        if (keyboard) keyboard->setVisible (keyboardVisible);
        if (transport)
        {
            transport->mixer.setToggleState (mixerVisible, dontSendNotification);
            transport->editor.setToggleState (editorVisible && ! mixerVisible, dontSendNotification);
            transport->keys.setToggleState (keyboardVisible, dontSendNotification);
        }
        resized();
        menuItemsChanged();
    }

    void toggleMixer()    { mixerVisible = ! mixerVisible; if (mixerVisible) editorVisible = false; updatePanels(); }
    void toggleKeyboard()
    {
        keyboardVisible = ! keyboardVisible;
        updatePanels();
        if (keyboardVisible && keyboard) keyboard->grabKeyboardFocus();
        else grabKeyboardFocus();
    }

    void toggleEditor()
    {
        if (editorVisible && ! mixerVisible) { editorVisible = false; updatePanels(); return; }

        if (pianoRoll->getClip() == nullptr)
        {
            te::MidiClip* mc = session.selection.getFirstItemOfType<te::MidiClip>();
            auto firstMidiOn = [&mc] (te::AudioTrack& t)
            {
                for (auto c : t.getClips())
                    if (mc == nullptr) mc = dynamic_cast<te::MidiClip*> (c);
            };
            if (mc == nullptr)
                if (auto t = session.selectedTrack()) firstMidiOn (*t);
            if (mc == nullptr)
                for (auto t : te::getAudioTracks (*session.getEdit())) firstMidiOn (*t);
            if (mc != nullptr) pianoRoll->setClip (mc);
        }
        mixerVisible = false;
        editorVisible = true;
        updatePanels();
    }

    void showEditorFor (te::MidiClip& mc)
    {
        pianoRoll->setClip (&mc);
        session.selection.selectOnly (&mc);
        editorVisible = true;
        mixerVisible = false;
        updatePanels();
    }

    void showInstrumentFor (te::AudioTrack& t)
    {
        session.selection.selectOnly (&t);
        if (isInstrument (t))
        {
            for (auto p : t.pluginList.getPlugins())
                if (p->isSynth()) { p->showWindowExplicitly(); return; }
            return;
        }

        // audio track: choose which input it records from
        PopupMenu m;
        auto& edit = t.edit;
        edit.getTransport().ensureContextAllocated();
        for (auto in : edit.getAllInputDevices())
        {
            if (in->getInputDevice().getDeviceType() != te::InputDevice::waveDevice) continue;
            const bool ticked = in->getTargets().contains (t.itemID);
            m.addItem (in->getInputDevice().getName(), true, ticked, [in, tp = te::AudioTrack::Ptr (&t)]
            {
                [[maybe_unused]] auto r = in->setTarget (tp->itemID, true, nullptr, 0);
            });
        }
        if (m.getNumItems() == 0)
            m.addItem ("No audio inputs - check Options > Audio & MIDI Settings", false, false, [] {});
        m.addSeparator();
        m.addItem ("Audio & MIDI Settings...", [this] { showAudioSettings(); });
        m.showMenuAsync ({});
    }

    void showAudioSettings()
    {
        auto* sel = new AudioDeviceSelectorComponent (session.engine.getDeviceManager().deviceManager, 0, 256, 0, 256,
                                                      true, false, true, false);
        sel->setSize (520, 560);
        DialogWindow::LaunchOptions o;
        o.content.setOwned (sel);
        o.dialogTitle = "Audio & MIDI Settings";
        o.dialogBackgroundColour = Theme::panel;
        o.useNativeTitleBar = true;
        o.launchAsync();
    }

    static void showShortcuts()
    {
        AlertWindow::showMessageBoxAsync (MessageBoxIconType::NoIcon, "Keyboard shortcuts",
            "Space - Play / Pause\nReturn - Go to start\nR - Record\nC - Cycle (loop)\nM - Metronome\n"
            "E - Piano roll\nX - Mixer\nK - Musical typing (A S D F... play notes)\nZ - Zoom to fit\n\n"
            "Ctrl/Cmd + Z - Undo,  + Shift - Redo\nCtrl/Cmd + T - Split at playhead\nCtrl/Cmd + D - Duplicate\n"
            "Ctrl/Cmd + S - Save\nCtrl/Cmd + B - Export\nDelete - Delete selection\n\n"
            "Ctrl/Cmd + mouse wheel - Zoom\nShift + mouse wheel - Scroll sideways\nAlt + drag a region - Copy it\n"
            "Drag the top of the ruler - Set the cycle range");
    }

    static void showAbout()
    {
        AlertWindow::showMessageBoxAsync (MessageBoxIconType::NoIcon, "About Cadenza",
            String ("Cadenza ") + APP_VERSION + "\nA free, open-source music studio for Windows, macOS and Linux.\n\n"
            "Made by SantaNarko. Licensed under the GNU AGPL v3.\n"
            "Built with Tracktion Engine and JUCE.");
    }

    void addRecent (const File& f)
    {
        auto& props = session.engine.getPropertyStorage().getPropertiesFile();
        RecentlyOpenedFilesList recent;
        recent.restoreFromString (props.getValue ("cadenzaRecent"));
        recent.addFile (f);
        props.setValue ("cadenzaRecent", recent.toString());
    }

    void updateTitle()
    {
        if (onTitleChanged)
            onTitleChanged (session.getTitle() + (session.hasUnsavedChanges() ? " *" : "") + "  -  Cadenza");
    }

    void changeListenerCallback (ChangeBroadcaster*) override
    {
        if (session.getEdit() != currentEdit)
            rebuild();
        updateTitle();
    }

    void timerCallback() override { updateTitle(); }
};

//==============================================================================
class MainWindow : public DocumentWindow
{
public:
    MainWindow (Session& s) : DocumentWindow ("Cadenza", Theme::bg, DocumentWindow::allButtons), session (s)
    {
        setUsingNativeTitleBar (true);
        auto* mc = new MainComponent (session);
        main = mc;
        mc->onTitleChanged = [this] (String t) { if (getName() != t) setName (t); };
        setContentOwned (mc, false);

       #if JUCE_MAC
        MenuBarModel::setMacMainMenu (mc);
       #else
        setMenuBar (mc, 24);
       #endif

        setResizable (true, false);
        setResizeLimits (900, 600, 10000, 10000);
        auto area = Desktop::getInstance().getDisplays().getPrimaryDisplay()->userBounds.toNearestInt();
        setBounds (area.reduced (jmin (60, area.getWidth() / 20), jmin (40, area.getHeight() / 20)));
        setVisible (true);
        mc->grabKeyboardFocus();
    }

    ~MainWindow() override
    {
       #if JUCE_MAC
        MenuBarModel::setMacMainMenu (nullptr);
       #else
        setMenuBar (nullptr);
       #endif
    }

    void closeButtonPressed() override { JUCEApplication::getInstance()->systemRequestedQuit(); }

    MainComponent* main = nullptr;

private:
    Session& session;
};
} // namespace cadenza

//==============================================================================
class CadenzaApplication : public JUCEApplication
{
public:
    const String getApplicationName() override    { return "Cadenza"; }
    const String getApplicationVersion() override { return APP_VERSION; }
    bool moreThanOneInstanceAllowed() override    { return false; }

    void initialise (const String& commandLine) override
    {
        LookAndFeel::setDefaultLookAndFeel (&lnf);
        engine = std::make_unique<te::Engine> ("Cadenza", std::make_unique<cadenza::CadenzaUIBehaviour>(), nullptr);
        engine->getPluginManager().setUsesSeparateProcessForScanning (true);
        session = std::make_unique<cadenza::Session> (*engine);

        if (commandLine.startsWith ("--selftest"))
        {
            cadenza::CadenzaUIBehaviour::headless = true;
            setApplicationReturnValue (runSelfTest (commandLine.fromFirstOccurrenceOf (" ", false, false).unquoted()) ? 0 : 1);
            quit();
            return;
        }

        auto arg = File::getCurrentWorkingDirectory().getChildFile (commandLine.unquoted().trim());
        auto last = session->lastSong();
        if (commandLine.isNotEmpty() && arg.existsAsFile() && session->open (arg)) {}
        else if (last.existsAsFile() && session->open (last)) {}
        else session->newSong();

        window = std::make_unique<cadenza::MainWindow> (*session);
    }

    void shutdown() override
    {
        window.reset();
        session.reset();
        engine.reset();
        LookAndFeel::setDefaultLookAndFeel (nullptr);
    }

    void systemRequestedQuit() override
    {
        if (window != nullptr && window->main != nullptr)
            window->main->confirmUnsaved ([] { JUCEApplication::getInstance()->quit(); });
        else
            quit();
    }

    void anotherInstanceStarted (const String& commandLine) override
    {
        auto f = File::getCurrentWorkingDirectory().getChildFile (commandLine.unquoted().trim());
        if (f.existsAsFile() && window != nullptr && window->main != nullptr)
            window->main->openFile (f);
    }

private:
    cadenza::CadenzaLookAndFeel lnf;

    // Builds a short song (drum beat + synth chords + audio file), renders it and checks it isn't silent.
    bool runSelfTest (const String& outPath)
    {
        using namespace cadenza;
        session->newSong();
        auto& edit = *session->getEdit();
        auto um = &edit.getUndoManager();
        auto tracks = te::getAudioTracks (edit);
        auto& ts = edit.tempoSequence;
        auto bars = [&ts] (double b) { return ts.toTime (te::BeatPosition::fromBeats (b * 4.0)); };

        if (auto drums = tracks[0])
            if (auto mc = drums->insertMIDIClip ("Beat", { bars (0), bars (2) }, nullptr))
                for (int i = 0; i < 16; ++i)
                {
                    auto& seq = mc->getSequence();
                    auto b = te::BeatPosition::fromBeats (i * 0.5);
                    auto len = te::BeatDuration::fromBeats (0.25);
                    seq.addNote (42, b, len, 90, 0, um);
                    if (i % 4 == 0) seq.addNote (36, b, len, 120, 0, um);
                    if (i % 4 == 2) seq.addNote (38, b, len, 110, 0, um);
                }

        if (auto keys = tracks[1])
            if (auto mc = keys->insertMIDIClip ("Chords", { bars (0), bars (2) }, nullptr))
                for (auto [bar, notes] : { std::pair { 0, std::vector<int> { 60, 64, 67 } }, { 1, std::vector<int> { 57, 60, 64 } } })
                    for (auto n : notes)
                        mc->getSequence().addNote (n, te::BeatPosition::fromBeats (bar * 4.0), te::BeatDuration::fromBeats (3.5), 100, 0, um);

        if (auto t = tracks[1]; t != nullptr && SystemStats::getEnvironmentVariable ("CADENZA_NOFX", {}).isEmpty())
            if (auto p = edit.getPluginCache().createNewPlugin (te::ReverbPlugin::xmlTypeName, {}))
                t->pluginList.insertPlugin (p, 1, nullptr);

        auto kick = DrumSynth::kitFolder().getChildFile ("Kick.wav");
        if (auto t = tracks[2])
            t->insertWaveClip ("Kick", kick, { { bars (1), bars (1) + 1s }, {} }, false);

        File out (outPath.isNotEmpty() ? outPath : File::getSpecialLocation (File::tempDirectory).getChildFile ("cadenza-selftest.wav").getFullPathName());
        out.deleteFile();
        MessageManager::getInstance()->runDispatchLoopUntil (1500);   // let samples load
        auto solo = SystemStats::getEnvironmentVariable ("CADENZA_SOLO", {});
        if (solo.isNotEmpty())
            for (int i = 0; i < tracks.size(); ++i)
                tracks[i]->setMute (i != solo.getIntValue());
        const bool ok = session->exportTo (out, false);

        AudioFormatManager fm;
        fm.registerBasicFormats();
        float peak = 0.0f; double secs = 0;
        if (auto r = std::unique_ptr<AudioFormatReader> (fm.createReaderFor (out)))
        {
            secs = (double) r->lengthInSamples / r->sampleRate;
            Range<float> lr[2];
            r->readMaxLevels (0, r->lengthInSamples, lr, 2);
            peak = jmax (std::abs (lr[0].getStart()), lr[0].getEnd(), std::abs (lr[1].getStart()), lr[1].getEnd());
        }

        // save/reload round trip
        auto song = File::getSpecialLocation (File::tempDirectory).getChildFile ("selftest.cadenza");
        session->saveAs (song);
        const bool reopened = session->open (song) && te::getAudioTracks (*session->getEdit()).size() == 3;

        std::cout << "SELFTEST export=" << (ok ? "ok" : "FAILED") << " length=" << secs << "s peak=" << peak
                  << " reopen=" << (reopened ? "ok" : "FAILED") << " file=" << out.getFullPathName() << std::endl;
        return ok && peak > 0.05f && secs > 3.0 && reopened;
    }
    std::unique_ptr<te::Engine> engine;
    std::unique_ptr<cadenza::Session> session;
    std::unique_ptr<cadenza::MainWindow> window;
};

START_JUCE_APPLICATION (CadenzaApplication)
