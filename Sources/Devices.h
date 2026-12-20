#pragma once
#import <AudioToolbox/AudioToolbox.h>
#include "AudioIO.hpp"
#include "Microphone.hpp"

template <class T> static T readProp(UInt32 d, UInt32 p, UInt32 sc = kAudioObjectPropertyScopeGlobal) {
    AudioObjectPropertyAddress a = {p, sc, kAudioObjectPropertyElementMain};
    T v = {};
    UInt32 n = sizeof(T);
    if (!d || AudioObjectGetPropertyData(d, &a, 0, nullptr, &n, &v) != noErr)
        return T{};
    return v;
}
static NSString *strProp(UInt32 dev, UInt32 prop) {
    return CFBridgingRelease(readProp<CFStringRef>(dev, prop));
}
static NSString *deviceName(UInt32 dev) {
    return strProp(dev, kAudioObjectPropertyName);
}
static NSString *deviceUID(UInt32 dev) {
    return strProp(dev, kAudioDevicePropertyDeviceUID);
}
static UInt32 systemDevice(bool input) {
    return readProp<UInt32>(kAudioObjectSystemObject, input ? kAudioHardwarePropertyDefaultInputDevice
                                                            : kAudioHardwarePropertyDefaultOutputDevice);
}
static UInt32 lookupUID(NSString *uid) {
    if (!uid.length)
        return 0;
    CFStringRef key = (__bridge CFStringRef)uid;
    AudioObjectPropertyAddress a = {kAudioHardwarePropertyTranslateUIDToDevice,
                                    kAudioObjectPropertyScopeGlobal, 0};
    UInt32 dev = 0, size = sizeof(dev);
    if (AudioObjectGetPropertyData(kAudioObjectSystemObject, &a, sizeof(key), &key, &size, &dev))
        return 0;
    return dev;
}
static bool alive(UInt32 dev) {
    return readProp<UInt32>(dev, kAudioDevicePropertyDeviceIsAlive) != 0;
}
static AudioStreamBasicDescription outputFormat(UInt32 d) {
    return readProp<AudioStreamBasicDescription>(d, kAudioDevicePropertyStreamFormat,
                                                 kAudioObjectPropertyScopeOutput);
}
static UInt32 speaker() {
    UInt32 d = systemDevice(false);
    return alive(d) && stereo(outputFormat(d)) ? d : 0;
}
static NSArray<NSNumber *> *devices(bool input, UInt32 skip) {
    AudioObjectPropertyAddress list = {kAudioHardwarePropertyDevices, kAudioObjectPropertyScopeGlobal, 0};
    UInt32 bytes = 0;
    if (AudioObjectGetPropertyDataSize(kAudioObjectSystemObject, &list, 0, nullptr, &bytes))
        return @[];
    std::vector<AudioObjectID> ids(bytes / sizeof(AudioObjectID));
    if (AudioObjectGetPropertyData(kAudioObjectSystemObject, &list, 0, nullptr, &bytes, ids.data()))
        return @[];
    NSMutableArray *result = [NSMutableArray array];
    for (auto d : ids) {
        if (!d || d == skip || !alive(d) || !deviceName(d).length || !deviceUID(d).length)
            continue;
        AudioObjectPropertyAddress streams = {
            kAudioDevicePropertyStreams,
            input ? kAudioObjectPropertyScopeInput : kAudioObjectPropertyScopeOutput, 0};
        UInt32 length = 0;
        if (!AudioObjectGetPropertyDataSize(d, &streams, 0, nullptr, &length) && length > 0)
            [result addObject:@(d)];
    }
    return result;
}
static bool setSystemOutput(UInt32 device) {
    AudioObjectPropertyAddress a = {kAudioHardwarePropertyDefaultOutputDevice,
                                    kAudioObjectPropertyScopeGlobal, 0};
    return !AudioObjectSetPropertyData(kAudioObjectSystemObject, &a, 0, nullptr, sizeof(device), &device);
}
static OSStatus callback(AudioObjectID, const AudioTimeStamp *, const AudioBufferList *in,
                         const AudioTimeStamp *, AudioBufferList *out, const AudioTimeStamp *, void *user) {
    processBuffers(*static_cast<Dsp *>(user), in, out);
    return noErr;
}
static void captureAudio(void *user, AudioQueueRef queue, AudioQueueBufferRef buffer, const AudioTimeStamp *,
                         UInt32, const AudioStreamPacketDescription *) {
    auto &stream = *static_cast<MicStream *>(user);
    stream.append(static_cast<const float *>(buffer->mAudioData), buffer->mAudioDataByteSize / sizeof(float));
    if (AudioQueueEnqueueBuffer(queue, buffer, 0, nullptr))
        stream.bad = true;
}
static bool queueUses(AudioQueueRef q, NSString *uid) {
    CFStringRef actual = nullptr;
    UInt32 n = sizeof(actual);
    if (!q || AudioQueueGetProperty(q, kAudioQueueProperty_CurrentDevice, &actual, &n))
        return false;
    return [CFBridgingRelease(actual) isEqualToString:uid];
}
