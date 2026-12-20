- (void)drawResponse {
    NSRect r = self.graph;
    double L = NSMinX(r), R = NSMaxX(r), T = NSMinY(r), B = NSMaxY(r), W = self.bounds.size.width;
    auto Y = [&](double v) { return T + (30. - v) * (B - T) / 45.; };
    BOOL drawB = count || club.enabled;
    NSString *label =
        club.enabled ? (club.attacks ? tr(@"With Club · max") : tr(@"With Club")) : tr(@"With preset");
    double x = 24;
    for (int k = 0; k < 3; k++) {
        if (k == 2 && !drawB)
            break;
        int color = k == 0 ? lav : k == 1 ? sky : amber;
        seg(x, 183, x + 16, 183, rgb(color), 2);
        dot(x + 8, 183, 2.7, rgb(color));
        tx(@[ tr(@"Measured"), tr(@"Correction preview"), label ][k], x + 22, 183, 12, rgb(ink), 0,
           NSFontWeightMedium);
        x += k == 0 ? 93 : 163;
    }
    if (!hovering)
        tx(tr(@"Target 0 dB   ·   Relative to midrange"), W - 22, 183, 12, rgb(sub), 1);
    for (double f : {20., 50., 100., 200., 500., 1000., 2000., 5000., 10000., 20000.}) {
        double xx = [self graphX:f];
        seg(xx, T, xx, B, rgb(edge));
        NSString *tick =
            f < 1000 ? @(int(f)).stringValue : [NSString stringWithFormat:tr(@"%dk"), int(f / 1000)];
        tx(tick, xx, B + 22, 12, rgb(sub), .5, NSFontWeightMedium);
    }
    for (int j = -15; j <= 30; j += 5) {
        double yy = Y(j);
        seg(L, yy, R, yy, rgb(j ? edge : teal, j ? 1 : .8), j ? .8 : 1.35);
        tx(j > 0 ? [NSString stringWithFormat:@"+%d", j] : @(j).stringValue, L - 14, yy, 11.5,
           rgb(j ? sub : teal), 1, NSFontWeightMedium);
    }
    tx(tr(@"dB"), L - 25, B + 22, 12, rgb(sub), 1);
    tx(tr(@"Hz"), R + 23, B + 22, 12, rgb(sub));
    int nearest = -1;
    double distance = 1.e6;
    [NSGraphicsContext saveGraphicsState];
    NSRectClip(r);
    for (int series = 0; series < 3; series++) {
        if (series == 2 && !drawB)
            continue;
        auto path = [NSBezierPath bezierPath];
        BOOL pen = NO;
        int color = series == 0 ? lav : series == 1 ? sky : amber;
        for (int j = 0; j < bandsN; j++) {
            if (!room.good[j]) {
                pen = NO;
                continue;
            }
            double f = fc(j), xx = [self graphX:f], val = room.db[j];
            if (series == 1)
                val += room.correction(f, depth, [self filterRate]);
            if (series == 2)
                val += [self sum:f] + club.gainAt(f, [self filterRate]);
            double yy = Y(val);
            if (pen)
                [path lineToPoint:NSMakePoint(xx, yy)];
            else
                [path moveToPoint:NSMakePoint(xx, yy)];
            pen = YES;
            dot(xx, yy, series == 0 ? 2.45 : 1.9, rgb(color));
            if (fabs(pointer.x - xx) < distance) {
                distance = fabs(pointer.x - xx);
                nearest = j;
            }
        }
        path.lineWidth = series == 0 ? 1.7 : 2.1;
        [rgb(color) setStroke];
        if (series == 1 && drawB) {
            CGFloat ds[] = {5., 4.};
            [path setLineDash:ds count:2 phase:0];
        }
        [path stroke];
    }
    [NSGraphicsContext restoreGraphicsState];
    if (hovering && nearest >= 0) {
        double f = fc(nearest), xx = [self graphX:f], v = room.db[nearest];
        seg(xx, T, xx, B, rgb(ink, .3));
        NSString *txt =
            [NSString stringWithFormat:tr(@"%@    Measured %@    Corrected %@"), hzstr(f), dbstr(v),
                                       dbstr(v + room.correction(f, depth, [self filterRate]))];
        if (drawB)
            txt = [txt stringByAppendingFormat:tr(@"    Result %@%@"),
                                               club.enabled && club.attacks ? tr(@"up to ") : @"",
                                               dbstr(v + [self sum:f] + club.gainAt(f, [self filterRate]))];
        tx(txt, W - 22, 183, 12, rgb(ink), 1, NSFontWeightMedium, YES);
    }
}
