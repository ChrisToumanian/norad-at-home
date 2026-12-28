#import "window.hpp"
#import <Cocoa/Cocoa.h>
#import <QuartzCore/QuartzCore.h>
#include <curl/curl.h>
#import "settings.hpp"
#include <cassert>

namespace hud {int previews();}
CGImageRef snapshot(hud::Engine::Image,bool);

static NSString* label(const std::wstring& text){
    return [NSString stringWithUTF8String:mac::utf8(text).c_str()]?:@"";
}
// Ordinary desktop clicks go straight to the Finder. Only Settings and
// the screen saver accept input.
@interface HUDWindow : NSWindow
@end
@implementation HUDWindow
- (BOOL)canBecomeKeyWindow {return !self.ignoresMouseEvents;}
@end

@interface Controller : NSObject <NSApplicationDelegate,NSMenuDelegate,HUDSettingsOwner,MapOwner>
@end
@implementation Controller {
    NSStatusItem* status;
    HUDWindow* window;
    HUDSettings* settings;
    MapController* map;
    BOOL browsing;
    CALayer* canvas;
    NSPanel* citation;
    NSButton* source;
    NSTimer* hoverTimer;
    std::shared_ptr<hud::WindowFrame> widgetFrame;
    std::wstring link;
    int testStage;
    dispatch_queue_t renderer;
    std::unique_ptr<hud::Engine> engine;
    hud::Config config;
    NSTimer* timer;
    NSPoint origin;
    id monitor;
    BOOL saver,hidden,busy,dirty,held,shuffle,searching;
    int reveal;
    NSUInteger revision;
    NSRect display;
    CGFloat density;
}
- (void)applicationDidFinishLaunching:(NSNotification*)notification {
    if([NSProcessInfo.processInfo.arguments containsObject:@"--smoke"]){
        // Exercise the real menu, window and saver without any external feeds.
        testStage=-1;
        fprintf(stderr,"Starting with default readings and offline feeds.\n");
        dispatch_after(dispatch_time(DISPATCH_TIME_NOW,60*NSEC_PER_SEC),dispatch_get_main_queue(),^{
            if(testStage)abort();
        });
    }else hud::loadConfig(hud::settingsPath(false),config);
    hud::observePlayers();
    if(!hud::supportsSpectrum() || ![NSUserDefaults.standardUserDefaults boolForKey:@"UseOutputSpectrum"] || mac::offline())
        config.setReading(hud::Spectrum,false);
    status=[NSStatusBar.systemStatusBar statusItemWithLength:NSVariableStatusItemLength];
    status.button.title=@"N@";
    status.button.toolTip=@"NORAD@home";
    status.menu=[NSMenu new];status.menu.delegate=self;
    renderer=dispatch_queue_create("net.zipfx.norad.render",DISPATCH_QUEUE_SERIAL);
    engine=std::make_unique<hud::Engine>();
    reveal=hud::Count;
    window=[[HUDWindow alloc] initWithContentRect:NSMakeRect(0,0,1,1)
             styleMask:NSWindowStyleMaskBorderless backing:NSBackingStoreBuffered defer:NO];
    window.releasedWhenClosed=NO;
    window.hasShadow=NO;
    window.contentView.wantsLayer=YES;
    // Own a sublayer so AppKit can redraw its backing layer at any time.
    canvas=[CALayer layer];
    canvas.contentsGravity=kCAGravityResize;
    [window.contentView.layer addSublayer:canvas];
    map=[[MapController alloc] initWithConfig:&config owner:self engine:engine.get() queue:renderer];
    browsing=config.windowed;
    citation=[[NSPanel alloc] initWithContentRect:NSMakeRect(0,0,1,1)
        styleMask:NSWindowStyleMaskBorderless|NSWindowStyleMaskNonactivatingPanel
        backing:NSBackingStoreBuffered defer:NO];
    citation.releasedWhenClosed=NO;citation.hasShadow=NO;citation.hidesOnDeactivate=NO;
    citation.backgroundColor=NSColor.controlBackgroundColor;
    citation.appearance=[NSAppearance appearanceNamed:NSAppearanceNameDarkAqua];
    source=[NSButton buttonWithTitle:@"" target:self action:@selector(openCitation:)];
    source.bordered=NO;source.lineBreakMode=NSLineBreakByTruncatingMiddle;
    source.font=[NSFont systemFontOfSize:12 weight:NSFontWeightMedium];
    citation.contentView=source;
    [self configure];
    if(browsing)[map present];
    __weak Controller* app=self;
    monitor=[NSEvent addLocalMonitorForEventsMatchingMask:NSEventMaskKeyDown|NSEventMaskLeftMouseDown|
            NSEventMaskRightMouseDown|NSEventMaskOtherMouseDown|NSEventMaskScrollWheel handler:^NSEvent*(NSEvent* event){
        Controller* target=app;
        if(target && target->saver){[target leaveSaver];return nil;}
        if(target && event.type==NSEventTypeKeyDown){
            // Menu-bar apps have no standard Edit menu to dispatch these shortcuts.
            if(event.modifierFlags&NSEventModifierFlagCommand){
                NSString* key=event.charactersIgnoringModifiers.lowercaseString;
                if([key isEqual:@"q"]){[NSApp terminate:nil];return nil;}
                if([event.window.firstResponder isKindOfClass:NSTextView.class]){
                    SEL action=nullptr;
                    if([key isEqual:@"a"])action=@selector(selectAll:);
                    if([key isEqual:@"c"])action=@selector(copy:);
                    if([key isEqual:@"v"])action=@selector(paste:);
                    if([key isEqual:@"x"])action=@selector(cut:);
                    if(action && [NSApp sendAction:action to:event.window.firstResponder from:nil])return nil;
                }
            }
            if(target->browsing && [target->map key:event])return nil;
        }
        return event;
    }];
    [self tick];
}
- (NSScreen*)screen {
    auto& name=saver?config.screenSaver.monitor:config.monitor;
    for(NSScreen* screen in NSScreen.screens)
        if(name==mac::wide(screen.localizedName.UTF8String))return screen;
    return NSScreen.screens.firstObject;
}
// Only the source strip receives clicks. The rest of the widget stays transparent to input.
- (void)openCitation:(id)sender {
    if(!hud::reportUrl(link))return;
    auto url=[NSURL URLWithString:label(link)];
    if(url)[NSWorkspace.sharedWorkspace openURL:url];
}
- (void)checkPointer:(NSTimer*)sender {
    NSPoint p=NSEvent.mouseLocation;
    if(window.visible && widgetFrame && NSPointInRect(p,window.frame)){
        auto r=window.frame;
        POINT hit{int((p.x-NSMinX(r))*density),int((NSMaxY(r)-p.y)*density)};
        for(auto& row:widgetFrame->links)if(PtInRect(&row.bounds,hit)){
            if(NSEvent.pressedMouseButtons && citation.visible)return;
            auto b=row.footer();
            link=row.source.url;
            source.title=[label(row.source.title) stringByAppendingString:@"  ↗"];
            source.toolTip=label(link);
            [citation setFrame:NSMakeRect(NSMinX(r)+b.left/density,NSMaxY(r)-b.bottom/density,
                (b.right-b.left)/density,(b.bottom-b.top)/density) display:YES];
            if(!citation.visible)[citation orderFrontRegardless];
            return;
        }
    }
    [citation orderOut:nil];link.clear();
}
- (void)configure {
    ++revision;
    dirty=YES;
    NSScreen* screen=[self screen];
    display=saver?screen.frame:screen.visibleFrame;
    density=screen.backingScaleFactor;
    window.opaque=saver;
    window.backgroundColor=saver?NSColor.blackColor:NSColor.clearColor;
    window.ignoresMouseEvents=!saver;
    window.level=saver?NSScreenSaverWindowLevel:CGWindowLevelForKey(kCGDesktopWindowLevelKey)+1;
    window.collectionBehavior=NSWindowCollectionBehaviorCanJoinAllSpaces|NSWindowCollectionBehaviorStationary|
                              NSWindowCollectionBehaviorIgnoresCycle|NSWindowCollectionBehaviorFullScreenAuxiliary;
    canvas.contentsScale=density;
    window.alphaValue=saver?1:config.brightness/100.;
    [timer invalidate];
    [hoverTimer invalidate];widgetFrame.reset();[citation orderOut:nil];
    if(!saver && !browsing && !hidden && !config.fullMap){
        citation.level=window.level+1;citation.collectionBehavior=window.collectionBehavior;
        hoverTimer=[NSTimer scheduledTimerWithTimeInterval:.12 target:self selector:@selector(checkPointer:) userInfo:nil repeats:YES];
    }
    if(hidden && !saver)return;
    // Idle layouts only wake once a second. Faster ticks never trigger new network requests.
    BOOL moving=browsing || saver || config.fullMap || (config.animate && config.theme());
    timer=[NSTimer timerWithTimeInterval:moving?.04:1 target:self selector:@selector(tickTimer:) userInfo:nil repeats:YES];
    [NSRunLoop.mainRunLoop addTimer:timer forMode:NSRunLoopCommonModes];
}
- (void)startSaver {
    [settings.window makeFirstResponder:nil];
    if(saver)return;
    saver=YES;origin=NSEvent.mouseLocation;
    [self configure];
    canvas.contents=nil;
    [window setFrame:display display:YES];
    [NSApp activateIgnoringOtherApps:YES];
    [window makeKeyAndOrderFront:nil];
    [NSCursor hide];
    [self tick];
}
- (void)leaveSaver {
    if(!saver)return;
    [NSCursor unhide];
    [window orderOut:nil];
    saver=NO;
    [self configure];
    [self tick];
}
- (void)applicationDidResignActive:(NSNotification*)note {if(saver)[self leaveSaver];}
- (void)applicationDidChangeScreenParameters:(NSNotification*)note {
    if(window){[self leaveSaver];[self configure];}
}
- (void)applicationWillTerminate:(NSNotification*)note {
    if(saver)[NSCursor unhide];
    [timer invalidate];[hoverTimer invalidate];
    if(monitor)[NSEvent removeMonitor:monitor];
}
// A GUI smoke run must exercise the window server, including an actual
// switch to full screen and back, in addition to the offline PNG tests.
- (void)checkWindow {
    assert(window.isVisible && canvas.contents && !CGRectIsEmpty(canvas.bounds));
    if(testStage==1){
        assert(window.ignoresMouseEvents && !window.opaque);
        [self menuNeedsUpdate:status.menu];
        auto entry=[status.menu itemWithTitle:@"Settings…"];
        assert(entry && !entry.submenu);
        [status.menu performActionForItemAtIndex:[status.menu indexOfItem:entry]];
        testStage=2;
        fprintf(stderr,"Switching on Full size map from the running app.\n");
        [settings exerciseControls];
        assert(config.fullMap);
    }else if(testStage==2){
        assert(engine->wall && engine->wall->widget && engine->wall->survey.mapWidth>0);
        fprintf(stderr,"Received widget map. Waiting for a refreshed frame.\n");
        testStage=3;
    }else if(testStage==3){
        testStage=4;
        [self startSaver];
    }else if(testStage==4){
        assert(!window.ignoresMouseEvents && window.opaque && NSEqualRects(window.frame,display));
        assert(!config.screenSaver.fullMap && engine->wall && !engine->wall->widget);
        fprintf(stderr,"Received independent screen saver.\n");
        testStage=5;
        [self leaveSaver];
    }else if(testStage==5){
        assert(engine->wall && engine->wall->widget);
        testStage=6;
        [settings exerciseMapSwitch:NO];
    }else{
        assert(window.ignoresMouseEvents && !saver && !engine->wall);
        [settings close];
        testStage=0;
        fprintf(stderr,"Passed map, Readings, AppKit menu, full size widget map, screen saver and return to desktop.\n");
        [NSApp terminate:nil];
    }
}
- (void)redraw {
    // Present intermediate frames while panning. Only configuration or page
    // changes invalidate an entire render already in flight.
    dirty=YES;
    [self tick];
}
- (void)showWidget {
    browsing=hidden=NO;config.windowed=false;
    [map.window orderOut:nil];[self save];[settings reload];
}
- (void)showMap:(id)sender {
    browsing=YES;hidden=NO;config.windowed=true;
    [window orderOut:nil];[self save];[map present];[settings reload];
}
- (void)tickTimer:(NSTimer*)sender {[self tick];}
- (void)tick {
    if(saver){
        NSPoint mouse=NSEvent.mouseLocation;
        if(hypot(mouse.x-origin.x,mouse.y-origin.y)>3){[self leaveSaver];return;}
    }
    if(busy || (!saver && hidden) || display.size.width<64 || display.size.height<64)return;
    const bool mapping=browsing && !saver;
    if(mapping && map.window.miniaturized)return;
    busy=YES;
    const auto serial=revision;
    const bool full=saver,changed=dirty,hold=held,randomize=shuffle;
    const int requested=reveal;
    reveal=hud::Count;
    dirty=shuffle=NO;
    auto size=mapping?map.size:display.size;
    CGFloat dpi=mapping?map.window.backingScaleFactor:density;
    const int w=int(size.width*dpi),h=int(size.height*dpi);
    auto active=full?config.saverView():mapping?[map selection]:config.active();
    for(int i=0;i<hud::ReadingEnd;++i)if(!hud::macSupported(hud::Metric(i)))active.setReading(hud::Metric(i),false);
    const bool readingsPage=mapping && !active.browsingMap;
    auto camera=active.browsingMap?[map camera]:hud::ManualMap{};
    camera.dpi=dpi;
    const auto grid=full || active.browsingMap?hud::SaverFrame::gridFor(w,h):
        mapping?hud::windowView::fitReadings(w,h,int(dpi*96),active.windowDensity,active):
        hud::fitGrid({L"",{0,0,w,h},unsigned(dpi*96),true},active);
    if(mapping && !active.browsingMap){active.columns=grid.columns;active.rows=grid.rows;}
    dispatch_async(renderer,^{
        @autoreleasepool {
            auto& model=engine->model;
            if(changed)model.layout.settle(GetTickCount64());
            model.layout.held=hold;
            if(requested!=hud::Count){
                auto metric=hud::Metric(requested);
                if(hud::extra(metric))engine->board.show(model,metric,GetTickCount64());
                else model.layout.reveal(metric,GetTickCount64());
            }
            if(randomize)model.shuffleOnce(active);
            auto frame=engine->draw(active,grid,full,w,h,changed,active.browsingMap?&camera:nullptr);
            auto image=snapshot(frame,full || active.browsingMap);
            std::shared_ptr<hud::WindowFrame> data;
            if(image && !full){
                data=std::make_shared<hud::WindowFrame>();
                data->collect(*engine,frame,active);
            }
            dispatch_async(dispatch_get_main_queue(),^{
                busy=NO;
                if(image && serial==revision && mapping){
                    if(map.readings==readingsPage)[map showFrame:image data:data];
                    if(testStage<0){
                        if(testStage==-3){testStage=1;[self showWidget];}
                        else{
                            int step=-testStage;
                            --testStage;
                            [map exercise:step];
                        }
                    }
                }else if(image && serial==revision && (!hidden||saver)){
                    widgetFrame=data;
                    NSRect rect=display;
                    if(!full){
                        CGFloat width=frame.w/density,height=frame.h/density;
                        CGFloat dx=std::max<CGFloat>(0,display.size.width-width);
                        CGFloat dy=std::max<CGFloat>(0,display.size.height-height);
                        CGFloat mx=std::min<CGFloat>(dx/2,config.margin),my=std::min<CGFloat>(dy/2,config.margin);
                        rect=NSMakeRect(display.origin.x+((config.corner&1)?dx-mx:mx),
                                        display.origin.y+((config.corner&2)?my:dy-my),width,height);
                    }
                    if(!NSEqualRects(rect,window.frame))[window setFrame:rect display:NO];
                    [CATransaction begin];[CATransaction setDisableActions:YES];
                    canvas.frame=window.contentView.bounds;
                    canvas.contents=(__bridge id)image;
                    [CATransaction commit];
                    if(!window.visible)[window orderFrontRegardless];
                    if(testStage)[self checkWindow];
                }
                if(image)CGImageRelease(image);
                if(dirty && (!hidden||saver))[self tick];
            });
        }
    });
}
- (void)save {
    // A preset or category action must never start audio capture on its own.
    if(![NSUserDefaults.standardUserDefaults boolForKey:@"UseOutputSpectrum"] || mac::offline())
        config.setReading(hud::Spectrum,false);
    if(!config.on(hud::Spectrum) && !mac::offline())
        [NSUserDefaults.standardUserDefaults removeObjectForKey:@"UseOutputSpectrum"];
    [map refresh];
    if(!hud::saveConfig(hud::settingsPath(false),config)){
        NSAlert* alert=[NSAlert new];alert.messageText=@"Couldn’t save NORAD@home settings.";
        alert.informativeText=@"Your changes will last until you quit the app.";[alert runModal];
    }
    [self configure];[self tick];
}
- (void)checkUpdates {
    if(searching){NSBeep();return;}
    searching=YES;
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_UTILITY,0),^{
        @autoreleasepool {
            auto body=mac::download(L"api.github.com",L"/repos/ChrisToumanian/norad-at-home/releases?per_page=30",
                                    2*1024*1024,false,nullptr);
            NSData* data=[NSData dataWithBytes:body.data() length:body.size()];
            id list=[NSJSONSerialization JSONObjectWithData:data options:0 error:nil];
            NSString* installed=[NSBundle.mainBundle objectForInfoDictionaryKey:@"CFBundleShortVersionString"];
            NSString* latest=nil;
            if([list isKindOfClass:NSArray.class])for(NSDictionary* release in list){
                if(![release isKindOfClass:NSDictionary.class] || [release[@"draft"] boolValue] || [release[@"prerelease"] boolValue])continue;
                NSString* tag=release[@"tag_name"];
                if(![tag isKindOfClass:NSString.class] || ![tag hasPrefix:@"mac-v"])continue;
                NSString* version=[tag substringFromIndex:5];
                if([version rangeOfString:@"^[0-9]+[.][0-9]+[.][0-9]+$" options:NSRegularExpressionSearch].location==NSNotFound)continue;
                if(!latest || [latest compare:version options:NSNumericSearch]==NSOrderedAscending)latest=version;
            }
            dispatch_async(dispatch_get_main_queue(),^{
                searching=NO;
                BOOL newer=latest && [installed compare:latest options:NSNumericSearch]==NSOrderedAscending;
                NSAlert* alert=[NSAlert new];
                alert.messageText=!latest?@"Couldn’t check for Mac updates":newer?@"A Mac update is available":@"NORAD@home is up to date";
                alert.informativeText=[@"Installed version " stringByAppendingString:installed];
                if(newer){
                    [alert addButtonWithTitle:[@"View release " stringByAppendingString:latest]];
                    [alert addButtonWithTitle:@"Later"];
                }
                if([alert runModal]==NSAlertFirstButtonReturn && newer)
                    [NSWorkspace.sharedWorkspace openURL:[NSURL URLWithString:
                        [@"https://github.com/ChrisToumanian/norad-at-home/releases/tag/mac-v" stringByAppendingString:latest]]];
            });
        }
    });
}
- (void)location {
    if(searching){NSBeep();return;}
    [NSApp activateIgnoringOtherApps:YES];
    NSAlert* dialog=[NSAlert new];
    dialog.messageText=@"Find a city";
    dialog.informativeText=@"Weather, maps and nearby readings use this location.";
    NSTextField* query=[[NSTextField alloc] initWithFrame:NSMakeRect(0,0,285,24)];
    query.stringValue=label(config.place.name);
    dialog.accessoryView=query;
    [dialog addButtonWithTitle:@"Search"];[dialog addButtonWithTitle:@"Cancel"];
    dialog.window.initialFirstResponder=query;
    if([dialog runModal]!=NSAlertFirstButtonReturn || !query.stringValue.length)return;
    searching=YES;
    auto name=mac::wide(query.stringValue.UTF8String);
    auto language=config.language;
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED,0),^{
        auto result=hud::searchPlaces(name,language);
        dispatch_async(dispatch_get_main_queue(),^{
            searching=NO;
            if(saver)[self leaveSaver];
            [NSApp activateIgnoringOtherApps:YES];
            NSAlert* alert=[NSAlert new];
            if(result.matches.empty()){
                alert.messageText=@"No matches found";
                alert.informativeText=label(result.error);
                [alert runModal];return;
            }
            alert.messageText=@"Choose a location";
            NSPopUpButton* list=[[NSPopUpButton alloc] initWithFrame:NSMakeRect(0,0,340,26)];
            for(auto& place:result.matches)[list.menu addItemWithTitle:label(place.name+L" · "+place.region) action:nil keyEquivalent:@""];
            [list selectItemAtIndex:0];alert.accessoryView=list;
            [alert addButtonWithTitle:@"Use location"];[alert addButtonWithTitle:@"Cancel"];
            if([alert runModal]==NSAlertFirstButtonReturn && list.indexOfSelectedItem>=0){
                config.place=result.matches[list.indexOfSelectedItem];[self save];[settings reload];
            }
        });
    });
}
- (hud::Grid)widgetGrid {
    auto screen=[self screen];
    CGFloat scale=screen.backingScaleFactor;
    NSSize size=screen.visibleFrame.size;
    return hud::fitGrid({L"",{0,0,int(size.width*scale),int(size.height*scale)},unsigned(scale*96),true},config);
}
- (void)revealReading:(hud::Metric)metric {reveal=metric;}
- (void)openSettings:(id)sender {
    if(!settings)settings=[[HUDSettings alloc] initWithConfig:&config owner:self];
    [settings present];
}
- (BOOL)applicationShouldHandleReopen:(NSApplication*)app hasVisibleWindows:(BOOL)visible {
    if(!saver){if(browsing)[map present];else [self openSettings:nil];}
    return YES;
}
- (void)screenSaver:(id)sender {[self startSaver];}
- (void)widgetMode:(id)sender{[self showWidget];}
- (void)toggleWidget:(id)sender {
    hidden=!hidden;
    if(hidden)[window orderOut:nil];
    [self configure];[self tick];
}
- (void)holdLayout:(id)sender {held=!held;dirty=YES;[self tick];}
- (void)shuffleNow:(id)sender {shuffle=dirty=YES;[self tick];}
- (void)menuNeedsUpdate:(NSMenu*)root {
    [root removeAllItems];
    // Store selectors and a long-lived target, never a captured menu builder.
    auto item=[&](NSString* title,SEL action,NSString* key=@""){
        auto entry=[root addItemWithTitle:title action:action keyEquivalent:key];
        entry.target=self;
        return entry;
    };
    item([label(config.tr(L"Settings")) stringByAppendingString:@"…"],@selector(openSettings:),@",");
    [root addItem:NSMenuItem.separatorItem];
    item(@"Start screen saver",@selector(screenSaver:));
    if(browsing)item(@"Widget mode",@selector(widgetMode:));
    else{
        item(@"Map window",@selector(showMap:));
        item(hidden?@"Show widget":@"Hide widget",@selector(toggleWidget:));
    }
    item(@"Hold layout",@selector(holdLayout:)).state=held?NSControlStateValueOn:NSControlStateValueOff;
    item(@"Shuffle now",@selector(shuffleNow:));
    [root addItem:NSMenuItem.separatorItem];
    item(@"Quit NORAD@home",@selector(terminate:),@"q").target=NSApp;
}
@end

int main(int argc,char** argv){
    @autoreleasepool {
        setlocale(LC_CTYPE,"en_US.UTF-8");
        curl_global_init(CURL_GLOBAL_DEFAULT);
        if(argc==2 && std::string_view(argv[1])=="--test")return hud::previews();
        if(argc==2 && std::string_view(argv[1])=="--check-weather"){
            auto result=hud::forecast(hud::Config{}.place);
            fprintf(stderr,"Tokyo weather returned %zu forecast days.\n",result.weather.days.size());
            return result.weather.days.size()==7?0:1;
        }
        NSApplication* app=NSApplication.sharedApplication;
        [app setActivationPolicy:NSApplicationActivationPolicyAccessory];
        Controller* controller=[Controller new];
        app.delegate=controller;
        [app run];
    }
    return 0;
}
