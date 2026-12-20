static UInt32 ownAudioObject() {
    pid_t pid = getpid();
    UInt32 process = 0;
    UInt32 n = sizeof(process);
    AudioObjectPropertyAddress addr = {kAudioHardwarePropertyTranslatePIDToProcessObject,
                                       kAudioObjectPropertyScopeGlobal, kAudioObjectPropertyElementMain};
    OSStatus err =
        AudioObjectGetPropertyData(kAudioObjectSystemObject, &addr, sizeof(pid), &pid, &n, &process);
    return err == noErr ? process : 0;
}
