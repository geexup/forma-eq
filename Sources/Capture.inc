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
        [self message:@"Выбери доступный микрофон."];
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
        [self message:@"Микрофон недоступен. Проверь подключение и разрешение macOS."];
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
        [self message:@"Выбери доступный микрофон в меню входа."];
        return;
    }
    ui->pending = YES;
    [ui syncControls];
    [self message:@"Доступ к микрофону…"];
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
                            [self message:@"Разреши Forma EQ доступ в настройках конфиденциальности macOS → "
                                          @"Микрофон."];
                            return;
                        }
                        if (![self->pendingInput isEqualToString:deviceUID([self inputID])]) {
                            [self message:@"Вход изменился. Выбери микрофон и повтори."];
                            return;
                        }
                        self->keepMic = (s->mic != nullptr);
                        if (![self openMicrophone]) {
                            if (s->mic) {
                                [self stopMicrophone];
                                [self message:@"Вход изменился. Повтори замер."];
                            }
                            return;
                        }
                        s->roomMode = NO;
                        if (run)
                            [self startSweep];
                        else {
                            [s syncControls];
                            [self message:
                                      self->connected
                                          ? @"Режим · Микрофон включён"
                                          : @"Микрофон включён. Для сравнения с музыкой нажми «Подключить»."];
                        }
                    });
                }];
}
- (void)micAction:(id)sender {
    if (ui->mic) {
        [self stopMicrophone];
        [self message:connected ? @"Режим · Микрофон выключен" : @"Микрофон выключен."];
        return;
    }
    [self requestInput:NO];
}
- (void)measureAction:(id)sender {
    if (ui->measuring) {
        [self finishSweep:NO reason:@"Замер остановлен. Сохранена прежняя АЧХ."];
        return;
    }
    sweepDevice = speaker();
    sweepUID = deviceUID(sweepDevice);
    NSString *source = deviceUID([self inputID]);
    if (!sweepDevice || !sweepUID.length) {
        [self message:@"Выбери стереовыход для измерения."];
        return;
    }
    if (!source.length) {
        [self message:@"Выбери доступный микрофон."];
        return;
    }
    NSAlert *a = [NSAlert new];
    a.messageText = @"Замер в точке прослушивания";
    a.informativeText =
        [NSString stringWithFormat:
                      @"Выход  ·  %@\nВход  ·  %@\n\nПоставь музыку на паузу и расположи микрофон в точке "
                      @"прослушивания. Два прохода займут 16 секунд. Тест идёт в обход эквалайзера.\n\nНачни "
                      @"с тихого уровня. Клавиша Esc остановит замер. Сохраняются только уровни по частотам.",
                      deviceName(sweepDevice), deviceName([self inputID])];
    NSPopUpButton *levels = [[NSPopUpButton alloc] initWithFrame:NSMakeRect(0, 0, 290, 30) pullsDown:NO];
    [levels addItemsWithTitles:@[
        @"−40 дБFS  ·  очень тихо", @"−34 дБFS", @"−28 дБFS  ·  тихо", @"−22 дБFS", @"−16 дБFS"
    ]];
    [levels selectItemAtIndex:0];
    a.accessoryView = levels;
    [a addButtonWithTitle:@"Начать"];
    [a addButtonWithTitle:@"Отмена"];
    [a beginSheetModalForWindow:win
              completionHandler:^(NSModalResponse result) {
                  if (result == NSAlertFirstButtonReturn) {
                      if (![source isEqualToString:deviceUID([self inputID])] ||
                          self->sweepDevice != speaker() ||
                          ![self->sweepUID isEqualToString:deviceUID(speaker())]) {
                          [self message:@"Устройства изменились. Проверь выбор и повтори замер."];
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
        [self finishSweep:NO reason:@"Проверь выход и выбранный микрофон."];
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
            [self finishSweep:NO reason:@"Не удалось открыть выбранный выход."];
            return;
        }
        [testOutput attachNode:player];
        [testOutput connect:player to:testOutput.mainMixerNode format:fmt];
        NSError *err = nil;
        if (![testOutput startAndReturnError:&err]) {
            [self finishSweep:NO reason:@"Не удалось запустить тестовый сигнал."];
            return;
        }
        if (speaker() != sweepDevice || [self inputID] != activeInput) {
            [self finishSweep:NO reason:@"Устройства изменились. Замер остановлен."];
            return;
        }
        [player scheduleBuffer:buf completionHandler:nil];
        readCursor = ui->mic->end();
        sweepStart = NSProcessInfo.processInfo.systemUptime;
        [player play];
        [self message:@"Идёт замер АЧХ"];
    } @catch (NSException *e) {
        [self finishSweep:NO reason:@"Ошибка воспроизведения. Прежняя АЧХ сохранена."];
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
    [self message:@"Сравниваю два прохода и подбираю фильтры…"];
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
                [self
                    message:[NSString
                                stringWithFormat:@"Совпали %d из 45 полос. Для применения нажми «Выровнять».",
                                                 result->total]];
            } else {
                [s syncControls];
                [self message:@[
                    @"", @"Запись прервалась. Предыдущий замер сохранён.",
                    @"Микрофон перегружен. Уменьши уровень и повтори замер.",
                    @"Сигнал не распознан. Проверь тишину и уровень теста.",
                    @"Проходы не совпали. Повтори в тишине. Прежний замер сохранён."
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
            [self finishSweep:NO reason:@"Изменился аудиовход."];
        [self stopMicrophone];
        [self message:@"Микрофон остановлен. Проверь выбранный вход."];
        return;
    }
    if (!ui->measuring)
        return;
    if (speaker() != sweepDevice || ![sweepUID isEqualToString:deviceUID(sweepDevice)] ||
        end - readCursor > MicStream::mask || now - sweepStart > 19) {
        [self finishSweep:NO reason:@"Изменился выход или прервался поток. Старый замер сохранён."];
        return;
    }
    while (readCursor != end && recording->size() < toneSize + rate / 3)
        recording->push_back(ui->mic->at(readCursor++));
    ui->progress = std::min(1., (now - sweepStart) * rate / toneSize);
    if (ui->progress >= 1 && recording->size() >= toneSize - rate / 5)
        [self finishSweep:YES reason:nil];
}
