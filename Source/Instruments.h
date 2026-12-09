/*  Cadenza — Copyright (C) 2026 SantaNarko. GNU AGPL v3. */
#pragma once
#include "Common.h"

namespace cadenza
{
//==============================================================================
// Synth presets for Tracktion's 4-oscillator synth.
struct SynthPreset { const char* name; };

inline StringArray getSynthPresetNames()
{
    return { "Soft Keys", "Warm Pad", "Deep Bass", "Bright Lead", "Pluck", "Strings", "Organ", "Init" };
}

inline void applySynthPreset (te::FourOscPlugin& s, const String& name)
{
    using W = te::SimpleLFO;
    // Values that are automatable must be set through their parameter, otherwise
    // the parameter keeps its old value. Shapes, voice counts and on/off switches are plain state.
    auto set = [] (te::AutomatableParameter::Ptr p, float v) { if (p != nullptr) p->setParameter (v, sendNotification); };

    auto osc = [&] (int i, int shape, float levelDb, float tune = 0, int voices = 1, float detune = 0)
    {
        auto* o = s.oscParams[i];
        o->waveShapeValue = shape;
        o->voicesValue = voices;
        set (o->level, levelDb);
        set (o->tune, tune);
        set (o->detune, detune);
        set (o->fineTune, 0);
    };
    auto env = [&] (float a, float d, float su, float r)
    {
        set (s.ampAttack, a); set (s.ampDecay, d); set (s.ampSustain, su); set (s.ampRelease, r);
    };
    auto filter = [&] (float noteFreq, float reso, float amount = 0, float fa = 0, float fd = 0.3f, float fs = 0)
    {
        s.filterTypeValue = 1; // low pass
        set (s.filterFreq, noteFreq); set (s.filterResonance, reso); set (s.filterAmount, amount);
        set (s.filterAttack, fa); set (s.filterDecay, fd); set (s.filterSustain, fs);
    };
    auto fx = [&] (float reverb, float chorus)
    {
        s.reverbOnValue = reverb > 0; set (s.reverbMix, reverb); set (s.reverbSize, 0.6f);
        s.chorusOnValue = chorus > 0; set (s.chorusMix, chorus);
        s.delayOnValue = false; s.distortionOnValue = false;
    };

    for (int i = 0; i < 4; ++i) osc (i, W::none, -100);
    s.voiceModeValue = 2;
    set (s.masterLevel, -16.0f);   // the synth has no voice normalisation, so chords add up fast

    if (name == "Soft Keys")       { osc (0, W::triangle, -3); osc (1, W::sine, -10, 12); env (0.005f, 0.9f, 35, 0.5f); filter (100, 10); fx (0.25f, 0.2f); }
    else if (name == "Warm Pad")   { osc (0, W::sawUp, -6, 0, 3, 0.18f); osc (1, W::sawUp, -8, -12, 2, 0.1f); env (1.2f, 1.0f, 85, 2.0f); filter (82, 15, 0.2f, 1.0f, 1.5f, 60); fx (0.45f, 0.35f); set (s.masterLevel, -20.0f); }
    else if (name == "Deep Bass")  { osc (0, W::sawUp, -4, -12); osc (1, W::square, -8, -24); env (0.003f, 0.4f, 70, 0.12f); filter (70, 30, 0.35f, 0, 0.25f, 10); fx (0, 0); s.voiceModeValue = 0; set (s.masterLevel, -10.0f); }
    else if (name == "Bright Lead"){ osc (0, W::sawUp, -4, 0, 2, 0.12f); osc (1, W::square, -9, 12); env (0.01f, 0.3f, 80, 0.25f); filter (112, 25, 0.2f); fx (0.2f, 0); s.delayOnValue = true; set (s.delayMix, 0.18f); set (s.masterLevel, -12.0f); }
    else if (name == "Pluck")      { osc (0, W::sawUp, -4); osc (1, W::triangle, -6, 12); env (0.002f, 0.35f, 0, 0.3f); filter (76, 35, 0.6f, 0, 0.22f, 0); fx (0.3f, 0); }
    else if (name == "Strings")    { osc (0, W::sawUp, -5, 0, 4, 0.22f); env (0.45f, 1.0f, 90, 1.2f); filter (95, 5); fx (0.4f, 0.45f); set (s.masterLevel, -20.0f); }
    else if (name == "Organ")      { osc (0, W::sine, -4); osc (1, W::sine, -8, 12); osc (2, W::sine, -12, 19); osc (3, W::sine, -14, 24); env (0.005f, 0.1f, 100, 0.08f); filter (135, 0); fx (0.25f, 0.4f); }
    else                           { osc (0, W::sawUp, -3); env (0.005f, 0.5f, 80, 0.2f); s.filterTypeValue = 0; fx (0, 0); }

    s.state.setProperty ("cadenzaPreset", name, nullptr);
}

//==============================================================================
// Drum kit: the sounds are synthesised the first time the app runs, so the
// kit is fully free to use and share.
struct DrumSound { const char* name; int note; };

inline const std::vector<DrumSound>& drumKit()
{
    static const std::vector<DrumSound> kit {
        { "Kick", 36 }, { "Rim", 37 }, { "Snare", 38 }, { "Clap", 39 }, { "Closed Hat", 42 },
        { "Low Tom", 45 }, { "Open Hat", 46 }, { "Mid Tom", 47 }, { "Crash", 49 }, { "High Tom", 50 },
        { "Ride", 51 }, { "Shaker", 70 }
    };
    return kit;
}

inline String drumNameForNote (int note)
{
    for (auto& d : drumKit())
        if (d.note == note)
            return d.name;
    return {};
}

namespace DrumSynth
{
    constexpr double sr = 44100.0;

    inline float noise (Random& r) { return r.nextFloat() * 2.0f - 1.0f; }

    inline AudioBuffer<float> render (const String& name)
    {
        Random rnd (name.hashCode());
        const bool longOne = name == "Crash" || name == "Ride" || name == "Open Hat";
        const int n = (int) (sr * (longOne ? 1.6 : 0.7));
        AudioBuffer<float> b (1, n);
        auto* d = b.getWritePointer (0);
        double phase = 0;
        float hp = 0, lastNoise = 0, lp = 0;

        for (int i = 0; i < n; ++i)
        {
            const double t = i / sr;
            float v = 0;
            const float nz = noise (rnd);
            hp = 0.6f * (hp + nz - lastNoise); lastNoise = nz;   // simple high-pass noise
            lp += 0.25f * (nz - lp);                               // simple low-pass noise

            if (name == "Kick")
            {
                const double f = 45.0 + 110.0 * std::exp (-t * 28.0);
                phase += MathConstants<double>::twoPi * f / sr;
                v = (float) (std::sin (phase) * std::exp (-t * 7.5)) + (t < 0.004 ? nz * 0.3f : 0.0f);
                v = std::tanh (v * 1.6f);
            }
            else if (name == "Snare")
            {
                phase += MathConstants<double>::twoPi * 190.0 / sr;
                v = (float) (std::sin (phase) * std::exp (-t * 22.0)) * 0.6f + hp * (float) std::exp (-t * 14.0) * 0.9f;
            }
            else if (name == "Rim")
            {
                phase += MathConstants<double>::twoPi * 520.0 / sr;
                v = (float) (std::sin (phase) * std::exp (-t * 60.0)) + hp * (float) std::exp (-t * 90.0) * 0.5f;
            }
            else if (name == "Clap")
            {
                const double bursts = (t < 0.03) ? std::exp (-std::fmod (t, 0.01) * 200.0) : std::exp (-(t - 0.03) * 16.0);
                v = hp * (float) bursts;
            }
            else if (name == "Closed Hat")  v = hp * (float) std::exp (-t * 45.0) * 0.7f;
            else if (name == "Open Hat")    v = hp * (float) std::exp (-t * 6.0) * 0.6f;
            else if (name == "Crash")       v = (hp * 0.7f + nz * 0.3f) * (float) std::exp (-t * 2.6) * 0.6f;
            else if (name == "Ride")
            {
                phase += MathConstants<double>::twoPi * 3200.0 / sr;
                v = (hp * 0.5f + (float) std::sin (phase) * 0.15f) * (float) std::exp (-t * 3.0) * 0.6f;
            }
            else if (name == "Shaker")      v = hp * (float) (std::sin (MathConstants<double>::pi * jmin (1.0, t / 0.08))) * (t < 0.08 ? 0.5f : 0.0f);
            else // toms
            {
                const double base = name == "Low Tom" ? 95.0 : name == "Mid Tom" ? 130.0 : 175.0;
                const double f = base + base * 0.6 * std::exp (-t * 20.0);
                phase += MathConstants<double>::twoPi * f / sr;
                v = (float) (std::sin (phase) * std::exp (-t * 7.0)) + lp * (float) std::exp (-t * 30.0) * 0.2f;
            }

            // tiny fade at the very end so nothing clicks
            if (i > n - 200) v *= (float) (n - i) / 200.0f;
            d[i] = jlimit (-1.0f, 1.0f, v * 0.9f);
        }
        return b;
    }

    inline File kitFolder()
    {
        return File::getSpecialLocation (File::userApplicationDataDirectory)
                   .getChildFile ("Cadenza").getChildFile ("Drum Kit");
    }

    // Writes the kit's WAV files once and returns the folder.
    inline File ensureKit()
    {
        auto dir = kitFolder();
        dir.createDirectory();
        WavAudioFormat wav;

        for (auto& s : drumKit())
        {
            auto f = dir.getChildFile (String (s.name) + ".wav");
            if (f.existsAsFile() && f.getSize() > 1000)
                continue;

            auto buffer = render (s.name);
            f.deleteFile();
            if (auto out = std::unique_ptr<OutputStream> (f.createOutputStream().release()))
            {
                auto opts = AudioFormatWriterOptions{}.withSampleRate (sr).withNumChannels (1).withBitsPerSample (24);
                if (auto writer = wav.createWriterFor (out, opts))
                    writer->writeFromAudioSampleBuffer (buffer, 0, buffer.getNumSamples());
            }
        }
        return dir;
    }
}

inline void setupDrumKit (te::SamplerPlugin& sampler)
{
    auto dir = DrumSynth::ensureKit();

    while (sampler.getNumSounds() > 0)
        sampler.removeSound (0);

    for (auto& s : drumKit())
    {
        auto f = dir.getChildFile (String (s.name) + ".wav");
        const String nm (s.name);
        auto len = (nm == "Crash" || nm == "Ride" || nm == "Open Hat") ? 1.6 : 0.7;
        sampler.addSound (f.getFullPathName(), s.name, 0.0, len, -5.0f);
        const int idx = sampler.getNumSounds() - 1;
        sampler.setSoundParams (idx, s.note, s.note, s.note);
        sampler.setSoundOpenEnded (idx, true);
    }
}
} // namespace cadenza
