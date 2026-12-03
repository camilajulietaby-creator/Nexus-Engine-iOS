// Apple output for the 3D audio mixer: AVAudioEngine + AVAudioSourceNode pulls interleaved stereo float from AudioMixer::render().
// UNVERIFIED: never compiled or run (no macOS / Xcode / iPhone in the development sandbox). Expect small API fixes on first build.
#import <AVFAudio/AVFAudio.h>
#import <Foundation/Foundation.h>
#include "AppleAudioBackend.h"
#include <vector>
namespace nx::audio {
namespace {
class AppleAudioBackend final:public IAudioBackend {
public:
  ~AppleAudioBackend() override{ stop(); }
  bool start(int sampleRate,Callback cb) override{
    stop(); cb_=std::move(cb); rate_=sampleRate;
#if TARGET_OS_IPHONE
    NSError* err=nil; AVAudioSession* s=[AVAudioSession sharedInstance];
    [s setCategory:AVAudioSessionCategoryAmbient error:&err];       // mixes with other audio, respects the silent switch
    [s setPreferredSampleRate:sampleRate error:&err]; [s setActive:YES error:&err];
    if(err){ NSLog(@"[nexus-audio] session: %@",err); err=nil; }
#endif
    engine_=[[AVAudioEngine alloc] init];
    AVAudioFormat* fmt=[[AVAudioFormat alloc] initWithCommonFormat:AVAudioPCMFormatFloat32 sampleRate:rate_ channels:2 interleaved:NO];
    Callback* cbp=&cb_; auto* scratch=&scratch_;
    node_=[[AVAudioSourceNode alloc] initWithFormat:fmt renderBlock:^OSStatus(BOOL*,const AudioTimeStamp*,AVAudioFrameCount frames,AudioBufferList* out){
      if(scratch->size()<(size_t)frames*2) scratch->resize((size_t)frames*2);        // grows only if the device asks for a bigger block than before
      (*cbp)(scratch->data(),(int)frames);
      for(UInt32 b=0;b<out->mNumberBuffers&&b<2;b++){ float* d=(float*)out->mBuffers[b].mData; for(AVAudioFrameCount i=0;i<frames;i++) d[i]=(*scratch)[i*2+b]; }
      return noErr; }];
    [engine_ attachNode:node_]; [engine_ connect:node_ to:engine_.mainMixerNode format:fmt];
    NSError* e2=nil; if(![engine_ startAndReturnError:&e2]){ NSLog(@"[nexus-audio] engine: %@",e2); engine_=nil; node_=nil; return false; }
    return true; }
  void stop() override{ if(engine_){ [engine_ stop]; engine_=nil; node_=nil; } }
  int sampleRate()const override{ return rate_; }
  const char* name()const override{ return "AVAudioEngine"; }
private:
  AVAudioEngine* engine_=nil; AVAudioSourceNode* node_=nil; Callback cb_; int rate_=48000; std::vector<float> scratch_;
};
}
std::unique_ptr<IAudioBackend> makeAppleAudioBackend(){ return std::make_unique<AppleAudioBackend>(); }
}
