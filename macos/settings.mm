#import "settings.hpp"
#import "engine.hpp"
#import <QuartzCore/QuartzCore.h>
#import <ServiceManagement/ServiceManagement.h>
#include <cassert>

// Lay out controls from the top down. A flipped document also starts the
// Readings scroll view at the first category, regardless of content height.
@interface HUDPage : NSView
@end
@implementation HUDPage
- (BOOL)isFlipped {return YES;}
- (void)drawRect:(NSRect)dirty {
    // The native window normally supplies this backing. Paint it in the
    // root view as well so saved previews have the same contrast.
    if(self==self.window.contentView){
        [self.window.backgroundColor setFill];
        NSRectFill(dirty);
    }
}
@end

namespace {
enum Tab { General, Appearance, Readings, Traffic };
enum Action {
    FullMap=1, Highlights, HighlightStep, Shuffle, Pace, Animate, Language,
    Units, Utc, Login, City, Tones, Priority, PublicIp, EnergyRate,
    Skin, Tint, ResetColor, Brightness, Decoration, Display, Corner, Margin,
    Columns, Rows, Scale, Mode, All, Gov, Ships, Starlink, Norad, AirMap,
    SeaMap, SatMap, SpaceX, Radius, HideEmpty, Search,
    Reading=100, Lock=Reading+hud::ReadingEnd, Show=Lock+hud::ReadingEnd
};
NSString* text(const std::wstring& value){
    return [NSString stringWithUTF8String:mac::utf8(value).c_str()]?:@"";
}
NSColor* tint(COLORREF value){
    return [NSColor colorWithSRGBRed:GetRValue(value)/255. green:GetGValue(value)/255.
                               blue:GetBValue(value)/255. alpha:1];
}
NSTextField* caption(NSView* view,NSString* title,CGFloat x,CGFloat y,CGFloat width,
                     bool heading=false){
    auto field=[NSTextField labelWithString:title];
    field.font=[NSFont systemFontOfSize:13 weight:heading?NSFontWeightSemibold:NSFontWeightRegular];
    field.frame=NSMakeRect(x,y,width,19);
    field.lineBreakMode=NSLineBreakByTruncatingTail;
    if(field.intrinsicContentSize.width>width)field.toolTip=title;
    [view addSubview:field];
    return field;
}
NSView* card(NSView* parent,CGFloat x,CGFloat y,CGFloat width,CGFloat height){
    auto panel=[[HUDPage alloc] initWithFrame:NSMakeRect(x,y,width,height)];
    panel.wantsLayer=YES;
    panel.layer.cornerRadius=10;
    panel.layer.backgroundColor=[NSColor colorWithWhite:1 alpha:.055].CGColor;
    panel.layer.borderColor=[NSColor colorWithWhite:1 alpha:.085].CGColor;
    panel.layer.borderWidth=1;
    [parent addSubview:panel];
    return panel;
}
void divider(NSView* parent,CGFloat y){
    NSBox* line=[[NSBox alloc] initWithFrame:NSMakeRect(14,y,parent.bounds.size.width-28,1)];
    line.boxType=NSBoxSeparator;
    [parent addSubview:line];
}
void section(NSView* parent,const char* symbol,NSString* title,int x,int y){
    auto icon=[NSImageView imageViewWithImage:[NSImage imageWithSystemSymbolName:
               [NSString stringWithUTF8String:symbol] accessibilityDescription:nil]];
    icon.frame=NSMakeRect(x,y,18,18);
    icon.contentTintColor=NSColor.systemOrangeColor;
    [parent addSubview:icon];
    caption(parent,title,x+25,y+1,272,true);
}
bool fileSource(hud::Metric metric){
    switch(metric){
        case hud::GpuWatts:case hud::CpuWatts:case hud::Vram:case hud::Health:
        case hud::LocalAI:case hud::PcPower:case hud::EnergyUse:case hud::PowerCost:return true;
        default:return false;
    }
}
}

@implementation HUDSettings {
    __weak id<HUDSettingsOwner> owner;
    hud::Config* c;
    NSSegmentedControl* tabs;
    HUDPage* page;
    NSScrollView* scroll;
    NSSearchField* search;
    NSTextField* count;
    NSStepper* step;
    NSSwitch* fullMap;
    NSButton* bulk;
    BOOL allEnabled;
    NSPopUpButton* skinPicker;
}
- (instancetype)initWithConfig:(hud::Config*)config owner:(id<HUDSettingsOwner>)delegate {
    NSWindow* panel=[[NSWindow alloc] initWithContentRect:NSMakeRect(0,0,696,548)
        styleMask:NSWindowStyleMaskTitled|NSWindowStyleMaskClosable|NSWindowStyleMaskMiniaturizable
        backing:NSBackingStoreBuffered defer:NO];
    if((self=[super initWithWindow:panel])){
        c=config;owner=delegate;
        panel.releasedWhenClosed=NO;
        panel.appearance=[NSAppearance appearanceNamed:NSAppearanceNameDarkAqua];
        panel.collectionBehavior=NSWindowCollectionBehaviorMoveToActiveSpace;
        panel.titlebarAppearsTransparent=YES;
        panel.titleVisibility=NSWindowTitleHidden;
        panel.backgroundColor=[NSColor colorWithSRGBRed:.102 green:.111 blue:.126 alpha:1];
        auto content=[[HUDPage alloc] initWithFrame:NSMakeRect(0,0,696,548)];
        panel.contentView=content;
        auto brand=caption(content,@"NORAD@home",24,10,180,true);
        brand.font=[NSFont systemFontOfSize:20 weight:NSFontWeightBold];
        brand.frame=NSMakeRect(24,7,180,29);
        auto name=[[NSMutableAttributedString alloc] initWithAttributedString:brand.attributedStringValue];
        [name addAttribute:NSForegroundColorAttributeName value:NSColor.systemOrangeColor range:NSMakeRange(5,5)];
        brand.attributedStringValue=name;
        tabs=[NSSegmentedControl segmentedControlWithLabels:@[@"",@"",@"",@""]
                trackingMode:NSSegmentSwitchTrackingSelectOne target:self action:@selector(tabChanged:)];
        tabs.frame=NSMakeRect(204,5,470,30);
        tabs.segmentStyle=NSSegmentStyleRounded;
        tabs.selectedSegment=General;
        [content addSubview:tabs];
        [panel center];
    }
    return self;
}
- (NSString*)tr:(const wchar_t*)key {return text(c->tr(key));}
- (void)present {
    [self reload];
    [NSApp activateIgnoringOtherApps:YES];
    [self showWindow:nil];
    [self.window makeKeyAndOrderFront:nil];
}
- (void)tabChanged:(id)sender {
    [self.window makeFirstResponder:nil];
    [self reload];
}
- (void)reload {
    self.window.title=[@"NORAD@home · " stringByAppendingString:[self tr:L"Settings"]];
    int i=0;
    for(auto title:{L"General",L"Appearance",L"Readings",L"Traffic"})
        [tabs setLabel:[self tr:title] forSegment:i++];
    [page removeFromSuperview];
    scroll=nil;search=nil;count=nil;step=nil;fullMap=nil;bulk=nil;skinPicker=nil;
    page=[[HUDPage alloc] initWithFrame:NSMakeRect(24,52,648,476)];
    [self.window.contentView addSubview:page];
    switch(tabs.selectedSegment){
        case General:[self general];break;
        case Appearance:[self appearance];break;
        case Readings:[self readings];break;
        case Traffic:[self traffic];break;
    }
}
- (void)add:(NSControl*)sender to:(NSView*)view key:(NSInteger)key label:(NSString*)title {
    sender.tag=key;
    sender.target=self;
    sender.action=@selector(change:);
    [sender setAccessibilityLabel:title];
    [view addSubview:sender];
}
- (NSSwitch*)toggle:(NSView*)view y:(int)y title:(const wchar_t*)name key:(NSInteger)key on:(BOOL)on {
    auto title=[self tr:name];
    CGFloat w=view.bounds.size.width;
    caption(view,title,14,y+10,w-78);
    auto toggle=[[NSSwitch alloc] initWithFrame:NSMakeRect(w-55,y+7,42,24)];
    toggle.state=on?NSControlStateValueOn:NSControlStateValueOff;
    [self add:toggle to:view key:key label:title];
    return toggle;
}
- (NSPopUpButton*)choice:(NSView*)view y:(int)y title:(const wchar_t*)name key:(NSInteger)key {
    auto title=[self tr:name];
    CGFloat w=view.bounds.size.width;
    caption(view,title,14,y+10,w-184);
    auto popup=[[NSPopUpButton alloc] initWithFrame:NSMakeRect(w-165,y+5,155,28) pullsDown:NO];
    [self add:popup to:view key:key label:title];
    return popup;
}
- (NSButton*)button:(NSView*)view rect:(NSRect)rect title:(NSString*)title key:(NSInteger)key {
    auto button=[NSButton buttonWithTitle:title target:nil action:nil];
    button.frame=rect;
    button.lineBreakMode=NSLineBreakByTruncatingTail;
    [self add:button to:view key:key label:title];
    return button;
}
- (void)general {
    section(page,"map",@"Widget and screen saver",0,0);
    auto map=card(page,0,26,648,76);
    fullMap=[self toggle:map y:1 title:L"Full size map" key:FullMap on:c->fullMap];
    caption(map,@"Use the entire widget and screen saver for one map.",14,43,345).textColor=NSColor.secondaryLabelColor;
    caption(map,c->language==hud::Language::English?@"Highlights per reading":[self tr:L"Per reading"],360,43,169).alignment=NSTextAlignmentRight;
    count=[[NSTextField alloc] initWithFrame:NSMakeRect(540,39,52,24)];
    count.alignment=NSTextAlignmentCenter;
    [(NSTextFieldCell*)count.cell setSendsActionOnEndEditing:YES];
    count.font=[NSFont monospacedDigitSystemFontOfSize:13 weight:NSFontWeightRegular];
    count.integerValue=c->mapStopLimit();
    count.toolTip=@"Highlights per category (1–64)";
    [self add:count to:map key:Highlights label:count.toolTip];
    step=[[NSStepper alloc] initWithFrame:NSMakeRect(596,37,22,28)];
    step.minValue=1;step.maxValue=hud::mapFeedLimit;step.integerValue=count.integerValue;
    step.valueWraps=NO;
    [self add:step to:map key:HighlightStep label:count.toolTip];

    section(page,"location",[self tr:L"Location"],0,119);
    auto place=card(page,0,145,315,155);
    [self button:place rect:NSMakeRect(8,5,299,30) title:[text(c->place.name) stringByAppendingString:@"…"] key:City];
    divider(place,39);
    auto language=[self choice:place y:40 title:L"Language" key:Language];
    for(auto& locale:hud::locales)[language addItemWithTitle:text(locale.name)];
    [language selectItemAtIndex:NSInteger(c->language)];
    auto units=[self choice:place y:78 title:L"Temperature" key:Units];
    [units addItemsWithTitles:@[@"°C",@"°F"]];
    [units selectItemAtIndex:c->fahrenheit];
    [self toggle:place y:116 title:L"Use UTC (Zulu)" key:Utc on:c->useUtc];

    section(page,"arrow.triangle.2.circlepath",[self tr:L"Shuffle sections"],333,119);
    auto rotation=card(page,333,145,315,155);
    auto pace=[self choice:rotation y:1 title:L"Switching pace" key:Pace];
    for(int seconds:hud::switchIntervals){
        [pace addItemWithTitle:seconds<60?[NSString stringWithFormat:@"%d s",seconds]:
                                      [NSString stringWithFormat:@"%d min",seconds/60]];
        if(seconds==c->switchSeconds)[pace selectItemAtIndex:pace.numberOfItems-1];
    }
    [self toggle:rotation y:39 title:L"Automatic shuffle" key:Shuffle on:c->shuffle];
    [self toggle:rotation y:77 title:L"Animations" key:Animate on:c->animate];
    [self toggle:rotation y:115 title:L"Event priority" key:Priority on:c->priority];

    section(page,"gearshape",[self tr:L"System"],0,316);
    auto system=card(page,0,342,315,119);
    auto login=SMAppService.mainAppService.status;
    [self toggle:system y:2 title:L"Run at startup" key:Login
               on:login==SMAppServiceStatusEnabled || login==SMAppServiceStatusRequiresApproval];
    [self toggle:system y:40 title:L"Sound effects" key:Tones on:c->tones];
    [self toggle:system y:78 title:L"Show public IP" key:PublicIp on:c->publicIp];
    section(page,"bolt",[self tr:L"Infrastructure"],333,316);
    auto energy=card(page,333,342,315,119);
    caption(energy,@"Electricity rate",14,13,150,true);
    caption(energy,@"USD per kWh  ·  power.csv",14,39,277).textColor=NSColor.secondaryLabelColor;
    [self button:energy rect:NSMakeRect(8,72,299,30) title:[NSString stringWithFormat:@"$%.6g …",c->energyRate] key:EnergyRate];
}

- (void)slider:(NSView*)view y:(int)y title:(const wchar_t*)name key:(NSInteger)key value:(int)value {
    auto label=[self tr:name];
    bool level=key==Brightness,margin=key==Margin;
    NSString* suffix=level?@"%":margin?@" px":@"×";
    caption(view,label,14,y,194);
    auto readout=caption(view,[NSString stringWithFormat:@"%d%@",value,suffix],212,y,88);
    readout.font=[NSFont monospacedDigitSystemFontOfSize:13 weight:NSFontWeightMedium];
    readout.alignment=NSTextAlignmentRight;
    readout.tag=1000+key;
    auto slider=[NSSlider sliderWithValue:value minValue:level?20:margin?0:1
                                maxValue:level?100:margin?120:hud::maxGrid target:nil action:nil];
    slider.frame=NSMakeRect(12,y+23,291,27);
    slider.trackFillColor=NSColor.systemOrangeColor;
    if(!level && !margin){
        slider.numberOfTickMarks=hud::maxGrid;
        slider.allowsTickMarkValuesOnly=YES;
    }
    [self add:slider to:view key:key label:label];
}
- (void)appearance {
    section(page,"paintpalette",[self tr:L"Appearance"],0,0);
    auto theme=card(page,0,26,315,205);
    skinPicker=[self choice:theme y:3 title:L"Skin" key:Skin];
    for(auto& skin:hud::skins())[skinPicker addItemWithTitle:text(skin.name)];
    [skinPicker selectItemAtIndex:c->skin];
    caption(theme,[self tr:L"Primary color"],14,55,136);
    NSColorWell* well=[[NSColorWell alloc] initWithFrame:NSMakeRect(152,49,47,28)];
    well.color=tint(c->color);
    [self add:well to:theme key:Tint label:[self tr:L"Primary color"]];
    [self button:theme rect:NSMakeRect(201,48,105,30) title:[self tr:L"Reset"] key:ResetColor];
    divider(theme,87);
    [self slider:theme y:100 title:L"Brightness" key:Brightness value:c->brightness];
    [self toggle:theme y:160 title:L"Decorative Japanese text" key:Decoration on:c->decorativeJapanese];

    section(page,"display",[self tr:L"Monitor"],333,0);
    auto screen=card(page,333,26,315,205);
    auto displays=[self choice:screen y:3 title:L"Monitor" key:Display];
    [displays addItemWithTitle:[self tr:L"Primary display"]];
    for(NSScreen* monitor in NSScreen.screens){
        auto item=[displays.menu addItemWithTitle:monitor.localizedName action:nil keyEquivalent:@""];
        item.representedObject=monitor.localizedName;
        if(mac::wide(monitor.localizedName.UTF8String)==c->monitor)[displays selectItem:item];
    }
    auto corners=[self choice:screen y:45 title:L"Anchor corner" key:Corner];
    for(auto corner:hud::corners)[corners addItemWithTitle:[self tr:corner]];
    [corners selectItemAtIndex:c->corner];
    auto scale=[self choice:screen y:86 title:L"HUD size" key:Scale];
    for(auto size:hud::scales){
        [scale addItemWithTitle:[NSString stringWithFormat:@"%d%%  ·  %d px",size,320*size/100]];
        if(size==c->scale)[scale selectItemAtIndex:scale.numberOfItems-1];
    }
    [self slider:screen y:139 title:L"Edge margin" key:Margin value:c->margin];

    section(page,"square.grid.2x2",@"Widget grid",0,250);
    auto grid=card(page,0,276,648,112);
    [self slider:grid y:23 title:L"Width" key:Columns value:c->columns];
    auto second=[[HUDPage alloc] initWithFrame:NSMakeRect(333,0,315,112)];
    [grid addSubview:second];
    [self slider:second y:23 title:L"Height" key:Rows value:c->rows];
    caption(page,@"The grid fits the available space on your display. Full size map uses the same footprint.",
            4,410,640).textColor=NSColor.secondaryLabelColor;
}
- (void)traffic {
    section(page,"airplane",[self tr:L"Aircraft"],0,0);
    auto air=card(page,0,26,315,91);
    [self toggle:air y:7 title:L"Air traffic map" key:AirMap on:c->aircraftMap];
    [self toggle:air y:45 title:L"Government aircraft only" key:Gov on:c->governmentAircraftOnly];
    section(page,"ferry",[self tr:L"Marine"],333,0);
    auto sea=card(page,333,26,315,91);
    [self toggle:sea y:7 title:L"Marine traffic map" key:SeaMap on:c->marineMap];
    [self toggle:sea y:45 title:L"Hide stationary vessels" key:Ships on:c->hideStationary];

    section(page,"antenna.radiowaves.left.and.right",[self tr:L"Satellites"],0,139);
    auto satellites=card(page,0,165,315,130);
    [self toggle:satellites y:7 title:L"Satellite map" key:SatMap on:c->satelliteMap];
    [self toggle:satellites y:45 title:L"Hide Starlink" key:Starlink on:c->hideStarlink];
    [self toggle:satellites y:83 title:L"Hide NORAD satellites" key:Norad on:c->hideNorad];
    section(page,"flame",[self tr:L"Launches"],333,139);
    auto launches=card(page,333,165,315,130);
    auto radius=[self choice:launches y:7 title:L"Launch radius" key:Radius];
    for(int miles:hud::launchRadii){
        [radius addItemWithTitle:[NSString stringWithFormat:@"%d mi",miles]];
        if(miles==c->launchRadius)[radius selectItemAtIndex:radius.numberOfItems-1];
    }
    [self toggle:launches y:45 title:L"SpaceX only" key:SpaceX on:c->spaceXOnly];
    [self toggle:launches y:83 title:L"Hide when empty" key:HideEmpty on:c->hideEmptyLaunches];
    section(page,"location",[self tr:L"Current location"],0,318);
    auto location=card(page,0,344,648,105);
    caption(location,text(c->place.name),14,14,343,true);
    [self button:location rect:NSMakeRect(385,7,252,32) title:[self tr:L"Change location"] key:City];
    auto note=[NSTextField wrappingLabelWithString:[self tr:L"Weather, launches, aircraft, satellites and vessels share this location."]];
    note.frame=NSMakeRect(14,50,615,44);
    note.textColor=NSColor.secondaryLabelColor;
    [location addSubview:note];
}
- (void)readings {
    auto mode=[self choice:card(page,0,0,315,41) y:1 title:L"Operating mode" key:Mode];
    for(auto name:hud::modes)[mode addItemWithTitle:[self tr:name]];
    [mode selectItemAtIndex:c->mode];
    search=[[NSSearchField alloc] initWithFrame:NSMakeRect(331,8,181,26)];
    search.placeholderString=[self tr:L"Readings"];
    search.sendsSearchStringImmediately=YES;
    [self add:search to:page key:Search label:search.placeholderString];
    bulk=[self button:page rect:NSMakeRect(516,5,137,30) title:@"" key:All];
    scroll=[[NSScrollView alloc] initWithFrame:NSMakeRect(0,52,648,389)];
    scroll.drawsBackground=NO;
    scroll.hasVerticalScroller=YES;
    scroll.autohidesScrollers=YES;
    [page addSubview:scroll];
    [self refreshReadings:NO];
    auto note=caption(page,@"Lock a reading to keep it in the layout. CSV readings need a local data file.",1,452,646);
    note.textColor=NSColor.secondaryLabelColor;
}
- (void)refreshReadings:(BOOL)keepPosition {
    NSPoint origin=keepPosition?scroll.contentView.bounds.origin:NSZeroPoint;
    bool all=true;
    int y=0,w=int(scroll.contentSize.width)-4;
    auto list=[[HUDPage alloc] initWithFrame:NSMakeRect(0,0,w,1)];
    auto query=search.stringValue;
    for(int group=1;group<hud::ModeCount;++group){
        NSString* category=[self tr:hud::modes[group]];
        int n=0;
        NSView* block=nil;
        for(int i=0;i<hud::ReadingEnd;++i){
            auto metric=hud::Metric(i);
            if(metric==hud::Count || metric==hud::EndMetric)continue;
            int barGroup=metric==hud::LaunchBar?hud::SpaceMode:hud::SystemMode;
            if(metric>hud::EndMetric?group!=barGroup:!hud::inMode(hud::Mode(group),metric))continue;
            bool supported=hud::macSupported(metric);
            bool on=supported && c->readingOn(metric);
            if(supported && !on)all=false;
            NSString* name=[self tr:hud::readingName(metric)];
            auto alias=metric==hud::Aircraft?[self tr:L"Aircraft"]:metric==hud::Satellites?[self tr:L"Satellites"]:@"";
            if(query.length && ![name localizedCaseInsensitiveContainsString:query] &&
               ![category localizedCaseInsensitiveContainsString:query] &&
               ![alias localizedCaseInsensitiveContainsString:query])continue;
            if(!block){
                caption(list,category,2,y+4,w-4,true).textColor=NSColor.systemOrangeColor;
                y+=28;
                block=card(list,0,y,w,1);
            }
            int x=8+(n%2)*(w/2),row=6+(n/2)*35;
            if(!supported)name=[name stringByAppendingString:@"  ·  unavailable"];
            else if(fileSource(metric))name=[name stringByAppendingString:@"  ·  CSV"];
            auto title=[self button:block rect:NSMakeRect(x+3,row+2,w/2-98,29) title:name key:Show+i];
            title.bordered=NO;
            title.alignment=NSTextAlignmentLeft;
            title.enabled=supported;
            title.toolTip=name;
            auto pin=[NSButton buttonWithImage:[NSImage imageWithSystemSymbolName:c->locks[i]?@"lock.fill":@"lock.open"
                                      accessibilityDescription:nil] target:nil action:nil];
            pin.frame=NSMakeRect(x+w/2-93,row+4,26,25);
            pin.bordered=NO;
            pin.enabled=on;
            pin.contentTintColor=c->locks[i]?NSColor.systemOrangeColor:NSColor.secondaryLabelColor;
            pin.toolTip=[(c->locks[i]?@"Unlock ":@"Lock ") stringByAppendingString:name];
            [self add:pin to:block key:Lock+i label:pin.toolTip];
            auto onOff=[[NSSwitch alloc] initWithFrame:NSMakeRect(x+w/2-61,row+4,42,24)];
            onOff.state=on?NSControlStateValueOn:NSControlStateValueOff;
            onOff.enabled=supported;
            [self add:onOff to:block key:Reading+i label:name];
            ++n;
        }
        if(block){
            int h=11+((n+1)/2)*35;
            [block setFrameSize:NSMakeSize(w,h)];
            y+=h+12;
        }
    }
    if(!y)caption(list,@"No matching readings",5,12,w-10);
    bulk.title=[self tr:all?L"Clear all":L"Turn all on"];
    allEnabled=all;
    [list setFrameSize:NSMakeSize(w,std::max<CGFloat>(y,scroll.contentSize.height))];
    scroll.documentView=list;
    [list scrollPoint:origin];
}

// AppKit keeps the control's integer tag. No delayed action depends on
// a local variable from the method that originally built the window.
- (void)change:(NSControl*)sender {
    NSInteger key=sender.tag;
    if(key==Search){[self refreshReadings:NO];return;}
    if(key>=Reading){
        // Clicking the name enables a reading, then pins or unpins it.
        // Turning a reading off always requires its own switch.
        bool title=key>=Show;
        auto metric=hud::Metric(key-(title?Show:key>=Lock?Lock:Reading));
        bool lock=title?c->readingOn(metric):key>=Lock;
        if(lock){
            auto grid=[owner widgetGrid];
            if(!c->toggleLock(metric,grid.capacity(),grid.columns*grid.lanes())){
                NSAlert* alert=[NSAlert new];
                alert.messageText=@"No free slots for this reading";
                alert.informativeText=@"Unlock another reading or increase the widget grid in Appearance.";
                [alert beginSheetModalForWindow:self.window completionHandler:nil];
                return;
            }
        }else c->setReading(metric,title || [(NSSwitch*)sender state]==NSControlStateValueOn);
        if((lock?c->locks[metric]:c->readingOn(metric)) && metric<hud::EndMetric)
            [owner revealReading:metric];
        [owner save];
        [self refreshReadings:YES];
        return;
    }
    auto popup=[sender isKindOfClass:NSPopUpButton.class]?(NSPopUpButton*)sender:nil;
    NSInteger index=popup.indexOfSelectedItem;
    if(popup && index<0)return;
    bool on=[sender isKindOfClass:NSSwitch.class] && [(NSSwitch*)sender state]==NSControlStateValueOn;
    bool rebuild=false;
    switch(key){
        case FullMap:c->fullMap=on;break;
        case Highlights:case HighlightStep:{
            int value=sender.intValue;
            if(value<1 || value>int(hud::mapFeedLimit)){
                NSBeep();count.integerValue=c->mapStopLimit();return;
            }
            count.integerValue=step.integerValue=value;
            c->mapHighlights=value;
            break;
        }
        case Shuffle:c->shuffle=on;break;
        case Animate:c->animate=on;break;
        case Pace:c->switchSeconds=hud::switchIntervals[index];break;
        case Language:c->language=hud::Language(index);rebuild=true;break;
        case Units:c->fahrenheit=index==1;break;
        case Utc:c->useUtc=on;break;
        case Priority:c->priority=on;break;
        case Tones:c->tones=on;break;
        case PublicIp:c->publicIp=on;break;
        case EnergyRate:[owner powerRate];[self reload];return;
        case City:[owner location];return;
        case Login:{
            auto service=SMAppService.mainAppService;
            NSError* error=nil;
            BOOL ok=on?[service registerAndReturnError:&error]:[service unregisterAndReturnError:&error];
            if(!ok && error)[[NSAlert alertWithError:error] runModal];
            else if(service.status==SMAppServiceStatusRequiresApproval)[SMAppService openSystemSettingsLoginItems];
            [self reload];return;
        }
        case Skin:c->skin=index;[[NSColorPanel sharedColorPanel] orderOut:nil];[[fallthrough]];
        case ResetColor:c->color=c->skinPrimary();rebuild=true;break;
        case Tint:{
            auto rgb=[[(NSColorWell*)sender color] colorUsingColorSpace:NSColorSpace.sRGBColorSpace];
            if(!rgb)return;
            c->color=RGB(lround(rgb.redComponent*255),lround(rgb.greenComponent*255),lround(rgb.blueComponent*255));
            break;
        }
        case Decoration:c->decorativeJapanese=on;break;
        case Display:c->monitor=index?mac::wide(popup.selectedItem.title.UTF8String):L"";break;
        case Corner:c->corner=int(index);break;
        case Scale:c->scale=hud::scales[index];break;
        case Margin:case Columns:case Rows:case Brightness:{
            int value=int(lround(sender.doubleValue));
            auto field=(NSTextField*)[sender.superview viewWithTag:1000+key];
            field.stringValue=[NSString stringWithFormat:@"%d%@",value,key==Brightness?@"%":key==Margin?@" px":@"×"];
            if(key==Columns)c->columns=value;
            if(key==Rows)c->rows=value;
            if(key==Margin)c->margin=value;
            if(key==Brightness)c->brightness=value;
            break;
        }
        case Mode:c->selectMode(hud::Mode(index));[self refreshReadings:NO];break;
        case All:c->setAllReadings(!allEnabled);[self refreshReadings:YES];break;
        case Gov:c->governmentAircraftOnly=on;break;
        case Ships:c->hideStationary=on;break;
        case Starlink:c->hideStarlink=on;break;
        case Norad:c->hideNorad=on;break;
        case AirMap:c->aircraftMap=on;break;
        case SeaMap:c->marineMap=on;break;
        case SatMap:c->satelliteMap=on;break;
        case SpaceX:c->spaceXOnly=on;break;
        case Radius:c->launchRadius=hud::launchRadii[index];break;
        case HideEmpty:c->hideEmptyLaunches=on;break;
        default:return;
    }
    [owner save];
    if(rebuild)[self reload];
}

// Capture the installed AppKit views, including the system's native controls.
- (void)capture:(NSString*)name {
    auto view=self.window.contentView;
    [view layoutSubtreeIfNeeded];
    [self.window displayIfNeeded];
    auto rep=[view bitmapImageRepForCachingDisplayInRect:view.bounds];
    [view cacheDisplayInRect:view.bounds toBitmapImageRep:rep];
    auto png=[rep representationUsingType:NSBitmapImageFileTypePNG properties:@{}];
    assert([png writeToFile:[@"build/previews/" stringByAppendingString:name] atomically:YES]);
}
- (void)exerciseControls {
    assert(self.window.isVisible);
    tabs.selectedSegment=Appearance;
    [self tabChanged:tabs];
    assert(skinPicker.numberOfItems>=7);
    [self capture:@"appearance.png"];
    tabs.selectedSegment=Traffic;
    [self tabChanged:tabs];
    [self capture:@"traffic.png"];
    auto filter=(NSSwitch*)[page viewWithTag:Gov];
    assert(filter && !c->governmentAircraftOnly);
    filter.state=NSControlStateValueOn;
    [filter sendAction:filter.action to:filter.target];
    assert(c->governmentAircraftOnly);
    filter.state=NSControlStateValueOff;
    [filter sendAction:filter.action to:filter.target];
    assert(!c->governmentAircraftOnly);
    tabs.selectedSegment=Readings;
    [self tabChanged:tabs];
    assert(scroll.documentView.frame.size.height>scroll.bounds.size.height);
    [self capture:@"readings.png"];
    search.stringValue=@"air";
    [search sendAction:search.action to:search.target];
    assert([scroll.documentView viewWithTag:Reading+hud::Aircraft]);
    assert(![scroll.documentView viewWithTag:Reading+hud::Cpu]);
    auto flight=(NSSwitch*)[scroll.documentView viewWithTag:Reading+hud::Aircraft];
    flight.state=NSControlStateValueOff;
    [flight sendAction:flight.action to:flight.target];
    assert(!c->readingOn(hud::Aircraft));
    for(bool locked:{false,true,false}){
        auto name=(NSButton*)[scroll.documentView viewWithTag:Show+hud::Aircraft];
        [name sendAction:name.action to:name.target];
        assert(c->readingOn(hud::Aircraft) && c->locks[hud::Aircraft]==locked);
    }
    tabs.selectedSegment=General;
    [self tabChanged:tabs];
    [self exerciseMapSwitch:YES];
    [self capture:@"settings.png"];
}
- (void)exerciseMapSwitch:(BOOL)on {
    fullMap.state=on?NSControlStateValueOn:NSControlStateValueOff;
    [fullMap sendAction:fullMap.action to:fullMap.target];
    assert(c->fullMap==bool(on));
    hud::Config loaded;
    assert(hud::loadConfig(hud::settingsPath(false),loaded) && loaded.fullMap==bool(on));
}
@end
