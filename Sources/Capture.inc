- (void)saveRoom {
    NSMutableArray *data = [NSMutableArray array];
    for (auto &p : ui->room.passes)
        for (auto &band : p.band) {
            [data addObject:@(band.db)];
            [data addObject:@(band.snr)];
        }
    [NSUserDefaults.standardUserDefaults setObject:data forKey:@"measurement_v1"];
}
- (void)loadRoom {
    NSArray *data = [NSUserDefaults.standardUserDefaults arrayForKey:@"measurement_v1"];
    if (data.count != 4 * bandsN)
        return;
    int n = 0;
    Room saved;
    for (auto &p : saved.passes)
        for (auto &band : p.band) {
            if (![data[n] isKindOfClass:NSNumber.class] || ![data[n + 1] isKindOfClass:NSNumber.class])
                return;
            band.db = [data[n++] doubleValue];
            band.snr = [data[n++] doubleValue];
            if (!isfinite(band.db) || !isfinite(band.snr))
                return;
        }
    if (saved.prepare()) {
        ui->room = saved;
        ui->savedRoom = YES;
        [ui syncDsp];
    }
}
- (void)startClock {
    if (timer)
        return;
    timer = [NSTimer timerWithTimeInterval:1. / 30.
                                    target:self
                                  selector:@selector(tick:)
                                  userInfo:nil
                                   repeats:YES];
    [[NSRunLoop mainRunLoop] addTimer:timer forMode:NSRunLoopCommonModes];
}
- (void)stopMicrophone {
    if (inputQueue) {
        AudioQueueStop(inputQueue, true);
        AudioQueueDispose(inputQueue, true);
        inputQueue = nullptr;
    }
    activeInput = 0;
    activeUID = nil;
    ui->mic.reset();
    ui->spectrum.resetMic();
    if (!connected) {
        [timer invalidate];
        timer = nil;
    }
    [ui syncControls];
}
- (BOOL)openMicrophone {
    if (ui->mic)
        return activeInput == [self inputID] && queueUses(inputQueue, activeUID);
    activeInput = [self inputID];
    activeUID = deviceUID(activeInput);
    if (!alive(activeInput) || !activeUID.length) {
        [self message:tr(@"Select an available microphone.")];
        return NO;
    }
    // The input queue is pinned to one UID. Core Audio converts the physical
    // sample rate to the sweep clock without changing the global input device.
    AudioStreamBasicDescription fmt = {};
    fmt.mFormatID = kAudioFormatLinearPCM;
    fmt.mFormatFlags = kAudioFormatFlagsNativeFloatPacked;
    fmt.mSampleRate = rate;
    fmt.mChannelsPerFrame = 1;
    fmt.mBitsPerChannel = 32;
    fmt.mFramesPerPacket = 1;
    fmt.mBytesPerFrame = fmt.mBytesPerPacket = sizeof(float);
    auto stream = std::make_shared<MicStream>();
    OSStatus e = AudioQueueNewInput(&fmt, captureAudio, stream.get(), nullptr, nullptr, 0, &inputQueue);
    CFStringRef uid = (__bridge CFStringRef)activeUID;
    if (!e)
        e = AudioQueueSetProperty(inputQueue, kAudioQueueProperty_CurrentDevice, &uid, sizeof(uid));
    for (int i = 0; !e && i < 4; i++) {
        AudioQueueBufferRef b = nullptr;
        e = AudioQueueAllocateBuffer(inputQueue, 512 * sizeof(float), &b);
        if (!e)
            e = AudioQueueEnqueueBuffer(inputQueue, b, 0, nullptr);
    }
    if (!e)
        e = AudioQueueStart(inputQueue, nullptr);
    if (e || !queueUses(inputQueue, activeUID) || activeInput != [self inputID]) {
        [self stopMicrophone];
        [self message:tr(@"Microphone unavailable. Check its connection and macOS permissions.")];
        return NO;
    }
    ui->mic = stream;
    ui->spectrum.resetMic();
    micCheck = NSProcessInfo.processInfo.systemUptime;
    micLast = 0;
    [self startClock];
    [ui syncControls];
    return YES;
}
- (void)requestInput:(BOOL)run {
    if (ui->pending || ui->analysis || ui->measuring)
        return;
    pendingInput = deviceUID([self inputID]);
    if (!pendingInput.length || !alive([self inputID])) {
        [self message:tr(@"Choose an available microphone from the input menu.")];
        return;
    }
    ui->pending = YES;
    [ui syncControls];
    [self message:tr(@"Requesting microphone access…")];
    int token = ++serial;
    [AVCaptureDevice
        requestAccessForMediaType:AVMediaTypeAudio
                completionHandler:^(BOOL granted) {
                    dispatch_async(dispatch_get_main_queue(), ^{
                        if (self->serial != token)
                            return;
                        Studio *s = self->ui;
                        s->pending = NO;
                        [s syncControls];
                        if (!granted) {
                            [self message:tr(@"Allow Forma EQ to use the microphone in System Settings → "
                                             @"Privacy & Security → Microphone.")];
                            return;
                        }
                        if (![self->pendingInput isEqualToString:deviceUID([self inputID])]) {
                            [self message:tr(@"The input changed. Select a microphone and try again.")];
                            return;
                        }
                        self->keepMic = (s->mic != nullptr);
                        if (![self openMicrophone]) {
                            if (s->mic) {
                                [self stopMicrophone];
                                [self message:tr(@"The input changed. Please measure again.")];
                            }
                            return;
                        }
                        s->roomMode = NO;
                        if (run)
                            [self startSweep];
                        else {
                            [s syncControls];
                            [self message:self->connected
                                              ? tr(@"Mode · Microphone on")
                                              : tr(@"Microphone on. Click ⏻ to compare with music.")];
                        }
                    });
                }];
}
- (void)micAction:(id)sender {
    if (ui->mic) {
        [self stopMicrophone];
        [self message:connected ? tr(@"Mode · Microphone off") : tr(@"Microphone off.")];
        return;
    }
    [self requestInput:NO];
}
- (void)measureAction:(id)sender {
    if (ui->measuring) {
        [self finishSweep:NO reason:tr(@"Measurement stopped. The previous response has been kept.")];
        return;
    }
    sweepDevice = speaker();
    sweepUID = deviceUID(sweepDevice);
    NSString *source = deviceUID([self inputID]);
    if (!sweepDevice || !sweepUID.length) {
        [self message:tr(@"Choose a stereo output for the measurement.")];
        return;
    }
    if (!source.length) {
        [self message:tr(@"Select an available microphone.")];
        return;
    }
    NSAlert *a = [NSAlert new];
    a.messageText = tr(@"Measure frequency response");
    a.informativeText = [NSString
        stringWithFormat:
            tr(@"Output  ·  %@\nInput  ·  %@\n\nPause your music and place the microphone at your listening "
               @"position. Two sweeps will take 16 seconds and bypass the equalizer.\n\nStart at a low "
               @"level. Press Esc to stop. Only frequency levels are saved."),
            deviceName(sweepDevice), deviceName([self inputID])];
    NSPopUpButton *levels = [[NSPopUpButton alloc] initWithFrame:NSMakeRect(0, 0, 290, 30) pullsDown:NO];
    [levels addItemsWithTitles:@[
        tr(@"−40 dBFS  ·  very quiet"), tr(@"−34 dBFS"), tr(@"−28 dBFS  ·  quiet"), tr(@"−22 dBFS"),
        tr(@"−16 dBFS")
    ]];
    [levels selectItemAtIndex:0];
    a.accessoryView = levels;
    [a addButtonWithTitle:tr(@"Start")];
    [a addButtonWithTitle:tr(@"Cancel")];
    [a beginSheetModalForWindow:win
              completionHandler:^(NSModalResponse result) {
                  if (result == NSAlertFirstButtonReturn) {
                      if (![source isEqualToString:deviceUID([self inputID])] ||
                          self->sweepDevice != speaker() ||
                          ![self->sweepUID isEqualToString:deviceUID(speaker())]) {
                          [self message:tr(@"Devices changed. Check the selection and measure again.")];
                          return;
                      }
                      self->level = -40 + 6 * (int)levels.indexOfSelectedItem;
                      [self requestInput:YES];
                  }
              }];
}
- (void)startSweep {
    ui->measuring = YES;
    ui->progress = 0;
    ui->spectrum.resetMic();
    [ui syncControls];
    if (speaker() != sweepDevice || ![sweepUID isEqualToString:deviceUID(sweepDevice)] ||
        [self inputID] != activeInput) {
        [self finishSweep:NO reason:tr(@"Check the output and the selected microphone.")];
        return;
    }
    @try {
        sweepTone = std::make_shared<Samples>(makeSweep(level));
        recording = std::make_shared<Samples>();
        recording->reserve(toneSize + rate);
        AVAudioFormat *fmt = [[AVAudioFormat alloc] initStandardFormatWithSampleRate:rate channels:2];
        AVAudioPCMBuffer *buf = [[AVAudioPCMBuffer alloc] initWithPCMFormat:fmt frameCapacity:toneSize];
        buf.frameLength = toneSize;
        for (int j = 0; j < 2; j++)
            memcpy(buf.floatChannelData[j], sweepTone->data(), toneSize * sizeof(float));
        testOutput = [AVAudioEngine new];
        player = [AVAudioPlayerNode new];
        AudioUnit unit = testOutput.outputNode.audioUnit;
        if (!unit || AudioUnitSetProperty(unit, kAudioOutputUnitProperty_CurrentDevice,
                                          kAudioUnitScope_Global, 0, &sweepDevice, sizeof(sweepDevice))) {
            [self finishSweep:NO reason:tr(@"Could not open the selected output.")];
            return;
        }
        [testOutput attachNode:player];
        [testOutput connect:player to:testOutput.mainMixerNode format:fmt];
        NSError *err = nil;
        if (![testOutput startAndReturnError:&err]) {
            [self finishSweep:NO reason:tr(@"Could not start the test signal.")];
            return;
        }
        if (speaker() != sweepDevice || [self inputID] != activeInput) {
            [self finishSweep:NO reason:tr(@"Devices changed. Measurement stopped.")];
            return;
        }
        [player scheduleBuffer:buf completionHandler:nil];
        readCursor = ui->mic->end();
        sweepStart = NSProcessInfo.processInfo.systemUptime;
        [player play];
        [self message:tr(@"Measuring room response")];
    } @catch (NSException *e) {
        [self finishSweep:NO reason:tr(@"Playback failed. The previous response has been kept.")];
    }
}
- (void)finishSweep:(BOOL)ok reason:(NSString *)msg {
    [player stop];
    [testOutput stop];
    testOutput = nil;
    player = nil;
    ui->measuring = NO;
    auto y = recording, t = sweepTone;
    recording.reset();
    sweepTone.reset();
    if (!keepMic)
        [self stopMicrophone];
    else
        ui->spectrum.resetMic();
    if (!ok || !t || !y) {
        [ui syncControls];
        [self message:msg];
        return;
    }
    ui->analysis = YES;
    [ui syncControls];
    [self message:tr(@"Comparing sweeps and fitting filters…")];
    int token = ++serial;
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
        auto result = std::make_shared<Room>();
        int e = measure(*result, *y, *t);
        std::fill(y->begin(), y->end(), 0);
        dispatch_async(dispatch_get_main_queue(), ^{
            if (token != self->serial)
                return;
            Studio *s = self->ui;
            s->analysis = NO;
            if (!e) {
                s->room = *result;
                [s roomReady];
                [self saveRoom];
                [s saveSettings];
                [self message:tr(@"Measurement complete. Turn on Room correction to hear the result.")];
            } else {
                [s syncControls];
                [self message:@[
                    @"", tr(@"Recording interrupted. The previous measurement has been kept."),
                    tr(@"Microphone overloaded. Lower the level and measure again."),
                    tr(@"Test signal not detected. Check the room noise and sweep level."),
                    tr(@"Sweeps disagree. Try again in a quiet room. The previous measurement has been "
                       @"kept.")
                ][e]];
            }
        });
    });
}
- (void)inputTick:(double)now {
    if (!ui->mic)
        return;
    unsigned end = ui->mic->end();
    if (end != micLast) {
        micCheck = now;
        micLast = end;
    }
    if (now - micCheck > 1.8 || ui->mic->bad || [self inputID] != activeInput || !alive(activeInput) ||
        !queueUses(inputQueue, activeUID)) {
        if (ui->measuring)
            [self finishSweep:NO reason:tr(@"Audio input changed.")];
        [self stopMicrophone];
        [self message:tr(@"Microphone stopped. Check the selected input.")];
        return;
    }
    if (!ui->measuring)
        return;
    if (speaker() != sweepDevice || ![sweepUID isEqualToString:deviceUID(sweepDevice)] ||
        end - readCursor > MicStream::mask || now - sweepStart > 19) {
        [self
            finishSweep:NO
                 reason:tr(@"Output changed or streaming stopped. The previous measurement has been kept.")];
        return;
    }
    while (readCursor != end && recording->size() < toneSize + rate / 3)
        recording->push_back(ui->mic->at(readCursor++));
    ui->progress = std::min(1., (now - sweepStart) * rate / toneSize);
    if (ui->progress >= 1 && recording->size() >= toneSize - rate / 5)
        [self finishSweep:YES reason:nil];
}
