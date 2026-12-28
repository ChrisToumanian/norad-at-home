#pragma once
#include "engine.hpp"
#import <Cocoa/Cocoa.h>

namespace hud {
struct WindowFrame {
    int width=0,height=0;
    MapPicks picks;
    vector<ReadingLink> links;
    std::map<Metric,wstring> status;
    void collect(Engine& engine,Engine::Image image,const Config& config);
};
}
@protocol MapOwner <NSObject>
- (void)save;
- (void)redraw;
- (void)continueMotion;
- (void)showWidget;
- (void)openSettings:(id)sender;
- (void)screenSaver:(id)sender;
- (void)revealReading:(hud::Metric)metric;
@end

@interface MapController : NSWindowController <NSWindowDelegate,NSSearchFieldDelegate>
- (instancetype)initWithConfig:(hud::Config*)config owner:(id<MapOwner>)delegate
                        engine:(hud::Engine*)engine queue:(dispatch_queue_t)renderer;
- (void)refresh;
- (void)present;
- (BOOL)readings;
- (hud::Config)selection;
- (hud::ManualMap)camera;
- (NSSize)size;
- (void)showFrame:(CGImageRef)image data:(std::shared_ptr<hud::WindowFrame>)frame;
- (BOOL)key:(NSEvent*)event;
- (void)exercise:(int)stage;
@end
