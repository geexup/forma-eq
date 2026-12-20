- (void)configureClub {
    clubBtn = makeButton(self, @"Клуб", self, @selector(toggleClub:), 6);
    clubBtn.toolTip = @"Отдельная полоса поверх любого пресета B. Режим A остаётся без обработки.";
    clubEdit = makeButton(self, @"Настройки Клуба", self, @selector(editClub:), 7);
    clubEdit.toolTip = @"Настроить частоту, усиление и ширину полосы «Клуб»";
    clubAttacks = makeButton(self, @"Только удары", self, @selector(toggleAttacks:), 6);
    clubAttacks.toolTip = @"Усиление включается при нарастании баса и спадает на длинной ноте. Выключи для "
                          @"постоянного усиления.";
    clubReset = makeButton(self, @"Сброс клуба", self, @selector(resetClub:), 1);
    clubReset.toolTip = @"Вернуть параметры «Клуба» по умолчанию. База и пресет сохранятся.";
    clubDone = makeButton(self, @"Готово", self, @selector(editClub:), 1);
    NSArray *names = @[ @"Частота Клуба", @"Усиление Клуба", @"Ширина полосы Клуба" ];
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
    clubParams[0].toolTip = @"Центр полосы от 50 до 85 Гц";
    clubParams[1].toolTip = @"Максимальная прибавка от 0 до 4 дБ. На пиках действует ограничение.";
}
- (void)layoutClub:(double)start {
    clubBtn.frame = NSMakeRect(start, 118, 92, 29);
    clubEdit.frame = NSMakeRect(start + 96, 118, 34, 29);
    clubAttacks.frame = NSMakeRect(22, self.bounds.size.height - 83, 158, 29);
    clubReset.frame = restoreBtn.frame;
    clubDone.frame = cutBtn.frame;
    for (int j = 0; j < 3; j++)
        clubParams[j].frame = params[j].frame;
}
- (void)refreshClub {
    BOOL busy = measuring || pending || analysis;
    clubBtn.active = club.enabled;
    clubEdit.active = clubPanel;
    clubAttacks.active = club.attacks;
    [clubBtn setAccessibilityLabel:club.enabled ? @"Клуб включён" : @"Клуб выключен"];
    [clubAttacks setAccessibilityLabel:club.attacks ? @"Только удары включено" : @"Только удары выключено"];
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
        stringWithFormat:@"Вправо — шире. Сейчас Q %.1f. Границы показаны на половине усиления в дБ.",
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
    tx([NSString stringWithFormat:@"Клуб  ·  %.0f–%.0f Гц", center - half, center + half], 23, H - 102, 13,
       rgb(lime), 0, NSFontWeightSemibold, YES);
    NSArray *titles = @[ @"Частота", @"Усиление", @"Ширина" ];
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
