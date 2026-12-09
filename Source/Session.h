/*  Cadenza — Copyright (C) 2026 SantaNarko. GNU AGPL v3. */
#pragma once
#include "Common.h"
#include "Instruments.h"

namespace cadenza
{
//==============================================================================
// Owns the open song (a Tracktion "Edit") and everything you can do to it as a whole.
class Session : public ChangeBroadcaster,
                private ChangeListener
{
public:
    explicit Session (te::Engine& e) : engine (e)
    {
        selection.addChangeListener (this);
        setupDevices();
    }

    ~Session() override
    {
        selection.removeChangeListener (this);
        closeEdit();
    }

    te::Engine& engine;
    te::SelectionManager selection { engine };

    te::Edit* getEdit()             { return edit.get(); }
    File getFile() const            { return file; }
    bool isUntitled() const         { return untitled; }
    String getTitle() const         { return file.getFileNameWithoutExtension(); }

    static File songsFolder()
    {
        auto d = File::getSpecialLocation (File::userDocumentsDirectory).getChildFile ("Cadenza");
        d.createDirectory();
        return d;
    }

    //==============================================================================
    void newSong()
    {
        auto f = songsFolder().getNonexistentChildFile ("Untitled Song", ".cadenza", false);
        closeEdit();
        file = f;
        untitled = true;
        edit = te::createEmptyEdit (engine, f);
        for (auto t : te::getAudioTracks (*edit))   // start from a clean slate
            edit->deleteTrack (t);
        prepareEdit();

        auto& ts = edit->tempoSequence;
        ts.getTempo (0)->setBpm (120.0);
        ts.getTimeSig (0)->setStringTimeSig ("4/4");

        // a ready-to-play starting point: drums, a synth and an audio track
        addTrack (TrackKind::drums, "Drums");
        addTrack (TrackKind::synth, "Keys");
        addTrack (TrackKind::audio, "Audio 1");
        edit->getUndoManager().clearUndoHistory();
        edit->getTransport().setPosition (0s);
        sendChangeMessage();
    }

    bool open (const File& f)
    {
        if (! f.existsAsFile())
            return false;

        closeEdit();
        file = f;
        untitled = false;
        edit = te::loadEditFromFile (engine, f);
        prepareEdit();
        rememberLast();
        RecentlyOpenedFilesList::registerRecentFileNatively (f);
        sendChangeMessage();
        return true;
    }

    bool save()
    {
        if (edit == nullptr)
            return false;

        te::EditFileOperations (*edit).writeToFile (file, false);
        rememberLast();
        untitled = false;
        edit->resetChangedStatus();
        sendChangeMessage();
        return true;
    }

    bool saveAs (const File& f)
    {
        if (edit == nullptr)
            return false;

        file = f.withFileExtension (".cadenza");
        edit->editFileRetriever = [f = file] { return f; };
        te::EditFileOperations (*edit).writeToFile (file, false);
        RecentlyOpenedFilesList::registerRecentFileNatively (file);
        return save();
    }

    bool hasUnsavedChanges() const  { return edit != nullptr && edit->hasChangedSinceSaved(); }

    // Renders the whole song (or the loop range, if looping) to a WAV/FLAC/OGG file.
    bool exportTo (const File& out, bool onlyLoopRange)
    {
        if (edit == nullptr)
            return false;

        edit->getTransport().stop (false, true);
        te::TimeRange range { 0s, edit->getLength() };
        if (onlyLoopRange)
            range = edit->getTransport().getLoopRange();

        juce::BigInteger tracks;
        int i = 0;
        for (auto t : te::getAllTracks (*edit))
            tracks.setBit (i++);

        te::Renderer::Parameters p (*edit);
        p.destFile = out;
        p.time = range;
        p.tracksToDo = tracks;
        p.usePlugins = true;
        p.useMasterPlugins = true;
        p.sampleRateForAudio = 44100.0;
        p.bitDepth = 24;
        p.shouldNormalise = false;
        p.realTimeRender = false;
        p.canRenderInMono = false;
        p.ditheringEnabled = true;
        p.endAllowance = 2s;   // a little tail so reverbs and long notes can ring out

        auto& fm = engine.getAudioFileFormatManager();
        if (out.hasFileExtension ("flac"))     p.audioFormat = fm.getFlacFormat();
        else if (out.hasFileExtension ("ogg")) { p.audioFormat = fm.getOggFormat(); p.quality = 8; }
        else                                   p.audioFormat = fm.getWavFormat();

        return te::Renderer::renderToFile ("Exporting", p).existsAsFile();
    }

    //==============================================================================
    te::AudioTrack* addTrack (TrackKind kind, String name = {})
    {
        if (edit == nullptr)
            return nullptr;

        auto audioTracks = te::getAudioTracks (*edit);
        auto t = edit->insertNewAudioTrack (te::TrackInsertPoint (nullptr, audioTracks.isEmpty() ? nullptr : audioTracks.getLast()),
                                            nullptr);
        if (t == nullptr)
            return nullptr;

        const int colour = nextColour++;
        t->state.setProperty (colourIndexID, colour, nullptr);
        t->state.setProperty (kindID, kind == TrackKind::synth ? "synth" : kind == TrackKind::drums ? "drums" : "audio", nullptr);
        t->setColour (Theme::trackColour (colour));

        if (name.isEmpty())
            name = kind == TrackKind::drums ? "Drums" : kind == TrackKind::synth ? "Synth" : "Audio " + String (audioTracks.size() + 1);
        t->setName (name);

        if (kind == TrackKind::synth)
        {
            if (auto p = edit->getPluginCache().createNewPlugin (te::FourOscPlugin::xmlTypeName, {}))
            {
                t->pluginList.insertPlugin (p, 0, nullptr);
                if (auto s = dynamic_cast<te::FourOscPlugin*> (p.get()))
                    applySynthPreset (*s, "Soft Keys");
            }
        }
        else if (kind == TrackKind::drums)
        {
            if (auto p = edit->getPluginCache().createNewPlugin (te::SamplerPlugin::xmlTypeName, {}))
            {
                t->pluginList.insertPlugin (p, 0, nullptr);
                if (auto s = dynamic_cast<te::SamplerPlugin*> (p.get()))
                    setupDrumKit (*s);
            }
        }

        selection.selectOnly (t.get());
        return t.get();
    }

    void deleteSelected()
    {
        if (edit == nullptr)
            return;

        auto items = selection.getSelectedObjects();
        for (auto obj : items)
        {
            if (auto c = dynamic_cast<te::Clip*> (obj))
                c->removeFromParent();
            else if (auto n = dynamic_cast<te::Track*> (obj))
                if (dynamic_cast<te::AudioTrack*> (n) != nullptr)
                    edit->deleteTrack (n);
        }
        selection.deselectAll();
    }

    void duplicateSelectedClips()
    {
        for (auto c : selection.getItemsOfType<te::Clip>())
            if (auto ct = dynamic_cast<te::ClipTrack*> (c->getTrack()))
            {
                auto copy = te::duplicateClip (*c);
                if (copy != nullptr)
                    copy->setStart (c->getPosition().getEnd(), false, true);
                ignoreUnused (ct);
            }
    }

    void splitSelectedAtPlayhead()
    {
        if (edit == nullptr) return;
        auto t = edit->getTransport().getPosition();
        for (auto c : selection.getItemsOfType<te::Clip>())
            if (c->getPosition().time.contains (t))
                if (auto ct = dynamic_cast<te::ClipTrack*> (c->getTrack()))
                    ct->splitClip (*c, t);
    }

    te::AudioTrack* selectedTrack()
    {
        if (auto t = selection.getFirstItemOfType<te::AudioTrack>())
            return t;
        if (auto c = selection.getFirstItemOfType<te::Clip>())
            return dynamic_cast<te::AudioTrack*> (c->getTrack());
        return nullptr;
    }

    //==============================================================================
    // Audio + MIDI devices: MIDI keyboards play the selected instrument track,
    // the first audio input records into armed audio tracks.
    void setupDevices()
    {
        auto& dm = engine.getDeviceManager();
        dm.rescanMidiDeviceList();

        for (auto& m : dm.getMidiInDevices())
        {
            m->setMonitorMode (te::InputDevice::MonitorMode::on);   // hear the instrument while playing
            m->setEnabled (true);
        }
    }

    void routeInputsToSelection()
    {
        if (edit == nullptr)
            return;

        auto* t = selectedTrack();
        if (t == nullptr)
            return;

        edit->getTransport().ensureContextAllocated();
        auto um = &edit->getUndoManager();

        for (auto in : edit->getAllInputDevices())
        {
            const auto type = in->getInputDevice().getDeviceType();
            const bool isMidi = type == te::InputDevice::physicalMidiDevice || type == te::InputDevice::virtualMidiDevice;

            if (isMidi && isInstrument (*t))
            {
                if (in->getTargets().getFirst() != t->itemID)
                {
                    const bool wasArmed = ! in->getTargets().isEmpty() && in->isRecordingEnabled (in->getTargets().getFirst());
                    um->beginNewTransaction();
                    [[maybe_unused]] auto r = in->setTarget (t->itemID, true, nullptr, 0);
                    in->setRecordingEnabled (t->itemID, wasArmed);
                }
            }
        }
    }

    // Arm/disarm a track for recording. Audio tracks get the first audio input.
    void setArmed (te::AudioTrack& t, bool arm)
    {
        if (edit == nullptr) return;
        edit->getTransport().ensureContextAllocated();

        if (! isInstrument (t) && ! Helpers::trackHasInput (t))
        {
            for (auto in : edit->getAllInputDevices())
                if (in->getInputDevice().getDeviceType() == te::InputDevice::waveDevice)
                {
                    [[maybe_unused]] auto r = in->setTarget (t.itemID, false, nullptr, 0);
                    break;
                }
        }

        if (isInstrument (t))
        {
            selection.selectOnly (&t);
            routeInputsToSelection();
        }

        Helpers::armTrack (t, arm);
        sendChangeMessage();
    }

    // The on-screen / computer keyboard plays notes into this "virtual" device.
    te::VirtualMidiInputDevice* getVirtualKeyboard()
    {
        auto& dm = engine.getDeviceManager();
        const String name ("Cadenza Keyboard");

        for (auto& d : dm.getMidiInDevices())
            if (d->getName() == name)
                return dynamic_cast<te::VirtualMidiInputDevice*> (d.get());

        if (dm.createVirtualMidiDevice (name).wasOk())
            for (auto& d : dm.getMidiInDevices())
                if (d->getName() == name)
                {
                    d->setEnabled (true);
                    d->setMonitorMode (te::InputDevice::MonitorMode::on);
                    return dynamic_cast<te::VirtualMidiInputDevice*> (d.get());
                }

        return nullptr;
    }

    File lastSong()
    {
        return File (engine.getPropertyStorage().getPropertiesFile().getValue ("cadenzaLastSong"));
    }

private:
    std::unique_ptr<te::Edit> edit;

    void rememberLast()
    {
        engine.getPropertyStorage().getPropertiesFile().setValue ("cadenzaLastSong", file.getFullPathName());
    }
    File file;
    bool untitled = true;
    int nextColour = 0;

    void prepareEdit()
    {
        edit->playInStopEnabled = true;
        edit->clickTrackEnabled = false;
        edit->editFileRetriever = [f = file] { return f; };
        edit->getTransport().ensureContextAllocated();

        int maxColour = -1;
        for (auto t : te::getAudioTracks (*edit))
            maxColour = jmax (maxColour, (int) t->state.getProperty (colourIndexID, -1));
        nextColour = maxColour + 1;

        getVirtualKeyboard();
        setupDevices();
        edit->getTransport().ensureContextAllocated();
    }

    void closeEdit()
    {
        selection.deselectAll();
        if (edit != nullptr)
            edit->getTransport().stop (false, true);
        edit.reset();
    }

    void changeListenerCallback (ChangeBroadcaster*) override
    {
        routeInputsToSelection();
    }
};
} // namespace cadenza
