    // Local drawing coordinates match the original 188 x 165 instrument.
    void ring(float x,float y,float radius,Color tint,float width=1){
        Pen pen(tint,width);g.DrawEllipse(&pen,x-radius,y-radius,2*radius,2*radius);
    }
    void graph(const Instrument& v,float x,float y,float width,float height,double fixedHigh=-1){
        if(quasar()){qGraph(v,x,y,width,height,fixedHigh);return;}
        for(int i=0;i<=3;i++)stroke(x,y+height*i/3,x+width,y+height*i/3,faded(ice,72),.65f);
        for(int i=0;i<=8;i++)stroke(x+width*i/8,y,x+width*i/8,y+height,faded(ice,54),.65f);
        if(isScope())scopeRule(x,y,width,height,hot);
        if(v.trace.empty())return;
        double low=0,high=1;
        if(fixedHigh>=0)high=fixedHigh?fixedHigh:std::max(1.,*std::max_element(v.trace.begin(),v.trace.end())*1.15);
        else if(v.kind!=Instrument::Equalizer){
            auto [lo,hi]=std::minmax_element(v.trace.begin(),v.trace.end());
            low=*lo;high=*hi;
            if(!v.second.empty()){
                low=std::min(low,*std::min_element(v.second.begin(),v.second.end()));
                high=std::max(high,*std::max_element(v.second.begin(),v.second.end()));
            }
            if(high-low<.0001){low-=.5;high+=.5;}
        }
        auto state=g.Save();
        g.SetClip(RectF(x,y,width,height),CombineModeIntersect);
        auto plot=[&](const vector<double>& values,Color color){
            if(values.empty())return;
            vector<PointF> path;
            float step=width/values.size();
            for(size_t i=0;i<values.size();i++){
                float a=float(std::clamp((values[i]-low)/(high-low),0.,1.));
                if(v.kind==Instrument::Equalizer){
                    for(int k=0;k<=int(a*10);k++)box(x+step*i,y+height-(k+1)*height/11,step*.74f,height/14,k==int(a*10)?mint:color);
                }else path.emplace_back(x+2+(width-4)*i/std::max<size_t>(1,values.size()-1),y+height-(2+a*(height-4)));
            }
            if(path.empty())return;
            if(isScope()){
                Pen trace(color,1.1f);
                for(size_t i=1;i<path.size();++i){
                    PointF mid{path[i].X,path[i-1].Y};
                    g.DrawLine(&trace,path[i-1],mid);g.DrawLine(&trace,mid,path[i]);
                }
                box(path.back().X-2,path.back().Y-2,4,4,v.warning?red:mint);
                return;
            }
            if(skin && !terminal())for(auto pt:path)stroke(pt.X,pt.Y,pt.X,y+height,faded(color,90),.85f);
            Pen pen(color,1.3f);
            if(path.size()>1)g.DrawLines(&pen,path.data(),int(path.size()));
            SolidBrush head(terminal()?red:color);g.FillEllipse(&head,path.back().X-2,path.back().Y-2,4.f,4.f);
        };
        plot(v.trace,isScope()?(v.warning?red:hot):skin && !v.warning?mint:hot);
        plot(v.second,isScope()?mint:skin?hot:ice);
        g.Restore(state);
    }
    void dataStrip(Metric id){
        if(!extra(id)){
            const auto* message=barGroup(id)==Temperatures?L"No compatible sensors":
                id==LaunchBar?L"NO UPCOMING MATCHES":id==Adapter?L"AWAITING DATA":L"No reports";
            if(skin)bandArt();else for(float y:{232.f,272.f})stroke(l.left(),y,l.right(),y,faded(ice,105),.8f);
            label(config.tr(readingName(id)),l.left()+(amp()?8:3),252,125,13,ice,false,L"Bahnschrift",true);
            label(config.tr(message),145,252,l.right()-(amp()?153:148),12,hot,true,L"Bahnschrift",true);
            return;
        }
        auto it=model.instruments.find(id);if(it==model.instruments.end())return;
        auto saved=g.Save();
        if(l.bands)g.TranslateTransform(0,-221);
        auto& v=it->second;
        if(skin)bandArt();else for(float y:{232.f,272.f})stroke(l.left(),y,l.right(),y,faded(ice,105),.8f);
        float inset=amp()?8:aero()?7:3;
        if(isScope()){
            auto title=config.tr(channel(id).name);
            scopeKey(title,l.left()+inset,242,std::min(107.f,textWidth(title,11,L"Consolas")+6),14,11,hot);
            scopeRule(l.left()+inset,249,107,21,hot);
        }else if(skin)type(config.tr(channel(id).name),l.left()+inset,243,107,amp()?11:13,aero()||amp()?ink(Skin::Paper):hot,Skin::Title);
        else label(config.tr(channel(id).name),l.left()+3,242,107,12,ice,false,L"Bahnschrift",true);
        wstring value=v.headline+L" "+v.unit,text=v.caption;
        const auto* pt=v.points.empty()?nullptr:&v.points[v.pick(model.viewUtc)];
        if(pt){value=pt->name;text=pt->description(config);}
        recordLink(id,pt,l.left(),232,l.right()-l.left(),40);
        if(id==Position && !v.offline)value=v.headline;
        if(isScope())type(value,l.left()+6,259,101,15,v.warning && id!=AirQuality?red:hot,Skin::Title);
        else if(skin)type(value,l.left()+inset,amp()?259:262,108,amp()?15:17,v.warning && id!=AirQuality?red:amp()?hot:ink(Skin::Paper),amp()?Skin::Digits:Skin::Body);
        else label(value,l.left()+3,261,108,14,v.warning && id!=AirQuality?red:hot,false,L"Consolas",true);
        if(amp()){
            // Keep right-aligned details and charts inside the sunken bezel.
            g.TranslateTransform(129,0);
            g.ScaleTransform(1-6.f/(l.right()-129),1);
            g.TranslateTransform(-129,0);
        }
        if((id==Antipode || id==Locator) && v.fields.size()>=2){
            for(int i=0;i<2;++i){
                const auto& f=v.fields[i];
                label(config.tr(f.title),133,242+i*19,46,11,ice,false,L"Bahnschrift",true);
                label(f.text(config),180,242+i*19,l.right()-183,14,hot,true,L"Consolas",true);
            }
        }else if(id==Position && !v.offline){
            label(text,131,242,l.right()-134,12,ice,true,L"Bahnschrift",true);
            label(v.unit,131,261,l.right()-134,14,hot,true,L"Consolas",true);
        }else if(id==GpsWeek && !v.fields.empty()){
            label(config.tr(text)+L"   "+v.legend,131,242,l.right()-134,12,mint,true,L"Bahnschrift",true);
            label(config.tr(v.fields.front().title)+L"   "+v.fields.front().text(config),131,261,l.right()-134,13,hot,true,L"Consolas",true);
        }else if(id==PcPower){
            label(config.tr(v.caption),131,242,85,12,mint,false,L"Bahnschrift",true);
            label(config.tr(v.legend),131,261,85,12,hot,false,L"Bahnschrift",true);
            graph(v,219,237,l.right()-222,32);
        }else if(!v.trace.empty())graph(v,129,237,l.right()-132,32);
        else{
            label(config.tr(text),131,242,l.right()-134,12,mint,true,L"Bahnschrift",true);
            wstring details=v.legend;
            if(!v.fields.empty())details=config.tr(v.fields[0].title)+L"   "+v.fields[0].text(config)+L" "+v.fields[0].unit;
            label(details,131,261,l.right()-134,13,hot,true,L"Consolas",true);
        }
        g.Restore(saved);
    }
    void diskOfMoon(double phase){
        // Scan the illuminated half of a sphere. The terminator is an ellipse.
        const float cx=94+moreX/2,cy=78+moreY/2;
        const float zoom=1+moreY/104,r=39*zoom;
        SolidBrush dark(faded(ice,27));g.FillEllipse(&dark,cx-r,cy-r,2*r,2*r);
        float cosine=float(cos(phase*deg));
        if(moreY){
            // Draw the terminator as a continuous curve at wall resolution.
            vector<PointF> limb;
            float sign=phase<180?1.f:-1.f;
            for(int i=-90;i<=90;i++)limb.emplace_back(cx+sign*r*cos(i*deg),cy+r*sin(i*deg));
            for(int i=90;i>=-90;i--)limb.emplace_back(cx+sign*r*cosine*cos(i*deg),cy+r*sin(i*deg));
            SolidBrush lit(faded(hot,226));
            g.FillPolygon(&lit,limb.data(),int(limb.size()));
        }else for(int y=-39;y<39;++y){
            float dx=sqrt(r*r-(y+.5f)*(y+.5f));
            float x=phase<180?cosine*dx:-dx;
            box(94+x,78+y,dx*(1-cosine),1.18f,faded(hot,226));
        }
        for(auto pt:{PointF(86,55),PointF(76,72),PointF(83,83),PointF(110,64),PointF(120,75),PointF(98,100)}){
            float r=(pt.X==76?9.f:pt.X==98?4.f:6.f)*zoom;
            pt.X=cx+(pt.X-94)*zoom;pt.Y=cy+(pt.Y-78)*zoom;
            SolidBrush maria(Color(50,17,9,4));g.FillEllipse(&maria,pt.X-r,pt.Y-r,r*2,r*2);
            ring(pt.X,pt.Y,r,faded(ice,63),.6f);
        }
        ring(cx,cy,r,faded(ice,200));ring(cx,cy,45*zoom,faded(ice,76),.6f);
        for(int i=0;i<36;i++){
            double a=i*10*deg;
            auto n=i%9?47.f:51.f;stroke(cx+45*zoom*cos(a),cy+45*zoom*sin(a),cx+n*zoom*cos(a),cy+n*zoom*sin(a),i%9?ice:mint,.8f);
        }
        for(auto side:{-1,1})for(int i=-3;i<=3;i++)stroke(cx+side*62*zoom,cy+9*i*zoom,cx+side*(i?66:73)*zoom,cy+9*i*zoom,faded(line,150));
    }
    void worldPanel(const Instrument& v,size_t focus){
        const float cx=94+moreX/2,cy=78+moreY/2;
        double scale=std::min((171.+moreX)/360,(94.+moreY)/180);
        auto project=[=](double lat,double lon){return PointF(float(cx+lon*scale),float(cy-lat*scale));};
        auto state=g.Save();g.SetClip(RectF(8,31,172+moreX,94+moreY),CombineModeIntersect);
        for(int j=-2;j<=2;j++)stroke(9,cy+j*30*scale,179+moreX,cy+j*30*scale,faded(ice,60),.6f);
        for(int j=-5;j<=5;j++)stroke(cx+j*30*scale,34,cx+j*30*scale,122+moreY,faded(ice,60),.6f);
        auto paths=[&](const vector<vector<POINT>>& data,bool fill){
            Pen pen(fill?faded(ice,190):faded(hot,144),fill?.65f:.52f);
            SolidBrush brush(faded(ice,48));vector<PointF> poly;
            for(auto& path:data){
                poly.clear();
                for(auto& pt:path)poly.push_back(project(pt.y*.1,pt.x*.1));
                if(fill && poly.size()>2)g.FillPolygon(&brush,poly.data(),int(poly.size()));
                if(poly.size()>1)g.DrawLines(&pen,poly.data(),int(poly.size()));
            }
        };
        paths(continents(),true);
        if(l.focus==Daylight){
            for(int i=0;i<int(scale*360);i++){
                double lon=i/scale-180;
                double y=atan(-cos((lon-v.angle)*deg)/tan(v.phase*deg))/deg;
                float edge=project(y,lon).Y;
                float north=cy-90*scale,south=cy+90*scale;
                box(cx-180*scale+i,v.phase>=0?north:edge,1.05f,v.phase>=0?edge-north:south-edge,faded(hot,93));
            }
            auto sun=project(v.phase,std::remainder(v.angle,360.));ring(sun.X,sun.Y,3,hot,2);
        }else paths(v.paths,false);
        auto home=project(config.place.lat,config.place.lon);
        box(home.X-1.7f,home.Y-1.7f,3.4f,3.4f,mint);
        for(size_t i=0;i<v.points.size();++i){
            auto& p=v.points[i];auto pt=project(p.lat,p.lon);
            box(pt.X-1.25f,pt.Y-1.25f,2.5f,2.5f,hot);
            if(i==focus)ring(pt.X,pt.Y,5,mint,1.4f);
        }
        g.Restore(state);
    }
    void planetPanel(const Instrument& v,size_t focus){
        const float cx=94+moreX/2,cy=81+moreY/2;
        float zoom=1+moreY/102;
        constexpr float sizes[]={1.85f,2.3f,2.5f,2.f,3.3f,2.9f,2.4f,2.4f};
        if(v.points.size()!=std::size(sizes))return;
        if(quasar()){qPlanets(v,focus);return;}
        if(skin)calibration(cx-40*zoom,cy-40*zoom,80*zoom,80*zoom);
        const Color gold(255,209,100);
        auto disk=[&](float x,float y,float r,Color color){
            SolidBrush fill(color);g.FillEllipse(&fill,x-r,y-r,2*r,2*r);
        };
        // Look down from ecliptic north. Only the radius is schematic.
        std::array<PointF,8> dots;
        for(size_t i=0;i<dots.size();++i){
            double angle=v.points[i].lon*deg;
            float r=(9.5f+5.2f*i)*zoom;
            ring(cx,cy,r,i==focus?faded(hot,195):faded(ice,85),i==focus?1.f:.65f);
            dots[i]={cx+r*float(cos(angle)),cy-r*float(sin(angle))};
        }
        // Keep labels in the same vertical order as their planets. Reserve a
        // separate row even if all eight planets line up on one side of the Sun.
        for(bool right:{false,true}){
            vector<size_t> order;
            for(size_t i=0;i<dots.size();++i)if((dots[i].X>=cx)==right)order.push_back(i);
            if(order.empty())continue;
            std::sort(order.begin(),order.end(),[&](size_t a,size_t b){return dots[a].Y<dots[b].Y;});
            float gap=std::min(17.f+moreY*.11f,(87.f+moreY)/std::max(1.f,float(order.size()-1)));
            float x=right?cx+48*zoom:cx-48*zoom;
            // Start near the marker, spreading out the innermost callouts.
            std::array<float,8> rows;
            for(size_t j=0;j<order.size();++j){
                auto p=dots[order[j]];
                float y=p.Y+(p.Y-cy)*std::abs(x-p.X)/(58.f*zoom);
                rows[j]=std::clamp(y,37+gap*j,124.f+moreY);
            }
            for(size_t j=order.size()-1;j>0;--j)rows[j-1]=std::min(rows[j-1],rows[j]-gap);
            for(size_t j=0;j<order.size();++j){
                auto i=order[j];auto p=dots[i];
                float y=rows[j];
                auto ink=i==focus?(terminal()?red:mint):ice;
                stroke(x,y,p.X,p.Y,faded(ink,i==focus?235:128),i==focus?1.f:.7f);
                label(config.tr(v.points[i].name),right?x+3:8,y,cx-48*zoom-11,10.3f,ink,!right,L"Bahnschrift",true);
            }
        }
        if(aero())aero::bead(g,cx,cy,5.3f*zoom,gold);
        else {disk(cx,cy,5.3f*zoom,hot);disk(cx,cy,3.6f*zoom,gold);}
        for(int k=0;k<12;k++){
            auto a=k*30*deg;
            stroke(cx+6*zoom*cos(a),cy+6*zoom*sin(a),cx+7.3*zoom*cos(a),cy+7.3*zoom*sin(a),hot,.9f);
        }
        for(size_t i=0;i<dots.size();++i){
            auto x=dots[i].X,y=dots[i].Y,r=sizes[i]*zoom;
            auto ink=i==2?ice:i>=6?Color(121,186,240):i==1||i==5?gold:hot;
            disk(x,y,r+.75f,Color(12,19,28));
            if(aero())aero::bead(g,x,y,r,i==2?mint:i==3?Color(255,147,131):ink);
            else disk(x,y,r,ink);
            if(i==4)stroke(x-2.8f*zoom,y,x+2.8f*zoom,y,gold,1.f);
            if(i==5)stroke(x-4.9f*zoom,y+1.9f*zoom,x+4.9f*zoom,y-1.9f*zoom,gold,1.1f);
            if(i==focus)ring(x,y,r+1.85f,terminal()?red:mint,1.f);
        }
        if(moreY)g.TranslateTransform(0,moreY);
        stroke(9,135,179+moreX,135,faded(line,165));
        label(format(L"%02u",unsigned(focus+1)),9,149,16,11.5f,mint,false,L"Consolas");
        label(config.tr(v.points[focus].name),29,149,78+moreX,13,hot,false,L"Bahnschrift",true);
        label(v.points[focus].subtitle,107+moreX,149,72,12.5f,ice,true,L"Consolas",true);
    }
    void region(const Instrument& v,size_t focus){
        const bool sky=v.kind==Instrument::Solar;
        const bool rain=v.kind==Instrument::Precipitation;
        float cx=94+moreX/2,cy=78+moreY/2;
        float radius=43+moreY/2,span=v.range;
        for(auto& row:v.points)span=std::max(span,float(row.miles));
        if(!rain)for(int n:{5,10,20,35,50,75,100,150,200,250,500})if(span<=n){span=float(n);break;}
        auto state=g.Save();g.SetClip(RectF(8,30,172+moreX,95+moreY),CombineModeIntersect);
        vector<PointF> dots;
        for(auto& pt:v.points){
            auto r=sky?radius*(1-pt.strength/90.):radius*pt.miles/span;
            dots.emplace_back(cx+r*sin(pt.bearing*deg),cy-r*cos(pt.bearing*deg));
        }
        if(!sky){
            auto& map=featureMap?*featureMap:surface.regionalMaps[l.focus];
            auto loaded=backdrop(map,int(round(span)),true);
            if(skin)calibration(26,46,136+moreX,64+moreY);
            if(rain && !v.frames.empty()){
                auto& data=v.frames[(model.viewUtc-v.stamp)%v.frames.size()];
                if(data.size()==256*256){
                    Bitmap frame(256,256,1024,PixelFormat32bppPARGB,reinterpret_cast<BYTE*>(const_cast<uint32_t*>(data.data())));
                    g.DrawImage(&frame,RectF(cx-2*radius,cy-2*radius,4*radius,4*radius));
                }
            }
            if(l.focus==Parks){
                vector<PointF> line;
                for(size_t i=0;i<v.points.size();++i)if(auto& area=v.points[i].park){
                    Pen edge(faded(mint,i==focus?245:149),i==focus?1.2f:.8f);
                    for(const auto& outline:area->outlines){
                        line.clear();
                        for(auto pt:outline)line.emplace_back(cx+radius*pt.east/span,cy-radius*pt.north/span);
                        if(line.size()>=2)g.DrawLines(&edge,line.data(),int(line.size()));
                    }
                }
            }
            if(l.focus==FlightRestrictions){
                for(size_t i=0;i<v.points.size();++i){
                    const auto& area=*v.points[i].restriction;
                    const auto* slot=area.next(model.viewUtc);
                    if(!slot)continue;
                    auto color=slot->start<=model.viewUtc?red:hot;
                    SolidBrush fill(faded(color,i==focus?70:34));
                    Pen edge(faded(color,i==focus?235:155),i==focus?1.2f:.8f);
                    for(const auto& outline:area.outlines){
                        vector<PointF> shape;shape.reserve(outline.size());
                        for(auto pos:outline)shape.emplace_back(cx+radius*pos.east/span,cy-radius*pos.north/span);
                        g.FillPolygon(&fill,shape.data(),int(shape.size()));
                        g.DrawPolygon(&edge,shape.data(),int(shape.size()));
                    }
                }
            }
            if(loaded)cityLabels(map,true,dots.data(),dots.size());
            for(int i=-3;i<=3;i++)stroke(cx+i*radius/2,31,cx+i*radius/2,125+moreY,faded(ice,68),.6f);
            for(int i=-2;i<=2;i++)stroke(8,cy+i*radius/2,180+moreX,cy+i*radius/2,faded(ice,68),.6f);
            label(format(L"%.0f %ls",span,config.tr(L"MI")),129+moreX,36,49,9.5f,ice,true,L"Consolas");
        }else{
            for(int i=0;i<36;++i){
                double a=i*10*deg;float r=radius+(i%3?2:5);
                stroke(cx+radius*sin(a),cy-radius*cos(a),cx+r*sin(a),cy-r*cos(a),ice,.75f);
            }
            label(L"W",cx-radius-23,cy,15,11,ice);label(L"E",cx+radius+14,cy,15,11,ice);
        }
        for(float r:{radius/2,radius})ring(cx,cy,r,faded(ice,127),.75f);
        stroke(cx,31,cx,125+moreY,faded(ice,105),.7f);stroke(8,cy,180+moreX,cy,faded(ice,105),.7f);
        label(L"N",10,37,10,10,ice);stroke(13,44,13,53,ice);
        polygon({{10,47},{13,42},{16,47}},ice);
        polygon({{cx-3,cy},{cx,cy-3},{cx+3,cy},{cx,cy+3}},mint);
        if(l.focus==Sun){
            float r=radius*(1-std::abs(v.phase)/90);
            float x=cx+r*sin(v.angle*deg),y=cy-r*cos(v.angle*deg);
            stroke(cx,cy,x,y,hot);ring(x,y,4,hot,2);
            for(int i=0;i<8;i++){
                auto a=i*45*deg;stroke(x+6*cos(a),y+6*sin(a),x+9*cos(a),y+9*sin(a),hot);
            }
            label(v.phase<0?L"EL −":L"EL +",135+moreX,37,40,10,mint,true,L"Consolas");
        }
        // A city or port can have several reports at this scale. Keep every
        // entry in the rotation while drawing one count at each tight group.
        vector<unsigned> counts;
        vector<bool> activeGroup;
        if(l.focus==FlightRestrictions){
            counts.resize(dots.size());activeGroup.resize(dots.size());
            for(size_t k=0;k<dots.size();++k){
                auto i=(focus+k)%dots.size(),group=i;
                for(size_t j=0;j<dots.size();++j)if(counts[j] &&
                    std::hypot(dots[i].X-dots[j].X,dots[i].Y-dots[j].Y)<7){group=j;break;}
                ++counts[group];
                if(auto& zone=v.points[i].restriction)
                    if(auto w=zone->next(model.viewUtc);w && w->start<=model.viewUtc)activeGroup[group]=true;
            }
        }
        for(size_t k=1;k<=dots.size();++k){
            auto i=(focus+k)%dots.size();float x=dots[i].X,y=dots[i].Y;
            auto& pt=v.points[i];bool active=i==focus;
            auto tint=pt.cautionUntil>model.viewUtc || (active && terminal())?red:active?mint:hot;
            if(pt.unmeasuredFire){
                SolidBrush dot(Color(255,61,51));g.FillEllipse(&dot,x-2,y-2,4.f,4.f);
                continue;
            }
            if(!counts.empty() && !counts[i])continue;
            if(pt.restriction){
                auto slot=pt.restriction->next(model.viewUtc);
                if(!slot)continue;
                tint=slot->start<=model.viewUtc?red:hot;
            }
            if(!counts.empty() && counts[i]>1){
                SolidBrush shade(Color(240,10,18,28));
                g.FillEllipse(&shade,x-5,y-5,10.f,10.f);
                ring(x,y,5,activeGroup[i]?red:tint,.8f);
                label(std::to_wstring(counts[i]),x-5,y,10,9.4f,tint,false,L"Consolas",true,true);
            }else if(l.focus==Parks){
                polygon({{x,y-4},{x+3,y+2},{x-3,y+2}},active?hot:mint);
                stroke(x,y+2,x,y+4,active?hot:mint);
            }else if(l.focus==Rail && pt.glyph!=Glyph::Generic && pt.course>=0){
                auto transform=g.Save();
                g.TranslateTransform(x,y);g.RotateTransform(float(pt.course));
                g.ScaleTransform(.67f,.67f);geography::vehicle(g,pt.glyph,tint);g.Restore(transform);
            }else if(pt.restriction){
                polygon({{x,y-3},{x+3,y},{x,y+3},{x-3,y}},tint);
            }else if(l.focus==Quakes||l.focus==Lightning){
                float age=pt.utc<model.viewUtc?float(model.viewUtc-pt.utc):0;
                int alpha=255-int(170*std::min(1.f,age/(l.focus==Quakes?86400.f:1800.f)));
                float r=l.focus==Quakes?float(std::clamp(1.4*pt.strength,1.8,8.)):2;
                ring(x,y,r,faded(tint,BYTE(alpha)),1.1f);
                if(active)ring(x,y,r+1+float(model.viewUtc%5)*1.9f,faded(tint,175-30*(model.viewUtc%5)));
            }else if(l.focus==Fires || l.focus==Wildfires){
                polygon({{x,y-3.2f},{x-3,y+2},{x+3,y+2}},tint);
            }else if(l.focus==Rail||l.focus==Road){
                box(x-2,y-2,4,4,tint);
            }else{
                SolidBrush dot(tint);g.FillEllipse(&dot,x-2,y-2,4.f,4.f);
            }
            if(active){ring(x,y,7,tint,1.15f);stroke(x-10,y,x-5,y,tint);stroke(x+5,y,x+10,y,tint);}
        }
        if(l.focus==FlightRestrictions)
            if(!terminal())box(19,30,109,12,Color(195,9,16,25));
        if(l.focus==FlightRestrictions && !v.points.empty()){
            if(auto slot=v.points[focus].restriction->next(model.viewUtc)){
                bool live=slot->start<=model.viewUtc;
                auto text=wstring(config.tr(live?L"ACTIVE":L"UPCOMING"))+L" "+remaining(live?slot->end:slot->start,model.viewUtc);
                label(text,21,36,104,10,live?red:hot,false,L"Consolas",true);
            }
        }
        g.Restore(state);
    }
    void dish(const DsnLink& a,size_t index,size_t count){
        const auto* mono=L"Consolas";
        // Elevation view. The rim and hoops are sections of a projected paraboloid.
        const auto dim=faded(ice,100);
        auto diagram=g.Save();
        if(moreY){
            // Only the antenna schematic uses the expanded drawing scale.
            float zoom=1+moreY/94;
            g.TranslateTransform(9,31);
            g.ScaleTransform(zoom,zoom);
            g.TranslateTransform(-9,-31);
        }
        for(int k=0;k<5;k++)stroke(12,40+k*20,95,40+k*20,faded(ice,36),.75f);
        for(int k=0;k<5;k++)stroke(14+k*20,37,14+k*20,120,faded(ice,36),.75f);
        stroke(18,121,88,121,ice);
        for(float sign:{-1.f,1.f}){
            stroke(51+sign*5,87,51+sign*18,118,hot,1.7f);
            stroke(51+sign*13,118,51-sign*9,100,line);
            stroke(51+sign*9,100,51-sign*4,89,line);
            box(51+sign*17-6,117,12,3,hot);
        }
        stroke(40,100,62,100,line);
        auto saved=g.Save();
        g.TranslateTransform(51,85);
        g.RotateTransform(-float(a.elevation));
        stroke(0,0,9,0,line,5);
        g.TranslateTransform(6,0);
        for(float t:{.33f,.66f,1.f}){
            float x=14*t*t;
            Pen hoop(t==1?hot:faded(line,165),t==1?1.4f:.85f);
            g.DrawEllipse(&hoop,x-7*t,-31*t,14*t,62*t);
        }
        for(int k=0;k<12;++k){
            float dx=7*cos(k*30*deg),dy=31*sin(k*30*deg);
            Pen rib(k%3?faded(line,191):hot,k%3?.8f:1.35f);
            g.DrawBezier(&rib,0.f,0.f,dx/3,dy/3,(14+2*dx)/3,2*dy/3,14+dx,dy);
        }
        for(float sign:{-1.f,1.f})stroke(14,sign*30,31,0,ice,1.1f);
        box(28,-2,6,4,hot);
        if(a.receiving || a.transmitting){
            int active=config.animate?int(model.viewUtc%3):1;
            for(int i=0;i<3;i++){
                int phase=a.receiving?2-i:i;
                float r=7+4*i;
                Pen wave(phase==active?mint:faded(mint,127),1.45f);
                g.DrawArc(&wave,31-r,-r,2*r,2*r,-39.f,78.f);
            }
        }
        g.Restore(saved);
        ring(51,85,4.5f,hot,1.6f);
        box(49.5f,83.5f,3,3,ice);

        g.Restore(diagram);
        if(moreX){
            const float left=286,right=178+moreX,span=right-left;
            label(format(L"%02u/%02u",unsigned(index+1),unsigned(count)),left,38,span,10.6f,ice,true,mono);
            label(a.craft,left,74,span,23,hot,true,L"Bahnschrift",true);
            stroke(left,96,right,96,dim);
            label(a.band,left,113,span-65,13,ice,false,mono,true);
            label(L"RX",right-52,113,18,12,a.receiving?mint:dim,true,mono);
            label(L"TX",right-18,113,18,12,a.transmitting?mint:dim,true,mono);
            double level=a.power<0?(a.power+180)/120:a.power/100;
            for(int i=0;i<32;i++)box(left+span*i/32,135,span/32-2,20,i<level*32?line:faded(line,50));
            Instrument series;series.trace.assign(a.history.begin(),a.history.end());
            if(series.trace.empty())series.trace.push_back(a.power);
            graph(series,left,170,span,127);
            return;
        }
        label(format(L"%02u/%02u",unsigned(index+1),unsigned(count)),105,38,73,10.6f,ice,true,mono);
        label(a.craft,104,58,74,23,hot,true,L"Bahnschrift",true);
        stroke(105,73,178,73,dim);
        label(a.band,105,85,24,13,ice,false,mono,true);
        label(L"RX",134,85,18,12,a.receiving?mint:dim,true,mono);
        label(L"TX",160,85,18,12,a.transmitting?mint:dim,true,mono);
        // Keep the instantaneous meter visible as real five-minute samples arrive.
        bool trend=a.history.size()>1;
        double level=a.power<0?(a.power+180)/120:a.power/100;
        for(int k=0;k<15;k++){
            box(105+5*k,99,3.5f,trend?6:13,k<level*15?line:faded(line,50));
            if(!trend)stroke(105+5*k,116,105+5*k,k%5?118:121,dim);
        }
        if(trend){
            for(int k=0;k<3;k++)stroke(105,109+k*6,178,109+k*6,dim,.65f);
            auto [lo,hi]=std::minmax_element(a.history.begin(),a.history.end());
            double span=std::max(a.receiving?6.:1.,*hi-*lo);
            auto y=[&](double p){return float(115-11*(p-(*lo+*hi)/2)/span);};
            float dx=72.f/(a.history.size()-1);
            for(size_t i=1;i<a.history.size();++i)
                stroke(105+(i-1)*dx,y(a.history[i-1]),105+i*dx,y(a.history[i]),ice,1.25f);
            box(175,y(a.history.back())-2,4,4,mint);
        }
    }
    void junoPanel(const Instrument& view){
        if(!view.jovian)return;
        const auto& m=*view.jovian;
        const auto* mono=L"Consolas";
        const auto gold=Color(255,209,100);
        const float cx=94+moreX/2,cy=79+moreY/2,zoom=1+moreY/96,r=zoom*std::max(6.f,m.radius);
        for(float x:{10.f,178.f+moreX})for(float y:{32.f,125.f+moreY}){
            stroke(x,y,x+(x<cx?6:-6),y,faded(ice,145));
            stroke(x,y,x,y+(y<cy?5:-5),faded(ice,145));
        }
        for(int i=-3;i<=3;++i){
            float x=cx+i*20*zoom;
            stroke(x,cy-1,x,cy+1,faded(ice,68),.75f);
            stroke(x-1,cy,x+1,cy,faded(ice,68),.75f);
        }
        // Thin belts and an oblate limb, oriented to Jupiter's projected pole.
        auto saved=g.Save();
        g.TranslateTransform(cx,cy);
        g.RotateTransform(m.northAngle);
        Pen rim(hot,1.15f);
        SolidBrush fill(faded(line,80));
        g.FillEllipse(&fill,-r,-.93f*r,2*r,1.86f*r);
        g.DrawEllipse(&rim,-r,-.93f*r,2*r,1.86f*r);
        for(float h:{-.65f,-.28f,.25f,.6f}){
            float x=r*sqrtf(1-h*h);
            stroke(-x,h*r*.93f,x,h*r*.93f,hot,std::abs(h)<.4f?1.5f:.65f);
        }
        g.Restore(saved);
        struct Tag {float x,y,w,radius;wstring name;Color ink;};
        vector<Tag> tags;
        auto tag=[&](float x,float y,float width,float size,const wchar_t* name,Color ink){
            wstring text=config.tr(name);
            for(auto& c:text)c=towupper(c);
            tags.push_back({x,y,width,size,text,ink});
        };
        if(m.tracked){
            auto a=m.craft;
            float x=cx+a.x*zoom,y=cy+a.y*zoom;
            auto ink=a.hidden?faded(gold,145):gold;
            if(m.outside){
                float h=std::hypot(a.x,a.y),dx=a.x/h,dy=a.y/h;
                polygon({{x+dx*4,y+dy*4},{x-dx*5-dy*3.7f,y-dy*5+dx*3.7f},
                         {x-dx*3,y-dy*3},{x-dx*5+dy*3.7f,y-dy*5-dx*3.7f}},ink);
                stroke(x-dx*6,y-dy*6,x-dx*10,y-dy*10,ink,1.3f);
            }else{
                // The Y-shaped three-panel spacecraft from the original dashboard.
                for(int k=0;k<3;k++){
                    float dx=cos((90+120*k)*deg),dy=sin((90+120*k)*deg);
                    stroke(x,y,x+5*dx,y+5*dy,ink,1.7f);
                }
            }
            tag(x,y,26,6,L"JUNO",ink);
        }
        tag(cx,cy,44,r+1,L"Jupiter",hot);
        const wchar_t* names[]={L"Callisto",L"Ganymede",L"Europa",L"Io"};
        const float widths[]={50,50,38,16};
        for(int k=0;k<4;k++){
            auto a=m.moons[3-k];
            float x=cx+a.x*zoom,y=cy+a.y*zoom;
            auto ink=a.hidden?faded(ice,143):ice;
            ring(x,y,2,ink,1.2f);
            if(!a.hidden)box(x-.65f,y-.65f,1.3f,1.3f,mint);
            tag(x,y,widths[k],3,names[k],ink);
        }
        // Find a clear label beside each marker, especially during conjunctions.
        vector<RectF> occupied;
        for(auto& a:tags)occupied.emplace_back(a.x-a.radius,a.y-a.radius,2*a.radius,2*a.radius);
        for(const auto& a:tags){
            float score=1e8f;
            RectF best;
            for(float dy:{0.f,-13.f,13.f,-26.f,26.f,-39.f,39.f,-52.f,52.f})for(int side:{1,-1,0}){
                if(!dy && !side)continue;
                float left=std::clamp(a.x+side*(a.w/2+a.radius+3)-a.w/2,11.f,177+moreX-a.w);
                float top=std::clamp(a.y+dy-6,32.f,113.f+moreY);
                RectF area(left,top,a.w,12);
                float cost=std::hypot(left+a.w/2-a.x,top+6-a.y)+(side<0?2:0);
                for(auto& other:occupied)if(area.IntersectsWith(other))cost+=1000;
                if(cost<score){score=cost;best=area;}
            }
            occupied.push_back(best);
            float x=std::clamp(a.x,best.X+2,best.X+a.w-2),y=std::clamp(a.y,best.Y+1,best.Y+11);
            float d=std::hypot(x-a.x,y-a.y);
            if(d>a.radius+6)stroke(a.x+(x-a.x)*a.radius/d,a.y+(y-a.y)*a.radius/d,x,y,faded(a.ink,133),.75f);
            label(a.name,best.X,best.Y+6,a.w,10.6f,a.ink,false,mono,true,true);
        }
        if(moreY)g.TranslateTransform(0,moreY);
        stroke(9,130,179+moreX,130,faded(line,165));
        if(m.nextObservation && m.tracked){
            label(view.caption,9,147,60,13,hot,false,mono);
            label(config.timeLabel(m.nextObservation,true),68+moreX,147,111,12.5f,mint,true,mono,true);
        }else{
            label(m.tracked?L"JPL / HORIZONS":config.tr(L"Moons only"),9,147,100,11.5f,hot,false,mono,true);
            label(config.place.name,111+moreX,147,68,11.5f,ice,true,L"Segoe UI",true);
        }
    }
    void stationPanel(const Instrument& v){
        if(!v.station)return;
        const auto& orbit=*v.station;
        if(l.focus==Orbitals){
            auto saved=g.Save();
            g.TranslateTransform(8,30);
            drawOrbitals(g,surface,model,config,orbit.id,172+moreX,99+moreY);
            g.Restore(saved);
            stroke(9,131+moreY,179+moreX,131+moreY,faded(ice,138),.8f);
            label(v.caption,10,146+moreY,78+moreX/2,14,hot,false,L"Consolas",true);
            label(v.legend,93+moreX/2,146+moreY,85+moreX/2,14,hot,true,L"Consolas",true);
            return;
        }
        auto& layer=featureMap?*featureMap:surface.regionalMaps[CrewStations];
        const float cx=94+moreX/2,cy=78+moreY/2,r=43+moreY/2;
        const int mid=int(orbit.track.size()/2);
        const auto* mono=L"Consolas";
        auto point=[&](int i){
            const auto& pt=orbit.track[mid+i];
            return PointF(cx+r*pt.east/orbit.radius,cy-r*pt.north/orbit.radius);
        };
        auto saved=g.Save();
        g.SetClip(RectF(8,31,172+moreX,94+moreY),CombineModeIntersect);
        // A separate north-up map follows the station, regardless of the
        // observer's location or the satellite grid's sky/map switch.
        bool mapped=backdrop(layer,orbit.radius,true,&orbit.center);
        if(skin)calibration(25,46,138+moreX,64+moreY);
        for(int i=-3;i<=3;++i){
            float d=r*i/2;
            auto guide=faded(ice,i?36:86);
            stroke(cx+d,31,cx+d,125+moreY,guide,.65f);
            if(std::abs(i)<=2)stroke(8,cy+d,180+moreX,cy+d,guide,.65f);
        }
        ring(cx,cy,r,faded(ice,110),.75f);
        PointF markers[]{point(-6),point(-3),point(3),point(6)};
        if(mapped)cityLabels(layer,true,markers,std::size(markers));
        for(int i=-mid;i<mid;++i){
            auto a=point(i),b=point(i+1);
            if(i<0){
                stroke(a.X,a.Y,a.X+.54f*(b.X-a.X),a.Y+.54f*(b.Y-a.Y),ice,1.1f);
            }else{
                stroke(a.X,a.Y,b.X,b.Y,faded(line,215),1.35f);
                if(i==4 || i==9){
                    float x=b.X-a.X,y=b.Y-a.Y,k=4/std::max(1.f,std::hypot(x,y));
                    x*=k;y*=k;
                    polygon({{b.X+x*.45f,b.Y+y*.45f},{b.X-x-y*.72f,b.Y-y+x*.72f},
                             {b.X-x+y*.72f,b.Y-y-x*.72f}},hot);
                }
            }
        }
        // Solar arrays flank the fixed station marker. Course is indicated by
        // the track arrows, not by an estimate of the spacecraft's attitude.
        SolidBrush ink(Color(235,9,19,28));g.FillEllipse(&ink,cx-12,cy-12,24.f,24.f);
        ring(cx,cy,12,terminal()?red:ice,.95f);
        stroke(cx-9,cy,cx+9,cy,mint,1.6f);
        for(int x:{-8,-5,3,6})for(int y:{-6,1})box(cx+x,cy+y,2,5,hot);
        box(cx-1.4f,cy-4,2.8f,8,mint);
        g.Restore(saved);
        label(L"N",9,36,12,10,ice,false,mono);
        stroke(12,45,12,55,ice,.8f);
        polygon({{9,46},{12,41},{15,46}},ice);
        label(L"500 MI",131+moreX,36,48,10,ice,true,mono);
        label(format(L"#%u",orbit.id),130+moreX,120+moreY,49,9.5f,ice,true,mono);
        if(model.satellites.sky.cached)label(config.tr(L"CACHED"),9,120+moreY,51,9.5f,mint,false,mono,true);
        stroke(9,130+moreY,179+moreX,130+moreY,faded(ice,138),.8f);
        label(v.caption,10,146+moreY,78+moreX/2,14,hot,false,mono,true);
        label(v.legend,93+moreX/2,146+moreY,85+moreX/2,14,hot,true,mono,true);
        stroke(cx,138+moreY,cx,154+moreY,faded(ice,130),.8f);
    }
    void skyPanel(const Instrument& v,size_t focus){
        if(!v.sky)return;
        const auto& sky=*v.sky;
        // Make room for long unbroken constellation names on the small dome.
        const float cx=moreX?61+moreX*.36f:52,cy=83+moreY/2,r=moreX?46+moreY/2:40;
        const auto* mono=L"Consolas";
        auto elapsed=model.viewUtc>v.stamp?model.viewUtc-v.stamp:0;
        const bool day=sky.sunAltitude>=0;
        auto dot=[&](float x,float y,float radius,Color tint){
            SolidBrush pen(tint);
            g.FillEllipse(&pen,x-radius,y-radius,2*radius,2*radius);
        };
        ring(cx,cy,r,faded(ice,185),.85f);
        for(int i=1;i<=2;++i)ring(cx,cy,r*i/3,faded(ice,54),.6f);
        for(int i=0;i<12;++i){
            float a=i*30*deg,x=std::sin(a),y=std::cos(a);
            stroke(cx,cy,cx+r*x,cy+r*y,faded(ice,i%3?33:70),.55f);
            stroke(cx+(r-2)*x,cy+(r-2)*y,cx+r*x,cy+r*y,faded(ice,155),.8f);
        }
        for(auto [text,x,y]:{std::tuple{L"N",cx,cy-r-5},std::tuple{L"S",cx,cy+r+5},
                             std::tuple{L"E",cx-r-5,cy},std::tuple{L"W",cx+r+5,cy}})
            label(text,x-5,y,10,9,ice,false,mono,true,true);
        size_t count=std::min<size_t>(12,sky.figures.size());
        size_t selected=count?(elapsed/5)%count:0;
        auto drawLines=[&](const StarView::Figure& figure,bool active){
            auto color=active?hot:faded(ice,day?80:128);
            for(auto& [a,b]:figure.lines)
                stroke(cx+a.x*r,cy+a.y*r,cx+b.x*r,cy+b.y*r,color,active?1.2f:.68f);
        };
        for(size_t i=0;i<count;++i)if(i!=selected)drawLines(sky.figures[i],false);
        if(count)drawLines(sky.figures[selected],true);
        for(auto& s:sky.stars){
            float radius=std::clamp(1.2f-s.mag*.23f,.42f,1.6f);
            dot(cx+r*s.x,cy+r*s.y,radius,s.mag<1.6f?hot:faded(ice,day?115:197));
        }
        auto marker=[&](const Contact& obj){
            double angle=obj.lon*deg,d=r*(1-obj.lat/90);
            return PointF(float(cx-d*std::sin(angle)),float(cy-d*std::cos(angle)));
        };
        for(const auto& obj:v.points){
            auto p=marker(obj);
            dot(p.X,p.Y,obj.strength<-8?2.7f:1.55f,hot);
        }
        float list=moreX?cx+r+22:103,span=179+moreX-list;
        label(config.tr(v.headline),list,38,span,11.5f,day?ice:mint,true,mono,true);
        stroke(list+3,48,179+moreX,48,faded(ice,130),.75f);
        label(config.tr(L"CONSTELLATIONS"),list-1,58,span+2,8.8f,ice,true,L"Bahnschrift",true);
        size_t visible=moreY?12:4,start=selected/visible*visible;
        for(size_t i=start;i<std::min(count,start+visible);++i){
            float y=73+(moreY?20:17)*(i%visible);
            if(i==selected)polygon({{list-1,y-3},{list+3,y},{list-1,y+3}},hot);
            auto color=i==selected?hot:ice;
            const auto& name=sky.figures[i].name;
            auto split=name.find(L' ');
            if(!moreX && name.size()>12 && split!=wstring::npos){
                label(name.substr(0,split),list+4,y-4,span-4,8.6f,color,true,L"Bahnschrift",true);
                label(name.substr(split+1),list+4,y+4,span-4,8.6f,color,true,L"Bahnschrift",true);
            }else label(name,list+4,y,span-4,name.size()>11?9.2f:10.6f,color,true,L"Bahnschrift",true);
        }
        stroke(9,139+moreY,179+moreX,139+moreY,faded(ice,138),.8f);
        if(!v.points.empty()){
            auto& obj=v.points[focus];
            auto p=marker(obj);
            ring(p.X,p.Y,4,mint,1);
            label(config.tr(obj.name),10,151+moreY,80+moreX,12.6f,hot,false,L"Bahnschrift",true);
            label(format(L"%03d°  +%.0f°",int(std::round(obj.lon))%360,obj.lat),88+moreX,151+moreY,90,11.5f,mint,true,mono,true);
        }else if(count)label(sky.figures[selected].name,9,151+moreY,170+moreX,11.6f,hot,false,mono,true,true);
    }
    void pollutionPanel(const Instrument& v){
        const auto& field=*v.airField;
        const float width=188+moreX,height=165+moreY,cx=width/2,cy=(airPlotTop+height)/2;
        const bool large=moreY>0;
        auto& map=featureMap?*featureMap:surface.regionalMaps[PollutionMap];
        // The weather layer fills the entire plot, including the usual sidebar.
        // Cache the sampled field and coastline together at display resolution.
        bool mapped=map.prepare(config.place,AirField::span/2,std::max(480,surface.size),false,
                                int(moreX),v.airField,0,0,false,terminal(),isScope(),0,config.skin);
        if(mapped){
            Bitmap patch(map.width,map.height,map.width*4,PixelFormat32bppPARGB,
                         reinterpret_cast<BYTE*>(map.pixels.data()));
            ImageAttributes edges;
            edges.SetWrapMode(WrapModeTileFlipXY);
            // Crop equally north and south so the plot keeps its scale and
            // the city labels stay registered with the underlying coastline.
            float crop=map.height*airPlotTop/(2.f*height);
            g.DrawImage(&patch,RectF(0,airPlotTop,width,height-airPlotTop),0,crop,
                        REAL(map.width),map.height-2*crop,UnitPixel,&edges);
        }else if(!terminal())box(0,airPlotTop,width,height-airPlotTop,Color(15,13,28));
        const auto font=terminal()?skin->fonts[Skin::Body].c_str():skin?L"Arial":L"Bahnschrift";
        const int weight=skin?FontStyleBold:FontStyleRegular;
        const Color amber=hot;
        const Color dark(10,7,17);
        if(!skin){
            for(float x:{1.f,width-1})for(float y:{1.f,height-1}){
                stroke(x,y,x+(x<cx?13:-13),y,line,2.2f);
                stroke(x,y,x,y+(y<cy?10:-10),line,2.2f);
            }
        }
        auto upper=[](wstring s){CharUpperBuffW(s.data(),DWORD(s.size()));return s;};
        auto plaque=[&](const RectF& r,Color tint,float strokeWidth){
            float x=r.X,y=r.Y,w=r.Width,h=r.Height;
            GraphicsPath outline;
            if(skin){
                float d=std::min(h*.4f,4.f);
                outline.AddArc(x,y,d,d,180,90);outline.AddArc(x+w-d,y,d,d,270,90);
                outline.AddArc(x+w-d,y+h-d,d,d,0,90);outline.AddArc(x,y+h-d,d,d,90,90);
                outline.CloseFigure();
                Pen glow(faded(tint,52),strokeWidth+1.7f);g.DrawPath(&glow,&outline);
            }else outline.AddRectangle(r);
            if(!terminal()){SolidBrush base(faded(dark,195));g.FillPath(&base,&outline);}
            Pen border(tint,strokeWidth);g.DrawPath(&border,&outline);
        };
        auto tag=[&](const RectF& r,const wstring& s,float size,Color tint,bool strong){
            plaque(r,tint,strong?1.15f:.7f);
            label(s,r.X+2,r.Y+r.Height*.5f,r.Width-4,size,tint,false,font,true,true,weight);
        };
        if(!mapped)return;

        // Labels sit next to the exact projected points. Try both sides of
        // each city, prioritizing the selected place and the largest cities.
        vector<RectF> busy;
        auto local=upper(config.place.name)+L"  "+v.headline;
        float lw=std::min(width*.54f,textWidth(local,12,font,weight)+9);
        RectF main(cx-lw/2,cy-27,lw,17);
        tag(main,local,12,amber,true);
        Pen ring(amber,1.25f);
        g.DrawEllipse(&ring,cx-4,cy-4,8.f,8.f);
        stroke(cx,cy-9,cx,cy-3,amber);stroke(cx-7,cy,cx+7,cy,amber);
        stroke(cx,cy+3,cx,cy+7,amber);
        busy.push_back(main);busy.emplace_back(cx-12,cy-10,24,20);
        auto room=[&](RectF r){
            r.Inflate(3,3);
            if(r.X<2 || r.Y<airPlotTop+2 || r.GetRight()>width-2 || r.GetBottom()>height-2)return false;
            for(auto& other:busy)if(r.IntersectsWith(other))return false;
            return true;
        };
        int remaining=large?12:5;
        for(const auto& city:map.cities){
            if(!remaining)break;
            float x=cx+city.x,y=cy+city.y;
            if(!room({x-1,y-1,2,2}) || !_wcsicmp(city.name.c_str(),config.place.name.c_str()))continue;
            float miles=AirField::span/width;
            int aqi=int(std::round(field.sample(city.x*miles,-city.y*miles)));
            auto text=upper(city.name)+L"  "+std::to_wstring(aqi);
            float w=textWidth(text,9.4f,font,weight)+8;
            if(w>width*.41f)continue;
            for(auto offset:{PointF(-w/2,-18),PointF(-w/2,5),PointF(5,-6.5f),PointF(-w-5,-6.5f)}){
                RectF pos(x+offset.X,y+offset.Y,w,13);
                if(!room(pos))continue;
                auto tint=skin?amber:ice;
                tag(pos,text,9.4f,tint,false);
                box(x-1.2f,y-1.2f,2.4f,2.4f,tint);
                busy.push_back(pos);busy.emplace_back(x-2,y-2,4,4);
                --remaining;break;
            }
        }
    }
    void headlines(const Instrument& v,size_t index){
        float w=168+moreX;
        if(v.points.empty()){
            label(config.tr(v.headline),10,80+moreY/2,w,12,ice,false,L"Segoe UI",true);
            return;
        }
        auto& p=v.points[index];
        const Color accent=p.cautionUntil>model.viewUtc?red:mint;
        auto face=config.locale().font;
        auto para=[&](const wstring& s,float y,float h,float size,int style,Color color){
            Font font(face,size,style,UnitPixel);StringFormat fmt;
            fmt.SetFormatFlags(StringFormatFlagsLineLimit);
            fmt.SetTrimming(StringTrimmingEllipsisWord);
            SolidBrush brush(color);
            g.DrawString(s.c_str(),-1,&font,RectF(10,y,w,h),&fmt,&brush);
        };
        auto place=p.utc+config.reportAge()<model.viewUtc?L"EARLIER · "+p.subtitle:p.subtitle;
        label(place,10,36,w-46,10.2f,accent,false,face,true);
        label(format(L"%02u/%02u",unsigned(index+1),unsigned(v.points.size())),10,36,w,10,ice,true,L"Consolas");
        para(p.name,45,49,11.9f,FontStyleBold,hot);
        para(p.brief,95,40+moreY,10,FontStyleRegular,ice);
        stroke(10,138+moreY,10+w,138+moreY,faded(ice,112),.7f);
        label(p.sources.empty()?v.caption:p.sources.front().title,10,149+moreY,w-78,10,accent,false,face);
        label(config.timeLabel(p.utc,true),10,149+moreY,w,10,ice,true,L"Consolas");
    }
    void eventTerminal(const SessionLog& log){
        constexpr auto mono=L"Consolas";
        constexpr float font=10.6f;
        const float end=179+moreX;
        auto amount=[](uint64_t bytes){
            if(bytes<1024)return format(L"%llu B",bytes);
            if(bytes<1048576)return format(L"%.1f KiB",bytes/1024.);
            if(bytes<1073741824)return format(L"%.1f MiB",bytes/1048576.);
            return format(L"%.1f GiB",bytes/1073741824.);
        };
        auto first=log.first(model.viewUtc);
        auto stop=std::min(first+SessionLog::visible,log.entries.size());
        for(auto i=first;i<stop;++i){
            const auto& e=log.entries[i];
            auto t=config.displayTime(e.utc);
            float y=34.4f+(i-first)*11.75f;
            label(format(L"%02d:%02d:%02d",t.wHour,t.wMinute,t.wSecond),9,y,49,font,mint,false,mono);
            if(e.bytes){
                label(e.source,61,y,66,font,ice,false,mono,true);
                label(config.tr(e.detail),130,y,end-187,font,hot,false,mono,true);
                label(amount(e.bytes),end-55,y,55,font,ice,true,mono,true);
            }else{
                auto detail=e.eventAt?config.timeLabel(e.eventAt,true):config.tr(e.detail);
                label(config.tr(e.source)+L": "+detail,61,y,end-61,font,hot,false,mono,true);
            }
        }
        stroke(9,136,end,136,faded(line,165));
        label(format(L"RX %llu  /  ",log.responses)+amount(log.bytes),9,147,end-91,11,ice,false,mono,true);
        label(format(L"%02u-%02u / %02u",unsigned(first+1),unsigned(stop),unsigned(log.entries.size())),
              end-78,147,78,11,mint,true,mono,true);
    }
    void instrument(){
        auto found=model.instruments.find(l.focus);if(found==model.instruments.end())return;
        auto& v=model.card(l.focus);
        auto focus=v.pick(model.viewUtc);
        bool fireAlert=l.focus==Wildfires && v.caution(model.viewUtc);
        const auto* mono=L"Consolas";
        bool local=v.aqi>=0 || v.kind==Instrument::Map || v.kind==Instrument::Precipitation ||
                   v.kind==Instrument::Solar || v.kind==Instrument::Lunar || v.kind==Instrument::StarDome;
        auto title=l.focus==FlightRestrictions?wstring(L"FAA TFR"):
                   wstring(config.tr(l.focus==PollutionMap?L"Air pollution":channel(l.focus).name));
        CharUpperBuffW(title.data(),DWORD(title.size()));
        float chip=std::clamp(22+title.size()*6.25f,68.f,126.f);
        if(!skin && v.airField)chip=std::min(168.f,textWidth(title,11.5f,L"Bahnschrift")+20);
        if(fireAlert){
            box(1,1,186+moreX,163+moreY,faded(Color(200,10,10),28));
            if(!skin)for(float x=chip+1;x<119;x+=6)
                polygon({{x,21},{x+3,21},{x+7,11},{x+4,11}},red);
        }
        if(!skin){
            polygon({{7,7},{chip,7},{chip-8,25},{7,25}},line);
            bool dark=line.GetR()*3+line.GetG()*6+line.GetB()<850;
            label(title,11,16,chip-18,11.5f,dark?Color(245,245,245):Color(23,9,2),false,L"Bahnschrift",true);
        }
        bool caution=fireAlert || (v.warning && !local);
        wstring right=caution?config.tr(L"CAUTION"):local?config.place.name:v.offline?L"—":config.timeLabel(v.stamp==1?model.viewUtc:v.stamp);
        if(v.kind==Instrument::StationTrack)right=v.headline;
        if(v.session)right=config.zoneLabel();
        if(v.airField)right=format(L"%ls  %d",config.tr(L"PEAK AQI"),v.airField->values[v.airField->peak]);
        if(skin)masthead(title,right,caution?red:ice,local?L"Segoe UI":mono,11.7f);
        else label(right,chip,16,180+moreX-chip,11.7f,caution?red:ice,true,local?L"Segoe UI":mono,true);
        if(v.offline && v.headline==L"No matching alerts"){
            label(config.tr(v.headline),10,80+moreY/2,168+moreX,12,ice,false,mono,true);
            return;
        }
        if(v.session){eventTerminal(*v.session);return;}
        recordLink(l.focus,focus<v.points.size()?&v.points[focus]:nullptr,0,0,188+moreX,165+moreY);
        if(newsReading(l.focus)){headlines(v,focus);return;}
        if(v.airField){if(quasar())qField(v);else pollutionPanel(v);return;}
        if(skin && !quasar() && !v.offline){
            if(v.kind==Instrument::Lunar||v.kind==Instrument::Jovian||v.kind==Instrument::Solar)
                calibration(17,38,154+moreX,80+moreY);
            if(v.kind==Instrument::StarDome||v.kind==Instrument::World)
                lattice(8,30,172+moreX,96+moreY,moreY?18:10);
        }
        auto line1=config.tr(v.caption),line2=config.tr(v.legend);
        if(v.showZone)line2=config.zoneLabel();
        auto row=[&](wstring a,wstring b,float y,bool active){
            if(active)polygon({{9,y-4},{14,y},{9,y+4}},mint);
            label(a,17,y,84+moreX,11.8f,active?mint:hot,false,L"Bahnschrift",true);
            label(b,102+moreX,y,76,11.6f,active?mint:ice,true,mono,true);
        };
        auto center=[&](wstring text,float y,float height,Color ink){
            label(text,9,y,170+moreX,height,ink,false,mono,true,true);
        };
        switch(v.kind){
        case Instrument::StationTrack:stationPanel(v);return;
        case Instrument::StarDome:skyPanel(v,focus);return;
        case Instrument::Jovian:junoPanel(v);return;
        case Instrument::Planetary:planetPanel(v,focus);return;
        case Instrument::Dish:{
            const auto& link=v.links[focus];
            dish(link,focus,v.links.size());
            line1=link.station;line2=link.dish;
            break;
        }
        case Instrument::World:worldPanel(v,focus);break;
        case Instrument::Precipitation:
            region(v,focus);
            if(!v.times.empty())line2=config.timeLabel(v.times[(model.viewUtc-v.stamp)%v.times.size()]);
            break;
        case Instrument::Lunar:if(quasar())qLunar(v.phase);else diskOfMoon(v.phase);break;
        case Instrument::Solar:case Instrument::Map:region(v,focus);break;
        case Instrument::Table:{
            auto n=v.points.size();
            bool count=v.deadline>model.viewUtc;
            if(count)center(L"T−"+remaining(v.deadline,model.viewUtc),48,22,hot);
            for(size_t i=0;i<std::min<size_t>(n,count?3:5);++i){
                auto index=(i+(n>5?focus:0))%n;auto& pt=v.points[index];
                row(config.tr(pt.name),pt.description(config),(count?74:39)+i*(count?19:18),index==focus);
            }
            if(!count && n<4 && !v.headline.empty())center(v.headline,109,14,hot);
            if(!count && n<4 && v.headline.empty() && n){
                auto& f=v.points[focus].fields;
                if(!f.empty())row(config.tr(f.front().title),f.front().text(config)+L" "+f.front().unit,104,false);
            }
            if(l.focus==HF)line2=L"D / N";
            else if(n && line1.empty())line1=channel(l.focus).source;
            if(n && line2.empty())line2=format(L"%02u/%02u",unsigned(focus+1),unsigned(n));
            break;
        }
        case Instrument::Mix:{
            const wchar_t* names[]{L"SOLAR",L"WIND",L"NUCLEAR",L"GAS",L"HYDRO",L"OTHER"};
            Color palette[]{hot,ice,mint,faded(hot,184),faded(ice,172),faded(hot,99)};
            double total=0;for(auto mw:v.trace)total+=mw;
            if(v.trace.size()!=6 || !(total>0))break;
            if(quasar()){qMix(v,total);break;}
            float x=10;
            for(int i=0;i<6;++i){
                double share=v.trace[i]/total;
                float width=float((168+moreX)*share);
                if(width>1)box(x,35,width-1,14+moreY*.42f,palette[i]);
                x+=width;
                float left=10+(i%2)*(87+moreX/2),y=65+moreY*.45f+(i/2)*(22+moreY*.2f);
                box(left,y-5,3,10,palette[i]);
                label(config.tr(names[i]),left+6,y,44+moreX/2,10.2f,hot,false,L"Bahnschrift",true);
                label(format(L"%.0f%%",100*share),left+50+moreX/2,y,30,11.2f,ice,true,mono,true);
                box(left,y+8,80+moreX/2,1,faded(ice,64));
            }
            break;
        }
        case Instrument::Chart:case Instrument::Equalizer:{
            if(l.focus==Tides){
                for(size_t i=0;i<std::min<size_t>(2,v.points.size());i++){
                    auto& pt=v.points[i];row(wstring(config.tr(pt.name))+L" "+config.timeLabel(pt.utc),pt.subtitle,40+i*17,!i);
                }
            }else{
                label(v.headline,10,48,104+moreX,26,hot,false,mono,true);
                label(v.unit,115+moreX,52,64,13.5f,ice,true,mono,true);
            }
            if(l.focus==Vram && !v.trace.empty()){
                for(int i=0;i<28;i++)box(10+i*(6+moreX/28),70,4.6f+moreX/28,13,i<v.trace.back()*.28?hot:faded(hot,49));
                graph(v,10,88,168+moreX,34+moreY);
            }else graph(v,10,70,168+moreX,52+moreY);
            break;
        }
        default:{
            wstring value=config.tr(v.headline),unit=v.unit;
            // Keep the percentage together in the large panel, including 100.0%.
            if(l.focus==GridCapacity && unit==L"%"){value+=unit;unit.clear();}
            if(skin){summary(v,value,unit);break;}
            center(value,unit.empty()?76:64,v.offline?17:v.headline.size()<=6?39:27,hot);
            if(v.aqi>=0){
                center(unit,92,13,ice);
                auto status=v.warning?red:v.aqi<=50?mint:hot;
                center(config.tr(v.airCategory()),114,12.5f,status);
            }else if(!unit.empty())center(unit,102,16,ice);
            for(float x:{12.f,176.f})for(int k=0;k<5;++k)box(x-1,38+k*3,2,1.5f,v.aqi>=0?line:mint);
            break;
        }
        }
        if(moreY)g.TranslateTransform(0,moreY);
        stroke(9,130,179+moreX,130,faded(line,165));
        if(!v.points.empty() && (v.kind==Instrument::Map || v.kind==Instrument::World)){
            auto& pt=v.points[focus];
            label(config.tr(pt.name),10,140,130+moreX,12.2f,hot,false,L"Bahnschrift",true);
            label(format(L"%02u/%02u",unsigned(focus+1),unsigned(v.highlightCount())),140+moreX,140,39,10.5f,fireAlert?ice:mint,true,mono);
            auto dist=format(pt.miles<100?L"%.1f %ls":L"%.0f %ls",pt.miles,config.tr(L"MI"));
            auto desc=pt.description(config);
            if(l.focus==Cables)desc=v.caption;
            if(l.focus==Parks)desc=L"OpenFreeMap · © OpenMapTiles · © OpenStreetMap";
            else if(pt.restriction)desc=config.tr(pt.subtitle);
            else if(v.kind==Instrument::Map){
                desc=format(L"%03d°  ",int(pt.bearing+.5)%360)+desc;
            }else if(l.focus!=Cables)dist=v.caption;
            if(l.focus==Parks)label(desc,10,154,169+moreX,7.7f,ice,false,L"Bahnschrift",true);
            else{
                label(config.tr(desc),10,154,107+moreX,10.7f,ice,false,L"Bahnschrift",true);
                label(dist,117+moreX,154,62,11,ice,true,mono,true);
            }
        }else{
            if(line1.empty())line1=channel(l.focus).source;
            if(line2.empty())line2=config.timeLabel(v.stamp);
            label(line1,9,147,100+moreX,11.6f,hot,false,L"Bahnschrift",true);
            label(line2,109+moreX,147,70,11.8f,v.aqi>=0?ice:mint,true,mono,true);
        }
    }
