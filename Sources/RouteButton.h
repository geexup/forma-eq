@interface RouteButton : NSButton
@property(nonatomic) BOOL input;
@property(nonatomic) BOOL automatic;
- (void)showName:(NSString *)name detail:(NSString *)detail;
@end
@implementation RouteButton
- (BOOL)isFlipped {
    return YES;
}
- (void)showName:(NSString *)name detail:(NSString *)detail {
    NSString *full = [NSString stringWithFormat:@"%@ · %@", detail, name];
    if ([self.toolTip isEqualToString:full])
        return;
    self.title = name;
    self.toolTip = full;
    [self setAccessibilityLabel:full];
    self.needsDisplay = YES;
}
- (void)drawRect:(NSRect)dirty {
    CGFloat w = self.bounds.size.width, y = NSMidY(self.bounds);
    box(self.bounds, 6, rgb(self.cell.isHighlighted ? 0x394550 : 0x222931));
    NSImage *symbol = [NSImage imageWithSystemSymbolName:self.input ? @"mic.fill" : @"speaker.wave.2.fill"
                                accessibilityDescription:nil];
    NSImageSymbolConfiguration *tint =
        [NSImageSymbolConfiguration configurationWithPaletteColors:@[ rgb(self.input ? rose : teal) ]];
    symbol = [symbol imageWithSymbolConfiguration:tint];
    double k = MIN(15. / symbol.size.width, 14. / symbol.size.height);
    NSSize size = NSMakeSize(symbol.size.width * k, symbol.size.height * k);
    [symbol drawInRect:NSMakeRect(14 - size.width / 2, y - size.height / 2, size.width, size.height)
              fromRect:NSZeroRect
             operation:NSCompositingOperationSourceOver
              fraction:1
        respectFlipped:YES
                 hints:nil];
    NSMutableParagraphStyle *style = [NSMutableParagraphStyle new];
    style.lineBreakMode = NSLineBreakByTruncatingTail;
    BOOL badge = self.automatic && w >= 190;
    if (badge) {
        box(NSMakeRect(w - 60, y - 8, 39, 16), 5, rgb(0x32404e));
        tx(tr(@"Auto"), w - 40.5, y, 10.5, rgb(0xc5d5e5), .5, NSFontWeightMedium);
    }
    [self.title drawInRect:NSMakeRect(27, y - 7.5, w - (badge ? 91 : 48), 16)
            withAttributes:@{
                NSFontAttributeName : [NSFont systemFontOfSize:12 weight:NSFontWeightMedium],
                NSForegroundColorAttributeName : rgb(ink),
                NSParagraphStyleAttributeName : style
            }];
    seg(w - 15, y - 1.6, w - 11, y + 2, rgb(sub), 1.25);
    seg(w - 11, y + 2, w - 7, y - 1.6, rgb(sub), 1.25);
}
@end
