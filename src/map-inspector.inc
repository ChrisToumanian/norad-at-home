// Windows-only presentation inside Plot. Deliberately independent of
// the decorative HUD skins and of the automatic camera and queue.
    void inspector(Tick now,float w,float h){
        // Match the 14 logical pixels used in the category rail, regardless
        // of the zoom or the independent scale of the map symbols.
        const float pixel=view.manual.dpi;
        g.ScaleTransform(pixel/u,pixel/u);w*=u/pixel;h*=u/pixel;
        const Color ink(238,238,240),body(210,209,212),muted(167,166,170),divider(54,54,56);
        const auto* active=view.current();
        const bool catalogOnly=!active && !view.manual.catalogShip.empty();
        Metric id=active?active->type:catalogOnly?Marine:view.manual.layer;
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
            if(c.language!=Language::English || key==L"ICAO" || key==L"IATA" || key==L"Reported ETA" ||
               key==L"Station ID" || key==L"Volcano ID" || key==L"Cable ID" || key==L"Service ID" || key==L"Brightness I4" || key==L"Brightness I5")return label;
            if(key==L"GRND SPEED")return wstring(L"Ground speed");
            if(key==L"VERT SPEED")return wstring(L"Vertical speed");
            if(key==L"PEAK AQI")return wstring(L"Peak AQI");
            if(key==L"US AQI" || key==L"MMSI" || key==L"NORAD" || key.size()<4)return label;
            if(id>=RoadCameras && key.find_first_of(L"abcdefghijklmnopqrstuvwxyz")!=wstring::npos)return label;
            if(!label.empty())CharLowerBuffW(label.data()+1,DWORD(label.size()-1));
            return label;
        };
        const float pad=3,span=w-2*pad;
        float x=pad;
        if(active){symbol(id,11,14,-1,body,.95f,active->item.glyph);x=26;}
        text(c.tr(id==Count?(c.alertsOnly?L"Alerts only":L"Regional map"):readingName(id)),heading,body,x,14,w-x);
        auto name=active?active->item.name:view.manual.namedPin.valid()?view.manual.namedPin.name:c.place.name;
        auto description=active?active->item.description(c):wstring{};
        if(active && newsReading(id))description=(active->item.utc+c.reportAge()<view.utc?
            L"Earlier · ≈ ":L"≈ ")+description;
        if(!active){
            description=view.visible?std::to_wstring(view.visible)+L"  "+c.tr(L"In view"):wstring(c.tr(c.alertsOnly?L"No matching alerts":L"No reports"));
            if((id==Cables && !view.cables.empty()) || (id==Radar && (!view.radar.empty() || view.clouds)))
                description=channel(id).source;
        }
        if(catalogOnly){
            name=view.manual.catalogShip;
            description=c.tr(L"No position");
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
        paragraph(name,nameFont,ink,newsReading(id)?std::clamp(h*.21f,52.f,120.f):52.f);
        if(!description.empty() && description!=name && description.size()<=44)
            paragraph(description,normal,muted,42);
        y+=9;
        line(pad,y,w-pad,y,divider);
        const float begin=y+10,bottom=h-(active?37.f:3.f);
        const float page=std::max(1.f,bottom-begin),usable=span-9;
        const auto& manual=view.manual;
        auto fields=details(active,id,air);
        if(catalogOnly){
            fields.push_back({L"MMSI",std::to_wstring(manual.selected.track),L""});
            fields.insert(fields.end(),manual.registry.begin(),manual.registry.end());
        }
        if(active){
            // Keep the live telemetry first. Details from a later lookup
            // append at the bottom without moving already visible rows.
            auto append=[&](const FieldValue& field){
                for(const auto& row:fields)if(row.title==field.title)return;
                fields.push_back(field);
            };
            if(note && !note->text.empty())
                fields.insert(fields.begin(),{note->title,note->text,L""});
            const auto& item=active->item;
            if((datedReport(id) || active->projecting()) && item.utc)
                fields.insert(fields.begin(),{L"Last reported",L"",L"",item.utc,true});
            if(active->projecting()){
                const auto limit=Tick(FullMapView::Target::AirMotion::horizon);
                fields.insert(fields.begin(),{L"Position",view.utc>=item.utc+limit?
                    L"Estimate paused":L"Estimated",L""});
            }
            if(id==Marine && item.shipSource!=ShipSource::Aishub)
                append({L"Source",shipCredit(item.shipSource),L""});
            for(const auto& field:item.fields)append(field);
            for(const auto& field:item.extraFields)append(field);
            if(newsReading(id)){
                auto priority=[](const FieldValue& f){
                    if(f.title==L"Alert reason")return 0;
                    if(f.title==L"FairGazette · automated summary" || f.title==L"Feed excerpt")return 1;
                    if(f.title==L"UPDATED" || f.title==L"OUTLETS")return 2;
                    return 3;
                };
                std::stable_sort(fields.begin(),fields.end(),[&](auto& a,auto& b){return priority(a)<priority(b);});
            }
            if(description.size()>44 && description!=name)
                append({L"Description",description,L""});
            for(const auto& field:manual.registry)append(field);
        }
        // Measure in the current language and font. Short pairs share a
        // line, while longer values get the full width and wrap naturally.
        struct Row {
            wstring key,value;
            float top,height,keyHeight;
            Metric icon=Count;
            wstring url{};
        };
        vector<Row> rows;
        float total=0;
        // Keep the primary action close to the title. Long source lists
        // go after the actual report, inside the same scrollable area.
        auto action=[&](const ReportLink& link){
            rows.push_back({{},L"↗  "+link.title,total,28,0,Count,link.url});total+=28;
        };
        size_t actions=active?std::min<size_t>(newsReading(id)?2:1,active->item.sources.size()):0;
        for(size_t i=0;i<actions;++i)action(active->item.sources[i]);
        if(!active && manual.namedPin.valid())fields=manual.registry;
        if(!active && !air && fields.empty()){
            std::array<unsigned,ReadingEnd> counts{};
            for(auto& t:view.targets)if(view.inFrame(t))++counts[t.type];
            vector<Metric> layers;
            for(int i=0;i<ReadingEnd;++i)if(counts[i])layers.push_back(Metric(i));
            std::stable_sort(layers.begin(),layers.end(),[&](auto a,auto b){return counts[a]>counts[b];});
            float pitch=std::clamp(page/std::max<size_t>(1,layers.size()),24.f,34.f);
            for(auto type:layers){
                rows.push_back({c.tr(readingName(type)),std::to_wstring(counts[type]),total,pitch,0,type});
                total+=pitch;
            }
        }
        auto measure=[&](const wstring& value,Font& font,float width){
            RectF bounds;
            g.MeasureString(value.c_str(),-1,&font,RectF(0,0,width,32000),nullptr,&bounds);
            return bounds;
        };
        for(const auto& field:fields){
            auto value=field.text(c),unit=c.tr(field.unit);
            if(value.empty())continue;
            if(!unit.empty())value+=(unit==L"°"?L"":L" ")+unit;
            auto key=field.title.empty()?wstring(c.tr(L"Updated")):title(field.title);
            float keyHeight=0,height=26;
            if(measure(key,normal,32000).Width+measure(value,normal,32000).Width+12>usable ||
               value.find_first_of(L"\r\n")!=wstring::npos){
                keyHeight=std::ceil(measure(key,small,usable).Height)+1;
                height=keyHeight+std::ceil(measure(value,normal,usable).Height)+9;
            }
            rows.push_back({std::move(key),std::move(value),total,height,keyHeight});
            total+=height;
        }
        if(active)for(size_t i=actions;i<active->item.sources.size();++i)action(active->item.sources[i]);
        if((active || catalogOnly || manual.namedPin.valid()) && !manual.attribution.empty()){
            rows.push_back({{},manual.attribution,total,27,0});total+=27;
        }
        const int limit=std::max(0,int(std::ceil(total-page)));
        const int offset=std::clamp(manual.scroll,0,limit);
        int left=view.left+view.mapWidth+int(view.sideGap*u);
        if(picks){
            picks->inspector={left,view.top,left+int(w*pixel),view.top+int(h*pixel)};
            picks->maxScroll=limit;
            picks->scrollPage=int(page);
        }
        auto clip=g.Save();
        g.SetClip(RectF(0,begin,w,page),CombineModeIntersect);
        SolidBrush light(ink),gray(muted);
        for(const auto& row:rows){
            float top=begin+row.top-offset,mid=top+row.height/2;
            if(top+row.height<=begin)continue;
            if(top>=bottom)break;
            if(row.icon!=Count){
                symbol(row.icon,11,mid,-1,muted,.92f);
                text(row.key,normal,body,26,mid,usable-53);
                text(row.value,normal,ink,pad+usable-33,mid,33,true);
            }else if(!row.url.empty()){
                text(row.value,normal,Color(153,211,231),pad,mid,usable);
                if(picks)picks->links.push_back({RECT{left,view.top+int(std::max(top,begin)*pixel),
                    left+int((pad+usable)*pixel),view.top+int(std::min(bottom,top+row.height)*pixel)},row.url});
            }else if(row.key.empty()){
                text(row.value,small,muted,pad,mid,usable);
            }else if(row.keyHeight){
                g.DrawString(row.key.c_str(),-1,&small,RectF(pad,top,usable,row.keyHeight),nullptr,&gray);
                g.DrawString(row.value.c_str(),-1,&normal,
                    RectF(pad,top+row.keyHeight,usable,row.height-row.keyHeight),nullptr,&light);
            }else{
                text(row.key,normal,muted,pad,mid,usable);
                text(row.value,normal,ink,pad,mid,usable,true);
            }
        }
        g.Restore(clip);
        if(limit && page>2){
            float grip=std::clamp(page*page/(page+limit),std::min(20.f,page-1),page-1);
            float start=begin+(page-grip)*offset/limit;
            line(w-2,start,w-2,start+grip,muted,2.5f);
            if(picks){
                auto bounds=[&](float a,float b){
                    return RECT{left+int((w-11)*pixel),view.top+int(a*pixel),left+int(w*pixel),view.top+int(b*pixel)};
                };
                picks->scrollTrack=bounds(begin,bottom);
                picks->scrollThumb=bounds(start,start+grip);
            }
        }
        if(active){
            line(pad,h-36,w-pad,h-36,divider);
            text(reportSource(*active,id,note,now),small,muted,pad,h-18,span-49);
            if(active->item.utc)text(c.timeLabel(active->item.utc),small,muted,w-59,h-18,56,true);
        }
    }
