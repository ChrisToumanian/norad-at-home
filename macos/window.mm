#import "window.hpp"
#import <QuartzCore/QuartzCore.h>
#include <cassert>

namespace hud {
void WindowFrame::collect(Engine& engine,Engine::Image image,const Config& c){
    width=image.w;height=image.h;
    if(!c.browsingMap){
        if(!engine.wall)links=engine.desktop.readingLinks;
        return;
    }
    // Retain interaction coordinates with the exact image presented by AppKit.
    // Keep the large geography buffers on the renderer.
    auto& src=engine.wall->picks;
    picks.marks=src.marks;picks.callouts=src.callouts;picks.links=src.links;
    picks.plot=src.plot;picks.inspector=src.inspector;picks.maxScroll=src.maxScroll;
    picks.scrollPage=src.scrollPage;picks.scrollThumb=src.scrollThumb;picks.scrollTrack=src.scrollTrack;
    picks.unit=src.unit;picks.miles=src.miles;picks.lat=src.lat;picks.lon=src.lon;
    auto utc=utcSeconds(),now=GetTickCount64();
    auto at=[&](Tick tick){return utc+(tick>now?(tick-now+999)/1000:0);};
    for(int i=0;i<ReadingEnd;++i){
        auto metric=Metric(i);
        if(!windowView::supports(metric) || !c.readingOn(metric))continue;
        bool busy=false;
        Tick due=0;
        if(extra(metric)){
            auto feed=channel(metric).feed;
            for(auto& task:engine.board.tasks)busy|=task.feed==feed && task.work.valid();
            due=engine.board.due[feed];
        }
        if(metric==Aircraft || metric==AirEmergency){
            busy=engine.airTask.valid();
            auto& air=engine.model.air;
            due=at(std::max({engine.nextFlight,air.blockedUntil,air.refreshAt>=FlightGrid::interval?
                air.refreshAt-FlightGrid::interval+FlightGrid::windowPoll:0}));
        }else if(metric==Marine){
            busy=engine.marineTask.valid() || engine.liners.pending.valid();
            auto& sea=engine.model.marine;
            due=at(std::max(sea.blockedUntil,sea.refreshAt>=MarineGrid::interval?
                sea.refreshAt-MarineGrid::interval+MarineGrid::windowPoll:0));
        }else if(metric==LaunchBar){busy=engine.launchTask.valid();due=at(engine.launches.refreshAt);}
        else if(metric==Satellites){busy=engine.satelliteTask.valid();due=engine.model.satellites.nextAt;}
        auto& text=status[metric];
        text=windowView::sources(metric);
        if(busy)text+=wstring(L" · ")+c.tr(L"Updating…");
        else if(due)text+=L" · "+windowView::estimate(c,due,utc);
    }
}
}

namespace {
NSString* stringFor(const std::wstring& s){return [NSString stringWithUTF8String:mac::utf8(s).c_str()]?:@"";}
void openSource(const std::wstring& url){
    if(!hud::reportUrl(url))return;
    NSURL* link=[NSURL URLWithString:stringFor(url)];
    if(link)[NSWorkspace.sharedWorkspace openURL:link];
}
NSButton* button(NSView* parent,NSString* text,NSRect frame,id target,SEL action){
    auto item=[NSButton buttonWithTitle:text target:target action:action];
    item.frame=frame;
    item.font=[NSFont systemFontOfSize:12];
    item.lineBreakMode=NSLineBreakByTruncatingTail;
    [parent addSubview:item];
    return item;
}
constexpr int topo=hud::ReadingEnd+1,water=topo+1;
constexpr CGFloat rail=216,bar=48;
}

@interface MapController (Input)
- (void)pointer:(NSEvent*)event;
@end
@interface FlippedView : NSView
@end
@implementation FlippedView
- (BOOL)isFlipped{return YES;}
- (void)drawRect:(NSRect)dirty {
    if(self==self.window.contentView){
        [self.window.backgroundColor setFill];NSRectFill(dirty);
        [[NSColor colorWithWhite:.13 alpha:1] setFill];NSRectFill(NSMakeRect(0,0,rail,self.bounds.size.height));
        [[NSColor colorWithWhite:.23 alpha:1] setFill];NSRectFill(NSMakeRect(rail,0,1,self.bounds.size.height));
    }
}
@end
@interface MapCanvas : FlippedView
@property(weak) MapController* delegate;
@end
@implementation MapCanvas
- (NSView*)hitTest:(NSPoint)p{return [super hitTest:p]?self:nil;}
- (BOOL)acceptsFirstResponder{return YES;}
- (void)mouseDown:(NSEvent*)e{[self.window makeFirstResponder:self];[self.delegate pointer:e];}
- (void)mouseUp:(NSEvent*)e{[self.delegate pointer:e];}
- (void)mouseDragged:(NSEvent*)e{[self.delegate pointer:e];}
- (void)scrollWheel:(NSEvent*)e{[self.delegate pointer:e];}
- (void)magnifyWithEvent:(NSEvent*)e{[self.delegate pointer:e];}
- (void)mouseMoved:(NSEvent*)e{[self.delegate pointer:e];}
- (void)updateTrackingAreas {
    [super updateTrackingAreas];
    for(NSTrackingArea* area in self.trackingAreas)[self removeTrackingArea:area];
    [self addTrackingArea:[[NSTrackingArea alloc] initWithRect:NSZeroRect
        options:NSTrackingMouseMoved|NSTrackingActiveInKeyWindow|NSTrackingInVisibleRect owner:self userInfo:nil]];
}
@end

@implementation MapController {
    __weak id<MapOwner> owner;
    hud::Config* prefs;
    hud::Engine* engine;
    dispatch_queue_t renderer,indexer;
    MapCanvas* canvas;
    NSImageView* imageView;
    NSView* hover;
    NSSegmentedControl* pages;
    NSScrollView* sidebar;
    NSSearchField* search;
    NSPopUpButton *modes,*age;
    NSSlider* density;
    NSButton* home;
    NSScrollView* matches;
    NSMutableDictionary<NSNumber*,NSButton*>* names;
    std::shared_ptr<hud::WindowFrame> frame;
    hud::Place location,origin,newsTown,dragOrigin;
    hud::ManualMap manual;
    POINT start;
    BOOL dragging,scrolling,restoring;
    int scrollStart;
    NSUInteger queryID;
    NSInteger choice;
    hud::search::Results rows;
    std::shared_ptr<hud::search::Atlas> atlas;
    hud::Place indexed;
    hud::Language indexedLanguage;
    bool indexedParks;
    hud::Tick nextAir,nextSea,nextCity;
}
- (instancetype)initWithConfig:(hud::Config*)config owner:(id<MapOwner>)delegate
                        engine:(hud::Engine*)worker queue:(dispatch_queue_t)queue {
    NSWindow* window=[[NSWindow alloc] initWithContentRect:NSMakeRect(0,0,1200,746)
        styleMask:NSWindowStyleMaskTitled|NSWindowStyleMaskResizable|NSWindowStyleMaskClosable|NSWindowStyleMaskMiniaturizable
        backing:NSBackingStoreBuffered defer:NO];
    if((self=[super initWithWindow:window])){
        prefs=config;owner=delegate;engine=worker;renderer=queue;
        indexer=dispatch_queue_create("net.zipfx.norad.search",DISPATCH_QUEUE_SERIAL);
        window.releasedWhenClosed=NO;window.title=@"NORAD@home";
        window.appearance=[NSAppearance appearanceNamed:NSAppearanceNameDarkAqua];
        window.backgroundColor=[NSColor colorWithWhite:.095 alpha:1];
        window.contentMinSize=NSMakeSize(930,528);
        window.acceptsMouseMovedEvents=YES;
        auto content=[[FlippedView alloc] initWithFrame:NSMakeRect(0,0,1200,746)];
        window.contentView=content;
        pages=[NSSegmentedControl segmentedControlWithLabels:@[@"Map",@"Readings"]
            trackingMode:NSSegmentSwitchTrackingSelectOne target:self action:@selector(switchPage:)];
        pages.selectedSegment=0;pages.frame=NSMakeRect(10,10,rail-20,28);
        [content addSubview:pages];
        modes=[[NSPopUpButton alloc] initWithFrame:NSMakeRect(9,47,rail-18,28) pullsDown:NO];
        modes.target=self;modes.action=@selector(mode:);[content addSubview:modes];
        sidebar=[[NSScrollView alloc] initWithFrame:NSMakeRect(0,84,rail,610)];
        sidebar.hasVerticalScroller=YES;sidebar.autohidesScrollers=YES;
        sidebar.drawsBackground=NO;
        sidebar.autoresizingMask=NSViewHeightSizable;
        [content addSubview:sidebar];
        int i=0;
        for(NSString* symbol in @[@"square.grid.2x2",@"display",@"gearshape"]){
            SEL actions[]={@selector(widget:),@selector(saver:),@selector(settings:)};
            NSString* titles[]={@"Widget mode",@"Screen saver",@"Settings"};
            auto item=button(content,@"",NSMakeRect(9+i*66,705,64,30),self,actions[i]);
            item.image=[NSImage imageWithSystemSymbolName:symbol accessibilityDescription:titles[i]];
            item.toolTip=titles[i++];item.autoresizingMask=NSViewMinYMargin;
        }
        search=[[NSSearchField alloc] initWithFrame:NSMakeRect(rail+10,11,230,27)];
        search.placeholderString=@"Find a place or report";
        search.delegate=self;
        [content addSubview:search];
        age=[[NSPopUpButton alloc] initWithFrame:NSMakeRect(rail+250,11,148,27) pullsDown:NO];
        for(int minutes:hud::reportMinutes)
            [age addItemWithTitle:[NSString stringWithFormat:@"Last %d %@",minutes<60?minutes:minutes/60,minutes<60?@"min":minutes==60?@"hour":@"hours"]];
        age.target=self;age.action=@selector(changeAge:);[content addSubview:age];
        auto title=[NSTextField labelWithString:@"Density"];
        title.frame=NSMakeRect(rail+412,15,58,21);[content addSubview:title];
        density=[NSSlider sliderWithValue:config->windowDensity minValue:10 maxValue:hud::maxDensity
                                 target:self action:@selector(changeDensity:)];
        density.frame=NSMakeRect(rail+470,12,100,24);
        density.continuous=NO;
    [density setAccessibilityLabel:@"Density"];
    [content addSubview:density];
        home=button(content,@"",NSMakeRect(rail+580,10,393,28),self,@selector(recenter:));
        home.autoresizingMask=NSViewWidthSizable;
        canvas=[[MapCanvas alloc] initWithFrame:NSMakeRect(rail+8,bar,1200-rail-20,746-bar-10)];
        canvas.delegate=self;
        canvas.autoresizingMask=NSViewWidthSizable|NSViewHeightSizable;
        [content addSubview:canvas];
        imageView=[[NSImageView alloc] initWithFrame:canvas.bounds];
        imageView.imageScaling=NSImageScaleAxesIndependently;
        [canvas addSubview:imageView];
        hover=[NSView new];hover.wantsLayer=YES;hover.hidden=YES;
        hover.layer.borderWidth=1.5;hover.layer.borderColor=NSColor.whiteColor.CGColor;
        [canvas addSubview:hover];
        matches=[[NSScrollView alloc] initWithFrame:NSMakeRect(rail+10,42,390,320)];
        matches.hasVerticalScroller=YES;matches.autohidesScrollers=YES;
        matches.wantsLayer=YES;matches.layer.cornerRadius=8;
        matches.hidden=YES;[content addSubview:matches];
        restoring=YES;
        NSScreen* display=NSScreen.screens.firstObject;
        for(NSScreen* s in NSScreen.screens)
            if(config->windowDisplay==mac::wide(s.localizedName.UTF8String))display=s;
        NSRect work=display.visibleFrame;
        NSRect target=NSMakeRect(work.origin.x+config->windowLeft,work.origin.y+config->windowTop,
            std::min<CGFloat>(work.size.width,config->windowWidth),std::min<CGFloat>(work.size.height,config->windowHeight));
        [window setFrame:[window constrainFrameRect:target toScreen:display] display:NO];
        if(config->windowDisplay.empty() || !NSIntersectsRect(target,work))[window center];
        restoring=NO;
        window.delegate=self;
        [self refresh];
    }
    return self;
}
- (void)present {
    [NSApp activateIgnoringOtherApps:YES];
    [self.window deminiaturize:nil];
    [self.window makeKeyAndOrderFront:nil];
    [owner redraw];
}
- (void)remember {
    if(restoring || !self.window.visible || (self.window.styleMask&NSWindowStyleMaskFullScreen))return;
    auto screen=self.window.screen;
    if(!screen)return;
    auto r=self.window.frame;
    prefs->windowDisplay=mac::wide(screen.localizedName.UTF8String);
    prefs->windowWidth=int(r.size.width);prefs->windowHeight=int(r.size.height);
    prefs->windowLeft=int(r.origin.x-screen.visibleFrame.origin.x);
    prefs->windowTop=int(r.origin.y-screen.visibleFrame.origin.y);
    hud::saveConfig(hud::settingsPath(false),*prefs);
}
- (void)windowDidResignKey:(NSNotification*)n{[self dismissSearch];}
- (void)windowDidMove:(NSNotification*)n{[self remember];}
- (void)windowDidEndLiveResize:(NSNotification*)n{[self remember];[owner redraw];}
- (void)windowDidResize:(NSNotification*)n{if(!restoring)[owner redraw];}
- (void)windowDidChangeBackingProperties:(NSNotification*)n{[owner redraw];}
- (BOOL)windowShouldClose:(NSWindow*)sender{[self dismissSearch];[owner showWidget];return NO;}
- (void)widget:(id)sender{[owner showWidget];}
- (void)saver:(id)sender{[owner screenSaver:sender];}
- (void)settings:(id)sender{[owner openSettings:sender];}
- (BOOL)readings{return pages.selectedSegment==1;}
- (NSSize)size{return canvas.bounds.size;}
- (hud::ManualMap)camera{return manual;}
- (hud::Config)selection {
    auto c=prefs->active();
    c.skin=hud::Skin::Default;c.brightness=100;c.shuffle=false;c.corner=0;
    if(self.readings){
        c.color=RGB(239,238,240);c.fullMap=false;
        c.setReading(hud::RoadCameras,false);c.setReading(hud::Roads,false);
    }else{
        c.setAllReadings(false);
        c.color=hud::orange;c.fullMap=c.browsingMap=true;
        c.windowRadius=manual.miles;
        c.windowAspect=std::max(1.,canvas.bounds.size.width-260)/std::max(1.,canvas.bounds.size.height-10);
        if(location.valid()){c.place=location;c.mapPanned=true;}
        c.newsTown=newsTown.valid()?newsTown:origin;
        for(int i=0;i<hud::ReadingEnd;++i){
            auto metric=hud::Metric(i);
            if(hud::windowView::supports(metric) && prefs->readingOn(metric) &&
               (manual.layer==hud::Count || metric==manual.layer || metric==hud::Roads))c.setReading(metric,true);
        }
    }
    return c;
}
- (void)recenter:(id)sender {
    [self dismissSearch];
    location={};newsTown={};manual.setSelection();manual.miles=hud::homeMapMiles;
    [owner redraw];
}
- (void)changeAge:(id)sender{prefs->windowMinutes=hud::reportMinutes[age.indexOfSelectedItem];[owner save];}
- (void)changeDensity:(id)sender{prefs->windowDensity=density.intValue;[owner save];}
- (void)switchPage:(id)sender {
    [self dismissSearch];manual.layer=hud::Count;manual.setSelection();
    frame.reset();imageView.image=nil;hover.hidden=YES;imageView.toolTip=nil;
    [self refresh];[owner redraw];
}
- (void)mode:(id)sender {
    auto value=modes.selectedItem.tag;
    if(value<hud::ModeCount)prefs->selectMode(hud::Mode(value));
    else if(value==100)prefs->alertsOnly=!prefs->alertsOnly;
    else if(value==101)prefs->priority=!prefs->priority;
    else if(value==102)prefs->tones=!prefs->tones;
    else prefs->setAllReadings(!prefs->anyReading());
    manual.layer=hud::Count;manual.setSelection();
    [owner save];
}
- (void)row:(id)sender {
    NSInteger key=[sender tag];
    if(key<0){
        auto group=hud::Mode(-key);
        if(NSEvent.modifierFlags&NSEventModifierFlagOption){
            bool any=false;
            for(int i=0;i<hud::ReadingEnd;i++)if(hud::windowView::belongs(group,hud::Metric(i),self.readings) &&
                hud::macSupported(hud::Metric(i)))any|=prefs->readingOn(hud::Metric(i));
            if(!self.readings && group==hud::EnvironmentMode){
                any|=prefs->topography || prefs->waterways;
                prefs->topography=prefs->waterways=!any;
            }
            for(int i=0;i<hud::ReadingEnd;i++)if(hud::windowView::belongs(group,hud::Metric(i),self.readings) &&
                hud::macSupported(hud::Metric(i)))prefs->setReading(hud::Metric(i),!any);
            manual.layer=hud::Count;
        }else prefs->windowGroups^=1u<<group;
    }else if(key==topo)prefs->topography=!prefs->topography;
    else if(key==water)prefs->waterways=!prefs->waterways;
    else{
        auto metric=hud::Metric(key);
        if(metric==hud::Spectrum && !prefs->on(metric) && !hud::confirmSpectrum()){
            [self refresh];return;
        }
        if([sender isKindOfClass:NSSwitch.class])prefs->setReading(metric,!prefs->readingOn(metric));
        else {
            prefs->setReading(metric,true);
            if(self.readings)[owner revealReading:metric];
            else{
                manual.layer=manual.layer==metric?hud::Count:metric;
                manual.setSelection();
            }
        }
    }
    [owner save];
}
- (void)refresh {
    if(origin.name!=prefs->place.name || origin.lat!=prefs->place.lat || origin.lon!=prefs->place.lon){
        origin=prefs->place;manual.startingCity=origin;
        location={};newsTown={};manual.miles=hud::homeMapMiles;manual.setSelection();
    }
    if(!prefs->readingOn(manual.layer))manual.layer=hud::Count;
    if(manual.selected.type!=hud::Count && !prefs->readingOn(manual.selected.type))manual.setSelection();
    auto tr=[&](const wchar_t* s){return stringFor(prefs->tr(s));};
    [pages setLabel:tr(L"Map") forSegment:0];[pages setLabel:tr(L"Readings") forSegment:1];
    home.title=[@"⌂  " stringByAppendingString:stringFor(origin.name)];
    home.toolTip=@"Return to the saved location (⌘0)";
    search.hidden=age.hidden=home.hidden=self.readings;
    density.intValue=prefs->windowDensity;
    density.toolTip=[NSString stringWithFormat:@"Density %d",prefs->windowDensity];
    for(int i=0;i<int(std::size(hud::reportMinutes));++i)
        if(prefs->windowMinutes==hud::reportMinutes[i])[age selectItemAtIndex:i];
    [modes removeAllItems];
    for(int i=0;i<hud::ModeCount;++i){
        [modes addItemWithTitle:tr(hud::modes[i])];
        modes.lastItem.tag=i;
    }
    [modes.menu addItem:NSMenuItem.separatorItem];
    auto option=[&](const wchar_t* text,bool checked,int key){
        [modes addItemWithTitle:[(checked?@"✓  ":@"") stringByAppendingString:tr(text)]];
        modes.lastItem.tag=key;
    };
    option(L"Alerts only",prefs->alertsOnly,100);
    option(L"Event priority",prefs->priority,101);
    option(L"Sound effects",prefs->tones,102);
    option(prefs->anyReading()?L"Clear all":L"Turn all on",false,103);
    [modes selectItemAtIndex:prefs->mode];
    auto old=sidebar.contentView.bounds.origin;
    auto list=[[FlippedView alloc] initWithFrame:NSMakeRect(0,0,sidebar.contentSize.width,1)];
    names=[NSMutableDictionary new];
    CGFloat y=0;
    for(int g=1;g<hud::ModeCount;++g){
        auto group=hud::Mode(g);
        bool open=prefs->windowGroups&(1u<<g),first=true;
        for(int i=0;i<=water;++i){
            auto metric=hud::Metric(i);
            if(i==topo || i==water){
                if(self.readings || group!=hud::EnvironmentMode)continue;
            }else if(i>=hud::ReadingEnd || !hud::windowView::belongs(group,metric,self.readings) || !hud::macSupported(metric))continue;
            if(first){
                auto header=button(list,[(open?@"▾  ":@"▸  ") stringByAppendingString:tr(hud::modes[g])],
                    NSMakeRect(9,y,rail-20,31),self,@selector(row:));
                header.tag=-g;header.bordered=NO;header.alignment=NSTextAlignmentLeft;
                header.font=[NSFont systemFontOfSize:13 weight:NSFontWeightSemibold];
                header.toolTip=@"Option-click to toggle this group";
                y+=32;first=false;
            }
            if(!open)break;
            auto title=tr(i==topo?L"Topography":i==water?L"Waterways":hud::readingName(metric));
            auto name=button(list,title,NSMakeRect(18,y,rail-75,28),self,@selector(row:));
            name.tag=i;name.bordered=NO;name.alignment=NSTextAlignmentLeft;
            if(i<hud::ReadingEnd){
                names[@(i)]=name;
                if(metric==manual.layer)name.contentTintColor=NSColor.systemOrangeColor;
            }
            auto toggle=[[NSSwitch alloc] initWithFrame:NSMakeRect(rail-55,y+2,39,23)];
            toggle.tag=i;toggle.target=self;toggle.action=@selector(row:);
            toggle.controlSize=NSControlSizeSmall;
            toggle.state=(i==topo?prefs->topography:i==water?prefs->waterways:prefs->readingOn(metric))?NSControlStateValueOn:NSControlStateValueOff;
            [toggle setAccessibilityLabel:title];
            [list addSubview:toggle];y+=29;
        }
    }
    [list setFrameSize:NSMakeSize(list.frame.size.width,std::max(y,sidebar.contentSize.height))];
    sidebar.documentView=list;[list scrollPoint:old];
}
- (void)showFrame:(CGImageRef)image data:(std::shared_ptr<hud::WindowFrame>)next {
    frame=next;
    auto size=canvas.bounds.size;
    NSRect target=canvas.bounds;
    if(self.readings){
        double scale=std::min({1./self.window.backingScaleFactor,size.width/frame->width,size.height/frame->height});
        target.size=NSMakeSize(frame->width*scale,frame->height*scale);
        target.origin.x=(size.width-target.size.width)/2;
    }
    imageView.frame=target;
    imageView.image=[[NSImage alloc] initWithCGImage:image size:target.size];
    for(auto& [metric,status]:frame->status)names[@(int(metric))].toolTip=stringFor(status);
    if(!self.readings){
        home.title=[NSString stringWithFormat:@"⌂  %@  ·  %.1f mi",stringFor(origin.name),manual.miles];
        manual.scroll=std::min(manual.scroll,frame->picks.maxScroll);
    }
}
- (void)pointer:(NSEvent*)event {
    if(!frame || NSIsEmptyRect(imageView.frame))return;
    auto pos=[canvas convertPoint:event.locationInWindow fromView:nil];
    NSRect area=imageView.frame;
    double sx=area.size.width/frame->width,sy=area.size.height/frame->height;
    POINT point{int((pos.x-area.origin.x)/sx),int((pos.y-area.origin.y)/sy)};
    auto& picks=frame->picks;
    auto type=event.type;
    if(type==NSEventTypeScrollWheel || type==NSEventTypeMagnify){
        if(self.readings)return;
        double dy=0;
        if(type==NSEventTypeMagnify)dy=event.magnification*5;
        else dy=event.scrollingDeltaY;
        if(type==NSEventTypeScrollWheel && PtInRect(&picks.inspector,point)){
            int delta=int(std::round(dy*(event.hasPreciseScrollingDeltas?1:30)*manual.dpi));
            manual.scroll=std::clamp(manual.scroll-delta,0,picks.maxScroll);
            [owner continueMotion];return;
        }else if(type==NSEventTypeScrollWheel && event.hasPreciseScrollingDeltas)dy/=65;
        manual.zoom(std::clamp(dy,-3.,3.),hud::ManualMap::limit(picks.plot.right-picks.plot.left,picks.plot.bottom-picks.plot.top));
        [owner continueMotion];return;
    }
    if(type==NSEventTypeLeftMouseDown){
        [self dismissSearch];
        start=point;dragging=NO;scrolling=PtInRect(&picks.scrollTrack,point);
        dragOrigin=location.valid()?location:origin;
        if(scrolling && !PtInRect(&picks.scrollThumb,point)){
            int delta=point.y<picks.scrollThumb.top?-picks.scrollPage:picks.scrollPage;
            manual.scroll=std::clamp(manual.scroll+delta,0,picks.maxScroll);
            [owner continueMotion];
        }
        scrollStart=manual.scroll;
        return;
    }
    if(type==NSEventTypeLeftMouseDragged){
        if(scrolling){
            int span=picks.scrollTrack.bottom-picks.scrollTrack.top-picks.scrollThumb.bottom+picks.scrollThumb.top;
            if(span>0)manual.scroll=std::clamp(scrollStart+MulDiv(point.y-start.y,picks.maxScroll,span),0,picks.maxScroll);
        }else if(PtInRect(&picks.plot,start)){
            if(!dragging && std::hypot(start.x-point.x,point.y-start.y)<4/sx)return;
            dragging=YES;
            double factor=2*manual.miles/(picks.plot.bottom-picks.plot.top);
            location=hud::offsetPlace(dragOrigin,(start.x-point.x)*factor,(point.y-start.y)*factor);
        }else return;
        [owner continueMotion];return;
    }
    if(type==NSEventTypeLeftMouseUp && (dragging || scrolling)){dragging=scrolling=NO;return;}
    auto hit=picks.nearest(point.x,point.y,std::max(6.f,picks.unit*10));
    std::wstring url;
    RECT box{};
    for(auto& item:frame->links)if(PtInRect(&item.bounds,point)){url=item.source.url;box=item.bounds;break;}
    for(auto& item:picks.links)if(PtInRect(&item.first,point)){url=item.second;box=item.first;break;}
    if(type==NSEventTypeMouseMoved){
        hover.hidden=!hit && url.empty();
        if(!url.empty()){
            hover.layer.cornerRadius=4;
            hover.frame=NSMakeRect(area.origin.x+box.left*sx,box.top*sy,(box.right-box.left)*sx,(box.bottom-box.top)*sy);
            imageView.toolTip=stringFor(url);
        }else if(hit){
            hover.layer.cornerRadius=9;
            hover.frame=NSMakeRect(hit->x*sx-9,hit->y*sy-9,18,18);
            imageView.toolTip=stringFor(hit->key.name);
        }else imageView.toolTip=nil;
        [(hover.hidden?NSCursor.arrowCursor:NSCursor.pointingHandCursor) set];
    }else if(type==NSEventTypeLeftMouseUp){
        if(!url.empty()){if(PtInRect(&box,start))openSource(url);return;}
        if(!self.readings && (hit || PtInRect(&picks.plot,point))){
            manual.setSelection(hit && !(manual.selected==hit->key)?hit->key:hud::MapKey{});
            [owner redraw];
        }
    }
}
- (void)dismissSearch {
    ++queryID;rows.clear();matches.hidden=YES;search.stringValue=@"";
}
- (void)choose:(NSButton*)item {
    if(item.tag<0 || size_t(item.tag)>=rows.size())return;
    auto& result=rows[item.tag];
    if(result.key.type!=hud::Count && !prefs->readingOn(result.key.type))return;
    if(manual.layer!=result.key.type)manual.layer=hud::Count;
    if(result.kind==hud::search::City)newsTown=result.place;
    hud::search::center(manual,location,result,frame?frame->picks:hud::MapPicks{});
    [self dismissSearch];[self.window makeFirstResponder:canvas];[self refresh];[owner redraw];
}
- (void)listResults:(BOOL)loading {
    auto list=[[FlippedView alloc] initWithFrame:NSMakeRect(0,0,370,1)];
    int y=4;
    choice=std::clamp<NSInteger>(choice,0,std::max(0,int(rows.size())-1));
    for(int i=0;i<int(rows.size());++i){
        auto& result=rows[i];
        auto name=result.place.name;
        if(!result.place.region.empty())name+=L"  ·  "+result.place.region;
        if(result.key.type!=hud::Count)name+=L"  ·  "+std::wstring(prefs->tr(hud::readingName(result.key.type)));
        auto item=button(list,stringFor(name),NSMakeRect(7,y,357,30),self,@selector(choose:));
        item.tag=i;item.bordered=NO;item.alignment=NSTextAlignmentLeft;item.toolTip=item.title;
        if(i==choice)item.contentTintColor=NSColor.systemOrangeColor;
        y+=31;
    }
    if(rows.empty() || loading){
        auto note=[NSTextField labelWithString:loading?@"Searching…":@"No matching reports or places"];
        note.frame=NSMakeRect(12,y+4,348,24);[list addSubview:note];y+=31;
    }
    [list setFrameSize:NSMakeSize(370,y+4)];
    [matches setFrameSize:NSMakeSize(390,std::min(264,y+4))];
    matches.documentView=list;matches.hidden=NO;
    [list scrollRectToVisible:NSMakeRect(0,4+31*choice,360,31)];
}
- (void)controlTextDidChange:(NSNotification*)note {
    auto serial=++queryID;
    auto query=mac::wide(search.stringValue.UTF8String);
    if(query.size()>96)query.resize(96);
    rows.clear();choice=0;
    if(hud::search::fold(query).empty()){matches.hidden=YES;return;}
    [self listResults:YES];
    auto c=[self selection];
    for(int i=0;i<hud::ReadingEnd;i++)
        if(hud::windowView::supports(hud::Metric(i)))c.setReading(hud::Metric(i),prefs->readingOn(hud::Metric(i)));
    // Local matches appear first. Late replies cannot reopen dismissed results.
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW,100*NSEC_PER_MSEC),dispatch_get_main_queue(),^{
        if(queryID!=serial)return;
        dispatch_async(renderer,^{
            auto hits=hud::search::reports(engine->model,c,query,engine->wall?engine->wall->survey.manual.recent:nullptr);
            dispatch_async(indexer,^{
                if(!atlas || indexed.lat!=c.place.lat || indexed.lon!=c.place.lon ||
                   indexedLanguage!=c.language || indexedParks!=c.on(hud::Parks)){
                    atlas=std::make_shared<hud::search::Atlas>();
                    indexed=c.place;indexedLanguage=c.language;indexedParks=c.on(hud::Parks);
                    hud::search::addPlaces(*atlas,indexed);
                    if(indexedParks)hud::search::addParks(*atlas,c.language);
                }
                auto local=hits;
                hud::search::combine(local,hud::search::catalog(query,c));
                hud::search::combine(local,hud::search::localPlaces(*atlas,c.place,query));
                dispatch_async(dispatch_get_main_queue(),^{
                    if(serial!=queryID)return;
                    hud::search::combine(rows,local);
                    [self listResults:NO];
                });
            });
        });
    });
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW,650*NSEC_PER_MSEC),dispatch_get_main_queue(),^{
        if(queryID!=serial)return;
        auto place=hud::search::cityQuery(query);
        auto request=hud::search::lookup(query,c);
        auto now=GetTickCount64();
        auto& limit=request.type==hud::Aircraft?nextAir:nextSea;
        bool cities=!place.empty() && now>=nextCity;
        bool reports=request.type!=hud::Count && now>=limit && place.find(L',')==std::wstring::npos &&
            std::none_of(rows.begin(),rows.end(),[](auto& r){return !r.rank && r.kind!=hud::search::Catalog;});
        if(!reports && !cities)return;
        if(cities)nextCity=now+800;
        if(reports)limit=now+(request.type==hud::Aircraft?10000:12000);
        auto budget=engine->budget;
        [self listResults:YES];
        for(bool city:{true,false}){
            if(city?!cities:!reports)continue;
            dispatch_async(dispatch_get_global_queue(QOS_CLASS_UTILITY,0),^{
                auto result=city?hud::search::cities(place,c.language):hud::search::fetch(request,c,budget);
                dispatch_async(dispatch_get_main_queue(),^{
                    auto& next=city?nextCity:request.type==hud::Aircraft?nextAir:nextSea;
                    next=std::max(next,GetTickCount64()+1000ull*result.retry);
                    if(queryID!=serial)return;
                    auto previous=rows.empty()?hud::search::Result{}:rows[choice];
                    hud::search::combine(rows,result.results);
                    if(choice>0)for(size_t i=0;i<rows.size();++i)
                        if(rows[i].key==previous.key && rows[i].place.name==previous.place.name)choice=i;
                    [self listResults:NO];
                });
            });
        }
    });
}
- (BOOL)key:(NSEvent*)event {
    if(event.window!=self.window)return NO;
    auto code=event.keyCode;
    if(event.modifierFlags&NSEventModifierFlagCommand){
        auto k=event.charactersIgnoringModifiers.lowercaseString;
        if([k isEqual:@"f"] && !self.readings){[self.window makeFirstResponder:search];[search selectText:nil];return YES;}
        if([k isEqual:@"0"]){[self recenter:nil];return YES;}
        if([k isEqual:@"w"]){[self.window performClose:nil];return YES;}
        if([k isEqual:@","]){[owner openSettings:nil];return YES;}
    }
    if(code==53){
        if(!matches.hidden){[self dismissSearch];[self.window makeFirstResponder:canvas];}
        else{manual.setSelection();manual.layer=hud::Count;[self refresh];[owner redraw];}
        return YES;
    }
    if(!matches.hidden){
        if(code==125 || code==126){choice+=code==125?1:-1;[self listResults:NO];return YES;}
        if((code==36 || code==76) && !rows.empty()){
            auto item=[NSButton new];item.tag=choice;[self choose:item];return YES;
        }
    }
    if(frame && (code==116 || code==121)){
        auto& picks=frame->picks;
        manual.scroll=std::clamp(manual.scroll+(code==116?-1:1)*picks.scrollPage,0,picks.maxScroll);
        [owner redraw];return YES;
    }
    return NO;
}
- (void)exercise:(int)stage {
    assert(frame && imageView.image && self.window.visible);
    auto view=self.window.contentView;
    [self.window displayIfNeeded];
    auto rep=[view bitmapImageRepForCachingDisplayInRect:view.bounds];
    [view cacheDisplayInRect:view.bounds toBitmapImageRep:rep];
    auto data=[rep representationUsingType:NSBitmapImageFileTypePNG properties:@{}];
    assert([data writeToFile:(stage==1?@"build/previews/window-map.png":@"build/previews/window-readings.png") atomically:YES]);
    if(stage==1){
        assert(!self.readings && frame->picks.plot.right>0);
        hud::search::Atlas local;
        hud::search::addPlaces(local,origin);
        rows=hud::search::localPlaces(local,origin,L"London");
        assert(!rows.empty());
        auto first=[NSButton new];first.tag=0;[self choose:first];
        auto view=[self selection];
        assert(view.mapPanned && view.place.name!=origin.name && prefs->place.name==origin.name);
        [self recenter:nil];
        assert(![self selection].mapPanned);
        fprintf(stderr,"Passed local map search, selection and home.\n");
        pages.selectedSegment=1;[self switchPage:nil];
    }else{
        assert(self.readings);
        pages.selectedSegment=0;[self switchPage:nil];
    }
}
@end
