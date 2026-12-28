#pragma once
#import <Cocoa/Cocoa.h>
#include "hud.hpp"

// The status item and the settings window share one live configuration.
// Only the app controller talks to the renderer or saves the file.
@protocol HUDSettingsOwner <NSObject>
- (void)save;
- (void)location;
- (void)checkUpdates;
- (void)screenSaver:(id)sender;
- (void)showMap:(id)sender;
- (void)showWidget;
- (void)revealReading:(hud::Metric)metric;
- (hud::Grid)widgetGrid;
@end

@interface HUDSettings : NSWindowController
- (instancetype)initWithConfig:(hud::Config*)config owner:(id<HUDSettingsOwner>)owner;
- (void)present;
- (void)reload;
- (void)exerciseControls;
- (void)exerciseMapSwitch:(BOOL)on;
@end
