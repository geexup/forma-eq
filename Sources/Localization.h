#pragma once
#import <Foundation/Foundation.h>

// macOS chooses the best available bundle language, including any per-app override.
static NSString *uiLanguage() {
#ifdef TESTRENDER
    return NSProcessInfo.processInfo.environment[@"FORMA_LANGUAGE"] ?: @"en";
#else
    static NSString *locale;
    if (!locale) {
        NSString *choice = [NSUserDefaults.standardUserDefaults stringForKey:@"interfaceLanguage"];
        locale = [@[@"ru",@"en"] containsObject:choice] ? choice : NSBundle.mainBundle.preferredLocalizations.firstObject ?: @"en";
    }
    return locale;
#endif
}
static NSString *tr(NSString *key) {
#ifdef TESTRENDER
    static NSDictionary *table;
    if (!table) {
        NSString *path =
            [NSString stringWithFormat:@"../../Resources/%@.lproj/Localizable.strings", uiLanguage()];
        table = [[NSString stringWithContentsOfFile:path encoding:NSUTF8StringEncoding
                                              error:nil] propertyListFromStringsFileFormat];
    }
    assert(table[key]);
    return table[key];
#else
    static NSBundle *bundle;
    if (!bundle) {
        NSString *path = [NSBundle.mainBundle pathForResource:uiLanguage() ofType:@"lproj"];
        bundle = path ? [NSBundle bundleWithPath:path] : NSBundle.mainBundle;
    }
    return [bundle localizedStringForKey:key value:key table:nil];
#endif
}
static NSString *decimalMark() {
    return [uiLanguage() isEqualToString:@"ru"] ? @"," : @".";
}
