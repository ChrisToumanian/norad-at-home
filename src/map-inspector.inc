// Windows-only presentation inside Plot. Deliberately independent of
// the decorative HUD skins and of the automatic camera and queue.
    void inspector(Tick now,float w,float h){
        const Color ink(238,238,240),body(210,209,212),muted(167,166,170),divider(54,54,56);
        const auto* active=view.current();
        Metric id=active?active->type:view.manual.layer;
        const bool air=id==PollutionMap && view.pollution;
        auto note=active && id==Aprs?active->item.aprs.get():nullptr;
        auto face=c.language==Language::English?L"Segoe UI Variable Text":c.locale().font;
        Font normal(face,14.f,FontStyleRegular,UnitPixel);
        Font small(face,12.6f,FontStyleRegular,UnitPixel);
        Font heading(face,14.f,FontStyleBold,UnitPixel);
        Font nameFont(face,18.f,FontStyleBold,UnitPixel);
        auto text=[&](const wstring& value,Font& font,Color color,float x,float y,float width,
                      bool right=false,float height=21.f){
            if(value.empty() || width<=0)return;
            StringFormat fmt;
            fmt.SetFormatFlags(StringFormatFlagsNoWrap);
            fmt.SetLineAlignment(StringAlignmentCenter);
            fmt.SetAlignment(right?StringAlignmentFar:StringAlignmentNear);
            fmt.SetTrimming(StringTrimmingEllipsisCharacter);
            SolidBrush b(color);
            g.DrawString(value.c_str(),-1,&font,RectF(x,y-height/2,width,height),&fmt,&b);
        };
        auto title=[&](const wstring& key){
            wstring label=c.tr(key);
            if(c.language!=Language::English)return label;
            if(key==L"GRND SPEED")return wstring(L"Ground speed");
            if(key==L"VERT SPEED")return wstring(L"Vertical speed");
            if(key==L"PEAK AQI")return wstring(L"Peak AQI");
            if(key==L"US AQI" || key==L"MMSI" || key==L"NORAD" || key.size()<4)return label;
            if(!label.empty())CharLowerBuffW(label.data()+1,DWORD(label.size()-1));
            return label;
        };
        const float pad=3,span=w-2*pad;
        float x=pad;
        if(active){symbol(id,11,14,-1,body,.95f);x=26;}
        text(c.tr(id==Count?L"Regional map":readingName(id)),heading,body,x,14,w-x);
        auto name=active?active->item.name:c.place.name;
        auto description=active?active->item.description(c):wstring{};
        if(!active){
            description=view.visible?std::to_wstring(view.visible)+L"  "+c.tr(L"In view"):wstring(c.tr(L"No reports"));
            if((id==Cables && !view.cables.empty()) || (id==Radar && (!view.radar.empty() || view.clouds)))
                description=channel(id).source;
        }
        if(air){
            Instrument local;local.aqi=view.pollution->values[AirField::count/2];
            description=c.tr(local.airCategory());
        }
        float y=38;
        auto paragraph=[&](const wstring& value,Font& font,Color color,float maxHeight){
            StringFormat fmt;
            fmt.SetTrimming(StringTrimmingEllipsisCharacter);
            fmt.SetFormatFlags(StringFormatFlagsLineLimit);
            RectF bounds,area(pad,y,span,maxHeight);
            g.MeasureString(value.c_str(),-1,&font,area,&fmt,&bounds);
            SolidBrush brush(color);
            g.DrawString(value.c_str(),-1,&font,area,&fmt,&brush);
            y+=std::min(maxHeight,bounds.Height)+5;
        };
        paragraph(name,nameFont,ink,52);
        if(!description.empty() && description!=name)paragraph(description,normal,muted,42);
        y+=9;
        line(pad,y,w-pad,y,divider);
        y+=10;
        if(!active && !air){
            std::array<unsigned,ReadingEnd> counts{};
            for(auto& t:view.targets)if(view.inFrame(t))++counts[t.type];
            vector<Metric> layers;
            for(int i=0;i<ReadingEnd;++i)if(counts[i])layers.push_back(Metric(i));
            std::stable_sort(layers.begin(),layers.end(),[&](auto a,auto b){return counts[a]>counts[b];});
            float pitch=std::clamp((h-45-y)/std::max<size_t>(1,layers.size()),20.f,34.f);
            for(auto type:layers){
                if(y+pitch>h-38)break;
                float mid=y+pitch/2;
                symbol(type,11,mid,-1,muted,.92f);
                text(c.tr(readingName(type)),normal,body,26,mid,w-75);
                text(std::to_wstring(counts[type]),normal,ink,w-46,mid,43,true);
                y+=pitch;
            }
        }
        auto fields=details(active,id,air);
        if(note && !note->wideLines.empty()){
            Tick spanMs=std::max<Tick>(1,note->duration(true)*1000);
            size_t first=note->firstLine((now-std::min(view.focusAt,now))%spanMs/1000,true);
            size_t count=std::min(note->wideLines.size(),AprsReport::visibleLines);
            text(title(note->title),small,muted,pad,y+10,span);
            y+=23;
            for(size_t i=0;i<count;i++,y+=18)
                text(note->wideLines[first+i],small,ink,pad,y+9,span);
            y+=9;
            line(pad,y,w-pad,y,divider);
            y+=6;
        }
        float step=std::min(43.f,(h-y-70)/std::max<size_t>(1,fields.size()));
        for(auto& field:fields){
            auto value=field.text(c),unit=c.tr(field.unit);
            if(!unit.empty())value+=(unit==L"°"?L"":L" ")+unit;
            float mid=y+step/2;
            text(title(field.title),step<24?small:normal,muted,pad,mid,span*.51f);
            text(value,step<24?small:normal,ink,pad+span*.51f,mid,span*.49f,true);
            y+=step;
        }
        if(active){
            text(reportSource(*active,id,note,now),small,muted,pad,h-54,span-49);
            if(active->item.utc)text(c.timeLabel(active->item.utc),small,muted,w-59,h-54,56,true);
        }
        line(pad,h-35,w-pad,h-35,divider);
        text(c.tr(L"Map objects"),normal,muted,pad,h-14,span-55);
        text(std::to_wstring(view.targets.size()),normal,ink,w-57,h-14,54,true);
    }
