// Both hosts track a rolling 30-probe window. Negative samples mean timeout.
void recordPing(Instrument& v,vector<double>& history,double ms){
    history.push_back(ms);if(history.size()>30)history.erase(history.begin());
    int lost=0,diffs=0;double jitter=0,prev=-1;
    for(auto x:history){
        if(x<0){lost++;continue;}
        if(prev>=0){jitter+=std::abs(x-prev);diffs++;}
        prev=x;v.trace.push_back(x);
    }
    v.kind=Instrument::Chart;v.headline=ms<0?L"TIMEOUT":format(L"%.0f",ms);v.unit=ms<0?L"":L"ms";
    v.caption=L"1.1.1.1";v.legend=L"ICMP";
    if(diffs)v.add(L"JITTER",format(L"%.1f",jitter/diffs),L"ms");
    v.add(L"LOSS",format(L"%.1f",100.*lost/history.size()),L"%");v.add(L"PROBES",std::to_wstring(history.size()));
}
