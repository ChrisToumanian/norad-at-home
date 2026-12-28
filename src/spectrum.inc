constexpr unsigned samples=2048;
using Complex=std::complex<double>;
void analyzeSpectrum(Instrument& v,std::array<Complex,samples>& fft,double rate){
    for(unsigned i=1,j=0;i<samples;++i){
        unsigned bit=samples>>1;
        for(;j&bit;bit>>=1)j^=bit;
        j^=bit;if(i<j)std::swap(fft[i],fft[j]);
    }
    for(unsigned len=2;len<=samples;len*=2){
        Complex step=std::polar(1.,-360*deg/len);
        for(unsigned i=0;i<samples;i+=len){
            Complex w=1.;
            for(unsigned j=0;j<len/2;j++){
                auto a=fft[i+j],b=w*fft[i+j+len/2];
                fft[i+j]=a+b;fft[i+j+len/2]=a-b;w*=step;
            }
        }
    }
    v.kind=Instrument::Equalizer;v.trace.assign(28,0);v.caption=L"LOOPBACK";v.legend=L"FFT 2048";
    double peak=0,hz=0;
    for(unsigned j=1;j<samples/2;j++){
        double freq=double(j)*rate/samples,amp=abs(fft[j])*4/samples;
        if(freq<30 || freq>16000 || !(amp>1e-6))continue;
        auto k=std::clamp(int(log(freq/30)/log(16000./30)*28),0,27);
        v.trace[k]=std::max(v.trace[k],std::clamp(1.+20*log10(amp)/75,0.,1.));
        if(amp>peak){peak=amp;hz=freq;}
    }
    if(peak>1e-5){
        v.headline=hud::format(L"%.0f",hz);v.unit=L"Hz";v.add(L"PEAK",hud::format(L"%.1f",20*log10(peak)),L"dBFS");
    }else v.headline=L"IDLE";
}
