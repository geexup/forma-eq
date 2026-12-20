#import <Cocoa/Cocoa.h>
#import <AVFoundation/AVFoundation.h>
#import <CoreAudio/CoreAudio.h>
#import <CoreAudio/AudioHardwareTapping.h>
#import <CoreAudio/CATapDescription.h>
#include <unistd.h>
#include "self.hpp"
#include "StudioView.h"
#include "Devices.h"
#ifdef TESTRENDER
#include "Fixture.hpp"
#endif
@interface Forma : NSObject <NSApplicationDelegate, NSWindowDelegate> {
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
- (void)applicationDidFinishLaunching:(NSNotification *)n {
#ifdef TESTRENDER
    [NSApp setActivationPolicy:NSApplicationActivationPolicyProhibited];
#endif
    NSMenu *main = [NSMenu new];
    NSMenuItem *app = [NSMenuItem new];
    [main addItem:app];
    app.submenu = [NSMenu new];
    [app.submenu addItemWithTitle:@"Закрыть Forma EQ" action:@selector(terminate:) keyEquivalent:@"q"];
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
    [ui syncControls];
    inputUID = [NSUserDefaults.standardUserDefaults stringForKey:@"inputUID"];
    [self refreshRoutes];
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
    [self message:speaker() ? @"Нажми «Подключить» для обработки звука. Микрофон включается отдельно."
                            : @"Выбери стереовыход macOS на 44,1–96 кГц."];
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
        [self finishSweep:NO reason:@"Остановлено."];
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
    ui->spectrum.reset();
    dsp.ring.clear();
    ui->connectBtn.enabled = YES;
    ui->connectBtn.style = 2;
    ui->connectBtn.title = @"Подключить";
    ui->connectBtn.needsDisplay = YES;
    ui->connectBtn.keyEquivalent = @"";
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
    [self fail:@"Отключено. Звук снова идёт напрямую."];
}
- (void)error:(NSString *)step code:(OSStatus)e {
    [self fail:[NSString
                   stringWithFormat:@"Не удалось подключиться (%@, код %d). Обработка выключена.", step, e]];
}
- (void)connect:(id)sender {
    if (connected || group || tap)
        return;
    device = speaker();
    if (!device) {
        [self fail:@"Выбери стереовыход macOS на 44,1–96 кГц."];
        return;
    }
    UInt32 selfID = ownAudioObject();
    NSString *uid = strProp(device, kAudioDevicePropertyDeviceUID);
    auto fmt = readProp<AudioStreamBasicDescription>(device, kAudioDevicePropertyStreamFormat,
                                                     kAudioObjectPropertyScopeOutput);
    if (!uid || !selfID || !stereo(fmt)) {
        [self fail:@"Для обработки нужен стереовыход на 44,1–96 кГц."];
        return;
    }
    ui->connectBtn.enabled = NO;
    [self message:@"Ожидание разрешения macOS на обработку системного звука…"];
    CATapDescription *td = [[CATapDescription alloc] initExcludingProcesses:@[ @(selfID) ]
                                                               andDeviceUID:uid
                                                                 withStream:0];
    td.name = @"Forma EQ";
    td.privateTap = YES;
    td.muteBehavior = CATapMutedWhenTapped;
    OSStatus e = AudioHardwareCreateProcessTap(td, &tap);
    if (e || !tap) {
        [self error:@"tap" code:e];
        return;
    }
    NSString *key = strProp(tap, kAudioTapPropertyUID);
    auto tfmt = readProp<AudioStreamBasicDescription>(tap, kAudioTapPropertyFormat);
    if (!key || !stereo(tfmt) || tfmt.mSampleRate != fmt.mSampleRate) {
        [self fail:@"Неподдерживаемый формат системного звука. Обработка выключена."];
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
        [self error:@"устройство" code:e];
        return;
    }
    if (speaker() != device) {
        [self fail:@"Выход изменился. Подключись ещё раз."];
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
        [self error:@"поток" code:e];
        return;
    }
    e = AudioDeviceStart(group, io);
    if (e) {
        [self error:@"запуск" code:e];
        return;
    }

    connected = YES;
    verified = NO;
    ui->online = YES;
    ui->connectBtn.enabled = YES;
    ui->connectBtn.style = 1;
    ui->connectBtn.title = @"Отключить";
    ui->connectBtn.keyEquivalent = @"\033";
    ui->connectBtn.needsDisplay = YES;
    begin = stale = NSProcessInfo.processInfo.systemUptime;
    [self message:@"Ожидаю музыку. Если macOS спросит, разреши системный звук."];
    [self startClock];
    [ui syncControls];
}
- (void)choose:(id)sender {
    if (sender)
        [ui selectMode:sender == ui->bBtn];
    [self message:connected ? @"Режим" : @"Обработка отключена. Нажми «Подключить» для живого спектра."];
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
        [self fail:@"Выход изменился. Нажми «Подключить» ещё раз."];
        [self refreshRoutes];
        return;
    }
    if (dsp.error.load()) {
        [self error:@"формат каналов" code:dsp.error.load()];
        return;
    }
    int blocks = dsp.running.load();
    if (blocks != prev) {
        prev = blocks;
        stale = now;
    }
    if (now - stale > (verified ? 4. : 14.)) {
        [self fail:@"Поток остановлен. Проверь разрешение на системный звук и подключись снова."];
        return;
    }
    if (!verified && dsp.heard.load() > 3) {
        verified = YES;
        if (!ui->measuring)
            [self choose:nil];
    }
    if (!verified && !ui->measuring && !ui->analysis && !ui->mic && now - begin > 60) {
        [self fail:@"Нет сигнала. Включи музыку, проверь доступ к системному звуку и подключись снова."];
        return;
    }
}
#ifdef TESTRENDER
- (void)renderTest {
    // No audio device is opened or preferences saved by the test renderer.
    fixture(ui->room);
    ui->savedRoom = YES;
    ui->outputs.automatic = YES;
    [ui->outputs showName:@"Студийные мониторы" detail:@"Системный выход macOS"];
    [ui->inputs showName:@"USB Microphone" detail:@"Вход Forma EQ"];
    for (int p = 0; p < 6; p++) {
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
    ui->connectBtn.title = @"Отключить";
    ui->connectBtn.style = 1;
    ui->message = @"Режим";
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
    for (int i = 0; i < 6; i++) {
        if (i == 5) {
            [win setContentSize:NSMakeSize(1040, 715)];
            ui->online = YES;
            ui->connectBtn.title = @"Отключить";
            ui->connectBtn.style = 1;
            ui->baseOn = YES;
            ui->depth = .60;
            [ui setProfile:1];
            [ui selectMode:YES];
            [ui syncControls];
            ui->message = @"Режим";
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
            [ui applyBase:nil];
            [ui profile:ui->presets[4]];
            ui->connectBtn.title = @"Подключить";
            ui->connectBtn.style = 2;
            ui->message = @"Нажми «Подключить» для обработки звука. Микрофон включается отдельно.";
        }
        [ui layoutSubtreeIfNeeded];
        NSBitmapImageRep *bmp = [ui bitmapImageRepForCachingDisplayInRect:ui.bounds];
        [ui cacheDisplayInRect:ui.bounds toBitmapImageRep:bmp];
        [[bmp representationUsingType:NSBitmapImageFileTypePNG
                           properties:@{}] writeToFile:[NSString stringWithFormat:@"preview%d.png", i]
                                            atomically:YES];
    }
    [NSApp terminate:nil];
}
#endif
- (void)windowDidMiniaturize:(NSNotification *)n {
    if (ui->measuring)
        [self finishSweep:NO reason:@"Замер остановлен при сворачивании."];
    if (ui->mic) {
        [self stopMicrophone];
        [self message:@"Окно было свёрнуто. Микрофон выключен."];
    }
}
- (void)windowWillClose:(NSNotification *)n {
    [NSApp terminate:nil];
}
- (void)applicationWillTerminate:(NSNotification *)n {
    [self releaseAudio];
#ifndef TESTRENDER
    [ui saveSettings];
    [routeTimer invalidate];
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
