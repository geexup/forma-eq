#pragma once
#import <Cocoa/Cocoa.h>

enum class PlaybackIcon { Off, Original, Equalizer };

// Reuse the six faders and detached control point from the Dock icon. The
// silhouette carries the state even in a monochrome or high-contrast menu bar.
static NSImage *menuBarIcon(PlaybackIcon state) {
    NSImage *image = [NSImage
         imageWithSize:NSMakeSize(20, 18)
               flipped:NO
        drawingHandler:^BOOL(NSRect rect) {
            const double heights[] = {4, 10, 16, 8, 11, 4};
            [NSColor.blackColor setFill];
            for (int j = 0; j < 6; j++) {
                double x = 2.5 + 3 * j;
                double h = state == PlaybackIcon::Original ? 8 : heights[j];
                double y = 9 - h * .5;
                if (j == 4 && state != PlaybackIcon::Original) {
                    [[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(x - 1.1, y + h - 2.2, 2.2, 2.2)] fill];
                    h -= 3.5;
                }
                [[NSBezierPath bezierPathWithRoundedRect:NSMakeRect(x - 1, y, 2, h) xRadius:1
                                                 yRadius:1] fill];
            }
            if (state == PlaybackIcon::Off) {
                NSBezierPath *slash = [NSBezierPath bezierPath];
                [slash moveToPoint:NSMakePoint(2.5, 16.5)];
                [slash lineToPoint:NSMakePoint(17.5, 1.5)];
                slash.lineCapStyle = NSLineCapStyleRound;
                [NSGraphicsContext saveGraphicsState];
                NSGraphicsContext.currentContext.compositingOperation = NSCompositingOperationClear;
                slash.lineWidth = 4;
                [slash stroke];
                [NSGraphicsContext restoreGraphicsState];
                [NSColor.blackColor setStroke];
                slash.lineWidth = 1.65;
                [slash stroke];
            }
            return YES;
        }];
    [image setTemplate:YES];
    return image;
}
