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
#include "ClipTools.h"
#include "PianoRoll.h"
#include "Plugins.h"
#include "Mixer.h"
#include "TransportBar.h"
#include "Updater.h"
#include "Browser.h"
#include "Welcome.h"

namespace cadenza
{
//==============================================================================
class MainComponent : public Component,
                      public MenuBarModel,
                      public DragAndDropContainer,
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
        // look for a newer Cadenza a little after start (at most once a day; not in the self test)
        if (! JUCEApplication::getCommandLineParameters().containsIgnoreCase ("selftest"))
            Timer::callAfterDelay (12000, [this] { CadenzaUpdate::check (false, &session.engine.getPropertyStorage().getPropertiesFile()); });
    }

    ~MainComponent() override
    {
        session.removeChangeListener (this);
        clearViews();
    }

    std::function<void (String)> onTitleChanged;

    //==============================================================================
    void paint (Graphics& g) override { g.fillAll (Theme::bg); }

    void showWelcome()
    {
        welcome = std::make_unique<WelcomeGuide>();
        welcome->onClose = [this]
        {
            Component::SafePointer<MainComponent> sp (this);
            MessageManager::callAsync ([sp] { if (sp) { sp->welcome.reset(); sp->grabKeyboardFocus(); } });
        };
        addAndMakeVisible (*welcome);
        welcome->setBounds (getLocalBounds());
        welcome->grabKeyboardFocus();
    }

    void resized() override
    {
        if (welcome != nullptr) welcome->setBounds (getLocalBounds());
        if (transport == nullptr) return;
        auto r = getLocalBounds();
        transport->setBounds (r.removeFromTop (Theme::transportH));

        if (keyboardVisible)
            keyboard->setBounds (r.removeFromBottom (88));
        if (libraryVisible && library != nullptr)
            library->setBounds (r.removeFromLeft (300));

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
            case 'y': case 'l': toggleLibrary(); return true;
            case 'z': arrange->zoomToFit(); return true;
            case 'a': if (auto t = session.selectedTrack()) TrackHeader::toggleAutomation (*t); return true;
            default: break;
        }
        return false;
    }

    //==============================================================================
    // Menus
    StringArray getMenuBarNames() override { return { TRANS ("File"), TRANS ("Edit"), TRANS ("Track"), TRANS ("View"), TRANS ("Options"), TRANS ("Help") }; }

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
            item (TRANS ("New Song"), c + "N", [this] { newSong(); });
            item (TRANS ("Open..."), c + "O", [this] { openSong(); });
            RecentlyOpenedFilesList recent;
            recent.restoreFromString (session.engine.getPropertyStorage().getPropertiesFile().getValue ("cadenzaRecent"));
            PopupMenu r;
            for (int i = 0; i < recent.getNumFiles(); ++i)
                r.addItem (recent.getFile (i).getFileNameWithoutExtension(), [this, f = recent.getFile (i)] { openFile (f); });
            m.addSubMenu (TRANS ("Open Recent"), r, r.getNumItems() > 0);
            m.addSeparator();
            item (TRANS ("Save"), c + "S", [this] { save(); });
            item (TRANS ("Save As..."), c + "Shift+S", [this] { saveAs(); });
            m.addSeparator();
            item (TRANS ("Import Audio or MIDI File..."), {}, [this] { importFile(); });
            item (TRANS ("Export Song (MP3 / WAV / FLAC / OGG)..."), c + "B", [this] { exportSong(); });
            item (TRANS ("Export Cycle Range..."), {}, [this] { exportSong (true); });
            item (TRANS ("Export Stems (every track as WAV)..."), {}, [this] { exportStems(); });
            m.addSeparator();
            item (TRANS ("Quit"), c + "Q", [] { JUCEApplication::getInstance()->systemRequestedQuit(); });
        }
        else if (index == 1 && edit != nullptr)
        {
            auto& um = edit->getUndoManager();
            item (TRANS ("Undo ") + um.getUndoDescription(), c + "Z", [&um] { um.undo(); }, um.canUndo());
            item (TRANS ("Redo"), c + "Shift+Z", [&um] { um.redo(); }, um.canRedo());
            m.addSeparator();
            item (TRANS ("Split at Playhead"), c + "T", [this, &um] { um.beginNewTransaction(); session.splitSelectedAtPlayhead(); });
            item (TRANS ("Duplicate"), c + "D", [this, &um] { um.beginNewTransaction(); session.duplicateSelectedClips(); });
            item (TRANS ("Delete"), "Del", [this, &um] { um.beginNewTransaction(); session.deleteSelected(); });
            item (TRANS ("Select All Regions"), {}, [this, edit]
            {
                session.selection.deselectAll();
                for (auto t : te::getAudioTracks (*edit))
                    for (auto cl : t->getClips()) session.selection.addToSelection (cl);
            });
        }
        else if (index == 2)
        {
            PopupMenu inst;
            for (auto& name : getSampledInstrumentNames())
                inst.addItem (name, [this, name] { session.addTrack (TrackKind::synth, {}, name); });
            inst.addItem (TRANS ("Synthesizer"), [this] { session.addTrack (TrackKind::synth); });
            m.addSubMenu (TRANS ("New Software Instrument Track"), inst);
            item (TRANS ("New Drum Machine Track"), {}, [this] { session.addTrack (TrackKind::drums); });
            item (TRANS ("New Audio Track"), {}, [this] { session.addTrack (TrackKind::audio); });
            item (TRANS ("New FX Bus (Reverb)"), {}, [this] { session.addBus ("Reverb"); });
            item (TRANS ("New FX Bus (Delay)"), {}, [this] { session.addBus ("Delay"); });
            m.addSeparator();
            item (TRANS ("Group Selected Tracks"), {}, [this] { session.groupSelectedTracks(); },
                  session.selection.getItemsOfType<te::AudioTrack>().size() > 1);
            item (TRANS ("Ungroup Selected Tracks"), {}, [this] { session.ungroupSelectedTracks(); });
            m.addSeparator();
            item (TRANS ("Delete Selected Track"), {}, [this]
            {
                if (auto t = session.selectedTrack()) { session.selection.deselectAll(); t->edit.deleteTrack (t); }
            }, session.selectedTrack() != nullptr);
        }
        else if (index == 3)
        {
            item (TRANS ("Mixer"), "X", [this] { toggleMixer(); }, true, mixerVisible);
            item (TRANS ("Piano Roll"), "E", [this] { toggleEditor(); }, true, editorVisible);
            item (TRANS ("Musical Typing Keyboard"), "K", [this] { toggleKeyboard(); }, true, keyboardVisible);
            item (TRANS ("Library (Loops and Files)"), "Y", [this] { toggleLibrary(); }, true, libraryVisible);
            m.addSeparator();
            item (TRANS ("Zoom to Fit"), "Z", [this] { arrange->zoomToFit(); });
            item (TRANS ("Zoom In"), c + "Wheel", [this] { vs->setZoom (vs->pixelsPerSecond * 1.4, 0); });
            item (TRANS ("Zoom Out"), c + "Wheel", [this] { vs->setZoom (vs->pixelsPerSecond / 1.4, 0); });
            PopupMenu h;
            for (auto [name, px] : { std::pair { "Small", 54 }, { "Medium", 78 }, { "Large", 120 } })
                h.addItem (TRANS (name), true, vs->trackHeight == px, [this, px = px] { vs->trackHeight = px; arrange->resized(); });
            m.addSubMenu (TRANS ("Track Height"), h);
        }
        else if (index == 4)
        {
            item (TRANS ("Audio & MIDI Settings..."), {}, [this] { showAudioSettings(); });
            {
                auto& props = session.engine.getPropertyStorage().getPropertiesFile();
                auto cur = props.getValue ("cadenzaLanguage", "auto");
                PopupMenu langs;
                for (auto [id, name] : { std::pair { "auto", "Automatic" }, { "en", "English" }, { "lt", "Lietuvi\xc5\xb3" } })
                    langs.addItem (String (id) == "auto" ? TRANS (name) : String::fromUTF8 (name), true, cur == id, [&props, id = String (id)]
                    {
                        props.setValue ("cadenzaLanguage", id);
                        props.saveIfNeeded();
                        AlertWindow::showMessageBoxAsync (MessageBoxIconType::InfoIcon, "Cadenza",
                                                          TRANS ("Cadenza will use the new language after a restart."));
                    });
                m.addSubMenu (TRANS ("Language"), langs);
            }
            item (TRANS ("Scan for Plugins (VST3/AU)..."), {}, [this] { showPluginScanner (session.engine); });
            if (edit != nullptr)
            {
                item (TRANS ("Metronome"), "M", [edit] { edit->clickTrackEnabled = ! edit->clickTrackEnabled.get(); }, true, edit->clickTrackEnabled.get());
                item (TRANS ("Count-in One Bar When Recording"), {}, [edit]
                {
                    edit->setCountInMode (edit->getCountInMode() == te::Edit::CountIn::none ? te::Edit::CountIn::oneBar : te::Edit::CountIn::none);
                }, true, edit->getCountInMode() != te::Edit::CountIn::none);
            }
        }
        else if (index == 5)
        {
            item (TRANS ("Welcome Guide"), {}, [this] { showWelcome(); });
            item (TRANS ("Open the Demo Song"), {}, [this] { confirmUnsaved ([this] { session.createDemoSong(); }); });
            item (TRANS ("Keyboard Shortcuts"), {}, [] { showShortcuts(); });
            item (TRANS ("Cadenza on GitHub"), {}, [] { URL ("https://github.com/SantaNarko/cadenza").launchInDefaultBrowser(); });
            item (TRANS ("Check for Updates..."), {}, [this] { CadenzaUpdate::check (true, &session.engine.getPropertyStorage().getPropertiesFile()); });
            item (TRANS ("About Cadenza"), {}, [] { showAbout(); });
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
        chooser = std::make_unique<FileChooser> (TRANS ("Open a song"), Session::songsFolder(), "*.cadenza;*.tracktionedit");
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
        chooser = std::make_unique<FileChooser> (TRANS ("Save song as"), session.getFile(), "*.cadenza");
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
        auto def = File::getSpecialLocation (File::userMusicDirectory).getChildFile (session.getTitle() + ".mp3");
        chooser = std::make_unique<FileChooser> (TRANS ("Export song"), def, "*.mp3;*.wav;*.flac;*.ogg");
        chooser->launchAsync (FileBrowserComponent::saveMode | FileBrowserComponent::canSelectFiles | FileBrowserComponent::warnAboutOverwriting,
                              [this, cycleOnly] (const FileChooser& fc)
                              {
                                  auto f = fc.getResult();
                                  if (f == File()) return;
                                  if (! f.hasFileExtension ("wav;flac;ogg;mp3")) f = f.withFileExtension (".wav");
                                  if (session.exportTo (f, cycleOnly))
                                      f.revealToUser();
                                  else
                                      AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, TRANS ("Export"),
                                                                        TRANS ("Nothing was exported - is the song empty?"));
                              });
    }

    void exportStems()
    {
        auto def = File::getSpecialLocation (File::userMusicDirectory).getChildFile (session.getTitle() + " stems");
        chooser = std::make_unique<FileChooser> (TRANS ("Choose a folder for the stems"), def.getParentDirectory());
        chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectDirectories,
                              [this] (const FileChooser& fc)
                              {
                                  auto dir = fc.getResult();
                                  if (dir == File()) return;
                                  auto folder = dir.getChildFile (File::createLegalFileName (session.getTitle() + " stems"));
                                  const int n = session.exportStems (folder);
                                  if (n > 0) folder.revealToUser();
                                  else AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, TRANS ("Export"),
                                                                         TRANS ("Nothing was exported - is the song empty?"));
                              });
    }

    void importFile()
    {
        auto* t = session.selectedTrack();
        chooser = std::make_unique<FileChooser> (TRANS ("Import"), File::getSpecialLocation (File::userMusicDirectory),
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
                        .withTitle (TRANS ("Save changes?"))
                        .withMessage (TRANS ("Do you want to save the changes to \"") + session.getTitle() + "\"?")
                        .withButton (TRANS ("Save"), 1).withButton (TRANS ("Don't Save"), 2).withButton (TRANS ("Cancel"), 0);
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
    std::unique_ptr<LibraryPanel> library;
    std::unique_ptr<WelcomeGuide> welcome;
    std::unique_ptr<FileChooser> chooser;
    bool mixerVisible = false, editorVisible = false, keyboardVisible = false, libraryVisible = false;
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
        library.reset();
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
        transport->library.onClick = [this] { toggleLibrary(); };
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

        library = std::make_unique<LibraryPanel> (session);
        library->importHandler = [this] (te::AudioTrack& t, const File& f, te::TimePosition at)
        {
            TrackLane lane (*vs, &t);
            lane.importFile (f, at);
        };
        addChildComponent (*library);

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
        if (view == "library") toggleLibrary();
    }

    void updatePanels()
    {
        if (mixer) mixer->setVisible (mixerVisible);
        if (pianoRoll) pianoRoll->setVisible (! mixerVisible && editorVisible);
        if (keyboard) keyboard->setVisible (keyboardVisible);
        if (library) library->setVisible (libraryVisible);
        if (transport)
        {
            transport->mixer.setToggleState (mixerVisible, dontSendNotification);
            transport->editor.setToggleState (editorVisible && ! mixerVisible, dontSendNotification);
            transport->keys.setToggleState (keyboardVisible, dontSendNotification);
            transport->library.setToggleState (libraryVisible, dontSendNotification);
        }
        resized();
        menuItemsChanged();
    }

    void toggleLibrary()  { libraryVisible = ! libraryVisible; updatePanels(); }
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
            m.addItem (TRANS ("No audio inputs - check Options > Audio & MIDI Settings"), false, false, [] {});
        m.addSeparator();
        m.addItem (TRANS ("Audio & MIDI Settings..."), [this] { showAudioSettings(); });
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
        AlertWindow::showMessageBoxAsync (MessageBoxIconType::NoIcon, TRANS ("Keyboard shortcuts"), TRANS ("Space - Play / Pause\nReturn - Go to start\nR - Record\nC - Cycle (loop)\nM - Metronome\n"
            "A - Automation for the selected track\nY - Library (loops and your files)\nE - Piano roll\nX - Mixer\nK - Musical typing (A S D F... play notes)\nZ - Zoom to fit\n\n"
            "Ctrl/Cmd + Z - Undo,  + Shift - Redo\nCtrl/Cmd + T - Split at playhead\nCtrl/Cmd + D - Duplicate\n"
            "Ctrl/Cmd + S - Save\nCtrl/Cmd + B - Export\nDelete - Delete selection\n\n"
            "Ctrl/Cmd + mouse wheel - Zoom\nShift + mouse wheel - Scroll sideways\nAlt + drag a region - Copy it\n"
            "Drag the top of the ruler - Set the cycle range"));
    }

    static void showAbout()
    {
        AlertWindow::showMessageBoxAsync (MessageBoxIconType::NoIcon, TRANS ("About Cadenza"),
            String ("Cadenza ") + APP_VERSION + "\n" + TRANS ("A free, open-source music studio for Windows, macOS and Linux.") + "\n\n"
            + TRANS ("Made by SantaNarko. Licensed under the GNU AGPL v3.") + "\n"
            + TRANS ("Built with Tracktion Engine and JUCE.") + "\n" + TRANS ("Piano, strings, bass and harp samples: VSCO-2 CE (CC0)."));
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

    // English, or Lithuanian when chosen (or when the computer is set to Lithuanian).
    static void applyLanguage (PropertiesFile& props)
    {
        auto lang = props.getValue ("cadenzaLanguage", "auto");
        if (lang == "auto")
            lang = SystemStats::getUserLanguage().startsWithIgnoreCase ("lt") || SystemStats::getDisplayLanguage().startsWithIgnoreCase ("lt") ? "lt" : "en";
        if (lang == "lt")
        {
            int size = 0;
            if (auto* data = CadenzaSounds::getNamedResource ("lt_txt", size))
                LocalisedStrings::setCurrentMappings (new LocalisedStrings (String::fromUTF8 (data, size), false));
        }
    }

    void initialise (const String& commandLine) override
    {
        LookAndFeel::setDefaultLookAndFeel (&lnf);
        engine = std::make_unique<te::Engine> ("Cadenza", std::make_unique<cadenza::CadenzaUIBehaviour>(), nullptr);
        engine->getPluginManager().setUsesSeparateProcessForScanning (true);
        applyLanguage (engine->getPropertyStorage().getPropertiesFile());
        session = std::make_unique<cadenza::Session> (*engine);

        if (commandLine.startsWith ("--selftest"))
        {
            cadenza::CadenzaUIBehaviour::headless = true;
            setApplicationReturnValue (runSelfTest (commandLine.fromFirstOccurrenceOf (" ", false, false).unquoted()) ? 0 : 1);
            quit();
            return;
        }

        auto& props = engine->getPropertyStorage().getPropertiesFile();
        const bool firstRun = ! props.getBoolValue ("cadenzaWelcomeShown", false);
        auto arg = File::getCurrentWorkingDirectory().getChildFile (commandLine.unquoted().trim());
        auto last = session->lastSong();
        if (commandLine.isNotEmpty() && arg.existsAsFile() && session->open (arg)) {}
        else if (firstRun) session->createDemoSong();
        else if (last.existsAsFile() && session->open (last)) {}
        else session->newSong();

        window = std::make_unique<cadenza::MainWindow> (*session);
        if (firstRun && window->main != nullptr)
        {
            props.setValue ("cadenzaWelcomeShown", true);
            props.saveIfNeeded();
            window->main->showWelcome();
        }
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
        if (SystemStats::getEnvironmentVariable ("CADENZA_DEMO", {}).isNotEmpty())
        {
            session->createDemoSong();
            MessageManager::getInstance()->runDispatchLoopUntil (2000);
            const bool ok = session->exportTo (File (outPath), false);
            std::cout << "SELFTEST demo export=" << (ok ? "ok" : "FAILED") << std::endl;
            return ok;
        }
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

        // automation: fade the keys out during the second bar
        if (auto t = tracks[1])
            if (auto vp = t->getVolumePlugin())
            {
                auto& curve = vp->volParam->getCurve();
                curve.addPoint (bars (1), vp->volParam->getCurrentValue(), 0.0f, um);
                curve.addPoint (bars (2), 0.0f, 0.0f, um);
                t->state.setProperty ("cadenzaAuto", vp->itemID.toString() + "|" + vp->volParam->paramID, nullptr);
            }

        // a sampled instrument: piano chords on a new track
        if (auto piano = session->addTrack (TrackKind::synth, {}, SystemStats::getEnvironmentVariable ("CADENZA_INSTR", "Piano")))
            if (auto mc = piano->insertMIDIClip ("Piano", { bars (0), bars (2) }, nullptr))
                for (auto n : { 48, 55, 64, 72 })
                    mc->getSequence().addNote (n, te::BeatPosition::fromBeats (n == 72 ? 2.0 : 0.0), te::BeatDuration::fromBeats (2.0), 100, 0, um);

        // FX bus: send the drums to a reverb bus
        if (auto bus = session->addBus ("Reverb"); bus != nullptr && SystemStats::getEnvironmentVariable ("CADENZA_NOSEND", {}).isEmpty())
            if (auto send = session->getOrCreateSend (*tracks[0], busNumberOf (*bus)))
                send->setGainDb (0.0f);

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

        auto mp3 = out.withFileExtension (".mp3");
        const bool mp3ok = session->exportTo (mp3, false) && mp3.getSize() > 20000;
        std::cout << "SELFTEST mp3=" << (mp3ok ? "ok" : "FAILED") << " size=" << mp3.getSize() << std::endl;

        // 1.2: stems, clip tools and markers
        auto stemDir = File::getSpecialLocation (File::tempDirectory).getChildFile ("cadenza-selftest-stems");
        stemDir.deleteRecursively();
        const int stems = session->exportStems (stemDir);
        float stemPeak = 0.0f;
        if (auto first = stemDir.findChildFiles (File::findFiles, false, "01 *.wav"); ! first.isEmpty())
            if (auto r = std::unique_ptr<AudioFormatReader> (fm.createReaderFor (first[0])))
            {
                Range<float> lr[2];
                r->readMaxLevels (0, r->lengthInSamples, lr, 2);
                stemPeak = jmax (std::abs (lr[0].getStart()), lr[0].getEnd());
            }
        const bool stemsOk = stems >= 4 && stemPeak > 0.05f;
        std::cout << "SELFTEST stems=" << stems << " firstPeak=" << stemPeak << (stemsOk ? " ok" : " FAILED") << std::endl;

        bool toolsOk = false;
        if (auto keys = tracks[1])
            for (auto c : keys->getClips())
                if (auto mc = dynamic_cast<te::MidiClip*> (c))
                {
                    const int before = mc->getSequence().getNotes().getFirst()->getNoteNumber();
                    tools::transpose (*mc, 12);
                    const int after = mc->getSequence().getNotes().getFirst()->getNoteNumber();
                    const int count = mc->getSequence().getNumNotes();
                    tools::humanize (*mc, 0.02, 10, 42);
                    toolsOk = after == before + 12 && mc->getSequence().getNumNotes() == count;
                    tools::transpose (*mc, -12);
                }
        bool fadeOk = false;
        if (auto t = tracks[2])
            for (auto c : t->getClips())
                if (auto ac = dynamic_cast<te::AudioClipBase*> (c))
                {
                    ac->setFadeIn (te::TimeDuration::fromSeconds (0.1));
                    ac->setFadeOut (te::TimeDuration::fromSeconds (0.2));
                    ac->setGainDB (-3.0f);
                    fadeOk = std::abs (ac->getFadeIn().inSeconds() - 0.1) < 1e-3 && std::abs (ac->getGainDB() + 3.0f) < 0.01f;
                }
        tools::addMarker (edit, "Intro", bars (0));
        tools::addMarker (edit, "Chorus", bars (1));
        const bool markersOk = tools::markers (edit).size() == 2 && tools::markers (edit)[1]->getName() == "Chorus";
        int scaleCount = 0;
        for (int n = 60; n < 72; ++n) scaleCount += tools::inScale (n, 0, tools::scales()[0].mask) ? 1 : 0;
        std::cout << "SELFTEST tools=" << (toolsOk ? "ok" : "FAILED") << " fades=" << (fadeOk ? "ok" : "FAILED")
                  << " markers=" << (markersOk ? "ok" : "FAILED") << " cMajorNotes=" << scaleCount << std::endl;

        // save/reload round trip
        auto song = File::getSpecialLocation (File::tempDirectory).getChildFile ("selftest.cadenza");
        session->saveAs (song);
        const bool reopened = session->open (song) && te::getAudioTracks (*session->getEdit()).size() == 5;
        const bool markersKept = reopened && tools::markers (*session->getEdit()).size() == 2;
        std::cout << "SELFTEST markersAfterReopen=" << (markersKept ? "ok" : "FAILED") << std::endl;

        std::cout << "SELFTEST export=" << (ok ? "ok" : "FAILED") << " length=" << secs << "s peak=" << peak
                  << " reopen=" << (reopened ? "ok" : "FAILED") << " file=" << out.getFullPathName() << std::endl;
        return ok && mp3ok && peak > 0.05f && secs > 3.0 && reopened && stemsOk && toolsOk && fadeOk && markersOk && markersKept && scaleCount == 7;
    }
    std::unique_ptr<te::Engine> engine;
    std::unique_ptr<cadenza::Session> session;
    std::unique_ptr<cadenza::MainWindow> window;
};

START_JUCE_APPLICATION (CadenzaApplication)
