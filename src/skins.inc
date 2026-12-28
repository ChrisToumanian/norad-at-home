// Included in data.cpp to share the settings reader's UTF-8 and JSON helpers.
// Parse once at startup. No file or JSON operations on the drawing path.
bool parseSkin(const string& json,Skin& result){
    using namespace picojson;
    if(json.empty() || json.size()>65536)return false;
    int depth=0;
    bool quoted=false,escape=false;
    for(char ch:json){
        if(escape){escape=false;continue;}
        if(quoted && ch=='\\'){escape=true;continue;}
        if(ch=='"')quoted=!quoted;
        if(quoted)continue;
        if((ch=='['||ch=='{') && ++depth>12)return false;
        if((ch==']'||ch=='}') && --depth<0)return false;
    }
    Json root;
    auto start=json.compare(0,3,"\xef\xbb\xbf")==0?3:0;
    auto it=json.begin()+start;
    if(wide(json).empty() || !parse(root,it,json.end()).empty() || !root.is<object>() ||
       num(root,"version",0)!=1 || json.find_first_not_of(" \r\n\t",it-json.begin())!=string::npos)return false;
    for(auto key:{"colors","fonts","fields","art","layouts","blocks","screensaver"}){
        if(!root.contains(key))root.get<object>()[key]=Json(object{});
        if(!root.get(key).is<object>())return false;
    }
    Skin s;
    s.name=str(root,"name");
    s.terminal=str(root,"style")==L"terminal";
    s.aero=str(root,"style")==L"aero";
    s.amp=str(root,"style")==L"amp";
    s.quasar=str(root,"style")==L"quasar";
    s.scope=str(root,"style")==L"jet" || str(root,"style")==L"scope";
    s.tacticalMap=str(root,"mapStyle")==L"tactical" ||
        (!root.contains("mapStyle") && s.name==L"Evangelion");
    if(s.name.empty() || s.name.size()>32 || s.name.find_first_of(L"\r\n\t&")!=wstring::npos)return false;
    const char* inks[]={"primary","paper","guide","signal","dark"};
    const char* faces[]={"title","display","body","digits","serif"};
    const char* layers[]={"panel","side","bar","readout","plot"};
    auto index=[](const wstring& key,const auto& keys){
        for(int i=0;i<int(std::size(keys));++i)if(key==wide(keys[i]))return i;
        return -1;
    };
    const char* arrangements[]={"stack","track","vector","orbit","levels","plate","forecast"};
    auto reader=[](const wstring& name){
        if(name==L"Passenger trains")return Rail;
        for(int i=0;i<EndMetric;i++)if(i!=Count && name==(i<Count?names[i]:channel(Metric(i)).name))return Metric(i);
        return Count;
    };
    // Settings strings are translated. Layout keys use stable English reader names.
    for(auto& item:root.get("layouts").get<object>()){
        const auto& value=item.second;
        if(value.is<array>() && value.get<array>().size()!=2)return false;
        std::array<Skin::Arrangement,2> choices{};
        for(size_t j=0;j<2;j++){
            const auto& v=value.is<array>()?value.get<array>()[j]:value;
            if(!v.is<string>())return false;
            auto i=index(wide(v.get<string>()),arrangements);
            if(i<0)return false;
            choices[j]=Skin::Arrangement(i);
        }
        if(item.first=="*"){s.layouts.fill(choices);continue;}
        auto id=reader(wide(item.first));
        if(id!=Count)s.layouts[id]=choices;
    }
    auto readColor=[](const Json& obj,const char* key,uint32_t& rgb){
        if(!obj.contains(key))return true;
        auto color=str(obj,key);
        if(color.size()!=7 || color[0]!='#' || color.find_first_not_of(L"0123456789ABCDEFabcdef",1)!=wstring::npos)return false;
        rgb=wcstoul(color.c_str()+1,nullptr,16);
        return true;
    };
    const auto& saver=root.get("screensaver");
    auto clockText=[&](const char* key,SaverStyle::Text& text){
        if(!saver.contains(key))return true;
        const auto& obj=saver.get(key);
        if(!obj.is<object>() || !readColor(obj,"color",text.color))return false;
        if(obj.contains("font")){
            text.font=str(obj,"font");
            if(text.font.empty() || text.font.size()>=LF_FACESIZE ||
               std::any_of(text.font.begin(),text.font.end(),[](wchar_t ch){return ch<32;}))return false;
        }
        if(obj.contains("size")){
            auto scale=num(obj,"size",0);
            if(scale<.5 || scale>2)return false;
            text.size=float(scale);
        }
        return true;
    };
    // UTC inherits only explicit clock choices, retaining its own default red.
    auto& style=s.screensaver;
    if(!readColor(saver,"background",style.background) ||
       !clockText("clock",style.clock) || !clockText("clock",style.utc) ||
       !clockText("utc",style.utc) || !clockText("labels",style.labels))return false;

    const auto& palette=root.get("colors");
    for(int i=0;i<Skin::InkCount;i++)if(palette.contains(inks[i])){
        uint32_t rgb;
        if(!readColor(palette,inks[i],rgb))return false;
        s.colors[i]=RGB(rgb>>16,rgb>>8,rgb);
    }
    const auto& fonts=root.get("fonts");
    for(int i=0;i<Skin::FaceCount;i++)if(fonts.contains(faces[i])){
        auto face=str(fonts,faces[i]);
        if(face.empty()||face.size()>=LF_FACESIZE)return false;
        s.fonts[i]=face;
    }
    auto numeric=[](const Json& obj,std::initializer_list<const char*> keys){
        for(auto k:keys)if(obj.contains(k) && !obj.get(k).is<double>())return false;
        return true;
    };
    auto field=[&](const Json& fields,const char* key,Skin::Field& f){
        if(!fields.contains(key))return true;
        const auto& obj=fields.get(key);
        if(!obj.is<object>() || !numeric(obj,{"x","y","width","size","align"}))return false;
        double alignment=num(obj,"align",f.align);
        if(alignment!=0 && alignment!=1 && alignment!=2)return false;
        auto font=index(str(obj,"font"),faces),ink=index(str(obj,"ink"),inks);
        if(font<0||ink<0)return false;
        f={float(num(obj,"x",f.x)),float(num(obj,"y",f.y)),float(num(obj,"width",f.width)),
           float(num(obj,"size",f.size)),Skin::Face(font),Skin::Ink(ink),int(alignment)};
        return f.x>=0 && f.x<=188 && f.y>=0 && f.y<=165 && f.width>=1 && f.width<=188 &&
               f.size>=7 && f.size<=112 && f.align>=0 && f.align<=2;
    };
    const auto& fields=root.get("fields");
    if(!field(fields,"title",s.title)||!field(fields,"number",s.number)||!field(fields,"unit",s.unit)||
       !field(fields,"caption",s.caption)||!field(fields,"value",s.value)||!field(fields,"suffix",s.suffix))return false;
    auto marks=[&](const Json& list,vector<Skin::Mark>& output){
        if(!list.is<array>()||list.get<array>().size()>64)return false;
        for(auto& obj:list.get<array>()){
            if(!obj.is<object>())return false;
            Skin::Mark mark;
            const char* shapes[]={"line","polygon","ellipse","rect"};
            int shape=index(str(obj,"shape"),shapes),ink=index(str(obj,"ink"),inks);
            if(ink<0||shape<0)return false;
            mark.shape=Skin::Mark::Shape(shape);mark.ink=Skin::Ink(ink);
            auto& points=obj.get("points");
            if(!points.is<array>())return false;
            auto n=points.get<array>().size();
            if(n>96 || n%2 || n<4 || (shape==1 && n<6) || (shape>=2 && n!=4))return false;
            for(auto& p:points.get<array>()){
                if(!p.is<double>()||!std::isfinite(p.get<double>())||std::abs(p.get<double>())>640)return false;
                mark.points.push_back(float(p.get<double>()));
            }
            if(shape>=2 && (mark.points[2]<=0 || mark.points[3]<=0))return false;
            if(!numeric(obj,{"stroke","opacity","period","offset"}))return false;
            mark.opacity=float(num(obj,"opacity",1));
            mark.stroke=float(num(obj,"stroke",1));
            if(mark.opacity<0||mark.opacity>1||mark.stroke<0||mark.stroke>10||(!shape&&mark.stroke==0))return false;
            const char* motions[]={"still","sweep","pulse","blink"};
            int motion=obj.contains("motion")?index(str(obj,"motion"),motions):0;
            if(motion<0)return false;
            mark.motion=Skin::Mark::Motion(motion);
            if(obj.contains("alternate")){
                if(!obj.get("alternate").is<bool>() || mark.motion!=Skin::Mark::Sweep)return false;
                mark.alternate=obj.get("alternate").get<bool>();
            }
            double period=num(obj,"period",motion==Skin::Mark::Sweep?30:6);
            double offset=num(obj,"offset",0);
            if(period<2 || period>180 || offset<0 || offset>180 ||
               floor(period)!=period || floor(offset)!=offset)return false;
            mark.period=int(period);mark.offset=int(offset);
            output.push_back(std::move(mark));
        }
        return true;
    };
    const auto& art=root.get("art");
    for(int i=0;i<Skin::LayerCount;i++)
        if(art.contains(layers[i]) && !marks(art.get(layers[i]),s.art[i]))return false;
    for(auto& item:root.get("blocks").get<object>()){
        auto id=reader(wide(item.first));
        if(id==Count)continue;
        auto& block=s.blocks[id];
        const auto& def=item.second;
        if(!def.is<object>() || (def.contains("art") && !marks(def.get("art"),block.art)))return false;
        if(!def.contains("cells"))continue;
        auto& cells=def.get("cells");
        if(!cells.is<object>() || cells.get<object>().size()>32)return false;
        for(auto& item2:cells.get<object>()){
            auto key=wide(item2.first);
            auto& obj=item2.second;
            Skin::Cell cell;
            if(key.empty() || key.size()>64 || !obj.is<object>() ||
               !obj.contains("caption") || !obj.contains("value") || !obj.contains("suffix") ||
               !field(obj,"caption",cell.caption) || !field(obj,"value",cell.value) ||
               !field(obj,"suffix",cell.suffix))return false;
            if(obj.contains("art") && !marks(obj.get("art"),cell.art))return false;
            if(obj.contains("bearing")){
                const auto& dial=obj.get("bearing");
                if(!dial.is<object>())return false;
                cell.dialX=float(num(dial,"x",-1));cell.dialY=float(num(dial,"y",-1));
                cell.radius=float(num(dial,"radius",-1));
                if(cell.dialX<0||cell.dialX>91||cell.dialY<0||cell.dialY>41||
                   cell.radius<3||cell.radius>20)return false;
            }
            block.cells.emplace_back(key,std::move(cell));
        }
    }
    result=std::move(s);
    return true;
}

// Map previous filenames in settings and extracted ZIPs to one picker entry.
static size_t legacySkin(const wstring& key){
    if(!_wcsicmp(key.c_str(),L"Tektronix.json"))return Skin::Techtronic;
    if(!_wcsicmp(key.c_str(),L"Scope.json"))return Skin::Jet;
    return Skin::Default;
}
const vector<Skin>& skins(){
    static const auto list=[](){
        vector<Skin> items(1);
        auto builtin=[&](int id,const wchar_t* name,const wchar_t* key){
            Skin item;
#ifdef __APPLE__
            parseSkin(string(mac::resource(id)),item);
#else
            if(auto res=FindResourceW(nullptr,MAKEINTRESOURCEW(id),RT_RCDATA)){
                auto data=static_cast<const char*>(LockResource(LoadResource(nullptr,res)));
                if(data)parseSkin(string(data,SizeofResource(nullptr,res)),item);
            }
#endif
            item.name=name;item.key=key;
            items.push_back(std::move(item));
        };
        builtin(8,L"Evangelion",L"evangelion");
        // Keep the filenames as keys so existing portable settings still match.
        builtin(10,L"Polar",L"Polar.json");
        builtin(11,L"Techtronic",L"Techtronic.json");
        builtin(12,L"Frutiger Aero",L"Frutiger Aero.json");
        builtin(13,L"Amp",L"Amp.json");
        builtin(14,L"Jet",L"Jet.json");
        builtin(23,L"Quasar",L"Quasar.json");
        const size_t included=items.size();
#ifdef __APPLE__
        vector<bool> overridden(included);
        for(auto& [name,bytes]:mac::userSkins()){
            auto n=bytes.size();
#else
        const auto path=settingsPath(false);
        const auto folder=path.substr(0,path.find_last_of(L"\\/")+1)+L"Skins";
        auto attrs=GetFileAttributesW(folder.c_str());
        if(attrs==INVALID_FILE_ATTRIBUTES || !(attrs&FILE_ATTRIBUTE_DIRECTORY) || (attrs&FILE_ATTRIBUTE_REPARSE_POINT))return items;
        WIN32_FIND_DATAW file{};
        HANDLE search=FindFirstFileW((folder+L"\\*.json").c_str(),&file);
        if(search==INVALID_HANDLE_VALUE)return items;
        int inspected=0;
        vector<bool> overridden(included);
        do{
            if(++inspected>128)break;
            wstring name=file.cFileName;
            if((file.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT)) ||
               file.nFileSizeHigh || file.nFileSizeLow>65536 || name.size()>110)continue;
            auto f=_wfopen((folder+L"\\"+name).c_str(),L"rb");
            if(!f)continue;
            string bytes(file.nFileSizeLow,'\0');
            size_t n=fread(bytes.data(),1,bytes.size(),f);fclose(f);
#endif
            Skin custom;
            if(n!=bytes.size() || !parseSkin(bytes,custom))continue;
            size_t legacy=legacySkin(name);
            if(legacy && legacySkin(custom.name+L".json")==legacy){
                // Prefer a valid current file regardless of enumeration order.
                if(overridden[legacy])continue;
                custom.name=items[legacy].name;
                name=items[legacy].key;
            }
            // A matching filename and display name override an embedded skin.
            auto original=std::find_if(items.begin(),items.begin()+included,[&](const Skin& s){
                return !_wcsicmp(s.name.c_str(),custom.name.c_str()) &&
                       !_wcsicmp((s.name+L".json").c_str(),name.c_str());
            });
            if(original!=items.begin()+included){
                overridden[original-items.begin()]=true;
                if(original==items.begin()){
                    // Default retains the native desktop renderer.
                    original->colors[Skin::Primary]=custom.colors[Skin::Primary];
                    original->screensaver=std::move(custom.screensaver);
                }else{
                    custom.key=original->key;*original=std::move(custom);
                }
                continue;
            }
            if(items.size()>=included+32)continue;
            if(std::any_of(items.begin(),items.end(),[&](const Skin& s){return !_wcsicmp(s.name.c_str(),custom.name.c_str());}))continue;
            custom.key=name;
            items.push_back(std::move(custom));
#ifdef __APPLE__
        }
#else
        }while(FindNextFileW(search,&file));
        FindClose(search);
#endif
        return items;
    }();
    return list;
}
