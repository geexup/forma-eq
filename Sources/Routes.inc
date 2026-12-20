- (UInt32)inputID {
    return inputUID.length ? lookupUID(inputUID) : systemDevice(true);
}
- (void)refreshRoutes {
    UInt32 out = systemDevice(false), inID = [self inputID];
    NSString *inputName = deviceName(inID);
    NSString *outputName = deviceName(out);
    ui->outputs.automatic = YES;
    ui->inputs.automatic = !inputUID.length;
    [ui->outputs showName:outputName ?: @"Нет выхода" detail:@"Выход · Как в настройках macOS"];
    [ui->inputs showName:inputName ?: @"Вход недоступен"
                  detail:inputUID.length ? @"Вход Forma EQ" : @"Вход · Как в настройках macOS"];
    double fs = outputFormat(out).mSampleRate;
    if (!connected && fs != ui->outputRate) {
        ui->outputRate = fs;
        [ui syncDsp];
    }
}
- (void)routeMenu:(RouteButton *)sender {
    if (ui->measuring || ui->analysis || ui->pending)
        return;
    BOOL input = sender == ui->inputs;
    NSMenu *m = [NSMenu new];
    m.autoenablesItems = NO;
    [m addItem:[NSMenuItem sectionHeaderWithTitle:input ? @"Микрофон Forma EQ" : @"Изменить выход для всего Mac"]];
    if (input) {
        NSMenuItem *item = [m addItemWithTitle:@"Как в настройках macOS"
                                        action:@selector(pickInput:)
                                 keyEquivalent:@""];
        item.target = self;
        item.state = inputUID.length ? NSControlStateValueOff : NSControlStateValueOn;
        [m addItem:[NSMenuItem separatorItem]];
    }
    for (NSNumber *number in devices(input, group)) {
        auto dev = number.unsignedIntValue;
        NSString *uid = deviceUID(dev), *name = deviceName(dev);
        if (!uid.length || !name.length)
            continue;
        BOOL supported = input || stereo(outputFormat(dev));
        if (!supported)
            name = [name stringByAppendingString:@"  ·  несовместимый формат"];
        SEL action = input ? @selector(pickInput:) : @selector(pickOutput:);
        NSMenuItem *item = [m addItemWithTitle:name action:action keyEquivalent:@""];
        item.representedObject = uid;
        item.target = self;
        item.enabled = supported;
        BOOL selected = input ? [uid isEqualToString:inputUID] : dev == systemDevice(false);
        item.state = selected ? NSControlStateValueOn : NSControlStateValueOff;
    }
    [m popUpMenuPositioningItem:nil atLocation:NSMakePoint(0, NSHeight(sender.bounds) + 2) inView:sender];
}
- (void)pickInput:(NSMenuItem *)item {
    NSString *uid = item.representedObject;
    if ((uid == nil && !inputUID) || [uid isEqualToString:inputUID])
        return;
    BOOL resume = ui->mic != nullptr;
    if (resume)
        [self stopMicrophone];
    inputUID = uid;
    if (uid)
        [NSUserDefaults.standardUserDefaults setObject:uid forKey:@"inputUID"];
    else
        [NSUserDefaults.standardUserDefaults removeObjectForKey:@"inputUID"];
    [self refreshRoutes];
    if (resume)
        [self requestInput:NO];
    else
        [self message:@"Вход выбран для спектра и замеров. Микрофон выключен."];
}
- (void)pickOutput:(NSMenuItem *)item {
    auto target = lookupUID(item.representedObject);
    if (target && target == systemDevice(false))
        return;
    if (!alive(target) || !stereo(outputFormat(target))) {
        [self message:@"Этот выход недоступен. Выбери другое устройство."];
        return;
    }
    if (connected)
        [self releaseAudio];
    if (!setSystemOutput(target))
        [self message:@"Не удалось сменить выход. Проверь настройки звука macOS."];
    else
        [self message:@"Выход изменён. Проверь громкость и нажми «Подключить»."];
    [self refreshRoutes];
}
