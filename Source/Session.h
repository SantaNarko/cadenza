/*  Cadenza — Copyright (C) 2026 Vakajank-cy. GNU AGPL v3. */
#pragma once
#include "Common.h"
#include "Instruments.h"
#include "Mp3Export.h"
#include "Loops.h"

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
        auto f = songsFolder().getNonexistentChildFile (TRANS ("Untitled Song"), ".cadenza", false);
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
        addTrack (TrackKind::drums, TRANS ("Drums"));
        addTrack (TrackKind::synth, TRANS ("Keys"));
        addTrack (TrackKind::audio, TRANS ("Audio") + " 1");
        edit->getUndoManager().clearUndoHistory();
        edit->getTransport().setPosition (0s);
        sendChangeMessage();
    }

    // A short song that shows what Cadenza can do: drums, bass, piano, strings, a lead and a reverb bus.
    File createDemoSong()
    {
        auto f = songsFolder().getChildFile (TRANS ("Cadenza Demo") + ".cadenza");
        closeEdit();
        file = f;
        untitled = false;
        edit = te::createEmptyEdit (engine, f);
        for (auto t : te::getAudioTracks (*edit))
            edit->deleteTrack (t);
        prepareEdit();
        edit->tempoSequence.getTempo (0)->setBpm (112.0);
        edit->tempoSequence.getTimeSig (0)->setStringTimeSig ("4/4");

        auto& ts = edit->tempoSequence;
        auto bar = [&ts] (double b) { return ts.toTime (te::BeatPosition::fromBeats (b * 4.0)); };
        auto put = [&] (te::AudioTrack* t, const char* loopId, double fromBar, int times)
        {
            if (t == nullptr) return;
            if (auto* l = LoopLibrary::find (loopId))
                for (int i = 0; i < times; ++i)
                    LoopLibrary::insert (*l, *t, bar (fromBar + i * l->lengthBeats / 4.0));
        };

        auto drums   = addTrack (TrackKind::drums, TRANS ("Drums"));
        auto bass    = addTrack (TrackKind::synth, TRANS ("Electric Bass"), "Electric Bass");
        auto piano   = addTrack (TrackKind::synth, TRANS ("Piano"), "Piano");
        auto strings = addTrack (TrackKind::synth, TRANS ("Strings"), "Strings");
        auto lead    = addTrack (TrackKind::synth, "Lead", "Bright Lead");
        auto reverb  = addBus ("Reverb");

        put (drums, "d-simple", 0, 4);        // bars 1-4: simple beat
        put (drums, "d-house", 4, 6);         // bars 5-16: fuller beat
        put (bass, "b-pop", 4, 3);            // bars 5-16
        put (piano, "c-pop", 0, 4);           // bars 1-16
        put (strings, "c-strings", 8, 2);     // bars 9-16
        put (lead, "m-lead", 12, 1);          // bars 13-16

        if (reverb != nullptr)
            for (auto [t, db] : { std::pair { piano, -10.0f }, { strings, -6.0f }, { lead, -8.0f }, { drums, -18.0f } })
                if (t != nullptr)
                    if (auto send = getOrCreateSend (*t, busNumberOf (*reverb)))
                        send->setGainDb (db);

        if (auto vp = bass ? bass->getVolumePlugin() : nullptr)  vp->setVolumeDb (-2.0f);
        if (auto vp = lead ? lead->getVolumePlugin() : nullptr)  vp->setVolumeDb (-4.0f);

        edit->getTransport().setLoopRange ({ 0s, bar (16) });
        edit->getUndoManager().clearUndoHistory();
        te::EditFileOperations (*edit).writeToFile (file, false);
        edit->resetChangedStatus();
        rememberLast();
        sendChangeMessage();
        return f;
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

        if (out.hasFileExtension ("mp3"))
        {
            auto tmp = File::createTempFile (".wav");
            const bool ok = exportTo (tmp, onlyLoopRange) && encodeMp3 (tmp, out, 192);
            tmp.deleteFile();
            return ok;
        }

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
        p.shouldNormalise = engine.getPropertyStorage().getPropertiesFile().getBoolValue ("cadenzaNormalize", false);
        p.normaliseToLevelDb = -0.3f;
        p.realTimeRender = false;
        p.canRenderInMono = false;
        p.ditheringEnabled = true;
        p.endAllowance = 2s;   // a little tail so reverbs and long notes can ring out

        auto& fm = engine.getAudioFileFormatManager();
        if (out.hasFileExtension ("flac"))     p.audioFormat = fm.getFlacFormat();
        else if (out.hasFileExtension ("ogg")) { p.audioFormat = fm.getOggFormat(); p.quality = 8; }
        else                                   p.audioFormat = fm.getWavFormat();

        return te::Renderer::renderToFile (TRANS ("Exporting"), p).existsAsFile();
    }

    // Renders every track that has regions to its own WAV file, for mixing in another program.
    int exportStems (const File& folder)
    {
        if (edit == nullptr) return 0;
        edit->getTransport().stop (false, true);
        folder.createDirectory();
        auto all = te::getAllTracks (*edit);
        int done = 0, n = 0;
        for (int i = 0; i < all.size(); ++i)
        {
            auto* at = dynamic_cast<te::AudioTrack*> (all[i]);
            if (at == nullptr || at->getClips().isEmpty() || at->isMuted (false)) continue;
            juce::BigInteger bits;
            bits.setBit (i);
            te::Renderer::Parameters p (*edit);
            p.destFile = folder.getChildFile (String (++n).paddedLeft ('0', 2) + " " + File::createLegalFileName (at->getName()) + ".wav");
            p.destFile.deleteFile();
            p.time = { 0s, edit->getLength() };
            p.tracksToDo = bits;
            p.usePlugins = true;
            p.useMasterPlugins = false;
            p.sampleRateForAudio = 44100.0;
            p.bitDepth = 24;
            p.shouldNormalise = false;
            p.realTimeRender = false;
            p.canRenderInMono = false;
            p.ditheringEnabled = true;
            p.endAllowance = 2s;
            p.audioFormat = engine.getAudioFileFormatManager().getWavFormat();
            if (te::Renderer::renderToFile (TRANS ("Exporting"), p).existsAsFile())
                ++done;
        }
        return done;
    }

    //==============================================================================
    te::AudioTrack* addTrack (TrackKind kind, String name = {}, String instrument = {})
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
        t->state.setProperty (kindID, kind == TrackKind::synth ? "synth" : kind == TrackKind::drums ? "drums"
                                      : kind == TrackKind::bus ? "bus" : "audio", nullptr);
        t->setColour (Theme::trackColour (colour));

        if (name.isEmpty())
            name = kind == TrackKind::drums ? TRANS ("Drums") : kind == TrackKind::synth ? (instrument.isNotEmpty() ? TRANS (instrument) : TRANS ("Synth"))
                                              : TRANS ("Audio") + " " + String (audioTracks.size() + 1);
        t->setName (name);

        if (kind == TrackKind::synth && getSampledInstrumentNames().contains (instrument))
        {
            if (auto p = edit->getPluginCache().createNewPlugin (te::SamplerPlugin::xmlTypeName, {}))
            {
                t->pluginList.insertPlugin (p, 0, nullptr);
                if (auto s = dynamic_cast<te::SamplerPlugin*> (p.get()))
                    setupSampledInstrument (*s, instrument);
            }
        }
        else if (kind == TrackKind::synth)
        {
            if (auto p = edit->getPluginCache().createNewPlugin (te::FourOscPlugin::xmlTypeName, {}))
            {
                t->pluginList.insertPlugin (p, 0, nullptr);
                if (auto s = dynamic_cast<te::FourOscPlugin*> (p.get()))
                    applySynthPreset (*s, getSynthPresetNames().contains (instrument) ? instrument : String ("Soft Keys"));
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

    // An FX bus: a track that receives "sends" from other tracks and runs one shared effect.
    te::AudioTrack* addBus (const String& effect = "Reverb")
    {
        if (edit == nullptr) return nullptr;
        int bus = 0;
        for (auto t : te::getAudioTracks (*edit))
            bus = jmax (bus, busNumberOf (*t) + 1);

        auto t = addTrack (TrackKind::bus, TRANS (effect) + " " + TRANS ("Bus"));
        if (t == nullptr) return nullptr;
        edit->setAuxBusName (bus, effect);

        if (auto ret = edit->getPluginCache().createNewPlugin (te::AuxReturnPlugin::xmlTypeName, {}))
        {
            ret->state.setProperty (te::IDs::busNum, bus, nullptr);
            t->pluginList.insertPlugin (ret, 0, nullptr);
        }
        const String type = effect == "Delay" ? te::DelayPlugin::xmlTypeName
                          : effect == "Chorus" ? te::ChorusPlugin::xmlTypeName : te::ReverbPlugin::xmlTypeName;
        if (auto fx = edit->getPluginCache().createNewPlugin (type, {}))
            t->pluginList.insertPlugin (fx, 1, nullptr);
        return t;
    }

    static te::AuxSendPlugin* findSend (te::AudioTrack& t, int bus)
    {
        for (auto p : t.pluginList.getPlugins())
            if (auto s = dynamic_cast<te::AuxSendPlugin*> (p))
                if (s->getBusNumber() == bus)
                    return s;
        return nullptr;
    }

    // Returns the send from this track to the bus, creating it (post-fader) if needed.
    te::AuxSendPlugin* getOrCreateSend (te::AudioTrack& t, int bus)
    {
        if (auto s = findSend (t, bus)) return s;
        auto p = edit->getPluginCache().createNewPlugin (te::AuxSendPlugin::xmlTypeName, {});
        if (p == nullptr) return nullptr;
        p->state.setProperty (te::IDs::busNum, bus, nullptr);
        int index = 0, i = 0;
        for (auto existing : t.pluginList.getPlugins())
        {
            ++i;
            if (dynamic_cast<te::VolumeAndPanPlugin*> (existing)) index = i;   // just after the fader
        }
        t.pluginList.insertPlugin (p, index, nullptr);
        auto s = dynamic_cast<te::AuxSendPlugin*> (p.get());
        if (s != nullptr) s->setGainDb (-60.0f);
        return s;
    }

    void groupSelectedTracks()
    {
        auto tracks = selection.getItemsOfType<te::AudioTrack>();
        if (tracks.size() < 2) return;
        int g = 1;
        for (auto t : te::getAudioTracks (*edit)) g = jmax (g, groupOf (*t) + 1);
        for (auto t : tracks) t->state.setProperty (groupID, g, &edit->getUndoManager());
    }

    void ungroupSelectedTracks()
    {
        for (auto t : selection.getItemsOfType<te::AudioTrack>())
            t->state.setProperty (groupID, 0, &edit->getUndoManager());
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
