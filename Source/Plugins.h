/*  Cadenza — Copyright (C) 2026 Vakajank-cy. GNU AGPL v3.
    Plugin menus, plugin windows (native VST3/AU editors or a generated one),
    and the plugin scanner. The window code follows the Tracktion Engine examples (GPLv3). */
#pragma once
#include "Common.h"
#include "Instruments.h"

namespace cadenza
{
//==============================================================================
// Knobs for every parameter of a built-in plugin, plus extra controls for the synth.
class GenericPluginEditor : public te::Plugin::EditorComponent, private Timer
{
public:
    explicit GenericPluginEditor (te::Plugin& p) : plugin (p)
    {
        if (auto synth = dynamic_cast<te::FourOscPlugin*> (&plugin))
            buildSynthControls (*synth);

        for (auto param : plugin.getAutomatableParameters())
        {
            auto* k = knobs.add (new Knob (*param));
            addAndMakeVisible (*k);
        }

        const int cols = jlimit (3, 8, (int) std::ceil (std::sqrt ((double) knobs.size() * 1.6)));
        const int rows = (knobs.size() + cols - 1) / cols;
        setSize (jmax (360, cols * knobW + 24), headerH + rows * knobH + 20);
        startTimerHz (15);
    }

    bool allowWindowResizing() override { return false; }
    ComponentBoundsConstrainer* getBoundsConstrainer() override { return nullptr; }

    void paint (Graphics& g) override
    {
        g.fillAll (Theme::panel);
        g.setColour (Theme::text);
        g.setFont (FontOptions (16.0f, Font::bold));
        g.drawText (displayName (plugin), 14, 8, getWidth() - 28, 24, Justification::centredLeft);
        if (knobs.isEmpty())
        {
            g.setColour (Theme::textDim);
            g.setFont (FontOptions (13.0f));
            g.drawText (TRANS ("This plugin has no settings."), getLocalBounds(), Justification::centred);
        }
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (12);
        auto top = r.removeFromTop (headerH - 12);
        top.removeFromTop (30);
        if (presets.isVisible())
        {
            auto row = top.removeFromTop (26);
            presets.setBounds (row.removeFromLeft (170));
            row.removeFromLeft (8);
            for (auto* c : waveBoxes) { c->setBounds (row.removeFromLeft (92)); row.removeFromLeft (4); }
        }

        const int cols = jmax (1, r.getWidth() / knobW);
        for (int i = 0; i < knobs.size(); ++i)
            knobs[i]->setBounds (r.getX() + (i % cols) * knobW, r.getY() + (i / cols) * knobH, knobW, knobH);
    }

private:
    struct Knob : public Component
    {
        Knob (te::AutomatableParameter& p) : param (p)
        {
            slider.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
            slider.setTextBoxStyle (Slider::TextBoxBelow, false, 74, 16);
            auto range = param.getValueRange();
            slider.setRange (range.getStart(), range.getEnd());
            slider.setValue (param.getCurrentValue(), dontSendNotification);
            if (auto def = param.getDefaultValue()) slider.setDoubleClickReturnValue (true, *def);
            slider.textFromValueFunction = [this] (double v) { return param.valueToString ((float) v) + " " + param.getLabel(); };
            slider.onDragStart = [this] { param.parameterChangeGestureBegin(); };
            slider.onDragEnd   = [this] { param.parameterChangeGestureEnd(); };
            slider.onValueChange = [this] { param.setParameter ((float) slider.getValue(), sendNotification); };
            addAndMakeVisible (slider);
            name.setText (param.getParameterName(), dontSendNotification);
            name.setJustificationType (Justification::centred);
            name.setFont (FontOptions (11.0f));
            name.setColour (Label::textColourId, Theme::textDim);
            addAndMakeVisible (name);
        }
        void resized() override
        {
            auto r = getLocalBounds().reduced (2);
            name.setBounds (r.removeFromTop (16));
            slider.setBounds (r);
        }
        void sync() { if (! slider.isMouseButtonDown()) slider.setValue (param.getCurrentValue(), dontSendNotification); }

        te::AutomatableParameter& param;
        Slider slider;
        Label name;
    };

    te::Plugin& plugin;
    OwnedArray<Knob> knobs;
    ComboBox presets;
    OwnedArray<ComboBox> waveBoxes;
    static constexpr int knobW = 84, knobH = 96;
    int headerH = 44;

    void buildSynthControls (te::FourOscPlugin& s)
    {
        headerH = 82;
        presets.addItemList (getSynthPresetNames(), 1);
        presets.setText (s.state.getProperty ("cadenzaPreset", "Preset").toString(), dontSendNotification);
        presets.onChange = [this, &s] { applySynthPreset (s, presets.getText()); };
        addAndMakeVisible (presets);

        for (int i = 0; i < 4; ++i)
        {
            auto* c = waveBoxes.add (new ComboBox());
            c->addItemList ({ TRANS ("Osc") + " " + String (i + 1) + ": " + TRANS ("Off"), TRANS ("Sine"), TRANS ("Triangle"), TRANS ("Saw Up"), TRANS ("Saw Down"), TRANS ("Square"), TRANS ("Noise") }, 1);
            c->setSelectedId (s.oscParams[i]->waveShapeValue.get() + 1, dontSendNotification);
            c->onChange = [&s, c, i] { s.oscParams[i]->waveShapeValue = c->getSelectedId() - 1; };
            addAndMakeVisible (c);
        }
    }

    void timerCallback() override
    {
        for (auto* k : knobs) k->sync();
    }
};

//==============================================================================
// Hosts the editor of a VST3 / AU plugin.
class ExternalEditor : public te::Plugin::EditorComponent
{
public:
    explicit ExternalEditor (te::ExternalPlugin& p) : plugin (p)
    {
        JUCE_AUTORELEASEPOOL
        {
            if (auto pi = plugin.getAudioPluginInstance())
            {
                editor.reset (pi->createEditorAndMakeActive());
                if (editor == nullptr)
                    editor = std::make_unique<GenericAudioProcessorEditor> (*pi);
                addAndMakeVisible (*editor);
            }
        }
        fit();
    }

    bool allowWindowResizing() override { return false; }
    ComponentBoundsConstrainer* getBoundsConstrainer() override { return editor ? editor->getConstrainer() : nullptr; }
    void resized() override { if (editor) editor->setBounds (getLocalBounds()); }
    void childBoundsChanged (Component* c) override { if (c == editor.get()) { plugin.edit.pluginChanged (plugin); fit(); } }

private:
    te::ExternalPlugin& plugin;
    std::unique_ptr<AudioProcessorEditor> editor;
    void fit() { setSize (jmax (8, editor ? editor->getWidth() : 0), jmax (8, editor ? editor->getHeight() : 0)); }
};

//==============================================================================
class PluginWindow : public DocumentWindow
{
public:
    explicit PluginWindow (te::Plugin& p)
        : DocumentWindow (displayName (p) + (p.getOwnerTrack() ? "  -  " + p.getOwnerTrack()->getName() : String()),
                          Theme::panel, DocumentWindow::closeButton, true),
          plugin (p)
    {
        setUsingNativeTitleBar (true);
        std::unique_ptr<te::Plugin::EditorComponent> ed;
        if (auto ext = dynamic_cast<te::ExternalPlugin*> (&plugin))
            ed = std::make_unique<ExternalEditor> (*ext);
        else
            ed = std::make_unique<GenericPluginEditor> (plugin);

        editor = std::move (ed);
        setContentNonOwned (editor.get(), true);
        setResizable (false, false);
        setBounds (getBounds() + plugin.windowState->choosePositionForPluginWindow());
        setAlwaysOnTop (true);
        setVisible (true);
        toFront (true);
    }

    ~PluginWindow() override
    {
        plugin.edit.flushPluginStateIfNeeded (plugin);
        clearContentComponent();
    }

    void closeButtonPressed() override { plugin.windowState->closeWindowExplicitly(); }
    void moved() override { plugin.windowState->lastWindowBounds = getBounds(); }

private:
    te::Plugin& plugin;
    std::unique_ptr<te::Plugin::EditorComponent> editor;
};

class CadenzaUIBehaviour : public te::UIBehaviour
{
public:
    static inline bool headless = false;

    // Long jobs like exporting run here, with a progress window (or quietly in self-test mode).
    void runTaskWithProgressBar (te::ThreadPoolJobWithProgress& job) override
    {
        if (headless || ! MessageManager::getInstance()->isThisTheMessageThread())
        {
            while (job.runJob() == ThreadPoolJob::jobNeedsRunningAgain) {}
            return;
        }

        struct Runner : public ThreadWithProgressWindow
        {
            Runner (te::ThreadPoolJobWithProgress& j)
                : ThreadWithProgressWindow (j.getJobName(), true, j.canCancel()), job (j) {}

            void run() override
            {
                while (! threadShouldExit())
                {
                    if (job.runJob() != ThreadPoolJob::jobNeedsRunningAgain)
                        break;
                    setProgress (job.getCurrentTaskProgress());
                }
            }
            te::ThreadPoolJobWithProgress& job;
        };

        Runner r (job);
        r.runThread();
    }

    std::unique_ptr<Component> createPluginWindow (te::PluginWindowState& pws) override
    {
        if (auto ws = dynamic_cast<te::Plugin::WindowState*> (&pws))
        {
            if (auto ext = dynamic_cast<te::ExternalPlugin*> (&ws->plugin))
                if (ext->getAudioPluginInstance() == nullptr)
                    return {};
            return std::make_unique<PluginWindow> (ws->plugin);
        }
        return {};
    }
};

//==============================================================================
// "Add effect" menu: Cadenza's built-in effects and every scanned VST3/AU plugin.
inline void showEffectMenu (te::Edit& edit, te::PluginList& list, int insertIndex, Component* target, std::function<void()> done = {})
{
    auto add = [&edit, &list, insertIndex, done] (const String& type, const PluginDescription& d)
    {
        if (auto p = edit.getPluginCache().createNewPlugin (type, d))
        {
            list.insertPlugin (p, insertIndex, nullptr);
            p->showWindowExplicitly();
            if (done) done();
        }
    };

    PopupMenu m;
    struct Builtin { const char* label; const char* type; };
    static const Builtin builtins[] = {
        { "EQ (4-band)", te::EqualiserPlugin::xmlTypeName }, { "Compressor", te::CompressorPlugin::xmlTypeName },
        { "Reverb", te::ReverbPlugin::xmlTypeName },          { "Delay", te::DelayPlugin::xmlTypeName },
        { "Chorus", te::ChorusPlugin::xmlTypeName },          { "Phaser", te::PhaserPlugin::xmlTypeName },
        { "Low/High Pass Filter", te::LowPassPlugin::xmlTypeName }, { "Pitch Shift", te::PitchShiftPlugin::xmlTypeName }
    };
    PopupMenu builtin;
    for (auto& b : builtins)
        builtin.addItem (b.label, [add, type = String (b.type)] { add (type, {}); });
    m.addSubMenu (TRANS ("Cadenza Effects"), builtin);

    auto& known = edit.engine.getPluginManager().knownPluginList;
    std::map<String, PopupMenu> byMaker;
    for (auto& d : known.getTypes())
        if (! d.isInstrument)
            byMaker[d.manufacturerName.isEmpty() ? String ("Other") : d.manufacturerName]
                .addItem (d.name + "  (" + d.pluginFormatName + ")", [add, d] { add (te::ExternalPlugin::xmlTypeName, d); });

    if (byMaker.empty())
        m.addItem (TRANS ("No VST3/AU effects found - use Options > Scan for Plugins"), false, false, [] {});
    else
    {
        PopupMenu ext;
        for (auto& [maker, sub] : byMaker)
            ext.addSubMenu (maker, sub);
        m.addSubMenu (TRANS ("Plugins (VST3/AU)"), ext);
    }

    m.showMenuAsync (target != nullptr ? PopupMenu::Options().withTargetComponent (target) : PopupMenu::Options());
}

// Replaces an instrument track's instrument with a VST3/AU instrument.
inline void showInstrumentMenu (te::AudioTrack& track, Component* target)
{
    auto& known = track.edit.engine.getPluginManager().knownPluginList;
    PopupMenu m;
    auto replace = [t = te::AudioTrack::Ptr (&track)] (te::Plugin::Ptr p)
    {
        if (p == nullptr) return;
        auto list = t->pluginList.getPlugins();
        if (! list.isEmpty() && list.getFirst()->isSynth())
            list.getFirst()->deleteFromParent();
        t->pluginList.insertPlugin (p, 0, nullptr);
        p->showWindowExplicitly();
    };

    m.addItem (TRANS ("Cadenza Synth"), [replace, &track]
    {
        auto p = track.edit.getPluginCache().createNewPlugin (te::FourOscPlugin::xmlTypeName, {});
        if (auto s = dynamic_cast<te::FourOscPlugin*> (p.get())) applySynthPreset (*s, "Soft Keys");
        replace (p);
    });
    for (auto& name : getSampledInstrumentNames())
        m.addItem (name, [replace, &track, name]
        {
            auto p = track.edit.getPluginCache().createNewPlugin (te::SamplerPlugin::xmlTypeName, {});
            if (auto s = dynamic_cast<te::SamplerPlugin*> (p.get())) setupSampledInstrument (*s, name);
            replace (p);
        });
    m.addItem (TRANS ("Cadenza Drum Kit"), [replace, &track]
    {
        auto p = track.edit.getPluginCache().createNewPlugin (te::SamplerPlugin::xmlTypeName, {});
        if (auto s = dynamic_cast<te::SamplerPlugin*> (p.get())) setupDrumKit (*s);
        replace (p);
    });

    PopupMenu ext;
    for (auto& d : known.getTypes())
        if (d.isInstrument)
            ext.addItem (d.name + "  (" + d.manufacturerName + ")", [replace, &track, d]
            {
                replace (track.edit.getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, d));
            });
    if (ext.getNumItems() > 0)
        m.addSubMenu (TRANS ("Plugins (VST3/AU)"), ext);

    m.showMenuAsync (PopupMenu::Options().withTargetComponent (target));
}

//==============================================================================
inline void showPluginScanner (te::Engine& engine)
{
    auto& pm = engine.getPluginManager();
    auto* list = new PluginListComponent (pm.pluginFormatManager, pm.knownPluginList,
                                          engine.getTemporaryFileManager().getTempFile ("PluginScanDeadMansPedal"),
                                          &engine.getPropertyStorage().getPropertiesFile(), true);
    list->setSize (760, 520);
    DialogWindow::LaunchOptions o;
    o.content.setOwned (list);
    o.dialogTitle = "Plugins - press Options > Scan to find your VST3/AU plugins";
    o.dialogBackgroundColour = Theme::panel;
    o.useNativeTitleBar = true;
    o.resizable = true;
    o.launchAsync();
}
} // namespace cadenza
