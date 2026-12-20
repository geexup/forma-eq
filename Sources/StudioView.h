#import <Cocoa/Cocoa.h>
#include "Analyzer.hpp"
static NSColor *rgb(int c, CGFloat a = 1) {
    return [NSColor colorWithSRGBRed:((c >> 16) & 255) / 255.
                               green:((c >> 8) & 255) / 255.
                                blue:(c & 255) / 255.
                               alpha:a];
}
constexpr int ink = 0xeaf0f6, sub = 0x9eaab9, dim = 0x818e9e, base = 0x171b22, plotbg = 0x101419,
              edge = 0x2d353e, teal = 0x40ded1, amber = 0xfab860, lav = 0xada5ff, rose = 0xff87ae,
              sky = 0x7bbaff, lime = 0xafe584;
static void box(NSRect r, double rad, NSColor *c) {
    [c setFill];
    [[NSBezierPath bezierPathWithRoundedRect:r xRadius:rad yRadius:rad] fill];
}
static void seg(double x, double y, double X, double Y, NSColor *c, double w = 1) {
    NSBezierPath *path = [NSBezierPath bezierPath];
    [path moveToPoint:NSMakePoint(x, y)];
    [path lineToPoint:NSMakePoint(X, Y)];
    path.lineWidth = w;
    [c setStroke];
    [path stroke];
}
static void dot(double x, double y, double r, NSColor *c) {
    [c setFill];
    [[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(x - r, y - r, 2 * r, 2 * r)] fill];
}
static void tx(NSString *s, double x, double y, double sz, NSColor *c, double align = 0,
               CGFloat weight = NSFontWeightRegular, BOOL mono = NO) {
    NSFont *ft = mono ? [NSFont monospacedDigitSystemFontOfSize:sz weight:weight]
                      : [NSFont systemFontOfSize:sz weight:weight];
    NSDictionary *a = @{NSFontAttributeName : ft, NSForegroundColorAttributeName : c};
    NSSize size = [s sizeWithAttributes:a];
    [s drawAtPoint:NSMakePoint(round(x - size.width * align), round(y - size.height / 2)) withAttributes:a];
}
static NSString *hzstr(double f) {
    return [NSString stringWithFormat:@"%.0f Гц", f];
}
static NSString *dbstr(double g) {
    return [[NSString stringWithFormat:@"%+.1f дБ", g] stringByReplacingOccurrencesOfString:@"."
                                                                                 withString:@","];
}
@interface Switch : NSButton
@property(nonatomic) int style;
@property(nonatomic) BOOL active;
@end
@implementation Switch
- (BOOL)isFlipped {
    return YES;
}
- (void)setActive:(BOOL)v {
    _active = v;
    self.needsDisplay = YES;
}
- (void)drawRect:(NSRect)dirty {
    if (_style == 6 || _style == 7) {
        double w = self.bounds.size.width, y = NSMidY(self.bounds);
        box(self.bounds, 7, rgb(self.cell.isHighlighted ? 0x3c4653 : (_active ? 0x304233 : 0x282f39)));
        if (_style == 7) {
            for (int i = 0; i < 3; i++) {
                double yy = y + (i - 1) * 5, cx = i == 1 ? w * .62 : w * .4;
                seg(9, yy, w - 9, yy, rgb(_active ? lime : ink), 1.25);
                dot(cx, yy, 2.1, rgb(_active ? lime : ink));
            }
        } else {
            tx(self.title, 11, y, 12, rgb(_active ? lime : ink), 0, NSFontWeightSemibold);
            box(NSMakeRect(w - 38, y - 8, 28, 16), 8, rgb(_active ? lime : 0x596573));
            dot(w - (_active ? 18 : 30), y, 6, rgb(_active ? plotbg : ink));
        }
        return;
    }
    BOOL focus = _active || _style == 2;
    int col = _style == 3 ? amber : _style == 4 ? rose : _style == 5 ? sky : teal;
    NSColor *bg = focus ? rgb(col) : rgb(self.cell.isHighlighted ? 0x3c4653 : 0x282f39);
    if (self.cell.isHighlighted && focus)
        bg = rgb(col, .72);
    box(self.bounds, 7, bg);
    tx(self.title, NSMidX(self.bounds), NSMidY(self.bounds), _style == 3 ? 12 : 13,
       focus ? rgb(plotbg) : rgb(ink), .5, NSFontWeightSemibold);
}
@end
static Switch *makeButton(NSView *v, NSString *name, id target, SEL action, int style) {
    Switch *b = [[Switch alloc] initWithFrame:NSZeroRect];
    b.bordered = NO;
    b.style = style;
    b.title = name;
    b.target = target;
    b.action = action;
    [b setAccessibilityLabel:name];
    [v addSubview:b];
    return b;
}
#include "RouteButton.h"
@interface Studio : NSView {
  @public
    RouteButton *outputs, *inputs;
    double outputRate;
    Dsp *dsp;
    Analyzer spectrum;
    FilterInfo config[limit];
    double response[Analyzer::bins + 1], reserve;
    int count, chosen;
    BOOL online, activeB;
    NSString *message;
    Switch *aBtn, *bBtn, *connectBtn, *restoreBtn, *cutBtn, *slots[limit];
    NSSlider *params[3];
    NSTrackingArea *tracking;
    Room room;
    ClubSettings club;
    BOOL clubPanel;
    double clubMeter;
    Switch *clubBtn, *clubEdit, *clubReset, *clubDone, *clubAttacks;
    NSSlider *clubParams[3];
    std::shared_ptr<MicStream> mic;
    BOOL baseOn, roomMode, measuring, savedRoom, pending, analysis;
    int preset;
    double depth, progress;
    FilterInfo profiles[6][limit];
    int sizes[6];
    Switch *micBtn, *matchBtn, *measureBtn, *flatBtn, *showBtn, *presets[5];
    NSSlider *strength;
    NSPoint pointer;
    BOOL hovering, dragging;
    double dragY, dragDb;
}
- (void)configure:(Dsp *)processor owner:(id)owner;
- (void)saveClub;
- (void)loadClub;
- (void)syncClub;
- (void)refreshClub;
- (double)sum:(double)f;
- (void)saveSettings;
- (void)resumeSettings;
- (void)refresh;
- (void)syncControls;
- (void)setProfile:(int)p;
- (void)roomReady;
- (void)showGraph:(id)sender;
- (void)applyBase:(id)sender;
- (void)update;
- (void)selectMode:(BOOL)b;
- (void)syncDsp;
- (void)reset:(id)sender;
@end
@implementation Studio
- (BOOL)isFlipped {
    return YES;
}
- (BOOL)isOpaque {
    return YES;
}
- (NSRect)graph {
    return NSMakeRect(65, 212, self.bounds.size.width - 135, self.bounds.size.height - 398);
}
- (double)graphY:(double)db {
    auto r = self.graph;
    return r.origin.y + r.size.height * (baseOn ? 8. - db : 6. - db) / (baseOn ? 32. : 24.);
}
- (double)graphX:(double)freq {
    auto r = self.graph;
    return r.origin.x + r.size.width * xval(freq);
}
- (double)filterRate {
    return outputRate >= 44100 && outputRate <= 96000 ? outputRate : 44100;
}
- (double)baseGain:(double)f {
    return baseOn ? room.correction(f, depth, [self filterRate]) : 0.;
}
- (double)sum:(double)f {
    double r = [self baseGain:f];
    for (int j = 0; j < count; j++)
        r += bellGain(config[j], f, [self filterRate]);
    return r;
}
- (NSPoint)node:(int)j {
    auto rect = self.graph;
    double f = config[j].freq;
    return NSMakePoint([self graphX:f],
                       std::clamp([self graphY:[self sum:f]], NSMinY(rect) + 6., NSMaxY(rect) - 6.));
}
#include "ClubView.inc"
- (void)configure:(Dsp *)processor owner:(id)owner {
    dsp = processor;
    message = @"";
    outputRate = 44100.;
    preset = -1;
    outputs = [RouteButton new];
    inputs = [RouteButton new];
    inputs.input = YES;
    for (RouteButton *button in @[ outputs, inputs ]) {
        button.bordered = NO;
        button.target = owner;
        button.action = @selector(routeMenu:);
        [self addSubview:button];
    }
    depth = 1.;
    micBtn = makeButton(self, @"Микрофон", owner, @selector(micAction:), 4);
    micBtn.toolTip = @"Показать живой спектр выбранного микрофона. Звук остаётся в памяти.";
    matchBtn = makeButton(self, @"Сравнять", self, @selector(toggleMatch:), 4);
    matchBtn.toolTip = @"Сопоставить высоту линий по середине диапазона. Меняет только график.";
    measureBtn = makeButton(self, @"Замер…", owner, @selector(measureAction:), 0);
    flatBtn = makeButton(self, @"Выровнять", self, @selector(applyBase:), 5);
    flatBtn.toolTip = @"Включить коррекцию комнаты с нейтральным пресетом. Повторное нажатие отключит базу.";
    showBtn = makeButton(self, @"АЧХ", self, @selector(showGraph:), 5);
    showBtn.toolTip = @"Переключаться между замером с расчётом и живым спектром";
    strength = [NSSlider sliderWithValue:1 minValue:0 maxValue:1 target:self action:@selector(amount:)];
    strength.controlSize = NSControlSizeSmall;
    strength.trackFillColor = rgb(sky);
    strength.continuous = YES;
    [strength setAccessibilityLabel:@"Сила выравнивания"];
    [self addSubview:strength];
    NSArray *titles = @[ @"Без пресета", @"Панч", @"Глубокий бас", @"Тепло", @"Наш B" ];
    for (int i = 0; i < 5; i++) {
        presets[i] = makeButton(self, titles[i], self, @selector(profile:), 3);
        presets[i].tag = i;
        [self defaultProfile:i];
    }
    presets[4].toolTip = @"Последняя настройка. 82 Гц, −2,3 дБ, Q 3,50 и 162 Гц, −3,5 дБ, Q 4,00";
    presets[0].toolTip = @"Оставить только базовую коррекцию комнаты";
    aBtn = makeButton(self, @"A   Оригинал", owner, @selector(choose:), 0);
    bBtn = makeButton(self, @"B   Эквалайзер", owner, @selector(choose:), 0);
    connectBtn = makeButton(self, @"Подключить", owner, @selector(toggle:), 2);
    restoreBtn = makeButton(self, @"Сбросить", self, @selector(reset:), 1);
    restoreBtn.toolTip = @"Сбросить правки выбранного пресета. База сохранится.";
    cutBtn = makeButton(self, @"Убрать", self, @selector(remove:), 1);
    for (int j = 0; j < limit; j++) {
        slots[j] = makeButton(self, @(j + 1).stringValue, self, @selector(slot:), 3);
        slots[j].tag = j;
    }
    for (int j = 0; j < 3; j++) {
        NSSlider *s = [NSSlider sliderWithValue:0 minValue:0 maxValue:1 target:self action:@selector(tune:)];
        s.continuous = YES;
        s.tag = j;
        [s setAccessibilityLabel:@[ @"Частота", @"Усиление", @"Добротность" ][j]];
        s.controlSize = NSControlSizeSmall;
        s.trackFillColor = rgb(amber);
        params[j] = s;
        [self addSubview:s];
    }
    [self configureClub];
    [self loadClub];
    [self defaultProfile:5];
    [self setProfile:0];
    [self selectMode:NO];
    [self syncControls];
}
- (void)layout {
    [super layout];
    double W = self.bounds.size.width, H = self.bounds.size.height;
    outputs.frame = NSMakeRect(207, 7, MIN(320., W - 777), 24);
    inputs.frame = NSMakeRect(207, 35, MIN(320., W - 777), 24);
    micBtn.frame = NSMakeRect(W - 557, 17, 115, 34);
    measureBtn.frame = NSMakeRect(114, 78, 101, 29);
    flatBtn.frame = NSMakeRect(223, 78, 124, 29);
    strength.frame = NSMakeRect(452, 80, 142, 24);
    showBtn.frame = NSMakeRect(W - 128, 78, 106, 29);
    double px = 114;
    double wide[] = {123, 75, 136, 82, 83}, compact[] = {107, 65, 122, 70, 71};
    auto widths = W < 960 ? compact : wide;
    for (int j = 0; j < 5; j++) {
        presets[j].frame = NSMakeRect(px, 118, widths[j], 29);
        px += widths[j] + 7;
    }
    matchBtn.frame = NSMakeRect(W - 148, 118, 126, 29);
    aBtn.frame = NSMakeRect(W - 430, 17, 121, 34);
    bBtn.frame = NSMakeRect(W - 305, 17, 134, 34);
    connectBtn.frame = NSMakeRect(W - 155, 17, 133, 34);
    for (int j = 0; j < limit; j++)
        slots[j].frame = NSMakeRect(22 + 31 * j, H - 82, 27, 27);
    cutBtn.frame = NSMakeRect(W - 148, H - 116, 126, 30);
    restoreBtn.frame = NSMakeRect(W - 148, H - 79, 126, 30);
    double w = (W - 415) / 3.;
    for (int j = 0; j < 3; j++)
        params[j].frame = NSMakeRect(229 + j * w, H - 84, w - 20, 25);
    [self layoutClub:px + 10];
}
- (void)updateTrackingAreas {
    [super updateTrackingAreas];
    if (tracking)
        [self removeTrackingArea:tracking];
    tracking = [[NSTrackingArea alloc] initWithRect:NSZeroRect
                                            options:NSTrackingInVisibleRect | NSTrackingActiveInKeyWindow |
                                                    NSTrackingMouseMoved | NSTrackingMouseEnteredAndExited
                                              owner:self
                                           userInfo:nil];
    [self addTrackingArea:tracking];
}
- (void)syncDsp {
    reserve = 0;
    for (int k = 0; k <= Analyzer::bins; k++) {
        double v = [self sum:hertz(k / (double)Analyzer::bins)];
        response[k] = v;
        reserve = std::max(reserve, v);
    }
    if (reserve > .02)
        reserve += .25;
    else
        reserve = 0;
    dsp->trimGoal = pow(10., -reserve / 20.);
    dsp->club.set(club);
    for (int j = 0; j < baseCount; j++) {
        auto b = room.filters[j];
        b.gain *= baseOn ? depth : 0;
        dsp->set(limit + j, b);
    }
    for (int j = 0; j < limit; j++) {
        FilterInfo s = config[j];
        if (j >= count)
            s.gain = 0;
        dsp->set(j, s);
    }
    self.needsDisplay = YES;
}
- (void)refresh {
    for (int j = 0; j < limit; j++) {
        slots[j].hidden = clubPanel || j > count;
        slots[j].active = j == chosen;
        slots[j].title = (j == count) ? @"+" : @(j + 1).stringValue;
        [slots[j] setAccessibilityLabel:slots[j].title];
        slots[j].needsDisplay = YES;
    }
    cutBtn.enabled = count > 0 && !measuring;
    cutBtn.alphaValue = cutBtn.enabled ? 1 : .4;
    for (auto s : params) {
        s.enabled = count > 0 && !measuring;
        s.hidden = clubPanel || count == 0;
    }
    if (!count) {
        slots[0].active = NO;
        [self syncDsp];
        return;
    }
    auto s = config[chosen];
    params[0].doubleValue = xval(s.freq);
    params[1].doubleValue = (s.gain + 12.) / 17.;
    params[2].doubleValue = log(s.q / .3) / log(8. / .3);
    [self syncDsp];
}
- (void)defaultProfile:(int)p {
    for (int j = 0; j < limit; j++)
        profiles[p][j] = eqSettings[j];
    sizes[p] = 0;
    if (p == 1) {
        sizes[p] = 2;
        profiles[p][0] = {104, 1.22, 3.0};
        profiles[p][1] = {60, 1.2, 1.2};
    }
    if (p == 2) {
        sizes[p] = 1;
        profiles[p][0] = {62, .8, 4.0};
    }
    if (p == 3) {
        sizes[p] = 2;
        profiles[p][0] = {152, .82, 2.1};
        profiles[p][1] = {5350, .8, -1.6};
    }
    if (p == 4) {
        sizes[p] = 2;
        profiles[p][0] = {82, 3.50, -2.3};
        profiles[p][1] = {162, 4., -3.5};
    }
}
- (void)setProfile:(int)p {
    if (preset >= 0 && preset != 0) {
        sizes[preset] = count;
        for (int j = 0; j < limit; j++)
            profiles[preset][j] = config[j];
    }
    preset = p;
    chosen = 0;
    count = sizes[p];
    for (int j = 0; j < limit; j++)
        config[j] = profiles[p][j];
    for (int i = 0; i < 5; i++)
        presets[i].active = i == p;
    [self refresh];
}
- (void)profile:(Switch *)button {
    [self setProfile:(int)button.tag];
    [self selectMode:YES];
    [self syncControls];
    message = online ? @"Режим" : @"Для прослушивания нажми «Подключить».";
}
- (void)reset:(id)sender {
    int p = preset == 5 ? 0 : preset;
    [self defaultProfile:p];
    preset = -1;
    [self setProfile:p];
    [self syncControls];
}
- (void)syncControls {
    [self refreshClub];
    BOOL busy = measuring || pending || analysis;
    for (auto c : {flatBtn, showBtn, micBtn, aBtn, bBtn, restoreBtn, cutBtn, connectBtn}) {
        c.enabled = !busy;
        c.alphaValue = busy ? .47 : 1;
    }
    for (auto c : presets) {
        c.enabled = !busy;
        c.alphaValue = busy ? .47 : 1;
    }
    for (auto c : slots) {
        c.enabled = !busy;
        c.alphaValue = busy ? .47 : 1;
    }
    for (auto s : params)
        s.enabled = !busy && count > 0;
    cutBtn.enabled = !busy && count > 0;
    cutBtn.alphaValue = cutBtn.enabled ? 1 : .42;
    for (RouteButton *button in @[ outputs, inputs ]) {
        button.enabled = !busy;
        button.alphaValue = busy ? .47 : 1;
    }
    for (Switch *button in @[ flatBtn, showBtn ]) {
        button.enabled = !busy && savedRoom;
        button.alphaValue = button.enabled ? 1 : .42;
    }
    strength.enabled = !busy && savedRoom;
    strength.doubleValue = depth;
    flatBtn.active = baseOn;
    flatBtn.title = baseOn ? @"База вкл.  ✓" : @"Выровнять";
    showBtn.title = roomMode ? @"Спектр" : @"АЧХ";
    showBtn.active = roomMode;
    micBtn.active = mic != nullptr;
    micBtn.title = mic ? @"●  Микрофон" : @"Микрофон";
    matchBtn.hidden = !mic || busy || roomMode || !online;
    matchBtn.active = spectrum.normalized;
    matchBtn.title = spectrum.normalized ? @"Уровень авто" : @"Уровень дБFS";
    measureBtn.title = measuring ? @"Стоп" : analysis ? @"Расчёт…" : @"Замер…";
    measureBtn.enabled = !pending && !analysis;
    measureBtn.keyEquivalent = measuring ? @"\033" : @"";
    measureBtn.active = measuring;
    connectBtn.keyEquivalent = online && !busy ? @"\033" : @"";
    for (auto c : {flatBtn, showBtn, micBtn, measureBtn, connectBtn, matchBtn}) {
        [c setAccessibilityLabel:c.title];
        c.needsDisplay = YES;
    }
    self.needsDisplay = YES;
}
- (void)applyBase:(id)sender {
    if (!savedRoom)
        return;
    baseOn = !baseOn;
    if (baseOn) {
        [self setProfile:0];
        [self selectMode:YES];
    }
    message = online ? @"Режим" : @"Для прослушивания нажми «Подключить».";
    [self syncControls];
    [self syncDsp];
}
- (void)amount:(NSSlider *)s {
    depth = round(100 * s.doubleValue) / 100;
    [self syncDsp];
}
- (void)showGraph:(id)sender {
    roomMode = !roomMode;
    [self syncControls];
}
- (void)toggleMatch:(id)sender {
    spectrum.normalized = !spectrum.normalized;
    [self syncControls];
}
- (void)roomReady {
    savedRoom = YES;
    roomMode = YES;
    baseOn = NO;
    [self syncControls];
    [self syncDsp];
}
- (void)add:(double)f gain:(double)g {
    if (count >= limit)
        return;
    if (preset == 0) {
        [self defaultProfile:5];
        [self setProfile:5];
    }
    chosen = count++;
    config[chosen] = {round(std::clamp(f, 20., 20000.)), 1.0, round(std::clamp(g, -12., 5.) * 10) / 10.};
    [self refresh];
}
- (void)slot:(Switch *)button {
    if (button.tag == count) {
        [self add:eqSettings[count].freq gain:0];
        return;
    }
    chosen = (int)button.tag;
    [self refresh];
}
- (void)remove:(id)sender {
    if (!count)
        return;
    if (count == 1) {
        [self setProfile:0];
        return;
    }
    for (int i = chosen; i < count - 1; i++)
        config[i] = config[i + 1];
    count--;
    chosen = std::min(count - 1, chosen);
    [self refresh];
}
- (void)tune:(NSSlider *)s {
    double t = s.doubleValue;
    auto &p = config[chosen];
    if (s.tag == 0)
        p.freq = round(hertz(t));
    else if (s.tag == 1)
        p.gain = round((t * 17. - 12) * 10.) / 10.;
    else
        p.q = round(.3 * pow(8. / .3, t) * 100) / 100.;
    [self syncDsp];
}
- (void)selectMode:(BOOL)b {
    activeB = b;
    aBtn.active = !b;
    bBtn.active = b;
    dsp->selected = b ? 1 : 0;
    self.needsDisplay = YES;
}
- (void)update {
    clubMeter =
        online && activeB && club.enabled
            ? std::max(clubMeter * .82, 20. * log10(1. + dsp->club.meter.load(std::memory_order_relaxed)))
            : 0.;
    if (online || mic)
        spectrum.compute(dsp->ring, mic.get(), online, !measuring);
    self.needsDisplay = YES;
}
- (void)mouseMoved:(NSEvent *)e {
    pointer = [self convertPoint:e.locationInWindow fromView:nil];
    hovering = NSPointInRect(pointer, self.graph);
    self.needsDisplay = YES;
}
- (void)mouseExited:(NSEvent *)e {
    hovering = NO;
    self.needsDisplay = YES;
}
- (void)mouseDown:(NSEvent *)e {
    if (roomMode || measuring || pending || analysis || clubPanel)
        return;
    [self mouseMoved:e];
    dragging = NO;
    double closest = 18;
    int who = -1;
    for (int j = 0; j < count; j++) {
        auto p = [self node:j];
        double d = hypot(pointer.x - p.x, pointer.y - p.y);
        if (d < closest) {
            closest = d;
            who = j;
        }
    }
    if (who >= 0) {
        chosen = who;
        dragging = YES;
        dragY = pointer.y;
        dragDb = config[chosen].gain;
        [self refresh];
        return;
    }
    auto r = self.graph;
    if (hovering && e.clickCount == 2 && count < limit) {
        double f = hertz((pointer.x - r.origin.x) / r.size.width);
        [self add:f
             gain:(baseOn ? 8. : 6.) - (pointer.y - r.origin.y) * (baseOn ? 32. : 24.) / r.size.height -
                  [self sum:f]];
    }
}
- (void)mouseDragged:(NSEvent *)e {
    if (!dragging || roomMode || measuring || pending || analysis || clubPanel)
        return;
    [self mouseMoved:e];
    auto r = self.graph;
    auto &p = config[chosen];
    p.freq = round(hertz(std::clamp((pointer.x - r.origin.x) / r.size.width, 0., 1.)));
    p.gain = round(10 * std::clamp(dragDb + (dragY - pointer.y) * (baseOn ? 32. : 24.) / r.size.height, -12.,
                                   5.)) /
             10.;
    [self refresh];
}
- (void)mouseUp:(NSEvent *)e {
    dragging = NO;
    [self mouseMoved:e];
}
#include "ResponseView.inc"
#include "Settings.inc"
- (void)drawRect:(NSRect)dirty {
    double W = self.bounds.size.width, H = self.bounds.size.height;
    auto r = self.graph;
    double L = NSMinX(r), R = NSMaxX(r), T = NSMinY(r), B = NSMaxY(r);
    [rgb(base) setFill];
    NSRectFill(self.bounds);
    tx(@"Forma EQ", 84, 34, 19, rgb(ink), 0, NSFontWeightSemibold);
    dot(189, 34, 3.8, online ? rgb(teal) : rgb(dim));
    seg(0, 66, W, 66, rgb(edge));
    tx(@"1   Комната", 22, 92, 13, rgb(sky), 0, NSFontWeightSemibold);
    seg(NSMinX(clubBtn.frame) - 8, 121, NSMinX(clubBtn.frame) - 8, 144, rgb(0x424e56));
    tx(@"2   Пресет", 22, 132, 13, rgb(amber), 0, NSFontWeightSemibold);
    tx([NSString stringWithFormat:@"Сила %.0f%%", depth * 100], 364, 92, 12, rgb(ink), 0, NSFontWeightMedium,
       YES);
    tx([NSString stringWithFormat:@"%d / 45 полос", room.total], W - 150, 92, 12, rgb(sub), 1,
       NSFontWeightMedium, YES);
    if (!mic && !measuring)
        tx(savedRoom ? @"Сохранённый замер" : @"Нет замера", W - 24, 132, 12, rgb(sub), 1);
    else if (mic && matchBtn.hidden)
        tx(@"●  Микрофон", W - 24, 132, 12, rgb(rose), 1);
    [rgb(plotbg) setFill];
    NSRectFill(NSMakeRect(0, 158, W, H - 297));
    seg(0, 158, W, 158, rgb(edge));
    if (roomMode) {
        [self drawResponse];
    } else {
        double xx = 24;
        for (int k = 0; k < 4; k++) {
            if (k == 3 && !mic)
                break;
            int color = k == 0 ? lav : k == 1 ? teal : k == 2 ? amber : rose;
            seg(xx, 183, xx + 16, 183, rgb(color), 2);
            if (k == 2)
                dot(xx + 8, 183, 3, rgb(color));
            tx(@[ @"Вход", @"Выход", @"Кривая B", @"Микрофон" ][k], xx + 22, 183, 12, rgb(ink), 0,
               NSFontWeightMedium);
            xx += k == 0 ? 73 : k == 1 ? 81 : 98;
        }
        if (club.enabled && (!hovering || !mic || W > 1010) && (!mic || W > 925)) {
            seg(xx + 7, 183, xx + 23, 183, rgb(lime), 2);
            tx(@"Клуб", xx + 29, 183, 12, rgb(lime), 0, NSFontWeightMedium);
        }
        if (hovering && !measuring) {
            double t = std::clamp((pointer.x - L) / (R - L), 0., 1.);
            int i = round(t * Analyzer::bins);
            NSString *sm = [NSString stringWithFormat:@"%@    EQ %@    Вх %.1f    Вых %.1f", hzstr(hertz(t)),
                                                      dbstr(response[i] + club.gainAt(hertz(t))),
                                                      spectrum.curve[0][i], spectrum.curve[1][i]];
            if (club.enabled && club.attacks)
                sm = [sm stringByReplacingOccurrencesOfString:@"EQ " withString:@"EQ до "];
            if (mic)
                sm = [sm stringByAppendingFormat:@"    Мик. %.1f", spectrum.curve[2][i]];
            tx([sm stringByAppendingString:@" дБFS"], W - 22, 183, 11.5, rgb(ink), 1, NSFontWeightMedium,
               YES);
        } else if (mic && !measuring) {
            auto &s = spectrum;
            NSString *lag = !online        ? @""
                            : s.sync.match ? [NSString stringWithFormat:@"Синхр. %.0f мс   ·   ",
                                                                        1000. * s.sync.delay / rate]
                                           : @"Поиск задержки   ·   ";
            NSString *trim = s.normalized && s.hasOffset
                                 ? [NSString stringWithFormat:@"Сдвиг графика %+.1f дБ", s.offset]
                                 : @"Без сдвига";
            tx([lag stringByAppendingString:trim], W - 22, 183, 12, rgb(rose), 1, NSFontWeightMedium, YES);
        } else
            tx(measuring
                   ? @"Тест без фильтров"
                   : (outputRate >= 44100 && outputRate <= 96000
                          ? [[NSString stringWithFormat:@"20 Гц — 20 кГц     /     %g кГц     /     Стерео",
                                                        outputRate / 1000.]
                                stringByReplacingOccurrencesOfString:@"."
                                                          withString:@","]
                          : @"Выбери стереовыход"),
               W - 22, 183, 12, rgb(sub), 1, NSFontWeightRegular, YES);
        // Preserve the full -96 dBFS floor. Normalization is display-only, so the shifted mic trace can
        // exceed 0.
        bool shifted = online && mic && spectrum.normalized && spectrum.hasOffset;
        int cap = shifted ? 24 : 0;
        if (shifted)
            for (int j = 0; j <= Analyzer::bins; j++)
                cap = std::max(cap, int(12 * ceil(spectrum.micLevel(j) / 12.)));
        auto specY = [&](double v) { return T + (B - T) * (cap - v) / (96. + cap); };
        double zero = [self graphY:0];
        for (double f : {20.,   30.,   40.,   50.,   60.,   70.,   80.,    90.,    100.,  150.,  200.,
                         300.,  400.,  500.,  600.,  700.,  800.,  900.,   1000.,  1500., 2000., 3000.,
                         4000., 5000., 6000., 7000., 8000., 9000., 10000., 15000., 20000.}) {
            bool major = f == 20 || f == 50 || f == 100 || f == 200 || f == 500 || f == 1000 || f == 2000 ||
                         f == 5000 || f == 10000 || f == 20000;
            double x = [self graphX:f];
            seg(x, T, x, B, rgb(major ? 0x2c353f : 0x1e252e), major ? 1 : .6);
            if (major) {
                NSString *tick =
                    f < 1000 ? @(int(f)).stringValue : [NSString stringWithFormat:@"%dк", int(f / 1000)];
                tx(tick, x, B + 22, 12, rgb(sub), .5, NSFontWeightMedium, YES);
            }
        }
        for (int j = 0; j <= 8; j++) {
            double y = T + (B - T) * j / 8;
            int eq = baseOn ? 8 - j * 4 : 6 - j * 3;
            seg(L, y, R, y, rgb(eq ? 0x273039 : 0x536273), eq ? .8 : 1.15);
            tx(eq > 0 ? [NSString stringWithFormat:@"+%d", eq] : @(eq).stringValue, L - 14, y, 11.5,
               rgb(eq == 0 ? amber : sub), 1, NSFontWeightMedium, YES);
        }
        for (int level = cap; level >= -96; level -= 12) {
            double y = specY(level);
            if (cap > 0)
                seg(R, y, R + 6, y, rgb(level > 0 ? rose : dim), 1);
            if (level == 0 && cap > 0)
                seg(L, y, R, y, rgb(sub, .43));
            tx(level > 0 ? [NSString stringWithFormat:@"+%d", level] : @(level).stringValue, R + 14, y, 11.5,
               rgb(level > 0 ? rose : sub), 0, NSFontWeightRegular, YES);
        }
        tx(@"дБ", L - 24, B + 22, 11.5, rgb(amber), 1, NSFontWeightMedium);
        tx(@"дБFS", R + 21, B + 22, 11.5, rgb(teal), 0, NSFontWeightMedium);
        [NSGraphicsContext saveGraphicsState];
        NSRectClip(r);
        if (online) {
            for (int channel : {1, 0}) {
                auto line = [NSBezierPath bezierPath];
                for (int i = 0; i <= Analyzer::bins; i++) {
                    NSPoint pt =
                        NSMakePoint(L + (R - L) * i / Analyzer::bins, specY(spectrum.curve[channel][i]));
                    if (i == 0)
                        [line moveToPoint:pt];
                    else
                        [line lineToPoint:pt];
                }
                if (channel == 1) {
                    NSBezierPath *area = [line copy];
                    [area lineToPoint:NSMakePoint(R, B)];
                    [area lineToPoint:NSMakePoint(L, B)];
                    [area closePath];
                    NSGradient *gr = [[NSGradient alloc] initWithStartingColor:rgb(teal, .32)
                                                                   endingColor:rgb(teal, .02)];
                    [gr drawInBezierPath:area angle:90];
                }
                line.lineWidth = channel == 0 ? 1.15 : 1.9;
                line.lineJoinStyle = NSLineJoinStyleRound;
                [rgb(channel == 0 ? lav : teal, channel == 0 ? .86 : 1.) setStroke];
                if (!channel) {
                    CGFloat dash[] = {3, 4};
                    [line setLineDash:dash count:2 phase:0];
                }
                [line stroke];
            }
        }
        if (mic) {
            NSBezierPath *trace = [NSBezierPath bezierPath];
            for (int i = 0; i <= Analyzer::bins; i++) {
                double value = spectrum.micLevel(i);
                NSPoint point = NSMakePoint(L + (R - L) * i / Analyzer::bins, specY(value));
                if (!i)
                    [trace moveToPoint:point];
                else
                    [trace lineToPoint:point];
            }
            trace.lineWidth = 1.8;
            trace.lineJoinStyle = NSLineJoinStyleRound;
            [rgb(rose, .97) setStroke];
            [trace stroke];
        }
        auto curve = [NSBezierPath bezierPath];
        for (int i = 0; i <= Analyzer::bins; i++) {
            NSPoint p = NSMakePoint(L + (R - L) * i / Analyzer::bins, [self graphY:response[i]]);
            if (i == 0)
                [curve moveToPoint:p];
            else
                [curve lineToPoint:p];
        }
        NSBezierPath *patch = [curve copy];
        [patch lineToPoint:NSMakePoint(R, zero)];
        [patch lineToPoint:NSMakePoint(L, zero)];
        [patch closePath];
        [rgb(amber, .09) setFill];
        [patch fill];
        curve.lineWidth = 2.4;
        curve.lineJoinStyle = NSLineJoinStyleRound;
        [rgb(amber) setStroke];
        if (!activeB) {
            CGFloat pattern[] = {7, 4};
            [curve setLineDash:pattern count:2 phase:0];
        }
        [curve stroke];
        [self drawClubCurve];
        if (hovering) {
            seg(pointer.x, T, pointer.x, B, rgb(ink, .3));
            seg(L, pointer.y, R, pointer.y, rgb(ink, .2));
        }
        [NSGraphicsContext restoreGraphicsState];
        if (count && !clubPanel)
            for (int i = 0; i <= count; i++) {
                int j = i == count ? chosen : i;
                if (i != count && chosen == i)
                    continue;
                auto p = [self node:j];
                BOOL sel = j == chosen;
                if (sel) {
                    dot(p.x, p.y, 16, rgb(amber, .19));
                    dot(p.x, p.y, 12, rgb(amber));
                }
                dot(p.x, p.y, sel ? 10 : 9.5, rgb(plotbg));
                dot(p.x, p.y, sel ? 8.7 : 8, rgb(amber));
                tx(@(j + 1).stringValue, p.x, p.y, 11, rgb(plotbg), .5, NSFontWeightBold);
            }
    }
    seg(0, H - 139, W, H - 139, rgb(edge));
    if (clubPanel) {
        [self drawClubPanel];
    } else {
        tx(preset == 5 ? @"Свои полосы" : @"Полосы", 23, H - 102, 13, rgb(sub), 0, NSFontWeightMedium);
        if (!count) {
            tx(@"Пресет отключён", 230, H - 101, 14, rgb(ink), 0, NSFontWeightMedium);
            tx(@"Можно выбрать пресет или добавить свою полосу кнопкой +", 230, H - 69, 12, rgb(sub));
        } else {
            double width = (W - 415) / 3.;
            auto curr = config[chosen];
            NSArray *names = @[ @"Частота", @"Уровень", @"Q" ];
            NSArray *values = @[
                hzstr(curr.freq), dbstr(curr.gain),
                [[NSString stringWithFormat:@"%.2f", curr.q] stringByReplacingOccurrencesOfString:@"."
                                                                                       withString:@","]
            ];
            for (int j = 0; j < 3; j++) {
                double x = 230 + j * width;
                tx(names[j], x, H - 102, 12, rgb(sub), 0, NSFontWeightMedium);
                tx(values[j], x + width - 23, H - 102, 13, rgb(ink), 1, NSFontWeightSemibold, YES);
            }
        }
    }
    seg(0, H - 38, W, H - 38, rgb(edge));
    if (measuring) {
        box(NSMakeRect(0, H - 40, progress * W, 3), 1, rgb(rose));
        tx([NSString stringWithFormat:@"Идёт замер   ·   Осталось %.0f с   ·   Для остановки нажми Esc",
                                      ceil((1 - progress) * toneSize / rate)],
           23, H - 19, 12, rgb(rose));
        return;
    }
    NSString *hint = message;
    if (online && [message hasPrefix:@"Режим"]) {
        if (!activeB)
            hint = club.enabled ? @"A   ·   Исходный звук. «Клуб» слышен только в режиме B."
                                : @"A   ·   Исходный звук без обработки.";
        else
            hint = [NSString stringWithFormat:@"B   ·   %@   /   %@",
                                              baseOn ? [NSString stringWithFormat:@"База %.0f%%", depth * 100]
                                                     : @"Без базы",
                                              preset == 5 ? @"Свой" : presets[preset].title];
    }
    if (online && activeB && [message hasPrefix:@"Режим"]) {
        if (club.enabled)
            hint = [hint stringByAppendingFormat:@"   /   Клуб  %d Гц  ·  %@%@", club.hz,
                                                 club.attacks ? @"удары до " : @"", dbstr(club.db10 / 10.)];
        else if (clubPanel)
            hint = @"«Клуб» выключен. Для прослушивания включи его рядом с пресетами.";
    }
    if (online && mic && spectrum.normalized && spectrum.hasOffset && hovering)
        hint = @"Значение микрофона под курсором показано без сдвига графика.";
    if (mic && spectrum.peak[2] > -.5)
        hint = @"Микрофон перегружен. Уменьши уровень входа.";
    tx(hint, 23, H - 19, 12, rgb(online ? ink : sub), 0, NSFontWeightRegular);
    NSString *head = reserve > 0 ? [NSString stringWithFormat:@"Запас B  %.1f дБ", reserve] : @"";
    if (online) {
        NSString *pk = spectrum.peak[1] < -90 ? @"−∞" : [NSString stringWithFormat:@"%.1f", spectrum.peak[1]];
        tx([NSString stringWithFormat:@"%@      Пик  %@ дБFS", head, pk], W - 22, H - 19, 12,
           rgb(spectrum.peak[1] > -.02 ? 0xff827b : teal), 1, NSFontWeightMedium, YES);
    } else if (reserve > 0)
        tx(head, W - 22, H - 19, 12, rgb(sub), 1);
}
@end
