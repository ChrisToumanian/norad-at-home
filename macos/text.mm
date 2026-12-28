#include "quartz.hpp"
#include <Foundation/Foundation.h>

namespace Gdiplus {
// Use standard macOS faces with similar weight and spacing. Custom skins
// may also name any locally installed PostScript face.
Font::Font(const wchar_t* name,float size,int style,int){
    std::wstring family(name);
    if(family==L"Bahnschrift" || family==L"Segoe UI")family=L"HelveticaNeue";
    if(family==L"Consolas" || family==L"Lucida Console")family=L"Menlo";
    if(family==L"Impact")family=L"HelveticaNeue-CondensedBlack";
    if(family==L"Arial Narrow")family=L"HelveticaNeue-CondensedBold";
    auto key=mac::utf8(family);
    CFStringRef fontName=CFStringCreateWithCString(nullptr,key.c_str(),kCFStringEncodingUTF8);
    face=CTFontCreateWithName(fontName,size,nullptr);
    CFRelease(fontName);
    unsigned traits=(style&1?kCTFontBoldTrait:0)|(style&2?kCTFontItalicTrait:0);
    if(traits){
        if(auto bold=CTFontCreateCopyWithSymbolicTraits(face,size,nullptr,traits,traits)){
            CFRelease(face);
            face=bold;
        }
    }
}
int GraphicsPath::AddString(const wchar_t* text,int,const FontFamily* family,int style,float em,PointF p,const StringFormat*){
    Font font(family->name.c_str(),em,style,UnitPixel);
    UniChar ch=*text;
    CGGlyph glyph;
    if(!CTFontGetGlyphsForCharacters(font.face,&ch,&glyph,1))return 1;
    auto flip=CGAffineTransformMake(1,0,0,-1,p.X,p.Y);
    auto outline=CTFontCreatePathForGlyph(font.face,glyph,&flip);
    if(!outline)return 1;
    CGPathAddPath(path,nullptr,outline);
    CGPathRelease(outline);
    return Ok;
}
static CFAttributedStringRef styled(const wchar_t* s,int n,const Font* f){
    auto string=CFStringCreateWithBytes(nullptr,reinterpret_cast<const UInt8*>(s),
        (n<0?wcslen(s):size_t(n))*sizeof(wchar_t),kCFStringEncodingUTF32LE,false);
    if(!string)return nullptr;
    const void* keys[]={kCTFontAttributeName,kCTForegroundColorFromContextAttributeName};
    const void* values[]={f->face,kCFBooleanTrue};
    auto attrs=CFDictionaryCreate(nullptr,keys,values,2,&kCFTypeDictionaryKeyCallBacks,&kCFTypeDictionaryValueCallBacks);
    auto value=CFAttributedStringCreate(nullptr,string,attrs);
    CFRelease(attrs);CFRelease(string);
    return value;
}
static CTLineRef lineFor(const wchar_t* s,int n,const Font* f){
    auto value=styled(s,n,f);
    if(!value)return nullptr;
    auto line=CTLineCreateWithAttributedString(value);
    CFRelease(value);
    return line;
}
int Graphics::MeasureString(const wchar_t* s,int n,const Font* f,PointF,const StringFormat*,RectF* r){
    auto line=lineFor(s,n,f);
    if(!line)return 1;
    CGFloat up,down;
    double width=CTLineGetTypographicBounds(line,&up,&down,nullptr);
    *r=RectF(0,0,width,up+down);
    CFRelease(line);
    return Ok;
}
// Measure and paint the same wrapped lines in map reports and bulletins.
static CGSize paragraph(CGContextRef context,const wchar_t* s,int n,const Font* f,
                        RectF box,const StringFormat* fmt,const Brush* ink){
    auto value=styled(s,n,f);
    if(!value)return CGSizeZero;
    auto layout=CTFramesetterCreateWithAttributedString(value);
    CFRelease(value);
    auto size=CTFramesetterSuggestFrameSizeWithConstraints(layout,CFRangeMake(0,0),nullptr,
                                                           CGSizeMake(box.Width,32000),nullptr);
    size.height=ceil(size.height);
    if(context){
        CGFloat height=std::min<CGFloat>(box.Height,size.height+1);
        CGFloat y=box.Y+(fmt?(box.Height-height)*fmt->vertical*.5:0);
        auto path=CGPathCreateWithRect(CGRectMake(0,0,box.Width,height),nullptr);
        auto frame=CTFramesetterCreateFrame(layout,CFRangeMake(0,0),path,nullptr);
        CGContextSaveGState(context);
        CGContextTranslateCTM(context,box.X,y+height);
        CGContextScaleCTM(context,1,-1);
        CGContextSetTextMatrix(context,CGAffineTransformIdentity);
        ink->color.fill(context);
        CTFrameDraw(frame,context);
        CGContextRestoreGState(context);
        CFRelease(frame);CGPathRelease(path);
    }
    CFRelease(layout);
    return size;
}
int Graphics::MeasureString(const wchar_t* s,int n,const Font* f,RectF r,const StringFormat* fmt,RectF* out){
    if(fmt && (fmt->flags&StringFormatFlagsNoWrap))return MeasureString(s,n,f,PointF(r.X,r.Y),fmt,out);
    auto size=paragraph(nullptr,s,n,f,r,fmt,nullptr);
    *out=RectF(r.X,r.Y,size.width,size.height);
    return Ok;
}
void Graphics::DrawString(const wchar_t* s,int n,const Font* f,RectF r,const StringFormat* fmt,const Brush* ink){
    if(r.Width>0 && r.Height>0 && (!fmt || !(fmt->flags&StringFormatFlagsNoWrap))){
        paragraph(c,s,n,f,r,fmt,ink);
        return;
    }
    if(!fmt)fmt=StringFormat::GenericTypographic();
    auto line=lineFor(s,n,f);
    if(!line)return;
    CGFloat up,down;
    double width=CTLineGetTypographicBounds(line,&up,&down,nullptr);
    if(r.Width>0 && width>r.Width){
        auto dots=lineFor(L"…",1,f);
        auto shorter=CTLineCreateTruncatedLine(line,r.Width,kCTLineTruncationEnd,dots);
        CFRelease(dots);CFRelease(line);
        if(!shorter)return;
        line=shorter;
        width=CTLineGetTypographicBounds(line,&up,&down,nullptr);
    }
    Save();
    TranslateTransform(r.X+(r.Width-width)*.5*fmt->horizontal,r.Y+up+(r.Height-up-down)*.5*fmt->vertical);
    ScaleTransform(1,-1);
    ink->color.fill(c);
    CGContextSetTextMatrix(c,CGAffineTransformIdentity);
    CGContextSetTextPosition(c,0,0);
    CTLineDraw(line,c);
    Restore(0);
    CFRelease(line);
}
}
