#import <Cocoa/Cocoa.h>
#import <AVFoundation/AVFoundation.h>
#import <CoreAudio/CoreAudio.h>
#import <CoreAudio/AudioHardwareTapping.h>
#import <CoreAudio/CATapDescription.h>
#include <unistd.h>
#include "self.hpp"
#include "StudioView.h"
#include "Devices.h"
#include "MenuBarIcon.h"
#ifdef TESTRENDER
#include "Fixture.hpp"
#include "PresetTests.hpp"
#endif
@interface Forma : NSObject <NSApplicationDelegate, NSWindowDelegate, NSMenuDelegate> {
    NSStatusItem *statusItem;
    PlaybackIcon lastIcon;
    NSWindow *win;
    Studio *ui;
    AVAudioEngine *testOutput;
    AVAudioPlayerNode *player;
    BOOL keepMic;
    AudioQueueRef inputQueue;
    NSString *inputUID, *activeUID, *sweepUID, *pendingInput;
    UInt32 activeInput, sweepDevice;
    NSTimer *routeTimer;
    int serial, level;
    double sweepStart, micCheck;
    unsigned micLast, readCursor;
    std::shared_ptr<Samples> recording, sweepTone;
    Dsp dsp;
    AudioObjectID device, tap, group;
    AudioDeviceIOProcID io;
    NSTimer *timer;
    BOOL connected, verified;
    double begin, stale, check;
    int prev;
}
@end
@implementation Forma
#include "Capture.inc"
#include "Routes.inc"
#include "MenuBar.inc"
- (void)applicationDidFinishLaunching:(NSNotification *)n {
#ifdef TESTRENDER
    [NSApp setActivationPolicy:NSApplicationActivationPolicyProhibited];
#endif
    NSMenu *main = [NSMenu new];
    NSMenuItem *app = [NSMenuItem new];
    [main addItem:app];
    app.submenu = [NSMenu new];
    [app.submenu addItemWithTitle:tr(@"Show Forma EQ") action:@selector(showMainWindow:) keyEquivalent:@"1"]
        .target = self;
    [app.submenu addItemWithTitle:tr(@"Settings…") action:@selector(showPreferences:) keyEquivalent:@","]
        .target = self;
    [app.submenu addItem:NSMenuItem.separatorItem];
    [app.submenu addItemWithTitle:tr(@"Quit Forma EQ") action:@selector(terminate:) keyEquivalent:@"q"];
    NSMenuItem *edit = [NSMenuItem new];
    [main addItem:edit];
    edit.submenu = [[NSMenu alloc] initWithTitle:tr(@"Edit")];
    [edit.submenu addItemWithTitle:tr(@"Cut") action:@selector(cut:) keyEquivalent:@"x"];
    [edit.submenu addItemWithTitle:tr(@"Copy") action:@selector(copy:) keyEquivalent:@"c"];
    [edit.submenu addItemWithTitle:tr(@"Paste") action:@selector(paste:) keyEquivalent:@"v"];
    [edit.submenu addItemWithTitle:tr(@"Select All") action:@selector(selectAll:) keyEquivalent:@"a"];
    NSApp.mainMenu = main;
    NSRect visible = NSScreen.mainScreen.visibleFrame;
    NSRect frame = NSMakeRect(0, 0, std::min(1040., visible.size.width - 25.),
                              std::min(715., visible.size.height - 25.));
    win = [[NSWindow alloc] initWithContentRect:frame
                                      styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskClosable |
                                                NSWindowStyleMaskMiniaturizable | NSWindowStyleMaskResizable |
                                                NSWindowStyleMaskFullSizeContentView
                                        backing:NSBackingStoreBuffered
                                          defer:NO];
    win.title = @"Forma EQ";
    win.titlebarAppearsTransparent = YES;
    win.titleVisibility = NSWindowTitleHidden;
    win.appearance = [NSAppearance appearanceNamed:NSAppearanceNameDarkAqua];
    win.backgroundColor = rgb(base);
    win.minSize = NSMakeSize(900, 600);
    win.releasedWhenClosed = NO;
    win.delegate = self;
    dsp.prepare(44100);
    ui = [[Studio alloc] initWithFrame:frame];
    win.contentView = ui;
    [ui configure:&dsp owner:self];
    [win center];
#ifndef TESTRENDER
    [self loadRoom];
    [ui resumeSettings];
    [ui applyDensity:(int)[NSUserDefaults.standardUserDefaults integerForKey:@"correctionBands"]];
    [ui syncControls];
    inputUID = [NSUserDefaults.standardUserDefaults stringForKey:@"inputUID"];
    [self refreshRoutes];
    [self configureMenuBar];
    routeTimer = [NSTimer scheduledTimerWithTimeInterval:.75
                                                 repeats:YES
                                                   block:^(NSTimer *timer) {
                                                       [self refreshRoutes];
                                                   }];
#endif
#ifdef TESTRENDER
    [self renderTest];
    return;
#endif
    [self message:speaker() ? tr(@"Click ⏻ to connect to system audio. The microphone turns on separately.")
                            : tr(@"Select a stereo macOS output at 44.1–96 kHz.")];
    [win makeKeyAndOrderFront:nil];
    [NSApp activateIgnoringOtherApps:YES];
}
- (void)message:(NSString *)s {
    ui->message = s;
    ui.needsDisplay = YES;
}
- (void)releaseAudio {
    ++serial;
    ui->analysis = ui->pending = NO;
    if (ui->measuring)
        [self finishSweep:NO reason:tr(@"Stopped.")];
    [self stopMicrophone];
    [timer invalidate];
    timer = nil;
    if (io && group) {
        AudioDeviceStop(group, io);
        AudioDeviceDestroyIOProcID(group, io);
    }
    io = nullptr;
    if (group)
        AudioHardwareDestroyAggregateDevice(group);
    group = 0;
    if (tap)
        AudioHardwareDestroyProcessTap(tap);
    tap = 0;
    connected = NO;
    verified = NO;
    device = 0;
    ui->online = NO;
    [self updateMenuBarIcon];
    ui->spectrum.reset();
    dsp.ring.clear();
    [ui syncControls];
}
- (void)toggle:(id)sender {
    if (connected)
        [self stop:nil];
    else
        [self connect:nil];
}
- (void)fail:(NSString *)s {
    [self releaseAudio];
    [self message:s];
}
- (void)stop:(id)sender {
    [self fail:tr(@"Disconnected. Audio now plays directly.")];
}
- (void)error:(NSString *)step code:(OSStatus)e {
    [self
        fail:[NSString stringWithFormat:tr(@"Could not connect (%@, code %d). Processing is off."), step, e]];
}
- (void)connect:(id)sender {
    if (connected || group || tap)
        return;
    device = speaker();
    if (!device) {
        [self fail:tr(@"Select a stereo macOS output at 44.1–96 kHz.")];
        return;
    }
    UInt32 selfID = ownAudioObject();
    NSString *uid = strProp(device, kAudioDevicePropertyDeviceUID);
    auto fmt = readProp<AudioStreamBasicDescription>(device, kAudioDevicePropertyStreamFormat,
                                                     kAudioObjectPropertyScopeOutput);
    if (!uid || !selfID || !stereo(fmt)) {
        [self fail:tr(@"Processing requires a stereo output at 44.1–96 kHz.")];
        return;
    }
    ui->connectBtn.enabled = NO;
    [self message:tr(@"Waiting for macOS permission to process system audio…")];
    CATapDescription *td = [[CATapDescription alloc] initExcludingProcesses:@[ @(selfID) ]
                                                               andDeviceUID:uid
                                                                 withStream:0];
    td.name = @"Forma EQ";
    td.privateTap = YES;
    td.muteBehavior = CATapMutedWhenTapped;
    OSStatus e = AudioHardwareCreateProcessTap(td, &tap);
    if (e || !tap) {
        [self error:tr(@"system audio capture") code:e];
        return;
    }
    NSString *key = strProp(tap, kAudioTapPropertyUID);
    auto tfmt = readProp<AudioStreamBasicDescription>(tap, kAudioTapPropertyFormat);
    if (!key || !stereo(tfmt) || tfmt.mSampleRate != fmt.mSampleRate) {
        [self fail:tr(@"Unsupported system audio format. Processing is off.")];
        return;
    }
    NSDictionary *properties = @{
        @kAudioAggregateDeviceUIDKey : NSUUID.UUID.UUIDString,
        @kAudioAggregateDeviceNameKey : @"Forma EQ",
        @kAudioAggregateDeviceIsPrivateKey : @YES,
        @kAudioAggregateDeviceIsStackedKey : @NO,
        @kAudioAggregateDeviceMainSubDeviceKey : uid,
        @kAudioAggregateDeviceSubDeviceListKey : @[ @{@kAudioSubDeviceUIDKey : uid} ],
        @kAudioAggregateDeviceTapAutoStartKey : @YES,
        @kAudioAggregateDeviceTapListKey :
            @[ @{@kAudioSubTapUIDKey : key, @kAudioSubTapDriftCompensationKey : @YES} ]
    };
    e = AudioHardwareCreateAggregateDevice((__bridge CFDictionaryRef)properties, &group);
    if (e || !group) {
        [self error:tr(@"device") code:e];
        return;
    }
    if (speaker() != device) {
        [self fail:tr(@"Output changed. Click ⏻ to reconnect.")];
        return;
    }
    ui->outputRate = fmt.mSampleRate;
    dsp.prepare(fmt.mSampleRate);
    ui->spectrum.reset();
    [ui syncDsp];
    dsp.selected = ui->activeB ? 1 : 0;
    prev = 0;
    e = AudioDeviceCreateIOProcID(group, callback, &dsp, &io);
    if (e || !io) {
        [self error:tr(@"stream") code:e];
        return;
    }
    e = AudioDeviceStart(group, io);
    if (e) {
        [self error:tr(@"startup") code:e];
        return;
    }

    connected = YES;
    verified = NO;
    ui->online = YES;
    [self updateMenuBarIcon];
    begin = stale = NSProcessInfo.processInfo.systemUptime;
    [self message:tr(@"Waiting for music. Allow system audio access if macOS asks.")];
    [self startClock];
    [ui syncControls];
}
- (void)showPreferences:(id)sender {
    [NSApp unhide:nil];
    [NSApp activateIgnoringOtherApps:YES];
    [ui showPreferences:sender];
}
- (void)choose:(id)sender {
    if (sender)
        [ui selectMode:ui->modeSelector.selectedSegment == 1];
    [self message:connected ? tr(@"Mode") : tr(@"Click ⏻ for the live spectrum and playback controls.")];
}
- (void)tick:(NSTimer *)t {
    double now = NSProcessInfo.processInfo.systemUptime;
    [self inputTick:now];
    if (win.isVisible && !win.isMiniaturized)
        [ui update];
    if (!connected || now - check < .14)
        return;
    check = now;
    if (speaker() != device || outputFormat(device).mSampleRate != dsp.ring.sampleRate) {
        [self fail:tr(@"Output changed. Click ⏻ to reconnect.")];
        [self refreshRoutes];
        return;
    }
    if (dsp.error.load()) {
        [self error:tr(@"channel format") code:dsp.error.load()];
        return;
    }
    int blocks = dsp.running.load();
    if (blocks != prev) {
        prev = blocks;
        stale = now;
    }
    if (now - stale > (verified ? 4. : 14.)) {
        [self fail:tr(@"Audio stopped. Check system audio permissions and reconnect.")];
        return;
    }
    if (!verified && dsp.heard.load() > 3) {
        verified = YES;
        if (!ui->measuring)
            [self choose:nil];
    }
    if (!verified && !ui->measuring && !ui->analysis && !ui->mic && now - begin > 60) {
        [self fail:tr(@"No signal. Play music, check system audio access and reconnect.")];
        return;
    }
}
#ifdef TESTRENDER
#include "MenuBarTests.inc"
- (void)renderTest {
    // No audio device is opened or preferences saved by the test renderer.
    fixture(ui->room);
    [self testMenuBar];
    assert(!ui->correctionBtn.enabled && !ui->showBtn.enabled && ui->strength.hidden);
    [ui toggleCorrection:nil];
    assert(!ui->baseOn);
    [ui roomReady];
    assert(!ui->baseOn && ui->correctionBtn.enabled && !ui->strength.enabled);
    [ui showGraph:nil];
    testPresets(ui);
    [ui buildPreferences];
    for (int i = 0; i < 3; i++) {
        ui->densitySelector.selectedSegment = i;
        [ui chooseDensity:ui->densitySelector];
        assert(ui->density == 6 * (i + 1));
    }
    [ui applyDensity:defaultRoomBands];
    for (int i = 0; i < 2; ++i) {
        ui->modeSelector.selectedSegment = i;
        [self choose:ui->modeSelector];
        assert(ui->activeB == i && dsp.selected == i);
    }
    ui->outputs.automatic = YES;
    [ui->outputs showName:tr(@"Studio monitors") detail:tr(@"macOS system output")];
    [ui->inputs showName:tr(@"USB microphone") detail:tr(@"Forma EQ input")];
    for (int p = 0; p < ui->profiles.count; p++) {
        [ui setProfile:p];
        [ui selectMode:NO];
        ui->club.enabled = false;
        [ui refreshClub];
        int n = ui->count;
        auto depth = ui->depth;
        BOOL base = ui->baseOn;
        double reserve = ui->reserve;
        FilterInfo old[limit];
        memcpy(old, ui->config, sizeof old);
        [ui toggleClub:nil];
        [ui editClub:nil];
        [ui toggleAttacks:nil];
        ui->clubParams[0].doubleValue = 78;
        [ui tuneClub:ui->clubParams[0]];
        assert(ui->club.hz == 78 && !ui->activeB && ui->club.enabled && ui->clubPanel);
        [ui resetClub:nil];
        [ui editClub:nil];
        assert(ui->club.hz == 65 && ui->club.attacks && ui->club.enabled && !ui->clubPanel);
        [ui toggleClub:nil];
        assert(!ui->club.enabled && !ui->activeB && ui->preset == p && ui->depth == depth &&
               ui->baseOn == base);
        assert(ui->count == n && ui->reserve == reserve && !memcmp(old, ui->config, sizeof old));
    }
    [ui setProfile:1];
    ui->baseOn = YES;
    ui->depth = .6;
    [ui syncDsp];
    [ui toggleClub:nil];
    [ui editClub:nil];
    [ui selectMode:YES];
    ui->online = YES;
    ui->mic = std::make_shared<MicStream>();
    [ui syncControls];
    ui->message = tr(@"Mode");
    float x[2048], out[2048];
    // Render a repeatable, broad musical spectrum from a synthetic chord and filtered noise.
    double pink = 0, brown = 0;
    ui->spectrum.normalized = false;
    for (int block = 0; block < 64; block++) {
        for (int n = 0; n < 1024; n++) {
            double t = (block * 1024 + n) / 44100.;
            double noise = drand48() - .5;
            pink = .84 * pink + .16 * noise;
            brown = .988 * brown + .012 * noise;
            double y = .02 * noise + .28 * pink + 1.6 * brown;
            for (double root : {55., 82.4, 110., 138.6, 164.8, 246.94, 329.63})
                for (int j = 1; j <= 32; j++)
                    y += .082 * cos(2 * M_PI * t * (root * j + j * j * .08) + j * j) / pow(j, 1.31);
            x[2 * n] = x[2 * n + 1] = y;
        }
        dsp.block(x, out, 1024);
        for (int j = 0; j < 1024; j++)
            x[j] = out[2 * j] * (.42 + .14 * sin(j * .1)) + .025 * sin(j * .35);
        ui->mic->append(x, 1024);
        [ui update];
    }
    ui->spectrum.offset = 0;
    ui->spectrum.hasOffset = false;
    for (int i = 0; i < 8; i++) {
        if (i == 7) {
            ui->savedRoom = NO;
            ui->baseOn = NO;
            [ui syncDsp];
            [ui syncControls];
        }
        if (i == 6) {
            [win setContentSize:NSMakeSize(900, 600)];
            for (NSString *name in @[ tr(@"Evening"), tr(@"Vocals"), tr(@"Headphones"), tr(@"Studio") ])
                [ui createPreset:name copyBands:YES];
        }
        if (i == 5) {
            [win setContentSize:NSMakeSize(1040, 715)];
            ui->online = YES;
            ui->baseOn = YES;
            ui->depth = .60;
            [ui setProfile:1];
            [ui selectMode:YES];
            [ui syncControls];
            ui->message = tr(@"Mode");
        }
        if (i == 1) {
            [ui showGraph:nil];
        }
        if (i == 2) {
            [win setContentSize:NSMakeSize(900, 600)];
            [ui editClub:nil];
            [ui profile:ui->presets[0]];
            assert(ui->club.enabled && ui->count == 0);
            ui->hovering = YES;
            ui->pointer = NSMakePoint(342, 288);
        }
        if (i == 3) {
            [ui profile:ui->presets[1]];
            [ui showGraph:nil];
        }
        if (i == 4) {
            [ui toggleClub:nil];
            ui->mic.reset();
            ui->hovering = NO;
            ui->online = NO;
            [ui toggleCorrection:nil];
            [ui profile:ui->presets[4]];
            ui->message = tr(@"Click ⏻ to connect to system audio. The microphone turns on separately.");
        }
        [ui layoutSubtreeIfNeeded];
        assert(NSMaxX(ui->morePresets.frame) <= NSMinX(ui->clubBtn.frame) - 12);
        assert(!ui->presets[ui->preset].hidden);
        assert(ui->connectBtn.active == ui->online && ui->micBtn.active == (ui->mic != nullptr));
        for (int j = 0; j < 3; j++)
            assert(NSEqualRects(ui->clubParams[j].frame, ui->params[j].frame));
        assert([ui->measureBtn.title sizeWithAttributes:@{
                   NSFontAttributeName : [NSFont systemFontOfSize:13 weight:NSFontWeightSemibold]
               }]
                       .width +
                   16 <=
               NSWidth(ui->measureBtn.frame));
        // Wait for AppKit's slider positions to settle after a size or value change.
        [NSRunLoop.currentRunLoop runUntilDate:[NSDate dateWithTimeIntervalSinceNow:.32]];
        if (i == 0) {
            NSView *body = ui->settingsWindow.contentView;
            [body layoutSubtreeIfNeeded];
            NSBitmapImageRep *settings = [body bitmapImageRepForCachingDisplayInRect:body.bounds];
            [body cacheDisplayInRect:body.bounds toBitmapImageRep:settings];
            [[settings representationUsingType:NSBitmapImageFileTypePNG
                                    properties:@{}] writeToFile:@"settings.png" atomically:YES];
        }
        NSBitmapImageRep *bmp = [ui bitmapImageRepForCachingDisplayInRect:ui.bounds];
        [ui cacheDisplayInRect:ui.bounds toBitmapImageRep:bmp];
        [[bmp representationUsingType:NSBitmapImageFileTypePNG
                           properties:@{}] writeToFile:[NSString stringWithFormat:@"preview%d.png", i]
                                            atomically:YES];
    }
    [NSApp terminate:nil];
}
#endif
// Keep playback running in the menu bar, but never start or leave the
// microphone running after the user dismisses the main window.
- (void)stopHiddenInput {
    if (ui->pending) {
        ++serial;
        ui->pending = NO;
        [ui syncControls];
        [self message:tr(@"Microphone off.")];
    }
    if (ui->measuring)
        [self finishSweep:NO reason:tr(@"Measurement stopped. The previous response has been kept.")];
    if (ui->mic) {
        [self stopMicrophone];
        [self message:tr(@"Microphone off.")];
    }
}
- (void)windowDidMiniaturize:(NSNotification *)n {
    [self stopHiddenInput];
}
- (void)applicationDidHide:(NSNotification *)n {
    [self stopHiddenInput];
}
- (BOOL)windowShouldClose:(NSWindow *)sender {
    if (sender != win || !statusItem)
        return YES;
    [self stopHiddenInput];
    [ui saveSettings];
    [win orderOut:nil];
    return NO;
}
- (void)windowWillClose:(NSNotification *)n {
    if (!statusItem)
        [NSApp terminate:nil];
}
- (void)applicationWillTerminate:(NSNotification *)n {
    [self releaseAudio];
#ifndef TESTRENDER
    [ui saveSettings];
    [routeTimer invalidate];
    ui->playbackChanged = nil;
    if (statusItem)
        [NSStatusBar.systemStatusBar removeStatusItem:statusItem];
#endif
}
@end
int main() {
    @autoreleasepool {
        [NSApplication sharedApplication];
        [NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];
        Forma *c = [Forma new];
        NSApp.delegate = c;
        [NSApp run];
    }
    return 0;
}
