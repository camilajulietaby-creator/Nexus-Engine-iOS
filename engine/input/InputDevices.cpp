#include "InputDevices.h"
#include <algorithm>
#include <cmath>
namespace nx::input {
ScriptedDevice& ScriptedDevice::at(uint64_t frame,RawEvent e){ if(!eventSane(e)) return *this; e.time=(double)frame*dt_; script_.push_back({frame,seq_++,e}); sorted_=false; return *this; }
void ScriptedDevice::sort(){ if(sorted_) return; std::stable_sort(script_.begin(),script_.end(),[](const Item& a,const Item& b){ return a.frame!=b.frame?a.frame<b.frame:a.seq<b.seq; }); sorted_=true; }
void ScriptedDevice::poll(double,std::vector<RawEvent>& out){ sort(); while(next_<script_.size()&&script_[next_].frame<=frame_) out.push_back(script_[next_++].e); frame_++; }
bool VirtualControls::addStick(const VirtualStickDef& d){ if(sticks_.size()>=kMaxStick||!(d.w>0)||!(d.h>0)||!(d.radius>0)||!std::isfinite(d.x+d.y+d.w+d.h+d.radius)||d.axisX<0||d.axisY<0||d.axisX>=kMaxVirtualAxes||d.axisY>=kMaxVirtualAxes) return false; sticks_.push_back(d); return true; }
bool VirtualControls::addButton(const VirtualButtonDef& d){ if(buttons_.size()>=kMaxButton||!(d.radius>0)||!std::isfinite(d.cx+d.cy+d.radius)||d.id<0||d.id>=kMaxVirtualButtons) return false; buttons_.push_back(d); return true; }
void VirtualControls::clear(){ sticks_.clear(); buttons_.clear(); owner_.clear(); }
bool VirtualControls::process(const RawEvent& e,std::vector<RawEvent>& out){
  if(!isTouchEvent(e.type)||!eventSane(e)) return false;
  if(e.type==EventType::TouchBegin){
    if(owner_.count(e.id)) return true;
    for(size_t i=0;i<sticks_.size();i++){ const VirtualStickDef& s=sticks_[i]; bool taken=false; for(auto& kv:owner_) if(kv.second.stick&&kv.second.index==i) taken=true; if(taken) continue;
      if(e.a>=s.x&&e.a<s.x+s.w&&e.b>=s.y&&e.b<s.y+s.h){ Owner o{true,i,s.floating?e.a:s.x+s.w*.5f,s.floating?e.b:s.y+s.h*.5f}; owner_[e.id]=o;
        float vx=(e.a-o.cx)/s.radius, vy=(e.b-o.cy)/s.radius; float l=std::sqrt(vx*vx+vy*vy); if(l>1.f){ vx/=l; vy/=l; } out.push_back(RawEvent::vaxis(e.time,s.axisX,vx)); out.push_back(RawEvent::vaxis(e.time,s.axisY,-vy)); return true; } }
    for(size_t i=0;i<buttons_.size();i++){ const VirtualButtonDef& b=buttons_[i]; float dx=e.a-b.cx, dy=e.b-b.cy; if(dx*dx+dy*dy<=b.radius*b.radius){ bool taken=false; for(auto& kv:owner_) if(!kv.second.stick&&kv.second.index==i) taken=true; if(taken) continue;
        owner_[e.id]=Owner{false,i}; out.push_back(RawEvent::vbutton(e.time,b.id,true)); return true; } }
    return false; }
  auto it=owner_.find(e.id); if(it==owner_.end()) return false; const Owner o=it->second;
  if(e.type==EventType::TouchMove){
    if(o.stick){ const VirtualStickDef& s=sticks_[o.index]; float vx=(e.a-o.cx)/s.radius, vy=(e.b-o.cy)/s.radius; float l=std::sqrt(vx*vx+vy*vy); if(l>1.f){ vx/=l; vy/=l; } out.push_back(RawEvent::vaxis(e.time,s.axisX,vx)); out.push_back(RawEvent::vaxis(e.time,s.axisY,-vy)); }
    return true; }
  if(o.stick){ const VirtualStickDef& s=sticks_[o.index]; out.push_back(RawEvent::vaxis(e.time,s.axisX,0.f)); out.push_back(RawEvent::vaxis(e.time,s.axisY,0.f)); } else out.push_back(RawEvent::vbutton(e.time,buttons_[o.index].id,false));
  owner_.erase(it); return true; }
void VirtualControls::releaseAll(double time,std::vector<RawEvent>& out){
  for(auto& kv:owner_){ if(kv.second.stick){ const VirtualStickDef& s=sticks_[kv.second.index]; out.push_back(RawEvent::vaxis(time,s.axisX,0.f)); out.push_back(RawEvent::vaxis(time,s.axisY,0.f)); } else out.push_back(RawEvent::vbutton(time,buttons_[kv.second.index].id,false)); } owner_.clear(); }
}
