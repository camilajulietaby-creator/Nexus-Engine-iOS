#pragma once
// Limiter (E10): deterministic, allocation-free stereo-linked peak limiter for the mixer output. Zero lookahead, INSTANT attack: the gain is dropped to ceiling/peak on the very sample that would
// exceed the ceiling, so |out| <= ceiling is GUARANTEED for every finite input (verified numerically in audio_tests); release is a one-pole recovery toward unity gain, never above the gain the
// current sample allows. Signals whose peak stays at or below the ceiling pass bit-identically (gain stays exactly 1). Non-finite samples are replaced by 0 before the gain is computed.
// Trade-off (honest): instant attack means gain steps on hard transients (some distortion) instead of the transparent look-ahead of a mastering limiter; it replaces hard clipping, which is worse.
#include <cmath>
namespace nx::audio {
class Limiter {
public:
  void configure(float ceiling,float releaseMs,int sampleRate){ ceiling_=std::isfinite(ceiling)?(ceiling<.01f?.01f:(ceiling>1.f?1.f:ceiling)):.98f; float r=std::isfinite(releaseMs)?(releaseMs<1.f?1.f:releaseMs):80.f; rel_=1.f-std::exp(-1.f/(r*.001f*(float)(sampleRate>0?sampleRate:48000))); }
  void reset(){ gain_=1.f; }
  float gain()const{ return gain_; } float ceiling()const{ return ceiling_; }
  // returns the number of frames where the limiter was active (gain < 1)
  int process(float* interleavedStereo,int frames){
    int active=0; for(int i=0;i<frames;i++){ float& l=interleavedStereo[(size_t)i*2]; float& r=interleavedStereo[(size_t)i*2+1]; if(!std::isfinite(l)) l=0.f; if(!std::isfinite(r)) r=0.f;
      float pk=std::fmax(std::fabs(l),std::fabs(r)); float allowed=pk>ceiling_?ceiling_/pk:1.f; float g=gain_+(1.f-gain_)*rel_; if(g>allowed) g=allowed; if(allowed<gain_) g=allowed; gain_=g;
      if(g<1.f){ l*=g; r*=g; active++; if(std::fabs(l)>ceiling_) l=l>0?ceiling_:-ceiling_; if(std::fabs(r)>ceiling_) r=r>0?ceiling_:-ceiling_; } }       // the clamps only absorb 1-ulp rounding
    return active; }
private:
  float ceiling_=.98f, rel_=.0003f, gain_=1.f;
};
}
