#include "InputSnapshot.h"
#include <algorithm>
#include <cmath>
namespace nx::input {
using nx::TouchPhase;
void InputSnapshot::beginFrame(){
  for(auto& d:keys_){ d.pressed=d.released=false; } for(auto& d:mouse_){ d.pressed=d.released=false; } for(auto& p:pad_) for(auto& d:p){ d.pressed=d.released=false; } for(auto& d:vbtn_){ d.pressed=d.released=false; }
  mdx_=mdy_=scroll_=0; for(TouchPoint& t:touch_){ if(t.phase==TouchPhase::None) continue; t.dx=t.dy=0; t.began=false; if(t.phase==TouchPhase::Ended||t.phase==TouchPhase::Cancelled) t=TouchPoint{}; else t.phase=TouchPhase::Stationary; } frame_++; }
TouchPoint* InputSnapshot::findTouch(int64_t id){ for(TouchPoint& t:touch_) if(t.phase!=TouchPhase::None&&t.phase!=TouchPhase::Ended&&t.phase!=TouchPhase::Cancelled&&t.id==id) return &t; return nullptr; }       // live touches only (an id may begin again in the frame it ended)
const TouchPoint* InputSnapshot::touchById(int64_t id)const{ const TouchPoint* ended=nullptr; for(const TouchPoint& t:touch_){ if(t.phase==TouchPhase::None||t.id!=id) continue; if(t.phase==TouchPhase::Ended||t.phase==TouchPhase::Cancelled) ended=&t; else return &t; } return ended; }       // live one wins over one that ended this frame
int InputSnapshot::touchCount()const{ int n=0; for(const TouchPoint& t:touch_) if(t.phase!=TouchPhase::None) n++; return n; }
const TouchPoint* InputSnapshot::touchAt(int slot)const{
  if(slot<0) return nullptr; std::array<const TouchPoint*,kMaxTouchPoints> a{}; int n=0; for(const TouchPoint& t:touch_) if(t.phase!=TouchPhase::None) a[(size_t)n++]=&t;
  std::sort(a.begin(),a.begin()+n,[](const TouchPoint* x,const TouchPoint* y){ return x->order<y->order; }); return slot<n?a[(size_t)slot]:nullptr; }
const TouchPoint* InputSnapshot::primaryTouch()const{ return touchAt(0); }
void InputSnapshot::releasePad(int p,double t){ for(Digital& d:pad_[(size_t)p]) set(d,false,t); padAx_[(size_t)p].fill(0.f); }
void InputSnapshot::resetAll(double t){
  for(Digital& d:keys_) set(d,false,t); for(Digital& d:mouse_) set(d,false,t); for(Digital& d:vbtn_) set(d,false,t); for(int p=0;p<kMaxPads;p++) releasePad(p,t); vax_.fill(0.f);
  for(TouchPoint& tp:touch_) if(tp.phase!=TouchPhase::None&&tp.phase!=TouchPhase::Ended) tp.phase=TouchPhase::Cancelled; }
void InputSnapshot::apply(const RawEvent& e){
  if(!eventSane(e)){ rejected_++; return; } applied_++; lastTime_=e.time; const double t=e.time;
  switch(e.type){
    case EventType::KeyDown: set(keys_[(size_t)e.code],true,t); break; case EventType::KeyUp: set(keys_[(size_t)e.code],false,t); break;
    case EventType::MouseButtonDown: set(mouse_[(size_t)e.code],true,t); break; case EventType::MouseButtonUp: set(mouse_[(size_t)e.code],false,t); break;
    case EventType::MouseMove: if(haveMouse_){ mdx_+=e.a-mx_; mdy_+=e.b-my_; } mx_=e.a; my_=e.b; haveMouse_=true; break;
    case EventType::MouseDelta: mdx_+=e.a; mdy_+=e.b; break; case EventType::Scroll: scroll_+=e.a; break;
    case EventType::PadConnected: padOn_[e.device]=true; break; case EventType::PadDisconnected: padOn_[e.device]=false; releasePad(e.device,t); break;
    case EventType::PadButtonDown: padOn_[e.device]=true; set(pad_[e.device][(size_t)e.code],true,t); break; case EventType::PadButtonUp: set(pad_[e.device][(size_t)e.code],false,t); break;
    case EventType::PadAxis: padOn_[e.device]=true; padAx_[e.device][(size_t)e.code]=std::max(-1.f,std::min(1.f,e.a)); break;
    case EventType::VirtualButtonDown: set(vbtn_[(size_t)e.code],true,t); break; case EventType::VirtualButtonUp: set(vbtn_[(size_t)e.code],false,t); break;
    case EventType::VirtualAxis: vax_[(size_t)e.code]=std::max(-1.f,std::min(1.f,e.a)); break;
    case EventType::TouchBegin: { TouchPoint* tp=findTouch(e.id); if(tp){ tp->dx+=e.a-tp->x; tp->dy+=e.b-tp->y; tp->x=e.a; tp->y=e.b; break; }            // duplicate begin = a move
      for(TouchPoint& s:touch_) if(s.phase==TouchPhase::None){ s.id=e.id; s.x=s.startX=e.a; s.y=s.startY=e.b; s.dx=s.dy=0; s.phase=TouchPhase::Began; s.began=true; s.beganAt=t; s.order=++touchOrder_; break; } break; }   // no free slot: ignored
    case EventType::TouchMove: { TouchPoint* tp=findTouch(e.id); if(!tp||tp->phase==TouchPhase::Ended||tp->phase==TouchPhase::Cancelled) break; tp->dx+=e.a-tp->x; tp->dy+=e.b-tp->y; tp->x=e.a; tp->y=e.b; if(tp->phase!=TouchPhase::Began) tp->phase=TouchPhase::Moved; break; }
    case EventType::TouchEnd: case EventType::TouchCancel: { TouchPoint* tp=findTouch(e.id); if(!tp||tp->phase==TouchPhase::Ended||tp->phase==TouchPhase::Cancelled) break; tp->phase=e.type==EventType::TouchEnd?TouchPhase::Ended:TouchPhase::Cancelled; break; }
    case EventType::ResetAll: resetAll(t); break; default: break; } }
Digital InputSnapshot::anyTouch()const{
  Digital d; for(const TouchPoint& t:touch_){ if(t.phase==TouchPhase::None) continue; if(t.began) d.pressed=true; if(t.phase==TouchPhase::Ended||t.phase==TouchPhase::Cancelled) d.released=true; else d.down=true; } return d; }
const Digital* InputSnapshot::digitalOf(const Control& c)const{
  switch(c.kind){ case ControlKind::Key: return c.code>0&&c.code<128?&keys_[c.code]:nullptr; case ControlKind::MouseButton: return c.code<kMouseButtons?&mouse_[c.code]:nullptr;
    case ControlKind::PadButton: return c.device<kMaxPads&&c.code<kPadButtons?&pad_[c.device][c.code]:nullptr; case ControlKind::VirtualButton: return c.code<kMaxVirtualButtons?&vbtn_[c.code]:nullptr; default: return nullptr; } }
bool InputSnapshot::down(const Control& c)const{ if(c.kind==ControlKind::Touch&&c.code==0) return anyTouch().down; const Digital* d=digitalOf(c); return d&&d->down; }
bool InputSnapshot::pressed(const Control& c)const{ if(c.kind==ControlKind::Touch&&c.code==0) return anyTouch().pressed; const Digital* d=digitalOf(c); return d&&d->pressed; }
bool InputSnapshot::released(const Control& c)const{ if(c.kind==ControlKind::Touch&&c.code==0) return anyTouch().released; const Digital* d=digitalOf(c); return d&&d->released; }
float InputSnapshot::value(const Control& c)const{
  switch(c.kind){
    case ControlKind::MouseAxis: switch((MouseAx)c.code){ case MouseAx::DeltaX: return mdx_; case MouseAx::DeltaY: return mdy_; case MouseAx::Scroll: return scroll_; case MouseAx::X: return mx_; case MouseAx::Y: return my_; default: return 0.f; }
    case ControlKind::PadAxis: return c.device<kMaxPads&&c.code<kPadAxes?padAx_[c.device][c.code]:0.f; case ControlKind::VirtualAxis: return c.code<kMaxVirtualAxes?vax_[c.code]:0.f;
    case ControlKind::Touch: { if(c.code==0) return anyTouch().down?1.f:0.f; const TouchPoint* p=primaryTouch(); if(!p) return 0.f; switch((TouchCtl)c.code){ case TouchCtl::DeltaX: return p->dx; case TouchCtl::DeltaY: return p->dy; case TouchCtl::X: return p->x; case TouchCtl::Y: return p->y; default: return 0.f; } }
    default: { const Digital* d=digitalOf(c); return d&&d->down?1.f:0.f; } } }
}
