    // Quasar uses a common scale for all instruments. The live readings drive
    // the plots. Only the radar sweep is decorative.
    static constexpr float qTau=6.28318530718f;
    Color qPaper() const {return ink(Skin::Paper);}
    Color qRule() const {return faded(Color(184,184,184),68);}
    Color qBlue() const {return Color(0,89,114);}
    Color qPale() const {return Color(237,231,175);}
    static wstring qUpper(wstring text){
        if(!text.empty())CharUpperBuffW(text.data(),DWORD(text.size()));
        return text;
    }
    void qText(const wstring& value,float x,float y,float width,float size,Color color,int align=0){
        type(value,x,y,width,size,color,Skin::Digits,align);
    }
    void qDot(float x,float y,float r,Color color){
        SolidBrush b(color);
        g.FillEllipse(&b,x-r,y-r,r*2,r*2);
    }
    void qArc(float x,float y,float r,float start,float sweep,Color c,float weight=1){
        if(sweep<=0 || r<=0)return;
        Pen pen(c,weight);
        g.DrawArc(&pen,x-r,y-r,2*r,2*r,start,sweep);
    }
    void qTicks(float cx,float cy,float r,int n,Color c){
        for(int k=0;k<n;++k){
            float a=qTau*k/n,u=cosf(a),v=sinf(a),end=r+(k%5?1.5f:3.4f);
            stroke(cx+r*u,cy+r*v,cx+end*u,cy+end*v,c,.6f);
        }
    }
    void qGrid(float x,float y,float w,float h,int cols,int rows){
        for(int i=0;i<=cols;i++){
            float px=x+i*w/cols;
            stroke(px,y,px,y+h,faded(ice,i%4?29:55),.55f);
            stroke(px,y+h,px,y+h-2,faded(ice,131),.6f);
        }
        for(int i=0;i<=rows;i++)stroke(x,y+i*h/rows,x+w,y+i*h/rows,qRule(),.5f);
    }
    void qFrame(float w,float h){
        for(float x:{1.f,w-1})for(float y:{1.f,h-1}){
            stroke(x,y,x+(x<2?4:-4),y,qRule(),.7f);
            stroke(x,y,x,y+(y<2?4:-4),qRule(),.7f);
        }
    }
    void qHead(const wstring& title,const wstring& tag,Color tagColor){
        float end=182+moreX;
        float room=tag.empty()?0:std::min((end-6)*.44f,textWidth(tag,10,L"Consolas")+5);
        qText(qUpper(title),6,12,end-room-7,10.7f,Color(193,193,193));
        qText(qUpper(tag),end-room,12,room,10,tagColor.GetValue()==ice.GetValue()?Color(69,173,197):tagColor,2);
        stroke(5,22,end,22,qRule(),.65f);
    }
    void qBand(float top){
        float x=l.left(),w=l.right()-x;
        stroke(x,top+2,x+w,top+2,qRule(),.65f);
        stroke(x,top+2,x,top+6,qRule(),.75f);
        stroke(x+w,top+2,x+w,top+6,qRule(),.75f);
    }
    void qMini(float x,float y,float w,float h,const std::deque<double>& values,Color color){
        if(values.empty())return;
        auto bounds=std::minmax_element(values.begin(),values.end());
        const double lo=std::min(0.,*bounds.first),range=std::max(1e-9,*bounds.second-lo);
        float dx=w/values.size();
        for(size_t i=0;i<values.size();++i){
            float a=1+float((values[i]-lo)/range)*(h-1);
            box(x+i*dx,y+h-a,std::max(.55f,dx-.7f),a,i+1==values.size()?mint:color);
        }
    }
    void qCard(float x,float y,float w,const Card& d,bool overlay){
        const auto c=d.alert?red:qPaper();
        const float h=overlay?32:40;
        if(overlay)box(x,y,w,h,faded(ink(Skin::Dark),207));
        const float suffix=d.unit.empty()?0:std::min(.36f*w,textWidth(d.unit,9,L"Consolas")+2);
        const bool gauge=d.percent>=0 && !overlay && w>=90 && d.value.size()<=4;
        float end=x+w-(gauge?28:0);
        stroke(x,y+.4f,x+w,y+.4f,qRule(),.6f);
        qText(qUpper(d.title),x+2,y+7,end-x-3,9.4f,d.alert?red:Color(175,175,175));
        type(d.value,x+2,y+(overlay?21:24),end-x-suffix-4,overlay?15:19,c,Skin::Display);
        qText(d.unit,end-suffix-2,y+(overlay?23:27),suffix,9.5f,ice,2);
        if(gauge){
            float fraction=float(std::clamp(d.percent*.01,0.,1.));
            qArc(end+14,y+20,11,-90,360,Color(53,53,53),2.5f);
            qArc(end+14,y+20,11,-90,fraction*360,d.alert?red:hot,2.5f);
            qArc(end+14,y+20,7,-90,fraction*360,ice);
            qDot(end+14+11*sinf(fraction*qTau),y+20-11*cosf(fraction*qTau),1.4f,mint);
        }
        if(!overlay && d.source<Count && model.history[d.source].size()>1)
            qMini(x+2,y+33,w-4,6,model.history[d.source],faded(hot,175));
    }

    // The ridges are overlapping time windows of the same samples, each
    // ending a little later. The front trace always reaches the current value.
    template<class Series>
    void qPlot(const Series& data,float x,float y,float w,float h,double lo,double hi,
               Color color,int layers=1,bool fill=true){
        if(data.empty())return;
        if(!(hi>lo)){lo-=.5;hi+=.5;}
        if(data.size()<12)layers=1;
        const int n=int(data.size()),stride=std::max(1,n/220);
        const int count=n-layers+1;
        const float height=layers==1?h:h*.48f;
        for(int j=0;j<layers;++j){
            const bool front=j==layers-1;
            const float bottom=y+height+(layers>1?(h-height)*j/(layers-1):0);
            vector<PointF> path;
            for(int k=0;;k=std::min(count-1,k+stride)){
                float px=x+w*k/std::max(1,count-1);
                float py=bottom-height*float(std::clamp((data[j+k]-lo)/(hi-lo),0.,1.));
                path.emplace_back(px,py);
                if(k==count-1)break;
            }
            if(fill && path.size()>1){
                SolidBrush area(layers>1?faded(ink(Skin::Dark),225):faded(qBlue(),143));
                path.emplace_back(x+w,bottom);path.emplace_back(x,bottom);
                g.FillPolygon(&area,path.data(),int(path.size()));path.resize(path.size()-2);
            }
            Pen pen(front?color:faded(qPaper(),BYTE(80+115*j/layers)),front?1.f:.72f);
            if(path.size()>1)g.DrawLines(&pen,path.data(),int(path.size()));
            if(front)qDot(path.back().X,path.back().Y,1.65f,mint);
        }
    }
    // A stack of time slices in perspective. Keep a separate, complete trace
    // below the surface so the first and last samples are easy to compare.
    void qSurface(const Instrument& v,float x,float y,float w,float h,double low,double high){
        float plot=h*.74f;
        int depth=std::min(14,int(v.trace.size()/3));
        int count=int(v.trace.size())-depth+1;
        float step=w*.74f/(count-1),span=plot*.58f;
        vector<PointF> previous;
        for(int z=0;z<depth;z++){
            float t=z/float(depth-1),left=x+w*.235f*(1-t),base=y+plot*(.6f+.38f*t);
            vector<PointF> points;
            for(int i=0;i<count;i++){
                float value=float(std::clamp((v.trace[i+z]-low)/(high-low),0.,1.));
                points.emplace_back(left+step*i,base-value*span);
            }
            points.emplace_back(left+step*(count-1),base);
            points.emplace_back(left,base);
            SolidBrush shade(faded(qBlue(),z+1==depth?106:43));
            g.FillPolygon(&shade,points.data(),int(points.size()));
            points.resize(count);
            Pen edge(z+1==depth?mint:faded(ice,BYTE(87+155*t)),.85f);
            g.DrawLines(&edge,points.data(),count);
            if(z)for(int i=0;i<count;i+=std::max(1,count/48))
                stroke(previous[i].X,previous[i].Y,points[i].X,points[i].Y,faded(hot,139),.6f);
            if(z+1==depth)qDot(points.back().X,points.back().Y,2,mint);
            previous.swap(points);
        }
        qGrid(x,y+plot+4,w,h-plot-4,20,3);
        qPlot(v.trace,x,y+plot+5,w,h-plot-6,low,high,ice);
    }
    void qGraph(const Instrument& v,float x,float y,float w,float h,double fixedHigh){
        qGrid(x,y,w,h,h>100?24:12,h>80?8:4);
        if(v.trace.empty())return;
        if(v.kind==Instrument::Equalizer){
            float step=w/v.trace.size();
            int rows=std::clamp(int(h/4),6,24);
            for(size_t i=0;i<v.trace.size();i++){
                float level=float(std::clamp(v.trace[i],0.,1.))*rows;
                for(int k=0;k<level;k++){
                    float t=float(k)/rows;
                    auto shade=t<.3f?qBlue():t<.57f?hot:t<.74f?ice:t<.9f?qPale():mint;
                    box(x+i*step,y+h-(k+1)*h/rows,step*.8f,h/rows*.74f,shade);
                }
            }
            return;
        }
        auto bounds=std::minmax_element(v.trace.begin(),v.trace.end());
        double lo=*bounds.first,hi=*bounds.second;
        for(auto n:v.second){hi=std::max(hi,n);lo=std::min(lo,n);}
        if(fixedHigh>=0){lo=0;hi=fixedHigh?fixedHigh:std::max(1.,hi*1.1);}
        if(h>100 && v.trace.size()>=12 && v.second.empty() && hi>lo){
            qSurface(v,x,y,w,h,lo,hi);
            return;
        }
        int layers=h>=50 && v.second.empty()?std::min(6,int(v.trace.size()/3)):1;
        qPlot(v.trace,x,y,w,h,lo,hi,v.warning||layers>1?mint:ice,std::max(1,layers));
        qPlot(v.second,x,y,w,h,lo,hi,mint,1,false);
    }
    void qTrace(Metric id){
        const auto& r=model.sample[id];
        const auto& values=model.history[id];
        float x=l.left(),start=x+84,w=l.right()-start-3;
        qBand(229);
        qText(r.shortName+config.tr(L" / 30s"),x+3,241,78,10,ice);
        type(r.digits+L" "+r.unit,x+3,259,77,17,qPaper(),Skin::Display);
        if(values.empty())return;
        double peak=r.percent?100:std::max(1.,*std::max_element(values.begin(),values.end())*1.06);
        qGrid(start,236,w,33,12,3);
        if(id==Rx || id==Tx){
            qMini(start,237,w,32,values,id==Rx?hot:qBlue());
        }else qPlot(values,start,237,w,31,0,peak,ice);
    }
    void qMeter(const Reading& r,bool secondary){
        float x=l.left(),w=l.right()-x;
        qBand(8);
        qText(qUpper(secondary?r.title:config.tr(L"SYSTEM STATUS")),x+3,20,w*.5f,9.8f,Color(184,184,184));
        qText(r.volumeName.empty()?r.shortName:r.volumeName,x+w*.5f,20,w*.5f-4,10,ice,2);
        type(r.digits+L"%",x+2,37,61,19,qPaper(),Skin::Display);
        float ratio=float(std::clamp(r.value*.01,0.,1.)),step=(w-68)/48;
        for(int i=0;i<48;i++){
            float px=x+65+i*step;
            auto col=i>=ratio*48?Color(50,50,50):i<24?qBlue():i<36?hot:i<43?qPale():mint;
            box(px,30,step-.85f,8,col);
            if(i%4==0)box(px,39.5f,.85f,i%12?2:4,ice);
        }
        float pos=x+65+ratio*48*step;
        stroke(pos,27,pos,42,mint,.95f);
    }
    // Each square in the capacity matrix represents one percentage point.
    void qCapacity(const Reading& r){
        int count=std::clamp(int(std::round(r.value)),0,100);
        for(int i=0;i<100;i++){
            float x=9+9.f*(i%10),y=114-9.f*(i/10);
            Color color=i<50?qBlue():i<75?hot:i<90?ice:qPale();
            box(x,y,7.4f,7.4f,i<count?(i==count-1?mint:color):Color(47,47,47));
        }
        type(r.digits,103,54,73,31,qPaper(),Skin::Display,2);
        qText(L"%",110,77,67,13,ice,2);
        auto& data=model.history[l.focus];
        qGrid(106,94,71,27,6,3);
        if(!data.empty())qPlot(data,106,95,71,25,0,100,ice);
    }
    void qForecast(const ForecastDay& day,const wchar_t* weekday,float y){
        const auto& week=model.sample.week;
        double low=day.low,high=day.high;
        for(auto& d:week){low=std::min(low,d.low);high=std::max(high,d.high);}
        float step=40.f/float(std::max(1.,high-low));
        qText(weekday,8,y,25,11,qPaper());
        weatherIcon(day.code,43,y);
        qText(format(L"%d°",config.degrees(day.low)),53,y,25,10,ice,2);
        stroke(81,y,121,y,qRule(),.8f);
        float x=81+step*float(day.low-low),end=81+step*float(day.high-low);
        stroke(x,y,end,y,hot,4);
        box(x-1,y-3,1.8f,6,ice);box(end-1,y-3,1.8f,6,mint);
        qText(format(L"%d°",config.degrees(day.high)),124,y,24,10,qPaper());
        if(day.rain>=0){
            qText(format(L"%d%%",day.rain),149,y,30,10,ice,2);
            box(150,y+6,28,1.3f,qRule());
            if(day.rain)box(150,y+6,28*std::clamp(day.rain/100.f,0.f,1.f),1.3f,hot);
        }
    }
    void qReadout(const Reading& r,bool weather){
        const auto unit=r.percent?L"%":r.unit;
        const auto& data=model.history[l.focus];
        if(weather){
            qText(qUpper(config.place.name),8,36,171,10,ice,2);
            type(r.digits,7,67,110,51,qPaper(),Skin::Display);
            type(unit,116,78,61,22,ice,Skin::Display,2);
            if(model.sample.week.size()>1){
                vector<double> low,high;
                for(auto& day:model.sample.week){low.push_back(day.low);high.push_back(day.high);}
                double a=*std::min_element(low.begin(),low.end()),b=*std::max_element(high.begin(),high.end());
                qGrid(9,100,168,27,int(low.size()-1),2);
                qPlot(low,9,101,168,25,a,b,ice);
                qPlot(high,9,101,168,25,a,b,mint,1,false);
            }else if(!model.sample.week.empty())weatherIcon(model.sample.week[0].code,150,112);
        }else if(r.percent && (l.focus==Ram || l.focus==Disk)){
            qCapacity(r);
        }else if(r.percent){
            float f=std::clamp(float(r.value*.01),0.f,1.f);
            float cx=62,cy=79;
            qTicks(cx,cy,48,60,faded(ice,148));
            for(int i=0;i<48;i++){
                float a=i*7.5f-90;
                bool lit=i<48*f;
                qArc(cx,cy,41,a,6.2f,lit?(i<24?qBlue():i<36?hot:i<43?ice:mint):Color(47,47,47),8);
            }
            qArc(cx,cy,34,-90,f*360,ice,.85f);
            qArc(cx,cy,46,360*f-92,4,mint,3);
            type(r.digits,cx-31,cy-4,62,29,qPaper(),Skin::Display,1);
            qText(unit,cx-15,cy+17,30,11,ice,1);
            qGrid(123,38,54,84,3,6);
            if(!data.empty())qPlot(data,123,39,54,82,0,100,ice);
        }else{
            type(r.digits,9,63,126,44,qPaper(),Skin::Display);
            qText(unit,137,73,41,13,ice,2);
            if(!data.empty())qMini(9,97,169,30,data,hot);
        }
        stroke(8,134,180,134,qRule(),.7f);
        qText(r.detail,8,148,72,11,ice);
        qText(r.note,81,148,99,11,qPaper(),2);
    }
    void qScope(float cx,float cy,float r){
        const auto saved=g.Save();
        g.SetClip(RectF(7,27,174+moreX,cy+r-23),CombineModeIntersect);
        stroke(8,cy,180+moreX,cy,faded(ice,88),.65f);
        stroke(cx,cy-r-4,cx,cy+r+4,faded(ice,84),.65f);
        for(int i=1;i<=4;i++)ring(cx,cy,r*i/4,faded(ice,i==4?165:77),.65f);
        qTicks(cx,cy,r,moreY?120:60,faded(ice,172));
        if(l.focus==Satellites){
            // Latitude-like guides make the satellite projection distinct from radar.
            Pen pen(faded(hot,145),.65f);
            for(int i=1;i<=3;i++){
                float d=r*i/4;
                g.DrawEllipse(&pen,cx-d,cy-r,2*d,2*r);
            }
        }else if(l.focus==Marine || l.focus==Aircraft){
            if(liveArt()){
                animatePath(MotionLayer::Rotate,faded(ice,165),.85f,{{cx,cy},{cx+r,cy}},12,310,0,{cx,cy});
                animatePath(MotionLayer::Rotate,faded(hot,38),0,{{cx,cy},{cx+r*.96f,cy-r*.265f},{cx+r,cy}},12,310,0,{cx,cy});
            }else{
                SolidBrush b(faded(hot,34));g.FillPie(&b,cx-r,cy-r,2*r,2*r,128.f,20.f);
                stroke(cx,cy,cx-.848f*r,cy+.53f*r,faded(ice,190),.9f);
            }
        }
        g.Restore(saved);
    }
    template<class Target>
    void qVectors(const vector<Target>& contacts,const vector<PointF>& pts,size_t selected){
        auto saved=g.Save();
        g.SetClip(RectF(8,29,172+moreX,moreY+(l.focus==Aircraft?109.f:96.f)),CombineModeIntersect);
        for(size_t i=0;i<contacts.size();i++){
            const auto& t=contacts[i];
            if(t.track<0)continue;
            const auto p=pts[i];
            float a=float(t.track)*qTau/360.f,dx=sinf(a),dy=-cosf(a);
            float len=i==selected?(moreY?67:24):(moreY?31:15);
            auto color=i==selected?mint:ice;
            stroke(p.X,p.Y,p.X+dx*len,p.Y+dy*len,faded(color,168),.72f);
            qDot(p.X+dx*len,p.Y+dy*len,1.15f,color);
        }
        g.Restore(saved);
        // On the large radar, compare the selected contact with the others
        // in range. Missing speeds stay blank. Headings are clockwise from north.
        if(moreY && l.widePlot && l.sideCount()>2){
            auto speed=[](const Target& t)->double{
                if constexpr(std::is_same_v<Target,Flight>)return t.groundSpeedKt.value_or(-1);
                else return t.speed;
            };
            double peak=0;
            for(const auto& t:contacts)peak=std::max(peak,speed(t));
            float x=78+moreX,cy=165;
            box(10,120,101,84,faded(ink(Skin::Dark),225));
            box(x,120,101,84,faded(ink(Skin::Dark),225));
            qText(qUpper(config.tr(L"TRACK")),13,127,95,9,ice);
            qText(qUpper(config.tr(L"SPEED")),x+3,127,66,9,ice);
            qText(config.tr(L"KT"),x+72,127,26,9,ice,2);
            qTicks(60,cy,30,40,ice);
            for(int i=1;i<=3;i++)ring(60,cy,i*10,qRule(),.65f);
            qGrid(x+4,138,93,56,8,4);
            float dx=93.f/contacts.size();
            for(size_t j=1;j<=contacts.size();j++){
                size_t i=(selected+j)%contacts.size();
                float s=float(speed(contacts[i])),h=peak>0?56*s/float(peak):0;
                if(s>=0){
                    box(x+4+dx*i,194-std::max(1.f,h),std::max(1.f,dx-2),std::max(1.f,h),i==selected?mint:qBlue());
                    if(i!=selected)box(x+4+dx*i,193-h,std::max(1.f,dx-2),1,ice);
                }
                if(contacts[i].track<0)continue;
                float a=float(contacts[i].track)*qTau/360.f;
                float u=60+29*sinf(a),v=cy-29*cosf(a);
                stroke(60,cy,u,v,i==selected?mint:hot,.9f);
                qDot(u,v,1.35f,i==selected?mint:ice);
            }
        }
    }
    // Project the actual heliocentric longitudes into a shallow orrery.
    // The orbit spacing is schematic, just as on the circular planet panel.
    void qPlanets(const Instrument& v,size_t focus){
        float x=94+moreX/2,y=80+moreY/2,w=75+moreX*.46f,h=37+moreY*.42f;
        float scale=1+moreY/140;
        // Large plots have room for the individual orbital positions. Keep
        // the compact widget focused on the selected planet's name.
        if(moreY){
            qGrid(10,36,168+moreX,82+moreY,20,10);
            for(int i=0;i<8;i++){
                float px=12+(i+.5f)*(164+moreX)/8.f;
                float lon=float(v.points[i].lon);
                auto tint=i==int(focus)?mint:ice;
                qText(qUpper(config.tr(v.points[i].name)),px-28,47,56,9.6f,tint,1);
                qText(format(L"%.1f°",lon),px-28,59,56,9.5f,qPaper(),1);
            }
            y+=17;h-=21;
        }
        stroke(8,y,180+moreX,y,qRule(),.6f);
        stroke(x,29,x,127+moreY,qRule(),.6f);
        for(int j=-8;j<=8;j++)stroke(x+w*j/8,y-1.6f,x+w*j/8,y+1.6f,faded(ice,150),.55f);
        for(int i=7;i>=0;--i){
            float a=(i+2.f)/9,p=w*a,b=h*a;
            Pen pen(faded(i==int(focus)?ice:hot,i==int(focus)?230:152),.7f);
            g.DrawEllipse(&pen,x-p,y-b,2*p,2*b);
        }
        qDot(x,y,7.4f*scale,mint);
        qArc(x,y,9*scale,0,360,faded(mint,118),.6f);
        for(size_t j=0;j<8;++j){
            size_t i=(focus+j+1)%8;
            float angle=float(v.points[i].lon)*qTau/360,frac=(i+2.f)/9;
            float px=x+frac*w*cosf(angle),py=y-frac*h*sinf(angle);
            float r=(i==4?3.6f:i==5?3.f:i<4?1.5f:2.3f)*scale;
            if(i==5)stroke(px-r*1.7f,py+r*.45f,px+r*1.7f,py-r*.45f,qPale(),.7f);
            qDot(px,py,r,i==focus?qPaper():i==4||i==5?qPale():ice);
            if(i==focus){
                ring(px,py,r+2.2f,mint,.95f);
                float yd=py<y?(moreY?75:32):124+moreY;
                stroke(px,py+(py<y?-r:r),px,yd,faded(mint,198),.75f);
                bool left=px>x;
                stroke(px,yd,px+(left?-6:6),yd,mint,.8f);
                qText(qUpper(config.tr(v.points[i].name)),left?px-81:px+8,yd,73,10.4f,qPaper(),left?2:0);
            }
        }
        float baseline=148+moreY;
        stroke(7,baseline-13,181+moreX,baseline-13,qRule(),.65f);
        qText(format(L"%02u / 08",unsigned(focus+1)),8,baseline,58,10,ice);
        qText(v.points[focus].subtitle,68,baseline,111+moreX,12,qPaper(),2);
    }
    void qLunar(double angle){
        const float cx=94+moreX/2,r=30+moreY*.41f,cy=65+moreY*.43f;
        auto phaseDisk=[&](float x,float y,float radius,double d){
            qDot(x,y,radius,Color(49,49,49));
            float sign=d<180?1.f:-1.f;
            vector<PointF> points;
            int step=radius<10?15:3;
            for(int j=-90;j<=90;j+=step)points.emplace_back(x+sign*radius*cos(j*deg),y+radius*sin(j*deg));
            for(int j=90;j>=-90;j-=step)points.emplace_back(x+sign*radius*cos(d*deg)*cos(j*deg),y+radius*sin(j*deg));
            SolidBrush lit(qPaper());g.FillPolygon(&lit,points.data(),int(points.size()));
        };
        phaseDisk(cx,cy,r,angle);
        qTicks(cx,cy,r+4,60,faded(ice,142));
        for(auto side:{-1,1}){
            stroke(cx+side*(r+8),cy,cx+side*(r+22),cy,qRule(),.75f);
            qDot(cx+side*(r+8),cy,1.25f,ice);
        }
        const float dx=(160+moreX)/16;
        for(int j=0;j<=16;++j)phaseDisk(14+dx*j,116+moreY,std::min(7.f,dx*.36f),22.5*j);
        float mark=14+(160+moreX)*float(angle/360.);
        stroke(mark,107+moreY,mark,125+moreY,mint,1.f);
    }
    // The wall can leave narrow margins when the layout is height-limited.
    // Reuse only the visible instruments' samples. No extra data is polled.
    template<class Contact>
    void qRegister(Metric metric,const vector<Contact>& entries,size_t index,float y,float h){
        if(entries.empty())return;
        const int n=std::min(8,int(entries.size()));
        index%=entries.size();
        qText(qUpper(config.tr(readingName(metric))),3,y+8,134,10,qPaper());
        qText(format(L"%02u",unsigned(entries.size())),138,y+8,25,10,hot,2);
        stroke(2,y+18,164,y+18,qRule(),.65f);
        float step=std::min(20.f,(h-97)/n);
        float maxRange=1;
        for(int i=0;i<n;i++)maxRange=std::max(maxRange,float(entries[(index+i)%entries.size()].miles));
        for(int i=0;i<n;i++){
            const auto& entry=entries[(index+i)%entries.size()];
            auto name=[&](){
                if constexpr(std::is_same_v<Contact,Satellite>)return entry.name;
                else return entry.call;
            };
            float cy=y+21+(i+.5f)*step;
            auto color=i?ice:mint;
            float a=float(entry.bearing)*qTau/360,u=sinf(a),v=-cosf(a);
            ring(9,cy,5,faded(color,127),.65f);
            stroke(9,cy,9+u*5,cy+v*5,color,1);
            qText(name(),20,cy,81,9.8f,i?qPaper():mint);
            qText(format(L"%.1f %ls",entry.miles,config.tr(L"MI")),101,cy,62,9.8f,color,2);
            stroke(20,cy+step*.41f,163,cy+step*.41f,qRule(),.55f);
            stroke(20,cy+step*.41f,20+140*float(entry.miles)/maxRange,cy+step*.41f,i?qBlue():mint,.85f);
        }
        float top=y+27+step*n,bottom=y+h-16;
        if constexpr(std::is_same_v<Contact,Satellite>){
            // The center of the sky dome is the zenith. Below-horizon objects
            // remain in the table but have no point on this plot.
            float r=(bottom-top)*.47f,cy=(bottom+top)*.5f;
            stroke(5,cy,161,cy,qRule(),.6f);
            stroke(83,top,83,bottom,qRule(),.6f);
            for(int i=1;i<=3;i++)ring(83,cy,r*i/3,faded(ice,121),.7f);
            qTicks(83,cy,r,36,ice);
            for(int i=n-1;i>=0;i--){
                auto& t=entries[(index+i)%entries.size()];
                if(t.elevation<0)continue;
                float angle=float(t.bearing)*qTau/360,range=r*(1-float(t.elevation)/90);
                float x=83+range*sinf(angle),py=cy-range*cosf(angle);
                stroke(83,cy,x,py,i?qBlue():mint,.65f);
                qDot(x,py,1.9f,i?ice:mint);
            }
            return;
        }
        qGrid(5,top,156,bottom-top,8,3);
        // North is at the seam. Plot bearing against range, never a made-up position.
        for(int i=n-1;i>=0;i--){
            auto& entry=entries[(index+i)%entries.size()];
            float x=5+156*float(entry.bearing)/360,py=bottom-(bottom-top)*float(entry.miles)/maxRange;
            stroke(x,bottom,x,py,i?hot:mint,.75f);
            qDot(x,py,2.3f,i?ice:mint);
        }
        for(int i=0;i<=4;i++)qText(format(L"%d°",90*i),std::clamp(i*39.f-7,2.f,139.f),bottom+8,27,8,ice);
    }
    void qHistory(Metric id,float y,float h){
        const auto& data=model.history[id];
        const auto& r=model.sample[id];
        qText(qUpper(r.title.empty()?r.shortName:r.title),3,y+9,123,10,qPaper());
        qText(config.tr(L"30s"),126,y+9,36,9,ice,2);
        stroke(2,y+19,163,y+19,qRule(),.65f);
        float base=y+h-12;
        if(id==Ram && r.percent){
            int count=std::clamp(int(std::round(r.value)),0,100);
            for(int i=0;i<100;i++){
                float x=4+9.f*(i%10),yy=y+31+9.f*(9-i/10);
                Color shade=i<count?(i==count-1?mint:i<20?qBlue():hot):Color(45,45,45);
                box(x,yy,7.2f,7.2f,shade);
            }
            type(r.digits+L"%",97,y+45,65,21,qPaper(),Skin::Display,2);
            qGrid(99,y+73,62,46,4,4);
            qPlot(data,99,y+73,62,46,0,100,ice);
        }else if(id==Gpu && r.percent){
            type(r.digits+L"%",3,y+39,158,22,qPaper(),Skin::Display);
            qGrid(4,y+61,158,h-73,10,4);
            qPlot(data,4,y+61,158,h-73,0,100,ice);
            float limit=158*std::clamp(float(r.value/100.),0.f,1.f);
            box(4,y+54,158,3,qRule());box(4,y+54,limit,3,hot);box(4+limit,y+52,1.3f,6,mint);
        }else if(r.percent){
            float cx=82,cy=y+h*.53f;
            float radius=std::min(59.f,(h-49)*.45f);
            qTicks(cx,cy,radius+3,60,faded(ice,155));
            for(size_t i=0;i<data.size();i++){
                float a=qTau*i/data.size(),f=std::clamp(float(data[i]*.01),0.f,1.f);
                float u=sinf(a),v=-cosf(a),outer=radius*(.5f+.5f*f);
                stroke(cx+radius*u*.5f,cy+radius*v*.5f,cx+radius*u,cy+radius*v,Color(46,46,46),3.6f);
                stroke(cx+radius*u*.5f,cy+radius*v*.5f,cx+outer*u,cy+outer*v,i+1==data.size()?mint:i%4?hot:ice,3.5f);
            }
            qArc(cx,cy,radius*.43f,-90,360,qRule(),.6f);
            type(r.digits,cx-radius*.42f,cy-3,radius*.84f,17,qPaper(),Skin::Display,1);
            qText(L"%",cx-13,cy+10,26,8,ice,1);
        }else{
            type(r.digits+L" "+r.unit,3,y+39,159,18,qPaper(),Skin::Display);
            float top=y+54;
            double peak=std::max(1.,*std::max_element(data.begin(),data.end()));
            qGrid(5,top,155,base-top,8,3);
            if(id==Rx){
                qPlot(data,5,top,155,base-top,0,peak,ice,7);
            }else{
                float step=155.f/data.size();
                for(size_t i=0;i<data.size();i++){
                    int n=std::clamp(int(18*data[i]/peak),0,18);
                    for(int j=0;j<n;j++)
                        qDot(5+(i+.5f)*step,base-(j+.5f)*(base-top)/18,std::min(1.4f,step*.35f),
                            j==17?mint:j>12?qPale():j>8?ice:hot);
                }
            }
        }
    }
    // Extrude the 11 x 7 AQI grid, keeping the peak and local cell tied to a
    // north-up locator. The large full-map view still uses geographic scale.
    void qField(const Instrument& v){
        const auto& field=*v.airField;
        constexpr int nx=AirField::cols,ny=AirField::rows;
        float w=188+moreX,h=165+moreY;
        int peak=field.values[field.peak];
        float dx=(w*.66f-13)/(nx+ny),dy=dx*.45f,base=h-25-dy*(nx+ny);
        float scale=(base-34)/std::max(1,peak);
        const auto saved=g.Save();
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        for(int row=0;row<ny;row++)for(int col=0;col<nx;col++){
            int i=row*nx+col,value=field.values[i];
            float x=9+dx*(ny+col-row),y=base+(col+row)*dy,top=y-3-value*scale;
            float f=float(value)/std::max(1,peak);
            bool crest=i==field.peak;
            Color cap=crest?mint:f>.93f?qPale():f>.78f?ice:f>.57f?hot:f>.32f?qBlue():Color(43,56,60);
            auto shade=[&](float m){return Color(BYTE(m*cap.GetR()),BYTE(m*cap.GetG()),BYTE(m*cap.GetB()));};
            float a=dx*.92f,b=dy*.92f;
            polygon({{x-a,top+b},{x,top+2*b},{x,y+2*b},{x-a,y+b}},shade(.4f));
            polygon({{x,top+2*b},{x+a,top+b},{x+a,y+b},{x,y+2*b}},shade(.68f));
            polygon({{x,top},{x+a,top+b},{x,top+2*b},{x-a,top+b}},cap);
            if(crest)stroke(x,top+b,x,27,mint,.75f);
            if(i==AirField::count/2)ring(x,top+b,dx*.23f,qPaper(),1);
        }
        g.Restore(saved);
        float x=w*.68f,side=w-x-9,mid=side*.6f;
        auto& map=featureMap?*featureMap:surface.regionalMaps[PollutionMap];
        if(map.prepare(config.place,AirField::spacing*(ny/2),320,false,0,{},300,180,false,false,false,
                       MapLayer::HideRoads,config.skin)){
            Bitmap img(map.width,map.height,map.width*4,PixelFormat32bppPARGB,reinterpret_cast<BYTE*>(map.pixels.data()));
            g.DrawImage(&img,RectF(x,31,side,mid),0,0,REAL(map.width),REAL(map.height),UnitPixel);
        }
        qGrid(x,31,side,mid,nx-1,ny-1);
        ring(x+side/2,31+mid/2,3,qPaper(),.8f);
        qDot(x+side*(field.peak%nx)/(nx-1),31+mid*(field.peak/nx)/(ny-1),2.3f,mint);
        qText(qUpper(config.place.name),x,41+mid,side,10,ice);
        type(format(L"%d",v.aqi),x,61+mid,side*.59f,21,qPaper(),Skin::Display);
        qText(v.unit,x+side*.57f,65+mid,side*.43f,9,ice,2);
        if(moreY){
            // West-to-east section through the selected city.
            auto first=field.values.begin()+(ny/2)*nx;
            vector<int> values(first,first+nx);
            qGrid(x,mid+85,side,h-mid-112,nx-1,5);
            qPlot(values,x,mid+85,side,h-mid-112,0,peak,ice);
        }
        stroke(7,h-18,w-7,h-18,qRule(),.65f);
        qText(format(L"%d × %d   /   %d %ls",nx,ny,AirField::spacing,config.tr(L"MI")),8,h-9,w*.58f,9,ice);
        qText(config.timeLabel(v.stamp),w*.64f,h-9,w*.36f-9,10,mint,2);
    }
    void qSummary(const Instrument& v,const wstring& text,const wstring& unit){
        float w=170+moreX,mid=74+moreY*.5f;
        if(v.aqi>=0){
            // Six bands keep the familiar air quality thresholds.
            constexpr int limits[]={0,51,101,151,201,301,501};
            for(int i=0;i<6;i++){
                float a=std::clamp(float(v.aqi-limits[i])/(limits[i+1]-limits[i]),0.f,1.f);
                float r=18+4.5f*i;
                qArc(55,mid,r,118,304,Color(52,52,52),3);
                qArc(55,mid,r,118,304*a,i<2?hot:i<3?qPale():mint,3);
            }
            type(text,9,mid,92,21,qPaper(),Skin::Display,1);
            type(unit,106,mid-10,69,14,ice,Skin::Digits);
            qText(config.tr(v.airCategory()),106,mid+11,w-98,11,v.warning?mint:qPaper());
        }else{
            type(text,9,mid-4,w,v.offline?17:v.headline.size()<6?46:26,qPaper(),Skin::Display,1);
            qText(unit,9,mid+29,w,12,ice,1);
            if(!v.trace.empty())qPlot(v.trace,10,111+moreY,w-2,14,0,*std::max_element(v.trace.begin(),v.trace.end()),ice);
            else for(int i=0;i<=48;i++)box(10+i*(w-2)/48,118+moreY,1.f,i%6?2:5,i==24?mint:faded(ice,118));
        }
    }
    void qMix(const Instrument& v,double sum){
        const wchar_t* names[]={L"SOLAR",L"WIND",L"NUCLEAR",L"GAS",L"HYDRO",L"OTHER"};
        const Color colors[]={qPale(),hot,mint,Color(128,128,128),ice,qBlue()};
        float r=32+moreY*.3f,cy=78+moreY/2,cx=51+moreX*.32f,angle=-90;
        qTicks(cx,cy,r*1.26f,60,qRule());
        for(int i=0;i<6;i++){
            float share=float(v.trace[i]/sum);
            qArc(cx,cy,r,angle,360*share-.9f,colors[i],r*.4f);
            angle+=360*share;
            float x=cx+1.48f*r,y=39+i*(15.5f+moreY/5);
            box(x,y-2,3,4,colors[i]);
            qText(config.tr(names[i]),x+6,y,45,9.6f,ice);
            qText(format(L"%.0f%%",100*share),x+52,y,128+moreX-x,10,qPaper(),2);
        }
        type(format(L"%.0f",sum),cx-r*.72f,cy-5,r*1.44f,moreY?24:13,qPaper(),Skin::Display,1);
        qText(v.unit,cx-r*.7f,cy+(moreY?15:8),r*1.4f,9.5f,ice,1);
    }
