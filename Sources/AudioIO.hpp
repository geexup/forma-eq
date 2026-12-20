#pragma once
#include <CoreAudio/CoreAudio.h>
#include "Equalizer.hpp"

static bool stereo(const AudioStreamBasicDescription &f) {
    return f.mChannelsPerFrame == 2 && f.mSampleRate >= 44100 && f.mSampleRate <= 96000 &&
           f.mFormatID == kAudioFormatLinearPCM && (f.mFormatFlags & kAudioFormatFlagIsFloat) &&
           !(f.mFormatFlags & kAudioFormatFlagIsBigEndian) && f.mBitsPerChannel == 32 &&
           f.mBytesPerFrame == ((f.mFormatFlags & kAudioFormatFlagIsNonInterleaved) ? 4 : 8);
}

static unsigned frameCount(const AudioBufferList *list) {
    if (!list || (list->mNumberBuffers != 1 && list->mNumberBuffers != 2))
        return 0;
    UInt32 channels = 2 / list->mNumberBuffers;
    UInt32 bytes = list->mBuffers[0].mDataByteSize;
    for (unsigned j = 0; j < list->mNumberBuffers; ++j) {
        const auto &b = list->mBuffers[j];
        if (b.mNumberChannels != channels || b.mDataByteSize != bytes)
            return 0;
    }
    return bytes % (channels * sizeof(float)) ? 0 : bytes / (channels * sizeof(float));
}

// Core Audio may expose L and R as two mono buffers. Keep the render callback
// allocation-free and retain the original fast path for packed stereo.
static void processBuffers(Dsp &d, const AudioBufferList *in, AudioBufferList *out) {
    unsigned frames = frameCount(out);
    if (!frames || frameCount(in) != frames || !out->mBuffers[0].mData ||
        (out->mNumberBuffers == 2 && !out->mBuffers[1].mData)) {
        if (out)
            for (unsigned j = 0; j < out->mNumberBuffers; ++j) {
                auto &b = out->mBuffers[j];
                if (b.mData)
                    memset(b.mData, 0, b.mDataByteSize);
            }
        d.error = 1;
        return;
    }
    if (in->mNumberBuffers == 1 && out->mNumberBuffers == 1 && in->mBuffers[0].mData) {
        d.block((const float *)in->mBuffers[0].mData, (float *)out->mBuffers[0].mData, frames);
        return;
    }
    constexpr unsigned batch = 512;
    float x[2 * batch], y[2 * batch];
    for (unsigned start = 0; start < frames; start += batch) {
        unsigned n = std::min(frames - start, batch);
        for (int c = 0; c < 2; ++c) {
            bool split = in->mNumberBuffers == 2;
            auto p = (const float *)in->mBuffers[split ? c : 0].mData;
            for (unsigned j = 0; j < n; ++j)
                x[2 * j + c] = p ? p[split ? start + j : 2 * (start + j) + c] : 0.f;
        }
        d.block(x, y, n);
        for (int c = 0; c < 2; ++c) {
            bool split = out->mNumberBuffers == 2;
            auto p = (float *)out->mBuffers[split ? c : 0].mData;
            for (unsigned j = 0; j < n; ++j)
                p[split ? start + j : 2 * (start + j) + c] = y[2 * j + c];
        }
    }
}
