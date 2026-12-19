/*  Cadenza — Copyright (C) 2026 Vakajank-cy. GNU AGPL v3. */
#pragma once
#include "Common.h"
#include "Plugins.h"
#include "Session.h"

namespace cadenza
{
//==============================================================================
class Meter : public Component, private Timer
{
public:
    Meter() { startTimerHz (30); }
    ~Meter() override { detach(); }

    void attach (te::LevelMeasurer& m) { detach(); measurer = &m; m.addClient (client); }
    void detach() { if (measurer) measurer->removeClient (client); measurer = nullptr; }

    void paint (Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour (Theme::bg);
        g.fillRoundedRectangle (r, 2.0f);
        auto w = (r.getWidth() - 1.0f) / 2.0f;
        for (int ch = 0; ch < 2; ++ch)
        {
            auto bar = r.withWidth (w).withX (r.getX() + (float) ch * (w + 1.0f));
            auto level = jlimit (0.0f, 1.0f, (levels[ch] + 60.0f) / 66.0f);
            auto fill = bar.withTop (bar.getBottom() - bar.getHeight() * level);
            g.setGradientFill (ColourGradient (Colour (0xffff453a), 0, bar.getY(), Theme::accent2, 0, bar.getBottom(), false));
            g.fillRect (fill);
        }
    }

private:
    te::LevelMeasurer* measurer = nullptr;
    te::LevelMeasurer::Client client;
    float levels[2] { -100.0f, -100.0f };

    void timerCallback() override
    {
        bool changed = false;
        for (int ch = 0; ch < 2; ++ch)
        {
            auto db = measurer ? client.getAndClearAudioLevel (ch).dB : -100.0f;
            auto v = jmax (db, levels[ch] - 1.6f);   // smooth fall-off
            if (std::abs (v - levels[ch]) > 0.05f) { levels[ch] = v; changed = true; }
        }
        if (changed) repaint();
    }
};

//==============================================================================
// One mixer channel strip.
class ChannelStrip : public Component, private Timer, private ValueTree::Listener
{
public:
    ChannelStrip (Session& s, te::AudioTrack* t) : session (s), track (t)
    {
        auto& edit = *session.getEdit();
        volumePlugin = track ? track->getVolumePlugin() : edit.getMasterVolumePlugin().get();
        pluginList = track ? &track->pluginList : &edit.getMasterPluginList();

        fader.setSliderStyle (Slider::LinearVertical);
        fader.setTextBoxStyle (Slider::TextBoxBelow, false, 62, 18);
        fader.setRange (-60.0, 6.0, 0.1);
        fader.setSkewFactorFromMidPoint (-12.0);
        fader.setDoubleClickReturnValue (true, 0.0);
        fader.textFromValueFunction = [] (double d) { return d <= -59.9 ? String ("-inf") : String (d, 1) + " dB"; };
        fader.onValueChange = [this]
        {
            if (volumePlugin == nullptr) return;
            if (track == nullptr) { volumePlugin->setVolumeDb ((float) fader.getValue()); return; }
            const float delta = (float) fader.getValue() - volumePlugin->getVolumeDb();
            forGroup (*track, [delta] (te::AudioTrack& t)
            {
                if (auto v = t.getVolumePlugin()) v->setVolumeDb (jlimit (-60.0f, 6.0f, v->getVolumeDb() + delta));
            });
        };
        addAndMakeVisible (fader);

        pan.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
        pan.setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
        pan.setRange (-1.0, 1.0, 0.01);
        pan.setDoubleClickReturnValue (true, 0.0);
        pan.setPopupDisplayEnabled (true, true, nullptr);
        pan.textFromValueFunction = [] (double v) { return std::abs (v) < 0.01 ? String ("C") : (v < 0 ? "L" : "R") + String (roundToInt (std::abs (v) * 100)); };
        pan.onValueChange = [this] { if (volumePlugin) volumePlugin->setPan ((float) pan.getValue()); };
        addAndMakeVisible (pan);

        addAndMakeVisible (meter);
        if (track)
        {
            if (auto lm = track->getLevelMeterPlugin())
                meter.attach (lm->measurer);
        }
        else if (auto epc = edit.getCurrentPlaybackContext())
            meter.attach (epc->masterLevels);

        name.setText (track ? track->getName() : TRANS ("Stereo Out"), dontSendNotification);
        name.setJustificationType (Justification::centred);
        name.setFont (FontOptions (12.0f, Font::bold));
        addAndMakeVisible (name);

        if (track)
        {
            for (auto* b : { &mute, &solo }) addAndMakeVisible (b);
            mute.setColour (TextButton::buttonOnColourId, Theme::mute);
            solo.setColour (TextButton::buttonOnColourId, Theme::solo);
            mute.onClick = [this] { const bool m = ! track->isMuted (false); forGroup (*track, [m] (te::AudioTrack& t) { t.setMute (m); }); };
            solo.onClick = [this] { const bool so = ! track->isSolo (false); forGroup (*track, [so] (te::AudioTrack& t) { t.setSolo (so); }); };

            if (isInstrument (*track))
            {
                addAndMakeVisible (instrument);
                instrument.onClick = [this] { showInstrumentMenu (*track, &instrument); };
            }
        }

        addAndMakeVisible (addFx);
        addFx.setTooltip (TRANS ("Add an effect"));
        addFx.onClick = [this] { showEffectMenu (*session.getEdit(), *pluginList, effectInsertIndex(), &addFx); };

        pluginList->state.addListener (this);
        buildSlots();
        startTimerHz (6);
    }

    ~ChannelStrip() override
    {
        if (pluginList) pluginList->state.removeListener (this);
    }

    void paint (Graphics& g) override
    {
        auto r = getLocalBounds().reduced (2, 0);
        g.setColour (Theme::panel);
        g.fillRoundedRectangle (r.toFloat(), 6.0f);
        auto c = track ? colourFor (*track) : Theme::text;
        g.setColour (c);
        g.fillRoundedRectangle (r.removeFromBottom (4).toFloat(), 2.0f);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (8, 6);
        r.removeFromBottom (4);
        name.setBounds (r.removeFromBottom (22));

        if (instrument.isVisible())
        {
            instrument.setBounds (r.removeFromTop (24));
            r.removeFromTop (4);
        }

        for (auto* s : slots)
        {
            s->setBounds (r.removeFromTop (22));
            r.removeFromTop (3);
        }
        addFx.setBounds (r.removeFromTop (22));
        r.removeFromTop (6);
        for (auto* k : sends)
        {
            k->setBounds (r.removeFromTop (26));
            r.removeFromTop (2);
        }
        r.removeFromTop (4);

        pan.setBounds (r.removeFromTop (40).withSizeKeepingCentre (40, 40));
        r.removeFromTop (4);
        if (track)
        {
            auto row = r.removeFromTop (22);
            mute.setBounds (row.removeFromLeft (row.getWidth() / 2 - 2));
            solo.setBounds (row.removeFromRight (row.getWidth() - 4));
            r.removeFromTop (6);
        }
        meter.setBounds (r.removeFromRight (12).withTrimmedBottom (20));
        fader.setBounds (r);
    }

private:
    Session& session;
    te::AudioTrack* track;
    te::VolumeAndPanPlugin* volumePlugin = nullptr;
    te::PluginList* pluginList = nullptr;
    Slider fader, pan;
    Meter meter;
    Label name;
    TextButton mute { "M" }, solo { "S" }, addFx { TRANS ("+ Effect") }, instrument;
    OwnedArray<TextButton> slots;
    struct SendKnob;
    OwnedArray<SendKnob> sends;

    // effects go before the track's own volume/meter plugins
    int effectInsertIndex()
    {
        int i = 0;
        for (auto p : pluginList->getPlugins())
        {
            if (dynamic_cast<te::VolumeAndPanPlugin*> (p) || dynamic_cast<te::LevelMeterPlugin*> (p))
                break;
            ++i;
        }
        return i;
    }

    void buildSlots()
    {
        slots.clear();
        instrument.setButtonText (TRANS ("Instrument"));
        for (auto p : pluginList->getPlugins())
        {
            if (dynamic_cast<te::VolumeAndPanPlugin*> (p) || dynamic_cast<te::LevelMeterPlugin*> (p)
                || dynamic_cast<te::AuxSendPlugin*> (p) || dynamic_cast<te::AuxReturnPlugin*> (p))
                continue;

            if (p->isSynth())
            {
                instrument.setButtonText (displayName (*p));
                instrument.onClick = [this, pp = te::Plugin::Ptr (p)] (void)
                {
                    PopupMenu m;
                    m.addItem (TRANS ("Open"), [pp] { pp->showWindowExplicitly(); });
                    m.addItem (TRANS ("Change Instrument..."), [this] { showInstrumentMenu (*track, &instrument); });
                    m.showMenuAsync (PopupMenu::Options().withTargetComponent (instrument));
                };
                continue;
            }

            auto* b = slots.add (new TextButton (displayName (*p)));
            b->setColour (TextButton::buttonColourId, p->isEnabled() ? Theme::accent.withAlpha (0.35f) : Theme::panelHi);
            b->setTooltip (TRANS ("Click to open, right-click for more"));
            b->onClick = [this, pp = te::Plugin::Ptr (p), b]
            {
                if (ModifierKeys::currentModifiers.isPopupMenu())
                {
                    PopupMenu m;
                    m.addItem (pp->isEnabled() ? TRANS ("Bypass") : TRANS ("Enable"), [pp] { pp->setEnabled (! pp->isEnabled()); });
                    m.addItem (TRANS ("Remove"), [pp] { pp->deleteFromParent(); });
                    m.showMenuAsync (PopupMenu::Options().withTargetComponent (b));
                }
                else
                    pp->showWindowExplicitly();
            };
            addAndMakeVisible (b);
        }
        buildSends();
        resized();
    }

    // One knob per FX bus: how much of this track goes to that bus.
    void buildSends()
    {
        sends.clear();
        if (track == nullptr || isBus (*track)) return;
        for (auto t : te::getAudioTracks (*session.getEdit()))
        {
            const int bus = busNumberOf (*t);
            if (bus < 0) continue;
            auto* knob = sends.add (new SendKnob (session, *track, bus, t->getName()));
            addAndMakeVisible (knob);
        }
    }

    struct SendKnob : public Component, private Timer
    {
        SendKnob (Session& s, te::AudioTrack& t, int b, const String& busName) : session (s), track (t), bus (b)
        {
            knob.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
            knob.setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
            knob.setRange (-60.0, 6.0, 0.1);
            knob.setSkewFactorFromMidPoint (-12.0);
            knob.setDoubleClickReturnValue (true, -60.0);
            knob.setColour (Slider::rotarySliderFillColourId, Theme::accent2);
            knob.setPopupDisplayEnabled (true, true, nullptr);
            knob.textFromValueFunction = [] (double d) { return d <= -59.9 ? String (TRANS ("off")) : String (d, 1) + " dB"; };
            knob.onDragStart = [this] { session.getEdit()->getUndoManager().beginNewTransaction(); };
            knob.onValueChange = [this]
            {
                if (auto send = session.getOrCreateSend (track, bus))
                    send->setGainDb ((float) knob.getValue());
            };
            addAndMakeVisible (knob);
            label.setText (busName, dontSendNotification);
            label.setFont (FontOptions (11.0f));
            label.setColour (Label::textColourId, Theme::textDim);
            addAndMakeVisible (label);
            sync();
            startTimerHz (5);
        }
        void resized() override
        {
            auto r = getLocalBounds();
            knob.setBounds (r.removeFromLeft (26));
            label.setBounds (r);
        }
        void sync()
        {
            if (knob.isMouseButtonDown()) return;
            auto* send = Session::findSend (track, bus);
            knob.setValue (send ? send->getGainDb() : -60.0, dontSendNotification);
        }
        void timerCallback() override { sync(); }

        Session& session;
        te::AudioTrack& track;
        int bus;
        Slider knob;
        Label label;
    };

    void timerCallback() override
    {
        if (volumePlugin)
        {
            if (! fader.isMouseButtonDown()) fader.setValue (volumePlugin->getVolumeDb(), dontSendNotification);
            if (! pan.isMouseButtonDown())   pan.setValue (volumePlugin->getPan(), dontSendNotification);
        }
        if (track)
        {
            mute.setToggleState (track->isMuted (false), dontSendNotification);
            solo.setToggleState (track->isSolo (false), dontSendNotification);
            name.setText (track->getName(), dontSendNotification);
        }
    }

    void valueTreeChildAdded (ValueTree&, ValueTree&) override        { triggerRebuild(); }
    void valueTreeChildRemoved (ValueTree&, ValueTree&, int) override { triggerRebuild(); }
    void valueTreeChildOrderChanged (ValueTree&, int, int) override   { triggerRebuild(); }
    void valueTreePropertyChanged (ValueTree& v, const Identifier& i) override
    {
        if (v.hasType (te::IDs::PLUGIN) && i == te::IDs::enabled) triggerRebuild();
    }
    void triggerRebuild()
    {
        Component::SafePointer<ChannelStrip> sp (this);
        MessageManager::callAsync ([sp] { if (sp) sp->buildSlots(); });
    }
};

//==============================================================================
class MixerView : public Component, private ValueTree::Listener
{
public:
    explicit MixerView (Session& s) : session (s)
    {
        addAndMakeVisible (viewport);
        viewport.setViewedComponent (&strips, false);
        viewport.setScrollBarsShown (false, true);
        session.getEdit()->state.addListener (this);
        rebuild();
    }

    ~MixerView() override
    {
        if (auto e = session.getEdit()) e->state.removeListener (this);
    }

    void paint (Graphics& g) override
    {
        g.fillAll (Theme::bg);
        g.setColour (Colours::black.withAlpha (0.6f));
        g.drawHorizontalLine (0, 0, (float) getWidth());
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (6);
        master->setBounds (r.removeFromRight (stripW));
        r.removeFromRight (8);
        viewport.setBounds (r);
        strips.setSize (jmax (r.getWidth(), channelStrips.size() * stripW), r.getHeight() - viewport.getScrollBarThickness());
        for (int i = 0; i < channelStrips.size(); ++i)
            channelStrips[i]->setBounds (i * stripW, 0, stripW, strips.getHeight());
    }

private:
    Session& session;
    Viewport viewport;
    Component strips;
    OwnedArray<ChannelStrip> channelStrips;
    std::unique_ptr<ChannelStrip> master;
    static constexpr int stripW = 110;

    void rebuild()
    {
        channelStrips.clear();
        for (auto t : te::getAudioTracks (*session.getEdit()))
            strips.addAndMakeVisible (channelStrips.add (new ChannelStrip (session, t)));
        master = std::make_unique<ChannelStrip> (session, nullptr);
        addAndMakeVisible (*master);
        resized();
    }

    void valueTreeChildAdded (ValueTree&, ValueTree& c) override        { if (te::TrackList::isTrack (c)) asyncRebuild(); }
    void valueTreeChildRemoved (ValueTree&, ValueTree& c, int) override { if (te::TrackList::isTrack (c)) asyncRebuild(); }
    void asyncRebuild()
    {
        Component::SafePointer<MixerView> sp (this);
        MessageManager::callAsync ([sp] { if (sp) sp->rebuild(); });
    }
};
} // namespace cadenza
