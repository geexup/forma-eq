// The current band editor runs on the main thread. The audio thread only sees
// the parameter snapshot sent by syncDsp, never the preset collection.
- (void)storeCurrentPreset {
    if (preset <= 0 || preset >= profiles.count)
        return;
    EQPreset *p = profiles[preset];
    p->size = count;
    std::copy_n(config, limit, p->bands.begin());
}
- (void)rebuildPresets {
    for (Switch *b in presets)
        [b removeFromSuperview];
    presets = [NSMutableArray array];
    for (EQPreset *p in profiles) {
        Switch *b = makeButton(self, p.title, self, @selector(profile:), ButtonStyle::Preset);
        b.tag = presets.count;
        b.toolTip = b.tag == 0
                        ? tr(@"Turn off the preset. Room correction and Club stay unchanged.")
                        : [NSString stringWithFormat:tr(@"%@ · Right-click for preset options"), p.title];
        b.active = b.tag == preset;
        if (b.tag)
            b.menu = [self actionsFor:b.tag];
        [presets addObject:b];
    }
    self.needsLayout = YES;
    self.needsDisplay = YES;
}
- (void)configurePresets {
    profiles = [NSMutableArray array];
    for (int k = 0; k <= 4; k++)
        [profiles addObject:[EQPreset factory:k]];
    newPreset = makeButton(self, @"+", self, @selector(addPreset:), ButtonStyle::Preset);
    newPreset.toolTip = tr(@"Create a preset or copy the current bands");
    [newPreset setAccessibilityLabel:tr(@"New preset")];
    morePresets = makeButton(self, @"•••", self, @selector(openPresets:), ButtonStyle::Preset);
    morePresets.toolTip = tr(@"All presets and actions for the selected preset");
    [morePresets setAccessibilityLabel:tr(@"Manage presets")];
    [self rebuildPresets];
}
- (void)layoutPresetsFrom:(CGFloat)start to:(CGFloat)end {
    constexpr CGFloat gap = 6, plus = 32;
    auto width = [](Switch *b) {
        CGFloat w = [b.title sizeWithAttributes:@{
                        NSFontAttributeName : [NSFont systemFontOfSize:12 weight:NSFontWeightSemibold]
                    }]
                        .width;
        return std::clamp(ceil(w) + 26., 60., 184.);
    };
    double required = plus + gap + 36.;
    for (Switch *b in presets)
        required += width(b) + gap;
    BOOL overflow = required > end - start;
    double menuWidth = overflow ? 88 : 36;
    double space = end - start - plus - gap - menuWidth;
    // Keep the neutral and selected buttons reachable at every window size.
    double reserved = preset > 0 ? width(presets[preset]) + gap : 0;
    double x = start;
    NSUInteger hidden = 0;
    for (Switch *b in presets) {
        double w = width(b);
        if (b.tag == preset)
            reserved = 0;
        b.hidden = b.tag != 0 && b.tag != preset && w + gap + reserved > space;
        if (b.hidden) {
            hidden++;
            continue;
        }
        b.frame = NSMakeRect(x, 118, w, 29);
        x += w + gap;
        space -= w + gap;
    }
    newPreset.frame = NSMakeRect(x, 118, plus, 29);
    morePresets.frame = NSMakeRect(x + plus + gap, 118, menuWidth, 29);
    morePresets.title =
        hidden ? [NSString stringWithFormat:tr(@"More %lu ▾"), (unsigned long)hidden] : @"•••";
    morePresets.needsDisplay = YES;
}
- (void)setProfile:(int)p {
    if (p < 0 || p >= profiles.count)
        return;
    [self storeCurrentPreset];
    preset = p;
    EQPreset *entry = profiles[p];
    chosen = 0;
    count = entry->size;
    std::copy_n(entry->bands.begin(), limit, config);
    for (Switch *b in presets)
        b.active = b.tag == p;
    self.needsLayout = YES;
    [self refresh];
}
- (void)profile:(id)sender {
    if (measuring || pending || analysis)
        return;
    [self setProfile:(int)[sender tag]];
    [self selectMode:YES];
    [self syncControls];
    message = online ? tr(@"Mode") : tr(@"Click ⏻ to listen.");
}
- (void)reset:(id)sender {
    if (preset <= 0)
        return;
    EQPreset *p = profiles[preset];
    count = p->initialSize;
    chosen = 0;
    std::copy_n(p->initial.begin(), limit, config);
    [self refresh];
    [self syncControls];
    [self saveSettings];
}
- (BOOL)nameExists:(NSString *)name except:(int)skip {
    for (int i = 0; i < profiles.count; i++)
        if (i != skip && [profiles[i].title caseInsensitiveCompare:name] == NSOrderedSame)
            return YES;
    return NO;
}
- (NSString *)availableName:(NSString *)baseName {
    NSString *s = baseName;
    for (int n = 2; [self nameExists:s except:-1]; n++)
        s = [NSString stringWithFormat:@"%@ %d", baseName, n];
    return s;
}
- (void)createPreset:(NSString *)name copyBands:(BOOL)copy {
    EQPreset *p = [EQPreset factory:-1];
    p->customName = [name copy];
    if (copy) {
        p->initialSize = p->size = count;
        std::copy_n(config, limit, p->bands.begin());
        p->initial = p->bands;
    }
    [profiles addObject:p];
    [self rebuildPresets];
    [self setProfile:(int)profiles.count - 1];
    if (clubPanel)
        [self editClub:nil];
    [self syncControls];
    [self saveSettings];
}
- (void)renamePresetAt:(int)i to:(NSString *)name {
    EQPreset *p = profiles[i];
    p->customName = [name copy];
    [self rebuildPresets];
    [self syncControls];
    [self saveSettings];
}
- (void)editNameAt:(int)idx initial:(NSString *)value copyBands:(BOOL)copy error:(NSString *)error {
    if (measuring || pending || analysis || idx == 0 || idx >= (int)profiles.count)
        return;
    BOOL adding = idx < 0;
    NSAlert *a = [NSAlert new];
    a.messageText = adding ? tr(@"New preset") : tr(@"Rename preset");
    a.informativeText = error ?: tr(@"The name appears on the button and in the preset menu.");
    BOOL offer = adding && count > 0;
    NSView *boxView = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 320, offer ? 61 : 27)];
    NSTextField *field = [[NSTextField alloc] initWithFrame:NSMakeRect(0, offer ? 34 : 0, 320, 26)];
    field.stringValue = value;
    field.placeholderString = tr(@"Preset name");
    [field setAccessibilityLabel:field.placeholderString];
    [boxView addSubview:field];
    NSButton *duplicate = [NSButton checkboxWithTitle:tr(@"Copy current bands") target:nil action:nil];
    if (offer) {
        duplicate.state = copy ? NSControlStateValueOn : NSControlStateValueOff;
        duplicate.frame = NSMakeRect(0, 0, 320, 24);
        [boxView addSubview:duplicate];
    }
    a.accessoryView = boxView;
    [a addButtonWithTitle:adding ? tr(@"Create") : tr(@"Save")];
    [a addButtonWithTitle:tr(@"Cancel")];
    a.window.initialFirstResponder = field;
    [a beginSheetModalForWindow:self.window
              completionHandler:^(NSModalResponse result) {
                  if (result != NSAlertFirstButtonReturn)
                      return;
                  NSString *s = [field.stringValue
                      stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceAndNewlineCharacterSet];
                  BOOL clone = offer && duplicate.state == NSControlStateValueOn;
                  NSString *problem = nil;
                  if (!s.length || s.length > 48 ||
                      [s rangeOfCharacterFromSet:NSCharacterSet.controlCharacterSet].location != NSNotFound)
                      problem = tr(@"Enter a name between 1 and 48 characters.");
                  else if ([self nameExists:s except:idx])
                      problem = tr(@"This name is taken. Choose another.");
                  if (problem) {
                      [self editNameAt:idx initial:s copyBands:clone error:problem];
                      return;
                  }
                  if (adding)
                      [self createPreset:s copyBands:clone];
                  else
                      [self renamePresetAt:idx to:s];
              }];
    [field selectText:nil];
}
- (void)addPreset:(id)sender {
    [self editNameAt:-1 initial:[self availableName:tr(@"My preset")] copyBands:YES error:nil];
}
- (void)renamePreset:(NSMenuItem *)item {
    [self editNameAt:(int)item.tag initial:profiles[item.tag].title copyBands:NO error:nil];
}
- (void)removePresetAt:(int)i {
    if (i <= 0 || i >= profiles.count)
        return;
    [self storeCurrentPreset];
    int next = preset == i ? 0 : preset - (i < preset ? 1 : 0);
    [profiles removeObjectAtIndex:i];
    preset = -1;
    [self rebuildPresets];
    [self setProfile:next];
    [self syncControls];
    [self saveSettings];
}
- (void)deletePreset:(NSMenuItem *)item {
    if (measuring || pending || analysis)
        return;
    int idx = (int)item.tag;
    NSAlert *a = [NSAlert new];
    a.messageText = [NSString stringWithFormat:tr(@"Delete “%@”?"), profiles[idx].title];
    a.informativeText =
        tr(@"This removes the preset and its bands. Room correction and Club stay unchanged.");
    [a addButtonWithTitle:tr(@"Cancel")];
    NSButton *remove = [a addButtonWithTitle:tr(@"Delete")];
    remove.hasDestructiveAction = YES;
    [a beginSheetModalForWindow:self.window
              completionHandler:^(NSModalResponse result) {
                  if (result == NSAlertSecondButtonReturn)
                      [self removePresetAt:idx];
              }];
}
- (BOOL)hasFactory:(int)kind {
    for (EQPreset *p in profiles)
        if (p->kind == kind)
            return YES;
    return NO;
}
- (void)restoreFactory:(id)sender {
    for (int k = 1; k <= 4; k++)
        if (![self hasFactory:k]) {
            EQPreset *p = [EQPreset factory:k];
            if ([self nameExists:p.title except:-1])
                p->customName = [self availableName:p.title];
            [profiles addObject:p];
        }
    [self rebuildPresets];
    [self syncControls];
    [self saveSettings];
}
- (NSMenu *)actionsFor:(NSInteger)idx {
    NSMenu *m = [NSMenu new];
    [m addItem:[NSMenuItem sectionHeaderWithTitle:profiles[idx].title]];
    for (int op = 0; op < 2; op++) {
        NSMenuItem *item = [m addItemWithTitle:op ? tr(@"Delete…") : tr(@"Rename…")
                                        action:op ? @selector(deletePreset:) : @selector(renamePreset:)
                                 keyEquivalent:@""];
        item.target = self;
        item.tag = idx;
    }
    return m;
}
- (void)openPresets:(Switch *)button {
    if (measuring || pending || analysis)
        return;
    NSMenu *m = preset > 0 ? [self actionsFor:preset] : [NSMenu new];
    if (m.numberOfItems)
        [m addItem:NSMenuItem.separatorItem];
    for (int pass = 0; pass < 2; pass++) {
        BOOL header = NO;
        for (Switch *b in presets) {
            if (!b.tag || b.hidden != (pass == 0))
                continue;
            if (!header) {
                [m addItem:[NSMenuItem
                               sectionHeaderWithTitle:pass ? tr(@"On the toolbar") : tr(@"More presets")]];
                header = YES;
            }
            NSMenuItem *item = [m addItemWithTitle:b.title action:@selector(profile:) keyEquivalent:@""];
            item.target = self;
            item.tag = b.tag;
            item.state = b.active ? NSControlStateValueOn : NSControlStateValueOff;
        }
    }
    for (int k = 1; k <= 4; k++)
        if (![self hasFactory:k]) {
            [m addItem:NSMenuItem.separatorItem];
            [m addItemWithTitle:tr(@"Restore deleted factory presets")
                         action:@selector(restoreFactory:)
                  keyEquivalent:@""]
                .target = self;
            break;
        }
    [m popUpMenuPositioningItem:nil atLocation:NSMakePoint(0, NSHeight(button.bounds) + 2) inView:button];
}
