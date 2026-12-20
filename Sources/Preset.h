#pragma once
#include "Equalizer.hpp"
#include <array>

// Factory identities stay stable across renames, deletions and localization.
// Identity zero is the neutral button, -1 is a user-created preset.
static NSString *factoryName(int kind) {
    return @[ tr(@"No preset"), tr(@"Punch"), tr(@"Deep bass"), tr(@"Warmth"), tr(@"Less boom") ][kind];
}
using Bands = std::array<FilterInfo, limit>;
static NSArray *encodeBands(const Bands &values, int size) {
    NSMutableArray *data = [NSMutableArray array];
    for (int j = 0; j < size; ++j) {
        auto b = values[j];
        [data addObject:@[ @(b.freq), @(b.q), @(b.gain) ]];
    }
    return data;
}
static bool decodeBands(NSArray *list, Bands &values, int &size) {
    if (![list isKindOfClass:NSArray.class] || list.count > limit)
        return false;
    Bands v;
    std::copy_n(eqSettings, limit, v.begin());
    int n = 0;
    for (NSArray *item in list) {
        if (![item isKindOfClass:NSArray.class] || item.count != 3)
            return false;
        for (id number in item)
            if (![number isKindOfClass:NSNumber.class])
                return false;
        FilterInfo b = {[item[0] doubleValue], [item[1] doubleValue], [item[2] doubleValue]};
        if (!(b.freq >= 20 && b.freq <= 20000 && b.q >= .3 && b.q <= 8 && b.gain >= -12 && b.gain <= 5))
            return false;
        v[n++] = b;
    }
    values = v;
    size = n;
    return true;
}
@interface EQPreset : NSObject {
  @public
    int kind, size, initialSize;
    Bands bands, initial;
    NSString *customName;
}
+ (instancetype)factory:(int)index;
- (NSString *)title;
- (NSDictionary *)record;
+ (instancetype)fromRecord:(NSDictionary *)record;
@end

@implementation EQPreset
+ (instancetype)factory:(int)index {
    EQPreset *p = [EQPreset new];
    p->kind = index;
    std::copy_n(eqSettings, limit, p->bands.begin());
    switch (index) {
    case 1:
        p->size = 2;
        p->bands[0] = {104, 1.22, 3};
        p->bands[1] = {60, 1.2, 1.2};
        break;
    case 2:
        p->size = 1;
        p->bands[0] = {62, .8, 4};
        break;
    case 3:
        p->size = 2;
        p->bands[0] = {152, .82, 2.1};
        p->bands[1] = {5350, .8, -1.6};
        break;
    case 4:
        p->size = 2;
        p->bands[0] = {82, 3.50, -2.3};
        p->bands[1] = {162, 4., -3.5};
        break;
    }
    p->initial = p->bands;
    p->initialSize = p->size;
    return p;
}
- (NSString *)title {
    return customName.length ? customName : factoryName(kind);
}
- (NSDictionary *)record {
    return @{
        @"kind" : @(kind),
        @"name" : customName ?: @"",
        @"bands" : encodeBands(bands, size),
        @"initial" : encodeBands(initial, initialSize)
    };
}
+ (instancetype)fromRecord:(NSDictionary *)record {
    if (![record isKindOfClass:NSDictionary.class] || ![record[@"kind"] isKindOfClass:NSNumber.class] ||
        ![record[@"name"] isKindOfClass:NSString.class])
        return nil;
    int index = [record[@"kind"] intValue];
    if (index == 0 || index < -1 || index > 4 || (index < 0 && ![record[@"name"] length]))
        return nil;
    EQPreset *p = [self factory:index];
    p->customName = record[@"name"];
    if (!decodeBands(record[@"bands"], p->bands, p->size))
        return nil;
    if (index < 0 && !decodeBands(record[@"initial"], p->initial, p->initialSize))
        return nil;
    return p;
}
@end
