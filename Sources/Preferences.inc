// Accessed on the AppKit thread. The audio callback only sees smooth filter targets.
- (void)applyDensity:(int)value {
    density = roomBands(value);
    if (savedRoom) {
        room.fit(density);
        [self syncDsp];
    }
    densitySelector.selectedSegment = density / 6 - 1;
}
- (void)chooseDensity:(NSSegmentedControl *)sender {
    if (pending || analysis || measuring)
        return;
    [self applyDensity:6 * ((int)sender.selectedSegment + 1)];
#ifndef TESTRENDER
    [NSUserDefaults.standardUserDefaults setInteger:density forKey:@"correctionBands"];
#endif
}
- (void)selectLanguage:(NSPopUpButton *)sender {
#ifndef TESTRENDER
    NSUserDefaults *defaults = NSUserDefaults.standardUserDefaults;
    if (sender.indexOfSelectedItem == 0)
        [defaults removeObjectForKey:@"interfaceLanguage"];
    else
        [defaults setObject:sender.indexOfSelectedItem == 1 ? @"en" : @"ru" forKey:@"interfaceLanguage"];
#endif
}
- (void)syncPreferences {
    if (!settingsWindow)
        return;
    densitySelector.enabled = !pending && !analysis && !measuring;
    densitySelector.selectedSegment = density / 6 - 1;
    measurementInfo.stringValue =
        savedRoom ? [NSString stringWithFormat:tr(@"%d of 45 frequency bands passed both checks"), room.total]
                  : tr(@"No measurement yet");
    measurementInfo.textColor = rgb(savedRoom ? teal : sub);
}
- (void)buildPreferences {
    constexpr CGFloat width = 490, height = 396, margin = 23, lineWidth = width - 2 * margin;
    settingsWindow = [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, width, height)
                                                 styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskClosable
                                                   backing:NSBackingStoreBuffered
                                                     defer:NO];
    settingsWindow.title = tr(@"Settings");
    settingsWindow.appearance = [NSAppearance appearanceNamed:NSAppearanceNameDarkAqua];
    settingsWindow.releasedWhenClosed = NO;
    settingsWindow.backgroundColor = rgb(base);
    NSView *body = [[PreferencesBody alloc] initWithFrame:NSMakeRect(0, 0, width, height)];
    settingsWindow.contentView = body;
    auto label = [&](NSString *s, CGFloat top, CGFloat h, BOOL heading) {
        NSTextField *f = [NSTextField wrappingLabelWithString:s];
        f.font = [NSFont systemFontOfSize:heading ? 14 : 12.5
                                   weight:heading ? NSFontWeightSemibold : NSFontWeightRegular];
        f.textColor = rgb(heading ? ink : sub);
        f.frame = NSMakeRect(margin, height - top - h, lineWidth, h);
        [body addSubview:f];
        return f;
    };
    auto separator = [&](CGFloat top) {
        NSBox *rule = [[NSBox alloc] initWithFrame:NSMakeRect(margin, height - top, lineWidth, 1)];
        rule.boxType = NSBoxSeparator;
        [body addSubview:rule];
    };
    label(tr(@"Correction filters"), 19, 21, YES);
    densitySelector = [NSSegmentedControl
        segmentedControlWithLabels:@[ tr(@"6 · Broad"), tr(@"12 · Standard"), tr(@"18 · Detailed") ]
                      trackingMode:NSSegmentSwitchTrackingSelectOne
                            target:self
                            action:@selector(chooseDensity:)];
    densitySelector.segmentDistribution = NSSegmentDistributionFillEqually;
    densitySelector.frame = NSMakeRect(margin, height - 81, lineWidth, 32);
    [densitySelector setAccessibilityLabel:tr(@"Correction filters")];
    [body addSubview:densitySelector];
    label(tr(@"Six filters smooth broad peaks. Twelve is the default. Eighteen follow smaller variations "
             @"that can change as you move. You can compare all three using one measurement."),
          90, 67, NO);
    separator(163);
    label(tr(@"Last measurement"), 180, 20, YES);
    measurementInfo = label(@"", 207, 22, NO);
    label(tr(@"Forma EQ checks 45 frequency bands. It uses a band when both sweeps agree within 3 dB and the "
             @"signal is at least 12 dB above the noise."),
          233, 60, NO);
    separator(301);
    label(tr(@"Interface language"), 324, 23, YES);
    NSPopUpButton *languages =
        [[NSPopUpButton alloc] initWithFrame:NSMakeRect(width - margin - 188, height - 349, 188, 30)
                                   pullsDown:NO];
    [languages addItemsWithTitles:@[ tr(@"System default"), @"English", @"Русский" ]];
    [languages setAccessibilityLabel:tr(@"Interface language")];
    languages.target = self;
    languages.action = @selector(selectLanguage:);
#ifndef TESTRENDER
    NSString *pref = [NSUserDefaults.standardUserDefaults stringForKey:@"interfaceLanguage"];
    [languages selectItemAtIndex:[pref isEqualToString:@"ru"] ? 2 : [pref isEqualToString:@"en"] ? 1 : 0];
#endif
    [body addSubview:languages];
    label(tr(@"Language changes take effect after reopening Forma EQ."), 356, 26, NO);
    [self syncPreferences];
}
- (void)showPreferences:(id)sender {
    if (!settingsWindow)
        [self buildPreferences];
    if (!settingsWindow.visible) {
        NSRect parent = self.window.frame;
        [settingsWindow setFrameOrigin:NSMakePoint(NSMidX(parent) - NSWidth(settingsWindow.frame) / 2,
                                                   NSMidY(parent) - NSHeight(settingsWindow.frame) / 2)];
    }
    [self syncPreferences];
    [settingsWindow makeKeyAndOrderFront:nil];
}
