// The platform transport only allows fixed loopback endpoints.
void inference(Instrument& v,Tick utc){
    using J=picojson::value;
    auto get=[](const J& a,const char* key)->const J&{static const J empty;return a.is<picojson::object>()?a.get(key):empty;};
    J ollama,comfy;
    if(picojson::parse(ollama,localRequest(11434,L"/api/ps")).empty()){
        auto& models=get(ollama,"models");
        if(models.is<picojson::array>() && !models.get<picojson::array>().empty()){
            auto& model=models.get<picojson::array>().front();
            auto& name=get(model,"name");auto& bytes=get(model,"size_vram");
            if(name.is<string>()){v.headline=fromBytes(name.get<string>());v.caption=L"OLLAMA";}
            if(bytes.is<double>())v.add(L"VRAM",format(L"%.1f",bytes.get<double>()/1073741824.),L"GiB");
        }
    }
    if(picojson::parse(comfy,localRequest(8188,L"/prompt")).empty()){
        auto& n=get(get(comfy,"exec_info"),"queue_remaining");
        if(n.is<double>()){
            if(v.headline.empty()){v.headline=L"ComfyUI";v.caption=L"QUEUE";}
            v.add(L"COMFYUI",format(L"%.0f",n.get<double>()));
            if(n.get<double>()>0){v.event=L"COMFYUI";v.alertUntil=utc+15;}
        }
    }
    std::istringstream metrics(localRequest(8080,L"/metrics"));
    string line;
    while(std::getline(metrics,line))if(line.rfind("llamacpp:predicted_tokens_seconds ",0)==0){
        double rate=0;if(sscanf(line.c_str(),"llamacpp:predicted_tokens_seconds %lf",&rate)!=1||!(rate>0))continue;
        v.add(L"LLAMA.CPP",format(L"%.1f",rate),L"t/s");if(v.headline.empty())v.headline=L"llama.cpp";
    }
}
