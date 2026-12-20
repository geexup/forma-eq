// Exercise AppKit menu actions without creating a real process tap or opening the mic.
- (void)testMenuBar {
    NSDictionary *saved = [ui presetSettings];
    auto oldClub = ui->club;
    NSMenu *menu = [NSMenu new];
    auto item = [&](SEL action, NSInteger tag = 0) -> NSMenuItem * {
        for (NSMenuItem *x in menu.itemArray) {
            if (x.action == action && x.tag == tag)
                return x;
            for (NSMenuItem *y in x.submenu.itemArray)
                if (y.action == action && y.tag == tag)
                    return y;
        }
        return nil;
    };
    [self menuNeedsUpdate:menu];
    assert([self playbackIcon] == PlaybackIcon::Off);
    assert([item(@selector(menuPower:)).title isEqual:tr(@"Turn Forma EQ on")]);
    assert(item(@selector(menuCorrection:)) && !item(@selector(menuCorrection:)).enabled);
    [self menuCorrection:nil];
    assert(!ui->baseOn);
    [ui roomReady];
    [ui showGraph:nil];
    [self menuNeedsUpdate:menu];
    assert(item(@selector(menuCorrection:)).enabled);
    [self menuPreset:item(@selector(menuPreset:), 1)];
    assert(ui->preset == 1 && ui->activeB && !connected && [self playbackIcon] == PlaybackIcon::Off);
    [self menuCorrection:nil];
    [self menuClub:nil];
    assert(ui->baseOn && ui->club.enabled != oldClub.enabled && ui->preset == 1);
    connected = ui->online = YES;
    [ui syncControls];
    [self menuNeedsUpdate:menu];
    assert([item(@selector(menuPower:)).title isEqual:tr(@"Turn Forma EQ off")]);
    assert(item(@selector(menuPreset:), 1).state == NSControlStateValueOn);
    assert(item(@selector(menuCorrection:)).state == NSControlStateValueOn);
    assert([self playbackIcon] == PlaybackIcon::Equalizer);
    [self menuMode:item(@selector(menuMode:), 0)];
    assert(!ui->activeB && ui->modeSelector.selectedSegment == 0 &&
           [self playbackIcon] == PlaybackIcon::Original);
    [ui selectMode:YES];
    [self menuNeedsUpdate:menu];
    assert(item(@selector(menuMode:), 1).state == NSControlStateValueOn);
    for (int i = 0; i < 9; ++i)
        [ui createPreset:[ui availableName:@"Mix"] copyBands:YES];
    [self menuNeedsUpdate:menu];
    assert(item(@selector(menuPreset:), ui->preset).menu == menu);
    assert(item(@selector(menuPreset:), 8).menu != menu);
    [self menuPreset:item(@selector(menuPreset:), 8)];
    assert(ui->preset == 8 && ui->presets[8].active);
    [ui renamePresetAt:8 to:@"Mix X"];
    [self menuNeedsUpdate:menu];
    assert([item(@selector(menuPreset:), 8).title isEqual:@"Mix X"]);
    [ui removePresetAt:8];
    [self menuNeedsUpdate:menu];
    assert(ui->preset == 0 && item(@selector(menuPreset:), 0).state == NSControlStateValueOn);
    ui->pending = YES;
    [self menuNeedsUpdate:menu];
    assert(!item(@selector(menuPower:)).enabled && !item(@selector(menuPreset:), 1).enabled);
    [self menuPower:nil];
    [self menuPreset:item(@selector(menuPreset:), 1)];
    assert(connected && ui->preset == 0);
    int prior = serial;
    [self stopHiddenInput];
    assert(!ui->pending && serial == prior + 1 && connected);
    ui->mic = std::make_shared<MicStream>();
    [self stopHiddenInput];
    assert(!ui->mic && connected);
    [self menuPower:nil];
    assert(!connected && !ui->online && [self playbackIcon] == PlaybackIcon::Off);
    ui->club = oldClub;
    ui->savedRoom = NO;
    assert([ui restoreSettings:saved legacy:NO]);
    // Render the actual three template images over a light background.
    NSBitmapImageRep *bmp = [[NSBitmapImageRep alloc] initWithBitmapDataPlanes:NULL
                                                                    pixelsWide:1320
                                                                    pixelsHigh:108
                                                                 bitsPerSample:8
                                                               samplesPerPixel:4
                                                                      hasAlpha:YES
                                                                      isPlanar:NO
                                                                colorSpaceName:NSDeviceRGBColorSpace
                                                                   bytesPerRow:0
                                                                  bitsPerPixel:0];
    [NSGraphicsContext saveGraphicsState];
    NSGraphicsContext.currentContext = [NSGraphicsContext graphicsContextWithBitmapImageRep:bmp];
    NSAffineTransform *transform = [NSAffineTransform transform];
    [transform scaleBy:2];
    [transform concat];
    [rgb(0xe9edf2) setFill];
    NSRectFill(NSMakeRect(0, 0, 660, 54));
    int n = 0;
    for (auto state : {PlaybackIcon::Off, PlaybackIcon::Original, PlaybackIcon::Equalizer}) {
        NSImage *icon = menuBarIcon(state);
        assert(icon.isTemplate);
        [icon drawInRect:NSMakeRect(20 + 220 * n, 18, 20, 18)];
        NSString *label =
            @[ tr(@"Forma EQ · Off"), tr(@"Forma EQ · On · Original"), tr(@"Forma EQ · On · Equalizer") ][n];
        label = [label stringByReplacingOccurrencesOfString:@"Forma EQ · " withString:@""];
        assert([label sizeWithAttributes:@{NSFontAttributeName:[NSFont systemFontOfSize:12 weight:NSFontWeightMedium]}].width < 166);
        tx(label, 50 + 220 * n, 27, 12, rgb(0x171b22), 0, NSFontWeightMedium);
        n++;
    }
    [NSGraphicsContext restoreGraphicsState];
    [[bmp representationUsingType:NSBitmapImageFileTypePNG properties:@{}] writeToFile:@"menu-bar.png"
                                                                            atomically:YES];
}
