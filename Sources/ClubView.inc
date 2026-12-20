- (void)configureClub {
    clubBtn = makeButton(self, tr(@"Club"), self, @selector(toggleClub:), ButtonStyle::Club);
    clubBtn.toolTip = tr(@"Emphasize kick drums and bass hits with any preset in Equalizer mode.");
    clubInfo = makeButton(self, tr(@"How Club works"), self, @selector(showClubInfo:), ButtonStyle::Info);
    clubInfo.toolTip = tr(@"Club adds punch to bass hits. Click for details.");
    clubEdit = makeButton(self, tr(@"Club settings"), self, @selector(editClub:), ButtonStyle::Sliders);
    clubEdit.toolTip = tr(@"Adjust the frequency, gain and bandwidth of Club");
    clubAttacks =
        makeButton(self, tr(@"Transients only"), self, @selector(toggleAttacks:), ButtonStyle::Club);
    clubAttacks.toolTip =
        tr(@"Boost bass attacks and ease off during sustained notes. Turn off for constant gain.");
    clubReset = makeButton(self, tr(@"Reset Club"), self, @selector(resetClub:), ButtonStyle::Action);
    clubReset.toolTip = tr(@"Restore Club defaults. Room correction and the preset stay unchanged.");
    clubDone = makeButton(self, tr(@"Done"), self, @selector(editClub:), ButtonStyle::Action);
    NSArray *names = @[ tr(@"Club frequency"), tr(@"Club gain"), tr(@"Club bandwidth") ];
    for (int j = 0; j < 3; j++) {
        NSSlider *s = [NSSlider sliderWithValue:(j == 0 ? 65 : 1)
                                       minValue:(j == 0 ? 50 : 0)
                                       maxValue:(j == 0   ? 85
                                                 : j == 1 ? 4
                                                          : 3)
                                         target:self
                                         action:@selector(tuneClub:)];
        s.continuous = YES;
        s.tag = j;
        s.controlSize = NSControlSizeSmall;
        s.trackFillColor = rgb(lime);
        [s setAccessibilityLabel:names[j]];
        clubParams[j] = s;
        [self addSubview:s];
    }
    clubParams[0].toolTip = tr(@"Center frequency from 50 to 85 Hz");
    clubParams[1].toolTip = tr(@"Maximum boost from 0 to 4 dB. Peak limiting is active.");
}
- (void)layoutClub:(double)start {
    clubBtn.frame = NSMakeRect(start, 118, 92, 29);
    clubInfo.frame = NSMakeRect(start + 94, 118, 30, 29);
    clubEdit.frame = NSMakeRect(start + 126, 118, 34, 29);
    clubAttacks.frame = NSMakeRect(22, self.bounds.size.height - 83, 158, 29);
    clubReset.frame = restoreBtn.frame;
    clubDone.frame = cutBtn.frame;
    for (int j = 0; j < 3; j++)
        clubParams[j].frame = params[j].frame;
}
- (void)refreshClub {
    BOOL busy = measuring || pending || analysis;
    clubBtn.active = clubInfo.active = club.enabled;
    clubEdit.active = clubPanel;
    clubAttacks.active = club.attacks;
    [clubBtn setAccessibilityLabel:club.enabled ? tr(@"Club on") : tr(@"Club off")];
    [clubAttacks setAccessibilityLabel:club.attacks ? tr(@"Transients only on") : tr(@"Transients only off")];
    for (auto b : {clubBtn, clubEdit, clubAttacks, clubReset, clubDone}) {
        b.enabled = !busy;
        b.alphaValue = busy ? .47 : 1;
    }
    for (auto b : {clubAttacks, clubReset, clubDone})
        b.hidden = !clubPanel;
    cutBtn.hidden = restoreBtn.hidden = clubPanel;
    for (int j = 0; j < limit; j++)
        slots[j].hidden = clubPanel || j > count;
    for (int j = 0; j < 3; j++) {
        params[j].hidden = clubPanel || count == 0;
        clubParams[j].hidden = !clubPanel;
        clubParams[j].enabled = !busy;
    }
    clubParams[0].doubleValue = club.hz;
    clubParams[1].doubleValue = club.db10 / 10.;
    clubParams[2].doubleValue = (60 - club.q10) / 10.;
    [self syncClub];
}
- (void)syncClub {
    dsp->club.set(club);
    clubParams[2].toolTip = [NSString
        stringWithFormat:tr(@"Move right to widen the band. Current Q %.1f. Edges show half the gain in dB."),
                         club.q10 / 10.];
    self.needsDisplay = YES;
}
- (void)toggleClub:(id)sender {
    if (measuring || analysis || pending)
        return;
    club.enabled = !club.enabled;
    [self refreshClub];
    [self saveClub];
}
- (void)toggleAttacks:(id)sender {
    club.attacks = !club.attacks;
    [self refreshClub];
    [self saveClub];
}
- (void)editClub:(id)sender {
    clubPanel = !clubPanel;
    dragging = NO;
    [self refreshClub];
}
- (void)tuneClub:(NSSlider *)s {
    if (s.tag == 0)
        club.hz = round(s.doubleValue);
    else if (s.tag == 1)
        club.db10 = round(s.doubleValue * 10.);
    else
        club.q10 = 60 - round(s.doubleValue * 10.);
    [self syncClub];
    [self saveClub];
}
- (void)resetClub:(id)sender {
    bool enabled = club.enabled;
    club = ClubSettings{};
    club.enabled = enabled;
    [self refreshClub];
    [self saveClub];
}
- (void)drawClubPanel {
    double W = self.bounds.size.width, H = self.bounds.size.height, w = (W - 415) / 3.;
    auto b = club.filter();
    double half = b.freq / (2 * b.q), center = hypot(b.freq, half);
    tx([NSString stringWithFormat:tr(@"Club  ·  %.0f–%.0f Hz"), center - half, center + half], 23, H - 102,
       13, rgb(lime), 0, NSFontWeightSemibold, YES);
    NSArray *titles = @[ tr(@"Frequency"), tr(@"Gain"), tr(@"Bandwidth") ];
    NSArray *v = @[ hzstr(b.freq), dbstr(b.gain), hzstr(2 * half) ];
    for (int j = 0; j < 3; j++) {
        double x = 230 + j * w;
        tx(titles[j], x, H - 102, 12, rgb(sub), 0, NSFontWeightMedium);
        tx(v[j], x + w - 23, H - 102, 13, rgb(ink), 1, NSFontWeightSemibold, YES);
    }
}
// Green outline is the maximum of the dynamic layer, not a measured response.
- (void)drawClubCurve {
    if (!club.enabled || !club.db10)
        return;
    auto r = self.graph;
    auto path = [NSBezierPath bezierPath];
    auto region = [NSBezierPath bezierPath];
    double minF = club.hz * .6, maxF = club.hz * 1.68;
    for (int i = 0; i <= 120; i++) {
        double f = minF * pow(maxF / minF, i / 120.);
        NSPoint p =
            NSMakePoint([self graphX:f], [self graphY:[self sum:f] + club.gainAt(f, [self filterRate])]);
        if (i == 0) {
            [path moveToPoint:p];
            [region moveToPoint:p];
        } else {
            [path lineToPoint:p];
            [region lineToPoint:p];
        }
    }
    for (int i = 120; i >= 0; i--) {
        double f = minF * pow(maxF / minF, i / 120.);
        [region lineToPoint:NSMakePoint([self graphX:f], [self graphY:[self sum:f]])];
    }
    [region closePath];
    [rgb(lime, activeB ? .20 : .08) setFill];
    [region fill];
    if (!activeB) {
        CGFloat ds[] = {3, 4};
        [path setLineDash:ds count:2 phase:0];
    }
    [rgb(lime, activeB ? 1. : .66) setStroke];
    path.lineWidth = 2.;
    [path stroke];
    if (online && activeB && clubMeter > .015) {
        double x = [self graphX:club.hz], y = [self graphY:[self sum:club.hz] + clubMeter];
        if (NSPointInRect(NSMakePoint(x, y), r)) {
            dot(x, y, 5, rgb(plotbg));
            dot(x, y, 3.8, rgb(lime));
        }
    }
}
- (void)showClubInfo:(id)sender {
    if (clubHelp.shown) {
        [clubHelp performClose:nil];
        return;
    }
    if (!clubHelp) {
        NSViewController *vc = [NSViewController new];
        NSView *body = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 350, 240)];
        vc.view = body;
        NSArray<NSString *> *lines = @[
            tr(@"How Club works"),
            tr(@"Club boosts a narrow bass band to give kick drums more impact. It works with any preset in "
               @"Equalizer mode."),
            tr(@"Transients only lets the boost fade on sustained notes to reduce boom. Turn it off for a "
               @"constant boost."),
            tr(@"Use the sliders icon to set the frequency (50–85 Hz), gain (up to 4 dB) and bandwidth.")
        ];
        double top = 16;
        for (int i = 0; i < lines.count; i++) {
            NSTextField *f = [NSTextField wrappingLabelWithString:lines[i]];
            f.font = [NSFont systemFontOfSize:i ? 13 : 15
                                       weight:i ? NSFontWeightRegular : NSFontWeightSemibold];
            f.textColor = rgb(i ? ink : lime);
            double h = ceil([f.cell cellSizeForBounds:NSMakeRect(0, 0, 314, 1000)].height) + 2;
            f.frame = NSMakeRect(18, -top - h, 314, h);
            [body addSubview:f];
            top += h + 10;
        }
        body.frame = NSMakeRect(0, 0, 350, top + 6);
        for (NSView *v in body.subviews)
            v.frame = NSOffsetRect(v.frame, 0, NSHeight(body.frame));
        clubHelp = [NSPopover new];
        clubHelp.appearance = [NSAppearance appearanceNamed:NSAppearanceNameDarkAqua];
        clubHelp.contentViewController = vc;
        clubHelp.behavior = NSPopoverBehaviorTransient;
    }
    [clubHelp showRelativeToRect:clubInfo.bounds ofView:clubInfo preferredEdge:NSRectEdgeMaxY];
}
