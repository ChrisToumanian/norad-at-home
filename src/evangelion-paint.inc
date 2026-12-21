    // Alternate view for the same model. All dimensions are in logical HUD units.
    Color ink(Skin::Ink id) const {
        if(id==Skin::Primary)return hot;
        if(id==Skin::Paper && hot.GetValue()==red.GetValue())return red;
        auto c=skin->colors[id];
        return Color(GetRValue(c),GetGValue(c),GetBValue(c));
    }
    float phase(int period,int offset=0) const {
        return config.animate?float((model.viewUtc+offset)%period)/period:0;
    }
    bool liveArt() const {return config.animate && surface.motion.live;}
    // Capture only decorations. Hold the phase for a whole reading across
    // sample updates, even if a different label or sensor value comes in.
    void animatePath(MotionLayer::Kind kind,Color color,float stroke,vector<PointF> path,
                     unsigned seconds,unsigned salt,int offset=0,PointF pivot={},PointF travel={},int steps=0){
        if(path.empty() || path.size()>48)return;
        unsigned key=unsigned(l.focus)+salt*131u;
        key^=key>>16;key*=0x7feb352du;key^=key>>15;key*=0x846ca68bu;key^=key>>16;
        auto& track=surface.motion.tracks.emplace_back();
        track.kind=kind;track.color=color.GetValue();
        track.periodMs=seconds*1000;
        if(kind==MotionLayer::Sweep || kind==MotionLayer::Rotate)
            track.periodMs=seconds*(870+(key>>16)%261);
        track.delayMs=(key%track.periodMs+offset*1000u)%track.periodMs;
        track.steps=steps;
        PointF axes[]={{0,0},{1,0},pivot,travel};
        g.TransformPoints(CoordinateSpaceDevice,CoordinateSpaceWorld,axes,4);
        track.pivot={axes[2].X,axes[2].Y};
        track.travel={axes[3].X-axes[0].X,axes[3].Y-axes[0].Y};
        track.stroke=stroke*std::hypot(axes[1].X-axes[0].X,axes[1].Y-axes[0].Y);
        g.TransformPoints(CoordinateSpaceDevice,CoordinateSpaceWorld,path.data(),int(path.size()));
        track.path.reserve(path.size());
        for(auto p:path)track.path.push_back({p.X,p.Y});
    }
    void lamps(float x,float y,float w,float h,Color color,int count,PointF step,unsigned salt){
        animatePath(MotionLayer::Chase,color,0,{{x,y},{x+w,y},{x+w,y+h},{x,y+h}},count,salt,0,{},step,count);
    }
    static int faceStyle(Skin::Face face){
        return face==Skin::Title?FontStyleBold:face==Skin::Serif?FontStyleBoldItalic:FontStyleRegular;
    }
    void type(const wstring& s,float x,float y,float width,float size,Color color,Skin::Face face,int align=0){
        if(s.empty()||width<=0)return;
        int style=quasar()?FontStyleRegular:faceStyle(face);
        label(s,x,y,width,size,color,align==2,skin->fonts[face].c_str(),true,align==1,style);
    }
    void field(Skin::Field f,const wstring& text,float limit,float x=0,float y=0, bool alert=false){
        auto clip=g.Save();
        g.SetClip(RectF(x,y,limit,165),CombineModeIntersect);
        type(text,x+f.x,y+f.y,std::min(limit-f.x,f.width),f.size,alert?red:ink(f.ink),f.font,f.align);
        g.Restore(clip);
    }
    void marks(const vector<Skin::Mark>& list,Skin::Layer layer,float x,float y,float width,float height,
               float baseWidth=0,float baseHeight=0){
        if(list.empty())return;
        auto saved=g.Save();
        g.TranslateTransform(x,y);
        g.SetClip(RectF(0,0,width,height),CombineModeIntersect);
        const float w=baseWidth?baseWidth:layer==Skin::BarArt?292:layer==Skin::SideArt?91:layer==Skin::PlotArt?172:188;
        const float h=baseHeight?baseHeight:layer==Skin::BarArt?46:layer==Skin::SideArt?41:layer==Skin::PlotArt?95:165;
        for(auto& mark:list){
            if(layer==Skin::PanelArt && l.focus==SystemInfo && mark.points[1]>=21 && mark.points[1]<=38)continue;
            if(mark.alternate && (surface.motion.candidates++&1))continue;
            bool live=liveArt() && mark.motion!=Skin::Mark::Still;
            float opacity=mark.opacity;
            float t=phase(mark.period,mark.offset+int(l.focus)*7);
            if(!live && config.animate && mark.motion==Skin::Mark::Pulse)opacity*=.62f+.38f*cosf(6.2831853f*t);
            if(!live && config.animate && mark.motion==Skin::Mark::Blink && t<1.f/mark.period)continue;
            bool sweep=mark.motion==Skin::Mark::Sweep;
            Color color=faded(ink(mark.ink),BYTE(opacity*255));
            float dx=sweep && !live?(width-12)*t:0;
            // Keep the header and footer registration marks at text scale
            // when the center screen grows. Stretch the plotting area only.
            float sx=sweep?1:width/w,sy=layer==Skin::PanelArt?1:height/h;
            float dy=layer==Skin::PanelArt && mark.points[1]>=h/2?height-h:0;
            const auto& p=mark.points;
            // Anchor the edge marks and bend in the header line, so the left
            // bracket never grows into the first letter on the large display.
            auto projectX=[&](float u){
                if(layer!=Skin::PanelArt || sweep)return dx+u*sx;
                return u<w/2?u:u+(width-w);
            };
            if(live){
                vector<PointF> path;
                if(mark.shape==Skin::Mark::Ellipse || mark.shape==Skin::Mark::Rectangle){
                    float a=projectX(p[0]),b=projectX(p[0]+p[2]),u=dy+p[1]*sy,v=u+p[3]*sy;
                    if(mark.shape==Skin::Mark::Rectangle)path={{a,u},{b,u},{b,v},{a,v}};
                    else for(int i=0;i<24;++i){
                        float theta=i*6.2831853f/24;
                        path.push_back({(a+b+(b-a)*cosf(theta))*.5f,(u+v+(v-u)*sinf(theta))*.5f});
                    }
                }else for(size_t k=0;k<p.size();k+=2)path.push_back({projectX(p[k]),dy+p[k+1]*sy});
                // Keep out-of-bounds custom art in the normal clipped painter.
                bool inside=true;
                for(auto v:path)inside&=v.X>=0 && v.X+(sweep?width-12:0)<=width && v.Y>=0 && v.Y<=height;
                if(inside){
                    if(mark.stroke && mark.shape!=Skin::Mark::Line)path.push_back(path.front());
                    auto kind=sweep?MotionLayer::Sweep:mark.motion==Skin::Mark::Blink?MotionLayer::Blink:MotionLayer::Pulse;
                    // Wide strips often have no focus metric. Give them an
                    // independent identity even on a one-cell desktop.
                    unsigned salt=1+layer*1024+mark.motion*256;
                    if(layer==Skin::BarArt)
                        salt+=l.launch?1:l.music?2:l.cooling?3:l.network?4:l.timeBar?5:
                              l.auxiliary!=Count?6+l.auxiliary:l.graph!=Count && y>8?6+EndMetric+l.graph:
                              y<=8?6+2*EndMetric+l.meter:6+3*EndMetric;
                    animatePath(kind,color,mark.stroke,std::move(path),mark.period,salt,mark.offset,{},{width-12,0});
                    continue;
                }
                if(sweep)dx=(width-12)*t;
                if(mark.motion==Skin::Mark::Pulse)color=faded(color,BYTE(opacity*255*(.62f+.38f*cosf(6.2831853f*t))));
                if(mark.motion==Skin::Mark::Blink && t<1.f/mark.period)continue;
            }
            Pen pen(color,mark.stroke);
            SolidBrush brush(color);
            if(mark.shape==Skin::Mark::Ellipse || mark.shape==Skin::Mark::Rectangle){
                RectF r(projectX(p[0]),dy+p[1]*sy,projectX(p[0]+p[2])-projectX(p[0]),p[3]*sy);
                if(mark.shape==Skin::Mark::Ellipse){
                    if(mark.stroke)g.DrawEllipse(&pen,r);else g.FillEllipse(&brush,r);
                }else if(mark.stroke)g.DrawRectangle(&pen,r);else g.FillRectangle(&brush,r);
            }else{
                PointF points[48];
                for(size_t k=0;k<p.size();k+=2)points[k/2]={projectX(p[k]),dy+p[k+1]*sy};
                if(mark.shape==Skin::Mark::Line)g.DrawLines(&pen,points,int(p.size()/2));
                else if(mark.stroke)g.DrawPolygon(&pen,points,int(p.size()/2));
                else g.FillPolygon(&brush,points,int(p.size()/2));
            }
        }
        g.Restore(saved);
    }
    const Skin::Block* block() const {
        auto it=skin->blocks.find(l.focus);
        return it==skin->blocks.end()?nullptr:&it->second;
    }
    void art(Skin::Layer layer,float x,float y,float width,float height){
        if(!skin)return;
        marks(skin->art[layer],layer,x,y,width,height);
        if(layer==Skin::PanelArt)if(auto b=block())marks(b->art,layer,x,y,width,height);
    }
    void bandArt(float top=229){
        if(quasar())qBand(top);
        if(amp())ampBand(top);
        if(aero())aero::body(g,{l.left()+.4f,top+1,l.right()-l.left()-.8f,44},10,ink(Skin::Dark),hot,true);
        art(Skin::BarArt,l.left(),top,l.right()-l.left(),46);
    }
    // Fine hexagonal plotting paper. The reference point and the measured
    // bearing of a contact stay in the existing coordinate projection.
    void lattice(float x,float y,float width,float height,float r){
        auto saved=g.Save();
        g.SetClip(RectF(x,y,width,height),CombineModeIntersect);
        const float h=r*.8660254f;
        Pen pen(faded(mint,46),.55f);
        for(int i=0;i*r*1.5f<width+r;++i)for(float cy=y+(i%2)*h;cy<y+height+h;cy+=2*h){
            float cx=x+i*1.5f*r;
            PointF pts[]={{cx-r,cy},{cx-r*.5f,cy-h},{cx+r*.5f,cy-h},{cx+r,cy}};
            g.DrawLines(&pen,pts,4);
        }
        g.Restore(saved);
    }
    void scope(float cx,float cy,float radius){
        if(isScope()){
            scopeRule(7,27,174+moreX,cy+radius-27+(l.focus==Aircraft?8:5),faded(hot,200));
            art(Skin::PlotArt,8,cy-radius,172+moreX,2*radius);
            return;
        }
        if(quasar()){qScope(cx,cy,radius);return;}
        if(amp()){ampScope(cx,cy,radius);return;}
        if(aero()){aeroScope(cx,cy,radius);return;}
        if(skin->terminal){terminalScope(cx,cy,radius);return;}
        auto saved=g.Save();
        g.SetClip(RectF(8,cy-radius-2,172+moreX,2*radius+4),CombineModeIntersect);
        art(Skin::PlotArt,8,cy-radius-2,172+moreX,2*radius+4);
        lattice(8,cy-radius-2,172+moreX,2*radius+4,moreY?15:9);
        constexpr float rad=3.14159265f/180;
        for(int d=0;d<360;d+=5){
            float a=d*rad,c=cosf(a),s=sinf(a);
            float len=d%30?1.7f:5;
            stroke(cx+radius*c,cy+radius*s,cx+(radius-len)*c,cy+(radius-len)*s,
                faded(mint,d%30?100:200),d%30?.65f:1.f);
        }
        Pen ring(faded(hot,137),.8f);
        for(float r:{.48f*radius,.96f*radius})
            g.DrawEllipse(&ring,cx-r,cy-r,r*2,r*2);
        Pen segment(mint,1.8f);
        for(int i=0;i<3;++i){
            if(liveArt()){
                vector<PointF> arc;
                for(int j=0;j<=8;++j){
                    float a=(i*120+13.f*j/8)*rad;
                    arc.push_back({cx+radius*cosf(a),cy+radius*sinf(a)});
                }
                animatePath(MotionLayer::Rotate,mint,1.8f,std::move(arc),60,6001,0,{cx,cy});
            }else g.DrawArc(&segment,cx-radius,cy-radius,2*radius,2*radius,
                            i*120.f+360*phase(60,int(l.focus)),13.f);
        }
        for(float offset:{-.7f,.7f})for(int i=-2;i<=2;++i){
            float x=cx+i*radius*.7f,y=cy+offset*radius;
            stroke(x-2,y,x+2,y,mint,.65f);stroke(x,y-2,x,y+2,mint,.65f);
        }
        g.Restore(saved);
    }
    // Size the two ends of the header using the fonts that will actually
    // draw them. The old fixed chip width wasted most of a wide map's rail.
    void masthead(const wstring& title,const wstring& tag,Color tagColor,const wchar_t* family,float size){
        if(quasar()){qHead(title,tag,tagColor);return;}
        if(isScope()){scopeHeader(title,tag,tagColor);return;}
        if(amp()){ampHeader(title,tag,tagColor);return;}
        if(aero()){aeroHeader(title,tag,tagColor);return;}
        if(skin->terminal){terminalHeader(title,tag,tagColor);return;}
        auto f=skin->title;
        const float end=179+moreX,gap=5;
        const float heading=textWidth(title,f.size,skin->fonts[f.font].c_str(),faceStyle(f.font));
        const float badge=textWidth(tag,size,family);
        const float available=std::max(1.f,end-f.x-gap);
        float tail=std::min(badge,std::max(available*.37f,available-heading));
        float head=std::min(available-tail,f.width+moreX);
        float y=12.5f;
        if(moreY){
            const float center=94+moreX/2;
            head=std::min(center-48-f.x,f.width+moreX);
            tail=std::min(badge,end-center-45);
            float x=center-35;
            for(int i=0;i<3;i++,x+=7)
                polygon({{x,18},{x+5,8},{x+9,8},{x+4,18}},mint);
            type(format(L"%03d",int(l.focus)+1),center-9,14,42,14,ink(Skin::Paper),Skin::Digits,1);
            float a=f.x+std::min(heading,head)+9,b=end-tail-9;
            if(a<center-43)stroke(a,13,center-43,13,faded(hot,132),.8f);
            if(b>center+36)stroke(center+36,13,b,13,faded(hot,132),.8f);
        }else if(heading*std::min(1.f,11.5f/f.size)>head || badge*std::min(1.f,9.5f/size)>tail){
            // Let a long translation and a long place name share two lines.
            head=tail=std::max(1.f,end-f.x);
            f.y=7;f.size=std::min(f.size,11.8f);
            y=17;size=std::min(size,9.5f);
        }
        f.width=head;
        field(f,title,f.x+head);
        label(tag,end-tail,y,tail,size,tagColor,true,family,true);
    }
    void readout(const Reading& r,bool weather){
        auto tag=weather?wstring(config.tr(L"WX")):r.volumeName;
        masthead(r.title,tag,ice,skin->fonts[Skin::Digits].c_str(),11.4f);
        if(skin->terminal){terminalReadout(r,weather);return;}
        if(aero()){aeroReadout(r,weather);return;}
        if(isScope()){scopeReadout(r,weather);return;}
        if(quasar()){qReadout(r,weather);return;}
        if(amp()){ampReadout(r,weather);return;}
        if(weather)type(config.place.name,9,38,170,13,mint,Skin::Body,2);
        art(Skin::ReadoutArt,0,0,188,165);
        auto number=skin->number;
        if(r.unit.empty()&&!r.percent)number.width=169;
        if(r.digits.size()>2)number.size=std::min(number.size,210.f/r.digits.size());
        field(number,r.digits,180);
        field(skin->unit,r.percent?L"%":r.unit,180);
        for(int i=0;i<10;++i){
            float y=122-i*7;
            bool lit=r.percent?i*10<r.value:!liveArt() && i==int(phase(10)*10);
            box(133,y,lit?8:4,2,lit?mint:faded(hot,115));
        }
        if(!r.percent && liveArt())lamps(133,122,8,2,mint,10,{0,-7},6002);
        type(r.detail,9,148,66,12,hot,Skin::Title);
        type(r.note,76,148,103,12,ink(Skin::Paper),Skin::Digits,2);
    }
    void sideCell(float x,float y,float w,const wstring& title,const wstring& val,
                  const wstring& unit,bool alert,double percent=-1){
        auto saved=g.Save();
        g.TranslateTransform(x,y);g.SetClip(RectF(0,-1,w,42),CombineModeIntersect);
        art(Skin::SideArt,0,0,w,41);
        auto header=skin->caption,body=skin->value,end=skin->suffix;
        float space=w-91;
        header.width+=space;
        end.x+=space;
        body.width+=space;
        if(unit.empty())body.width+=25;
        else if(unit.size()>4){end.width+=7;end.x-=7;body.width-=7;}
        if(val.size()>6)body.size=val.size()>11?12:15.5f;
        field(header,title,w,0,0,alert);
        field(body,val,w,0,0,alert);
        field(end,unit,w,0,0,alert);
        if(percent>=0){
            float p=float(std::clamp(percent,0.,100.)*.01);
            box(5,37,(w-9)*p,2,alert?red:mint);
        }
        g.Restore(saved);
    }
    // Bind an independent reading or a field of the current contact to the
    // same view. Formatting, localization and units are owned by the model.
    struct Card {
        const wstring &title,&value,&unit;
        bool alert;
        double percent;
        Metric source;
    };
    Card card(int i) const {
        if(i<int(l.side.size())){
            auto id=l.side[i];
            auto& r=model.sample[id];
            return {r.sideTitle,r.sideValue,r.sideUnit,r.lowSpace(),r.percent?r.value:-1,id};
        }
        auto& d=l.details[i-l.side.size()];
        return {d.title,d.value,d.unit,l.focus<Count&&model.sample[l.focus].lowSpace(),-1,Count};
    }
    // Cells have local coordinates. Remap the horizontal anchors to the
    // available track but retain font sizes and a circular direction dial.
    bool authored(const Card& d,float width,bool overlay){
        auto b=block();
        if(!b || width<(overlay?64:90))return false;
        auto match=std::find_if(b->cells.begin(),b->cells.end(),[&](const auto& entry){
            return d.source==Count?d.title==config.tr(entry.first):
                entry.first==names[d.source];
        });
        if(match==b->cells.end())return false;
        const auto& cell=match->second;
        float base=overlay?74:91,height=overlay?32:41;
        float scale=width/base;
        marks(cell.art,Skin::SideArt,0,0,width,height,base,height);
        if(cell.radius){
            wchar_t* end=nullptr;
            double bearing=wcstod(d.value.c_str(),&end);
            if(end!=d.value.c_str() && std::isfinite(bearing)){
                auto state=g.Save();
                g.TranslateTransform(cell.dialX*scale,cell.dialY);
                float r=cell.radius;
                ring(0,0,r,faded(ice,178),.85f);
                for(int k=0;k<4;k++){
                    stroke(0,-r-1,0,2-r,mint,.8f);
                    g.RotateTransform(90);
                }
                g.RotateTransform(float(fmod(bearing,360.)));
                polygon({{0,1-r},{3,3},{0,1},{-3,3}},hot);
                polygon({{0,r-1},{2,3},{0,2},{-2,3}},faded(ice,145));
                g.Restore(state);
            }
        }
        auto draw=[&](Skin::Field f,const wstring& value){
            f.x*=scale;f.width*=scale;
            field(f,value,width,0,0,d.alert);
        };
        draw(cell.caption,d.title);draw(cell.value,d.value);draw(cell.suffix,d.unit);
        return true;
    }
    template<class Visit> void mapLabels(Visit visit) const {
        // Keep a clear corridor around the range ring, its selected marker
        // and the compass. City placement and painting use the same rectangles.
        int n=l.sideCount();
        for(int i=0;i<n;i++){
            bool right=(i%2!=0)!=l.flip;
            float w=moreY?101:74;
            float y=n<=2?60+moreY/2:i<2?44+moreY*.22f:79+moreY*.78f;
            float x=right?179+moreX-w:10;
            if(!right && y<56){x+=8;w-=5;}
            visit(i,RectF(x,y,w,32),right);
        }
    }
    void mapTelemetry(){
        bool vector=l.focus!=Count && skin->layouts[l.focus][l.flip]==Skin::Vector;
        mapLabels([&](int i,RectF rect,bool right){
            auto d=card(i);
            auto clip=g.Save();
            g.SetClip(rect,CombineModeIntersect);
            const float x=rect.X,y=rect.Y,w=rect.Width,b=x+w;
            if(quasar()){qCard(x,y,w,d,true);g.Restore(clip);return;}
            if(isScope()){scopeCard(x,y,w,d,true);g.Restore(clip);return;}
            if(amp()){ampCard(x,y,w,i,d,true);g.Restore(clip);return;}
            if(aero()){
                aeroBank(x,y,w,i,d,true);
                g.Restore(clip);return;
            }
            const Color primary=d.alert?red:hot,accent=d.alert?red:mint,text=d.alert?red:ink(Skin::Paper);
            const float edge=right?x:b,dir=right?1:-1;
            Color shade=faded(ink(Skin::Dark),180);
            polygon({{x,y},{b-5,y},{b,y+5},{b,y+32},{x+5,y+32},{x,y+27}},shade);
            auto local=g.Save();
            g.TranslateTransform(x,y);
            bool custom=authored(d,w,true);
            g.Restore(local);
            if(!custom){
                // A frequency can have four fractional digits. Relocate the
                // unit to the caption line rather than dropping precision.
                float unit=d.unit.empty()?0:textWidth(d.unit,10,skin->fonts[Skin::Digits].c_str());
                bool topUnit=unit>0 && d.value.size()>=7 && unit<w*.4f;
                if(topUnit)unit=textWidth(d.unit,9,skin->fonts[Skin::Digits].c_str());
                float reserve=topUnit?unit:0;
                if(vector){
                    stroke(edge+dir*7,y+1,edge+dir,y+7,accent,1.2f);
                    stroke(edge+dir,y+7,edge+dir,y+26,faded(accent,145),.9f);
                    stroke(x+5,y+31,b-4,y+31,faded(primary,155),.75f);
                    type(d.title,x+(right?6:2),y+6,w-8-reserve,10.6f,accent,Skin::Title,right&&!topUnit?2:0);
                }else{
                    polygon({{x,y},{b,y},{b-5,y+11},{x,y+11}},primary);
                    type(d.title,x+3,y+5.6f,w-9-reserve,10.5f,ink(Skin::Dark),Skin::Title);
                    for(int k=0;k<3;k++)box(edge+dir*(k+1)*3-1,y+29,2,2,!liveArt() && k==int(phase(3)*3)?accent:primary);
                    if(liveArt())lamps(edge+dir*3-1,y+29,2,2,accent,3,{dir*3,0},6010+i);
                }
                if(topUnit){
                    type(d.unit,b-(vector&&right?2:6)-unit,y+6,unit,9,vector?primary:ink(Skin::Dark),Skin::Digits,2);
                    type(d.value,x+3,y+21,w-6,16,text,Skin::Body);
                }else{
                    unit=std::min(w*.42f,unit);
                    type(d.value,x+3,y+21,w-7-unit,17.5f,text,vector?Skin::Body:Skin::Display);
                    type(d.unit,b-3-unit,y+22,unit,10,vector?primary:accent,Skin::Digits,2);
                }
            }
            if(d.percent>=0)box(x+3,y+30,(w-6)*float(std::clamp(d.percent/100,0.,1.)),1,accent);
            g.Restore(clip);
            if(moreY){
                float ey=rect.Y+16;
                float px=edge-dir*24;
                stroke(edge,ey,px,ey,faded(primary,156),.8f);
                stroke(px,ey,px-dir*9,ey+(ey<160?9:-9),faded(primary,156),.8f);
            }
        });
    }
#include "terminal-paint.inc"
#include "aero-paint.inc"
#include "amp-paint.inc"
#include "scope-paint.inc"
#include "quasar-paint.inc"
    void sidePanel(Skin::Arrangement mode,float x,float y,float w,int i,Card d){
        if(aero()){aeroBank(x,y,w,i,d);return;}
        if(quasar()){qCard(x,y,w,d,false);return;}
        if(isScope()){scopeCard(x,y,w,d,false);return;}
        if(amp()){ampCard(x,y,w,i,d,false);return;}
        if(skin->terminal){terminalCell(x,y,w,i,d);return;}
        if(mode==Skin::Stack || mode==Skin::Track || mode==Skin::Vector){
            sideCell(x,y,w,d.title,d.value,d.unit,d.alert,d.percent);
            return;
        }
        auto saved=g.Save();
        g.TranslateTransform(x,y);
        g.SetClip(RectF(0,-1,w,42),CombineModeIntersect);
        Color primary=d.alert?red:hot,accent=d.alert?red:mint,text=d.alert?red:ink(Skin::Paper);
        const float size=d.value.size()>9?13:d.value.size()>6?16:21;
        const float suffix=d.unit.empty()?0:std::min(w*.38f,4+float(d.unit.size())*6);
        float left=3,end=w-3,baseline=25;
        Skin::Face face=Skin::Body;
        if(mode==Skin::Orbit){
            // Open ephemeris: the spine moves from one edge to the other.
            float dx=i%2?9:3;
            float next=i%2?3:9;
            if(i)stroke(dx,0,dx,5,faded(accent,111),.8f);
            if(i+1<l.sideCount()){
                stroke(dx,10,next,34,faded(accent,111),.8f);
                stroke(next,34,next,41,faded(accent,111),.8f);
            }
            polygon({{dx-3,7},{dx,4},{dx+3,7},{dx,10}},i?accent:primary);
            left=15;end=w-1;
            type(d.title,left,7,w-left,11,primary,Skin::Digits,2);
            stroke(left,14,w,14,faded(primary,76),.6f);
            face=Skin::Serif;baseline=27;
        }else if(mode==Skin::Plate){
            // Cut-corner label plates with a single light key.
            Color key=i==0?accent:primary;
            polygon({{0,0},{w,0},{w-6,13},{0,13}},i?faded(key,51):key);
            if(i)stroke(0,0,w,0,key,.8f);
            type(d.title,4,6.5f,w-12,11.5f,i?primary:ink(Skin::Dark),Skin::Title);
            left=1;baseline=27;face=i?Skin::Body:Skin::Display;
        }else if(mode==Skin::Forecast){
            // Asymmetric chevrons mark the daily extremes or precipitation.
            float a=w-13;
            bool rain=d.unit==L"%";
            bool down=(i-int(l.side.size()))==1;
            for(int k=0;k<(rain?3:2);k++){
                float y1=rain?12+k*6:down?16+k*6:22-k*6;
                float y2=y1+(rain?0:down?4:-4);
                polygon({{a,y1},{a+5,y2},{a+10,y1},{a+10,y1+2},{a+5,y2+2},{a,y1+2}},
                        k?faded(accent,116):accent);
            }
            end=a-2;left=5;face=Skin::Display;
            type(d.title,4,6,w-9,12,primary,Skin::Title);
            stroke(0,2,0,30,primary,1.4f);stroke(0,30,7,37,primary,.85f);
            stroke(7,37,w-2,37,faded(primary,84),.7f);
            if(rain && d.source==Count)
                box(8,37,(w-11)*std::clamp(float(_wtoi(d.value.c_str()))/100,0.f,1.f),1,accent);
        }else{
            left=4;
            type(d.title,4,7,w-6,12,primary,Skin::Title);
            baseline=23;
            const auto* series=d.source!=Count?&model.history[d.source]:nullptr;
            if(series && series->size()>1 && d.percent<0){
                double peak=std::max(1.,*std::max_element(series->begin(),series->end()));
                float step=(w-6)/(series->size()-1),py=0;
                for(size_t j=0;j<series->size();j++){
                    float h=39-7*float(std::clamp((*series)[j]/peak,0.,1.));
                    if(j)stroke(3+(j-1)*step,py,3+j*step,h,accent,.9f);
                    py=h;
                }
            }else{
                for(int j=0;j<18;j++){
                    bool lit=d.percent>=0?j<d.percent*.18:!liveArt() && j==int(phase(18,i*3)*18);
                    float u=3+j*(w-5)/18;
                    stroke(u,39,u+1,j%3?36:34,lit?accent:faded(primary,117),1.9f);
                }
                if(d.percent<0 && liveArt())
                    animatePath(MotionLayer::Chase,accent,1.9f,{{3,39},{4,36}},18,6020+i,0,{},{(w-5)/18,0},18);
            }
        }
        int align=mode==Skin::Orbit?2:0;
        type(d.value,left,baseline,end-left-suffix,size,text,face,align);
        type(d.unit,end-suffix,baseline+1,suffix,11,accent,Skin::Digits,2);
        if(d.percent>=0 && mode!=Skin::Levels)
            box(3,39,(w-6)*float(std::clamp(d.percent/100,0.,1.)),1.5f,accent);
        g.Restore(saved);
    }
    void bank(float x,float w){
        float y=55+21*(4-l.sideCount());
        for(int i=0;i<l.sideCount();i++){
            auto d=card(i);
            auto style=skin->layouts[l.focus][l.flip];
            // A neighbor can be an independent PC sensor even next to a forecast.
            if(d.source!=Count)style=skin->layouts[d.source][l.flip];
            auto state=g.Save();
            g.TranslateTransform(x,y);
            g.SetClip(RectF(0,0,w,41),CombineModeIntersect);
            bool custom=authored(d,w,false);
            g.Restore(state);
            if(!custom)sidePanel(style,x,y,w,i,d);
            y+=42;
        }
    }
    void capacity(const Reading& r,bool secondary){
        if(aero()){aeroMeter(r,secondary);return;}
        if(isScope()){scopeMeter(r,secondary);return;}
        if(quasar()){qMeter(r,secondary);return;}
        if(amp()){ampMeter(r,secondary);return;}
        if(skin->terminal){terminalMeter(r,secondary);return;}
        const float x=l.left(),right=l.right();
        bandArt(8);
        type(secondary?r.title:config.tr(L"SYSTEM STATUS"),x+1,24,92,15,hot,Skin::Title);
        if(!r.volumeName.empty())type(r.volumeName,x+1,40,92,11,ice,Skin::Body);
        else type(r.shortName,x+1,40,92,11,ice,Skin::Digits);
        float left=x+97,span=right-left-68;
        for(int i=0;i<20;++i){
            float a=left+i*span/20,b=a+span/20-1;
            bool lit=i<int(std::round(r.value/5));
            Color c=lit?(r.lowSpace()?red:mint):faded(line,75);
            polygon({{a,22},{b,18},{b,39},{a,43}},c);
            if(i%5==0)stroke(a,45,a,49,line);
        }
        type(r.shortName,right-65,22,64,10.5f,hot,Skin::Digits,2);
        type(r.digits+L"%",right-65,36,64,22,ink(Skin::Paper),Skin::Display,2);
    }
    void telemetry(Metric source){
        if(aero()){aeroTrace(source);return;}
        if(isScope()){scopeTrace(source);return;}
        if(quasar()){qTrace(source);return;}
        if(amp()){ampTrace(source);return;}
        if(skin->terminal){terminalTrace(source);return;}
        const auto& r=model.sample[source];
        bandArt();
        const float x=l.left(),end=l.right()-2;
        type(r.shortName+config.tr(L" / 30s"),x+2,243,82,13,hot,Skin::Title);
        type(r.digits+L" "+r.unit,x+2,262,85,17,ink(Skin::Paper),Skin::Body);
        auto& values=model.history[source];
        const double high=r.percent?100:values.empty()?1:std::max(1.,*std::max_element(values.begin(),values.end())*1.15);
        const float left=x+94,step=(end-left)/30;
        for(int i=0;i<=5;i++)stroke(left+i*6*step,237,left+i*6*step,270,faded(hot,92),.75f);
        stroke(left,253,end,253,faded(hot,103),.65f);
        float last=0;
        const size_t first=values.size()>30?values.size()-30:0;
        for(size_t k=first;k<values.size();++k){
            float a=end-float(values.size()-k)*step;
            float y=269-31*float(std::clamp(values[k]/high,0.,1.));
            box(a,y,step-1,270-y,faded(mint,67));
            stroke(a,y,a+step,y,mint,1.4f);
            if(k!=first)stroke(a,last,a,y,mint,.9f);
            last=y;
        }
    }
    void launchPanel(){
        const auto& s=model.strip;
        Color head=s.urgent?red:hot,value=s.urgent?red:ink(Skin::Paper);
        float x=l.left(),right=l.right();
        bandArt();
        if(s.urgent)for(float edge:{x,right-5})for(int i=0;i<5;++i){
            float y=232+i*8.f;
            polygon({{edge,y+4},{edge+5,y},{edge+5,y+4},{edge,y+8}},red);
        }
        float pad=s.urgent?8:(aero()||amp())?7:2;
        x+=pad;right-=pad;
        if(aero()&&!s.urgent)head=ink(Skin::Paper);
        if(isScope()){
            scopeKey(config.tr(s.urgent?L"CAUTION":L"LAUNCH"),x,241,59,13,12,head);
            scopeRule(x+59,235,96,12,head);
            scopeplot::bracket(g,{x+162,234,right-x-162,24},head);
        }else type(config.tr(s.urgent?L"CAUTION":L"LAUNCH"),x,241,60,14,head,Skin::Title);
        type(s.provider,x+62,241,97,11.5f,head,Skin::Body);
        type(s.description,x,253,155,12.5f,value,Skin::Body);
        type(s.site,x,266,149,10.5f,s.urgent?red:ice,Skin::Digits);
        type(s.countdown,x+161,isScope()?246:248,right-x-161,isScope()?19:23,value,Skin::Display,isScope()?1:2);
        type(s.when,x+153,266,(right-x-157)*.55f,10.5f,head,Skin::Digits,2);
        type(s.status,x+157+(right-x-157)*.55f,266,(right-x-157)*.45f,10,s.urgent?red:mint,Skin::Digits,2);
    }

    void coolingBank(const vector<Sensor>& sensors){
        bandArt();
        float width=(l.right()-l.left())/sensors.size();
        for(size_t i=0;i<sensors.size();++i){
            const auto& s=sensors[i];
            bool alert=s.highTemp();
            float x=l.left()+width*i;
            if(isScope()){
                auto color=alert?red:hot;
                auto name=config.tr(s.label);
                float a=std::min(width-6,textWidth(name,11,L"Consolas")+7);
                scopeKey(name,x+2,241,a,13,11,color);
                scopeRule(x+2,247,width-6,22,color);
                type(std::to_wstring(s.displayValue(config)),x+6,258,width-40,17,color,Skin::Title);
                type(s.displayUnit(config),x+width-35,258,27,12,color,Skin::Digits,2);
                continue;
            }
            if(i)stroke(x,237,x,269,faded(hot,120),.7f);
            Color signal=alert?red:mint;
            type(config.tr(s.label),x+6,243,width-26,12,alert?red:aero()?ink(Skin::Paper):hot,Skin::Title);
            type(std::to_wstring(s.displayValue(config)),x+5,261,width-50,21,alert?red:ink(Skin::Paper),Skin::Display);
            type(s.displayUnit(config),x+width-47,262,26,12,signal,Skin::Digits,2);
            float gx=x+width-11;
            if(s.unit==Sensor::RPM){
                auto compass=g.Save();
                g.TranslateTransform(gx-1,246);
                bool turn=s.value>0 && liveArt();
                if(s.value>0 && !turn)g.RotateTransform(phase(12)*360);
                for(int j=0;j<3;++j){
                    if(turn)animatePath(MotionLayer::Rotate,signal,0,{{0,-1},{1,-7},{5,-4},{3,-2}},12,6030+i);
                    else polygon({{0,-1},{1,-7},{5,-4},{3,-2}},signal);
                    g.RotateTransform(120);
                }
                g.Restore(compass);
            }else{
                // Temperatures use the sensor warning value when one is known.
                float ratio=float(s.value)/(s.warningC>0?s.warningC:100);
                for(int j=0;j<7;++j){
                    float y=267-j*4;
                    polygon({{gx-6,y},{gx+3,y-2},{gx+3,y},{gx-6,y+2}},
                            ratio*7>j?signal:faded(signal,55));
                }
            }
            if(alert)type(L"!",x+width-28,242,11,12,red,Skin::Display);
        }
    }
    void networkBank(){
        const auto& a=model.sample.adapter;
        bandArt();
        float left=l.left()+(amp()?6:aero()?5:0),right=l.right()-(amp()?6:aero()?4:0);
        type(config.tr(L"ADAPTER"),left+2,242,81,13,aero()?ink(Skin::Paper):hot,Skin::Title);
        type(a.name,left+2,255,81,11,ink(Skin::Paper),Skin::Body);
        type(a.speed,left+2,267,81,10,mint,Skin::Digits);
        for(int i=0;i<2;++i){
            float y=244+i*18;
            const auto& value=i?config.publicIp&&!a.publicIp.empty()?a.publicIp:L"—":a.localIp;
            polygon({{left+85,y},{left+89,y-4},{left+93,y},{left+89,y+4}},i?hot:mint);
            type(config.tr(i?L"PUBLIC IP":L"LOCAL IP"),left+96,y,57,11,hot,Skin::Title);
            type(value,left+153,y,right-left-155,13,ink(Skin::Paper),Skin::Digits,2);
        }
    }
    void clockCell(const wstring& title,const wstring& text,float x,float w,int slot,bool clock){
        if(isScope()){scopeClock(title,text,x,w,clock);return;}
        if(quasar()){
            if(!slot)qBand(229);
            qText(qUpper(title),x+3,242,w-6,10,ice,1);
            type(text,x+3,260,w-6,clock?19:14,qPaper(),Skin::Display,1);
            return;
        }
        if(amp()){ampClock(title,text,x,w,slot,clock);return;}
        if(aero()){
            if(!slot)bandArt();
            else stroke(x,236,x,268,faded(ice,145),.8f);
            type(title,x+6,242,w-12,10,ice,Skin::Title,1);
            type(text,x+5,260,w-10,clock?19:14,clock?mint:ink(Skin::Paper),clock?Skin::Display:Skin::Digits,1);
            return;
        }
        if(skin->terminal){
            if(!slot)bandArt();
            else stroke(x,237,x,268,mint,.55f);
            type(title,x+4,242,w-9,10,hot,Skin::Body);
            type(text,x+4,260,w-9,clock?17:14,clock?red:ink(Skin::Paper),Skin::Digits,2);
            return;
        }
        // Three cut-corner plates form one continuous clock when all fields are on.
        if(!slot)bandArt();
        const float a=x+1,b=x+w-1;
        Color color=clock?hot:mint;
        polygon({{a,236},{b-6,236},{b,242},{b,270},{a+6,270},{a,264}},faded(color,clock?48:19));
        stroke(a,236,b-6,236,color,.75f);stroke(b-6,236,b,242,color,.75f);
        type(title,a+4,243,w-10,10.5f,color,Skin::Title);
        if(clock)type(text,a+4,260,w-10,22,ink(Skin::Paper),Skin::Display,2);
        else type(text,a+4,260,w-10,16,ink(Skin::Paper),Skin::Digits,2);
    }
    void calibration(float x,float y,float width,float height){
        for(int i=0;i<3;++i){
            float px=x+width*i/2;
            for(int j=0;j<3;++j){
                float py=y+height*j/2;
                stroke(px-2.6f,py,px+2.6f,py,faded(mint,165),.8f);
                stroke(px,py-2.6f,px,py+2.6f,faded(mint,165),.8f);
            }
        }
    }
    void summary(const Instrument& v,const wstring& content,const wstring& unit){
        if(quasar()){qSummary(v,content,unit);return;}
        auto color=v.warning&&l.focus!=AirQuality?red:ink(Skin::Paper);
        float w=170+moreX;
        type(content,9,72,w,v.offline?18:v.headline.size()<6?53:32,color,
             v.offline?Skin::Body:Skin::Display,1);
        if(!unit.empty())type(unit,10,106,w-1,16,ice,Skin::Serif,2);
        if(v.aqi>=0){
            auto status=v.warning?red:v.aqi<=50?mint:hot;
            type(config.tr(v.airCategory()),9,106,w-53,14,status,Skin::Title);
            for(int i=0;i<6;i++){
                constexpr int bands[]={0,51,101,151,201,301};
                float x=10+i*28;
                polygon({{x,119},{x+25,119},{x+22,124},{x-3,124}},
                        v.aqi>=bands[i]?status:faded(status,42));
            }
        }else{
            for(int j=0;j<17;++j)box(9+j*5,118,3,j%4?2:4,faded(hot,171));
            if(liveArt())lamps(9,114,3,4,mint,17,{5,0},6040);
            else box(9+int(phase(17)*17)*5,114,3,4,mint);
        }
    }
