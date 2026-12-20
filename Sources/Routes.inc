- (UInt32)inputID {
    return inputUID.length ? lookupUID(inputUID) : systemDevice(true);
}
- (void)refreshRoutes {
    UInt32 out = systemDevice(false), inID = [self inputID];
    NSString *inputName = deviceName(inID);
    NSString *outputName = deviceName(out);
    ui->outputs.automatic = YES;
    ui->inputs.automatic = !inputUID.length;
    [ui->outputs showName:outputName ?: tr(@"No output") detail:tr(@"Output · Follow macOS")];
    [ui->inputs showName:inputName ?: tr(@"Input unavailable")
                  detail:inputUID.length ? tr(@"Forma EQ input") : tr(@"Input · Follow macOS")];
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
    [m addItem:[NSMenuItem sectionHeaderWithTitle:input ? tr(@"Forma EQ microphone")
                                                        : tr(@"Change output for the entire Mac")]];
    if (input) {
        NSMenuItem *item = [m addItemWithTitle:tr(@"Follow macOS")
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
            name = [name stringByAppendingString:tr(@"  ·  unsupported format")];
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
        [self message:tr(@"Input selected for spectrum and measurement. Microphone off.")];
}
- (void)pickOutput:(NSMenuItem *)item {
    auto target = lookupUID(item.representedObject);
    if (target && target == systemDevice(false))
        return;
    if (!alive(target) || !stereo(outputFormat(target))) {
        [self message:tr(@"Output unavailable. Choose another device.")];
        return;
    }
    if (connected)
        [self releaseAudio];
    if (!setSystemOutput(target))
        [self message:tr(@"Cannot switch output. Check macOS sound settings.")];
    else
        [self message:tr(@"Output changed. Check the volume and click ⏻.")];
    [self refreshRoutes];
}
