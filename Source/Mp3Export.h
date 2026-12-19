/*  Cadenza — Copyright (C) 2026 Vakajank-cy. GNU AGPL v3.
    Turns a rendered WAV into an MP3 with the shine encoder (LGPL, third_party/shine). */
#pragma once
#include "Common.h"

extern "C" {
#include "shine.h"
}

namespace cadenza
{
inline bool encodeMp3 (const File& wavIn, const File& mp3Out, int bitrateKbps = 192)
{
    AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<AudioFormatReader> reader (fm.createReaderFor (wavIn));
    if (reader == nullptr)
        return false;

    const int channels = reader->numChannels >= 2 ? 2 : 1;
    shine_config_t config;
    shine_set_config_mpeg_defaults (&config.mpeg);
    config.wave.channels = channels;
    config.wave.samplerate = (int) reader->sampleRate;
    config.mpeg.mode = channels == 2 ? SHINE_JOINT_STEREO : SHINE_MONO;
    config.mpeg.bitrate = bitrateKbps;
    config.mpeg.quality = SHINE_QUALITY_MAX;

    if (shine_check_config (config.wave.samplerate, config.mpeg.bitrate) < 0)
        return false;

    shine_t enc = shine_initialise (&config);
    if (enc == nullptr)
        return false;

    mp3Out.deleteFile();
    std::unique_ptr<FileOutputStream> out (mp3Out.createOutputStream());
    if (out == nullptr || out->failedToOpen())
    {
        shine_close (enc);
        return false;
    }

    const int perPass = shine_samples_per_pass (enc);
    AudioBuffer<float> block (channels, perPass);
    std::vector<int16_t> pcm ((size_t) (perPass * channels));
    bool ok = true;

    for (int64 pos = 0; pos < reader->lengthInSamples; pos += perPass)
    {
        const int n = (int) jmin ((int64) perPass, reader->lengthInSamples - pos);
        block.clear();
        reader->read (&block, 0, n, pos, true, channels > 1);

        for (int i = 0; i < perPass; ++i)
            for (int c = 0; c < channels; ++c)
            {
                auto v = jlimit (-1.0f, 1.0f, block.getSample (c, i));
                pcm[(size_t) (i * channels + c)] = (int16_t) roundToInt (v * 32767.0f);
            }

        int written = 0;
        if (auto* data = shine_encode_buffer_interleaved (enc, pcm.data(), &written))
            ok = ok && out->write (data, (size_t) written);
    }

    int written = 0;
    if (auto* data = shine_flush (enc, &written))
        ok = ok && out->write (data, (size_t) written);

    shine_close (enc);
    out->flush();
    return ok && mp3Out.getSize() > 0;
}
} // namespace cadenza
