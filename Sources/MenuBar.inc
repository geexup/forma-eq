// The menu is a view of the same state and invokes the same actions as the main window.
- (PlaybackIcon)playbackIcon {
    if (!connected)
        return PlaybackIcon::Off;
    return ui->activeB ? PlaybackIcon::Equalizer : PlaybackIcon::Original;
}
- (NSString *)playbackSummary {
    switch ([self playbackIcon]) {
    case PlaybackIcon::Off:
        return tr(@"Forma EQ · Off");
    case PlaybackIcon::Original:
        return tr(@"Forma EQ · On · Original");
    case PlaybackIcon::Equalizer:
        return tr(@"Forma EQ · On · Equalizer");
    }
}
- (void)updateMenuBarIcon {
    if (!statusItem)
        return;
    auto state = [self playbackIcon];
    NSStatusBarButton *button = statusItem.button;
    if (button.image && lastIcon == state)
        return;
    lastIcon = state;
    button.image = menuBarIcon(state);
    button.toolTip = [self playbackSummary];
    [button setAccessibilityLabel:button.toolTip];
}
- (void)configureMenuBar {
    statusItem = [NSStatusBar.systemStatusBar statusItemWithLength:NSVariableStatusItemLength];
    statusItem.autosaveName = @"Forma EQ";
    NSMenu *menu = [[NSMenu alloc] initWithTitle:@"Forma EQ"];
    menu.autoenablesItems = NO;
    menu.delegate = self;
    statusItem.menu = menu;
    __weak Forma *weakSelf = self;
    ui->playbackChanged = ^{
        [weakSelf updateMenuBarIcon];
    };
    [self updateMenuBarIcon];
}
- (BOOL)quickControlsAvailable {
    return !win.attachedSheet && !ui->pending && !ui->measuring && !ui->analysis;
}
- (void)menuNeedsUpdate:(NSMenu *)menu {
    [menu removeAllItems];
    menu.autoenablesItems = NO;
    BOOL ready = [self quickControlsAvailable];
    auto add = [&](NSString *label, SEL action, BOOL enabled, BOOL checked = NO) {
        NSMenuItem *item = [menu addItemWithTitle:label action:action keyEquivalent:@""];
        item.target = self;
        item.enabled = enabled;
        item.state = checked ? NSControlStateValueOn : NSControlStateValueOff;
        return item;
    };
    [menu addItem:[NSMenuItem sectionHeaderWithTitle:[self playbackSummary]]];
    NSMenuItem *power =
        add(connected ? tr(@"Turn Forma EQ off") : tr(@"Turn Forma EQ on"), @selector(menuPower:), ready);
    power.image = [NSImage imageWithSystemSymbolName:@"power" accessibilityDescription:nil];
    [menu addItem:NSMenuItem.separatorItem];
    add(tr(@"Original"), @selector(menuMode:), ready, !ui->activeB).tag = 0;
    add(tr(@"Equalizer"), @selector(menuMode:), ready, ui->activeB).tag = 1;
    [menu addItem:NSMenuItem.separatorItem];
    NSString *correction = ui->savedRoom
                               ? [NSString stringWithFormat:tr(@"Room correction %.0f%%"), 100 * ui->depth]
                               : tr(@"Room correction");
    NSMenuItem *roomItem = add(correction, @selector(menuCorrection:), ready && ui->savedRoom, ui->baseOn);
    roomItem.toolTip = ui->correctionBtn.toolTip;
    add(tr(@"Club"), @selector(menuClub:), ready, ui->club.enabled).toolTip = ui->clubBtn.toolTip;
    [menu addItem:NSMenuItem.separatorItem];
    [menu addItem:[NSMenuItem sectionHeaderWithTitle:tr(@"Presets")]];
    // One click for normal libraries. Keep the selection and neutral preset
    // visible even when the remaining entries need a submenu.
    NSMenu *more = nil;
    for (NSUInteger i = 0; i < ui->profiles.count; ++i) {
        NSMenu *parent = menu;
        if (ui->profiles.count > 8 && i >= 6 && i != ui->preset) {
            if (!more) {
                more = [[NSMenu alloc] initWithTitle:tr(@"More presets")];
                more.autoenablesItems = NO;
            }
            parent = more;
        }
        NSMenuItem *entry = [parent addItemWithTitle:ui->profiles[i].title
                                              action:@selector(menuPreset:)
                                       keyEquivalent:@""];
        entry.target = self;
        entry.enabled = ready;
        entry.tag = i;
        entry.state = ui->preset == i ? NSControlStateValueOn : NSControlStateValueOff;
    }
    if (more)
        add(more.title, nil, ready).submenu = more;
    [menu addItem:NSMenuItem.separatorItem];
    add(tr(@"Show Forma EQ"), @selector(showMainWindow:), YES);
    add(tr(@"Settings…"), @selector(showPreferences:), !win.attachedSheet).keyEquivalent = @",";
    [menu addItem:NSMenuItem.separatorItem];
    NSMenuItem *quit = add(tr(@"Quit Forma EQ"), @selector(terminate:), YES);
    quit.target = NSApp;
    quit.keyEquivalent = @"q";
}
- (void)menuPower:(id)sender {
    if (![self quickControlsAvailable])
        return;
    BOOL starting = !connected;
    [self toggle:sender];
    if (starting && !connected)
        [self showMainWindow:nil];
}
- (void)menuMode:(NSMenuItem *)sender {
    if (![self quickControlsAvailable])
        return;
    [ui selectMode:sender.tag == 1];
    [self choose:nil];
    [ui saveSettings];
}
- (void)menuCorrection:(id)sender {
    if ([self quickControlsAvailable])
        [ui toggleCorrection:sender];
}
- (void)menuClub:(id)sender {
    if ([self quickControlsAvailable])
        [ui toggleClub:sender];
}
- (void)menuPreset:(NSMenuItem *)sender {
    if (![self quickControlsAvailable] || sender.tag < 0 || sender.tag >= ui->profiles.count)
        return;
    [ui profile:sender];
    [ui saveSettings];
}
- (void)showMainWindow:(id)sender {
    [NSApp unhide:nil];
    [NSApp activateIgnoringOtherApps:YES];
    if (win.miniaturized)
        [win deminiaturize:nil];
    [win makeKeyAndOrderFront:nil];
}
- (BOOL)applicationShouldHandleReopen:(NSApplication *)app hasVisibleWindows:(BOOL)visible {
    [self showMainWindow:nil];
    return NO;
}
