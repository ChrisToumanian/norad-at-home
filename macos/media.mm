#include "instruments.hpp"
#import <Cocoa/Cocoa.h>
#import <CoreAudio/CoreAudio.h>
#import <CoreAudio/AudioHardwareTapping.h>
#import <CoreAudio/CATapDescription.h>
#include <cassert>
#include <atomic>
#include <complex>
#include <mutex>
#include <thread>

namespace hud {
namespace {
#include "spectrum.inc"
std::mutex playerLock;
Song track;
NSString* player;

// Capture one FFT window. Release the private tap even on timeout or a device change.
struct Samples {
    std::array<Complex,samples> fft{};
    std::atomic<unsigned> count{0};
    static OSStatus receive(AudioObjectID,const AudioTimeStamp*,const AudioBufferList* input,
        const AudioTimeStamp*,AudioBufferList*,const AudioTimeStamp*,void* context){
        auto& data=*static_cast<Samples*>(context);
        auto n=data.count.load(std::memory_order_relaxed);
        if(!input || !input->mNumberBuffers || n>=samples)return noErr;
        auto& buffer=input->mBuffers[0];
        auto channels=buffer.mNumberChannels;
        if(!channels || !buffer.mData)return noErr;
        auto pcm=static_cast<const float*>(buffer.mData);
        auto frames=buffer.mDataByteSize/(sizeof(float)*channels);
        for(unsigned i=0;i<frames && n<samples;++i){
            double mean=0;
            for(unsigned k=0;k<channels;++k)mean+=pcm[i*channels+k];
            data.fft[n++]=mean/channels;
        }
        data.count.store(n,std::memory_order_release);
        return noErr;
    }
};
struct API_AVAILABLE(macos(14.2)) OutputTap {
    Samples data;
    AudioObjectID tap=0,device=0;
    AudioDeviceIOProcID callback=nullptr;
    ~OutputTap(){
        if(callback){
            AudioDeviceStop(device,callback);
            AudioDeviceDestroyIOProcID(device,callback);
        }
        if(device)AudioHardwareDestroyAggregateDevice(device);
        if(tap)AudioHardwareDestroyProcessTap(tap);
    }
    bool read(Instrument& v){
        auto spec=[[CATapDescription alloc] initStereoGlobalTapButExcludeProcesses:@[]];
        spec.name=@"NORAD@home spectrum";
        [spec setPrivate:YES];spec.muteBehavior=CATapUnmuted;
        if(AudioHardwareCreateProcessTap(spec,&tap)!=noErr)return false;
        AudioStreamBasicDescription format{};
        UInt32 size=sizeof(format);
        AudioObjectPropertyAddress property{kAudioTapPropertyFormat,kAudioObjectPropertyScopeGlobal,kAudioObjectPropertyElementMain};
        if(AudioObjectGetPropertyData(tap,&property,0,nullptr,&size,&format)!=noErr ||
           format.mFormatID!=kAudioFormatLinearPCM || !(format.mFormatFlags&kAudioFormatFlagIsFloat) ||
           format.mBitsPerChannel!=32 || format.mSampleRate<16000)return false;
        NSDictionary* aggregate=@{
            @kAudioAggregateDeviceNameKey:@"NORAD@home spectrum",
            @kAudioAggregateDeviceUIDKey:NSUUID.UUID.UUIDString,
            @kAudioAggregateDeviceIsPrivateKey:@YES,
            @kAudioAggregateDeviceTapAutoStartKey:@YES,
            @kAudioAggregateDeviceTapListKey:@[@{@kAudioSubTapUIDKey:spec.UUID.UUIDString}]
        };
        if(AudioHardwareCreateAggregateDevice((__bridge CFDictionaryRef)aggregate,&device)!=noErr ||
           AudioDeviceCreateIOProcID(device,Samples::receive,&data,&callback)!=noErr ||
           AudioDeviceStart(device,callback)!=noErr)return false;
        for(int i=0;i<30 && data.count.load(std::memory_order_acquire)<samples;++i)
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        if(data.count.load(std::memory_order_acquire)<samples)return false;
        for(unsigned i=0;i<samples;++i)data.fft[i]*=.5*(1-cos(360*deg*i/(samples-1)));
        analyzeSpectrum(v,data.fft,format.mSampleRate);
        return true;
    }
};
}

bool supportsSpectrum(){
    if(@available(macOS 14.2,*))return true;
    return false;
}
void readSpectrum(Instrument& v,bool visible){
    if(mac::offline())return;
    if(@available(macOS 14.2,*)){
        static Tick retry=0;
        if(visible && GetTickCount64()>=retry){
            if(OutputTap{}.read(v))return;
            retry=GetTickCount64()+60000;
        }
        v.headline=retry>GetTickCount64()?L"UNAVAILABLE":L"CORE AUDIO";v.caption=L"FFT 2048";
    }
}
void testSpectrum(){
    std::array<Complex,samples> signal{};
    for(unsigned i=0;i<samples;i++)signal[i]=std::sin(2*180*deg*i*32/samples);
    Instrument v;
    analyzeSpectrum(v,signal,48000);
    assert(v.trace.size()==28 && v.headline==L"750");
}

// Listen only for player announcements. Never automate a player or start playback.
void observePlayers(){
    if(mac::offline())return;
    auto center=NSDistributedNotificationCenter.defaultCenter;
    for(NSString* name in @[@"com.apple.Music.playerInfo",@"com.spotify.client.PlaybackStateChanged"]){
        [center addObserverForName:name object:nil queue:NSOperationQueue.mainQueue usingBlock:^(NSNotification* notice){
            NSDictionary* info=notice.userInfo;
            NSString* state=info[@"Player State"];
            NSString* title=info[@"Name"];
            NSString* artist=info[@"Artist"];
            std::lock_guard<std::mutex> guard(playerLock);
            if(![state isKindOfClass:NSString.class] || ![state isEqual:@"Playing"]){
                if([player isEqual:name])track={};
                return;
            }
            if(![title isKindOfClass:NSString.class])return;
            player=name;track={};
            track.title=mac::wide(title.UTF8String?:"").substr(0,256);
            if([artist isKindOfClass:NSString.class])track.artist=mac::wide(artist.UTF8String?:"").substr(0,256);
            NSNumber* length=info[@"Total Time"]?:info[@"Duration"];
            if([length isKindOfClass:NSNumber.class])track.duration=length.doubleValue/1000;
        }];
    }
}
Song nowPlaying(){
    std::lock_guard<std::mutex> guard(playerLock);
    return track;
}
}
