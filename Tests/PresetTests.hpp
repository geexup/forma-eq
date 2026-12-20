#pragma once

// Called by the offline AppKit renderer before taking screenshots.
static void testPresets(Studio *ui) {
    NSDictionary *original = [ui presetSettings];
    NSArray *bands = @[ @[ @91, @1.5, @(-2) ] ];
    NSDictionary *legacy = @{
        @"profiles" : @[ @[], bands, @[], @[], @[], bands ],
        @"selection" : @5,
        @"strength" : @0.8,
        @"base" : @YES,
        @"B" : @YES
    };
    assert([ui restoreSettings:legacy legacy:YES]);
    assert(ui->profiles.count == 6 && ui->preset == 5 && ui->count == 1);
    assert(ui->config[0].freq == 91 && ui->baseOn && ui->activeB && ui->depth == .8);
    [ui setProfile:1];
    assert(ui->config[0].gain == -2);
    [ui toggleClub:nil];
    [ui toggleCorrection:nil];
    assert(!ui->baseOn && !ui->strength.enabled && ui->preset == 1 && ui->club.enabled);
    [ui toggleCorrection:nil];
    assert(ui->baseOn && ui->strength.enabled && ui->activeB && ui->preset == 1 && ui->club.enabled);
    assert(ui->config[0].gain == -2 && ui->depth == .8);
    [ui toggleClub:nil];
    [ui createPreset:@"Night" copyBands:YES];
    assert([ui nameExists:@"night" except:-1]);
    assert([[ui availableName:@"Night"] isEqualToString:@"Night 2"]);
    ui->config[0].gain = 3;
    [ui renamePresetAt:ui->preset to:@"Evening"];
    [ui removePresetAt:1];
    assert([ui->profiles[ui->preset].title isEqualToString:@"Evening"] && ui->config[0].gain == 3);
    [ui restoreFactory:nil];
    [ui restoreFactory:nil];
    assert(ui->profiles.count == 7 && [ui hasFactory:1]);
    NSDictionary *saved = [ui presetSettings];
    [ui createPreset:@"New" copyBands:NO];
    assert(ui->count == 0);
    assert([ui restoreSettings:saved legacy:NO]);
    assert([[ui presetSettings] isEqualToDictionary:saved]);
    [ui reset:nil];
    assert(ui->count == 1 && ui->config[0].gain == -2);
    [ui remove:nil];
    assert(ui->count == 0 && ui->preset > 0);
    for (int i = 0; i < 10; i++)
        [ui createPreset:[ui availableName:@"Long name for overflow"] copyBands:NO];
    [ui layoutPresetsFrom:106 to:728];
    assert(!ui->presets[0].hidden && !ui->presets[ui->preset].hidden);
    assert(ui->presets[ui->preset - 1].hidden && NSMaxX(ui->morePresets.frame) <= 728);
    int target = ui->preset - 1;
    [ui profile:ui->presets[target]];
    [ui layoutPresetsFrom:106 to:728];
    assert(ui->preset == target && !ui->presets[target].hidden);
    [ui removePresetAt:target];
    assert(ui->preset == 0 && ui->baseOn && ui->depth == .8);
    [ui layoutPresetsFrom:106 to:5106];
    for (Switch *b in ui->presets)
        assert(!b.hidden);
    assert([ui restoreSettings:original legacy:NO]);
    assert([[ui presetSettings] isEqualToDictionary:original]);
}
