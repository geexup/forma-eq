- (void)saveSettings {
    NSMutableArray *data = [NSMutableArray array];
    for (int p = 0; p < 6; p++) {
        NSMutableArray *one = [NSMutableArray array];
        int size = p == preset ? count : sizes[p];
        for (int j = 0; j < size; j++) {
            auto band = p == preset ? config[j] : profiles[p][j];
            [one addObject:@[ @(band.freq), @(band.q), @(band.gain) ]];
        }
        [data addObject:one];
    }
    [NSUserDefaults.standardUserDefaults setObject:@{
        @"profiles" : data,
        @"selection" : @(preset),
        @"strength" : @(depth),
        @"base" : @(baseOn),
        @"B" : @(activeB)
    }
                                            forKey:@"settings_v1"];
}
- (void)resumeSettings {
    NSDictionary *d = [NSUserDefaults.standardUserDefaults dictionaryForKey:@"settings_v1"];
    if (!d)
        return;
    NSArray *list = d[@"profiles"];
    int sel = [d[@"selection"] intValue];
    if (list.count != 6 || sel < 0 || sel >= 6)
        return;
    for (int p = 0; p < 6; p++) {
        NSArray *bands = list[p];
        if (bands.count > limit || p == 0)
            continue;
        for (int j = 0; j < bands.count; j++) {
            NSArray *v = bands[j];
            if (v.count != 3)
                continue;
            FilterInfo b = {[v[0] doubleValue], [v[1] doubleValue], [v[2] doubleValue]};
            if (b.freq >= 20 && b.freq <= 20000 && b.q >= .3 && b.q <= 8 && b.gain >= -12 && b.gain <= 5)
                profiles[p][j] = b;
        }
        sizes[p] = (int)bands.count;
    }
    depth = std::clamp([d[@"strength"] doubleValue], 0., 1.);
    baseOn = savedRoom && [d[@"base"] boolValue];
    preset = -1;
    [self setProfile:sel];
    [self selectMode:[d[@"B"] boolValue]];
    [self syncControls];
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
