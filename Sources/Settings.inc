- (NSDictionary *)presetSettings {
    [self storeCurrentPreset];
    NSMutableArray *data = [NSMutableArray array];
    for (EQPreset *p in profiles)
        if (p->kind != 0)
            [data addObject:[p record]];
    return @{
        @"profiles" : data,
        @"selection" : @(preset),
        @"strength" : @(depth),
        @"base" : @(baseOn),
        @"B" : @(activeB)
    };
}
- (void)saveSettings {
#ifndef TESTRENDER
    [NSUserDefaults.standardUserDefaults setObject:[self presetSettings] forKey:@"settings_v2"];
#endif
}
- (BOOL)restoreSettings:(NSDictionary *)d legacy:(BOOL)legacy {
    NSArray *list = d[@"profiles"];
    if (![list isKindOfClass:NSArray.class])
        return NO;
    NSMutableArray *loaded = [NSMutableArray arrayWithObject:[EQPreset factory:0]];
    int sel = [d[@"selection"] intValue];
    if (legacy) {
        // The last legacy slot was an unnamed free-form edit.
        if (list.count != 6)
            return NO;
        for (int i = 1; i < 6; i++) {
            EQPreset *p = [EQPreset factory:i < 5 ? i : -1];
            if (!decodeBands(list[i], p->bands, p->size))
                return NO;
            if (i == 5) {
                if (!p->size && sel != 5)
                    break;
                p->customName = tr(@"Custom bands");
                p->initial = p->bands;
                p->initialSize = p->size;
            }
            [loaded addObject:p];
        }
    } else {
        for (NSDictionary *record in list) {
            EQPreset *p = [EQPreset fromRecord:record];
            if (!p)
                return NO;
            [loaded addObject:p];
        }
    }
    if (sel < 0 || sel >= loaded.count)
        return NO;
    profiles = loaded;
    preset = -1;
    depth = std::clamp([d[@"strength"] doubleValue], 0., 1.);
    baseOn = savedRoom && [d[@"base"] boolValue];
    [self rebuildPresets];
    [self setProfile:sel];
    [self selectMode:[d[@"B"] boolValue]];
    [self syncControls];
    return YES;
}
- (void)resumeSettings {
    NSUserDefaults *defaults = NSUserDefaults.standardUserDefaults;
    if (![self restoreSettings:[defaults dictionaryForKey:@"settings_v2"] legacy:NO])
        [self restoreSettings:[defaults dictionaryForKey:@"settings_v1"] legacy:YES];
}
- (void)saveClub {
#ifndef TESTRENDER
    [NSUserDefaults.standardUserDefaults setInteger:club.pack() forKey:@"club_v1"];
#endif
}
- (void)loadClub {
#ifdef TESTRENDER
    return;
#endif
    NSNumber *value = [NSUserDefaults.standardUserDefaults objectForKey:@"club_v1"];
    if ([value isKindOfClass:NSNumber.class])
        club = ClubSettings::unpack(value.unsignedIntValue);
}
