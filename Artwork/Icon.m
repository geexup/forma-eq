// The same vector drawing is rendered directly at each Dock and Finder size.
#import <Cocoa/Cocoa.h>

static NSColor *color(unsigned hex) {
    return [NSColor colorWithSRGBRed:(hex >> 16) / 255.
                               green:((hex >> 8) & 255) / 255.
                                blue:(hex & 255) / 255.
                               alpha:1];
}
static NSBezierPath *tile(void) {
    NSBezierPath *p = [NSBezierPath bezierPath];
    [p moveToPoint:NSMakePoint(512, 100)];
    [p lineToPoint:NSMakePoint(630, 100)];
    [p curveToPoint:NSMakePoint(924, 394)
        controlPoint1:NSMakePoint(848, 100)
        controlPoint2:NSMakePoint(924, 176)];
    [p lineToPoint:NSMakePoint(924, 630)];
    [p curveToPoint:NSMakePoint(630, 924)
        controlPoint1:NSMakePoint(924, 848)
        controlPoint2:NSMakePoint(848, 924)];
    [p lineToPoint:NSMakePoint(394, 924)];
    [p curveToPoint:NSMakePoint(100, 630)
        controlPoint1:NSMakePoint(176, 924)
        controlPoint2:NSMakePoint(100, 848)];
    [p lineToPoint:NSMakePoint(100, 394)];
    [p curveToPoint:NSMakePoint(394, 100)
        controlPoint1:NSMakePoint(100, 176)
        controlPoint2:NSMakePoint(176, 100)];
    [p closePath];
    return p;
}
static void draw(int px) {
    NSBezierPath *surface = tile();
    [NSGraphicsContext saveGraphicsState];
    NSShadow *shadow = [NSShadow new];
    shadow.shadowColor = [NSColor colorWithWhite:0 alpha:.38];
    shadow.shadowOffset = NSMakeSize(0, -12. * px / 1024);
    shadow.shadowBlurRadius = 23. * px / 1024;
    [shadow set];
    [color(0x101524) setFill];
    [surface fill];
    [NSGraphicsContext restoreGraphicsState];
    [surface addClip];
    NSGradient *bg =
        [[NSGradient alloc] initWithColors:@[ color(0x111520), color(0x182439), color(0x304355) ]];
    [bg drawInBezierPath:surface angle:106];
    if (px >= 64) {
        surface.lineWidth = 7;
        [[NSColor colorWithWhite:1 alpha:.14] setStroke];
        [surface stroke];
    }
    // A six-fader contour with one amber control point.
    double h[] = {146, 335, 526, 266, 342, 132};
    NSBezierPath *mark = [NSBezierPath bezierPath];
    double width = px <= 32 ? 78. : 75.;
    for (int j = 0; j < 6; j++) {
        double x = 512 + (j - 2.5) * 105;
        double low = 512 - h[j] / 2, high = 512 + h[j] / 2;
        if (j == 4)
            high -= 110;
        [mark appendBezierPathWithRoundedRect:NSMakeRect(x - width / 2, low, width, high - low)
                                      xRadius:width / 2
                                      yRadius:width / 2];
    }
    NSGradient *bars = [[NSGradient alloc]
        initWithColors:@[ color(0xA6FFF1), color(0x30E0D0), color(0x699FFB), color(0xB69BFF) ]];
    [bars drawInBezierPath:mark angle:-30];
    NSBezierPath *point = [NSBezierPath bezierPathWithOvalInRect:NSMakeRect(623, 598, 93, 93)];
    [[[NSGradient alloc] initWithStartingColor:color(0xFF9D43)
                                   endingColor:color(0xFFE6A5)] drawInBezierPath:point angle:110];
}
int main(void) {
    @autoreleasepool {
        for (int size = 16; size <= 512; size *= 2) {
            if (size == 64)
                continue;
            for (int scale = 1; scale <= 2; scale++) {
                int px = size * scale;
                NSBitmapImageRep *bmp =
                    [[NSBitmapImageRep alloc] initWithBitmapDataPlanes:NULL
                                                            pixelsWide:px
                                                            pixelsHigh:px
                                                         bitsPerSample:8
                                                       samplesPerPixel:4
                                                              hasAlpha:YES
                                                              isPlanar:NO
                                                        colorSpaceName:NSDeviceRGBColorSpace
                                                           bytesPerRow:0
                                                          bitsPerPixel:0];
                [NSGraphicsContext saveGraphicsState];
                NSGraphicsContext.currentContext = [NSGraphicsContext graphicsContextWithBitmapImageRep:bmp];
                NSAffineTransform *t = [NSAffineTransform transform];
                [t scaleBy:px / 1024.];
                [t concat];
                draw(px);
                [NSGraphicsContext restoreGraphicsState];
                NSString *path = [NSString stringWithFormat:@"build/AppIcon.iconset/icon_%dx%d%@.png", size,
                                                            size, scale == 1 ? @"" : @"@2x"];
                if (![[bmp representationUsingType:NSBitmapImageFileTypePNG properties:@{}] writeToFile:path
                                                                                             atomically:YES])
                    return 1;
            }
        }
    }
}
