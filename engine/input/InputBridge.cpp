#include "InputBridge.h"
namespace nx::input {
void InputStateBridge::sync(const InputSystem& in,nx::InputState& st){
  const InputSnapshot& s=in.snapshot(); st.beginFrame();
  for(int i=1;i<128;i++){ nx::Key k=(nx::Key)i; if(!keyName(k)) continue; const Digital& d=s.key(k); bool was=st.keyDown(k);
    if(d.pressed&&d.released&&!d.down){ if(was) st.setKey(k,false); st.setKey(k,true); st.setKey(k,false); } else if(d.down!=was) st.setKey(k,d.down); }       // a one-frame tap keeps both edges
  for(int b=0;b<3;b++){ const Digital& d=s.mouseButton((MouseBtn)b); bool was=st.mouseDown(b); if(d.pressed&&d.released&&!d.down){ if(was) st.setMouseButton(b,false); st.setMouseButton(b,true); st.setMouseButton(b,false); } else if(d.down!=was) st.setMouseButton(b,d.down); }
  st.addScroll(s.scroll());
  std::map<int64_t,int> next;
  for(const TouchPoint& t:s.touchSlots()){ if(t.phase==nx::TouchPhase::None) continue; auto it=touchMap_.find(t.id); int slot;
    if(it==touchMap_.end()){ slot=st.touchBegin(t.startX,t.startY); if(slot<0) continue; if(t.x!=t.startX||t.y!=t.startY) st.touchMove(slot,t.x,t.y); } else { slot=it->second; if(t.dx!=0||t.dy!=0) st.touchMove(slot,t.x,t.y); }
    if(t.phase==nx::TouchPhase::Ended||t.phase==nx::TouchPhase::Cancelled) st.touchEnd(slot,t.phase==nx::TouchPhase::Cancelled); else next[t.id]=slot; }
  touchMap_=next; if(s.hasMouse()) st.setPointer(s.mouseX(),s.mouseY());       // after the touches: a real mouse wins over the touch-0 pointer, touch-only devices keep the touch pointer
  for(const auto& kv:axes1_) st.setAxisValue(kv.second,in.value(kv.first)); for(const auto& kv:axes2_){ V2 v=in.value2(kv.first); st.setAxisValue(kv.second.first,v.x); st.setAxisValue(kv.second.second,v.y); } }
void InputStateSource::poll(double now,std::vector<RawEvent>& out){
  for(int i=1;i<128;i++){ nx::Key k=(nx::Key)i; if(!keyName(k)) continue; bool d=s_.keyDown(k); if(s_.keyPressed(k)&&s_.keyReleased(k)&&!d&&!keys_[(size_t)i]){ out.push_back(RawEvent::key(now,k,true)); out.push_back(RawEvent::key(now,k,false)); } else if(d!=keys_[(size_t)i]) out.push_back(RawEvent::key(now,k,d)); keys_[(size_t)i]=d; }
  for(int b=0;b<3;b++){ bool d=s_.mouseDown(b); if(d!=mouse_[(size_t)b]) out.push_back(RawEvent::mouseButton(now,(MouseBtn)b,d)); mouse_[(size_t)b]=d; }
  if(!havePtr_||s_.pointerX()!=px_||s_.pointerY()!=py_){ if(havePtr_||s_.pointerX()!=0||s_.pointerY()!=0){ out.push_back(RawEvent::mouseMove(now,s_.pointerX(),s_.pointerY())); havePtr_=true; } px_=s_.pointerX(); py_=s_.pointerY(); }
  if(s_.scroll()!=0.f) out.push_back(RawEvent::scroll(now,s_.scroll()));
  std::map<int,std::pair<float,float>> cur;
  for(int i=0;i<s_.touchCount();i++){ nx::Touch t; if(!s_.touch(i,t)) continue; auto it=touches_.find(t.id);
    if(t.phase==nx::TouchPhase::Ended||t.phase==nx::TouchPhase::Cancelled){ if(it==touches_.end()) out.push_back(RawEvent::touch(now,EventType::TouchBegin,t.id,t.x,t.y)); out.push_back(RawEvent::touch(now,t.phase==nx::TouchPhase::Ended?EventType::TouchEnd:EventType::TouchCancel,t.id,t.x,t.y)); continue; }
    if(it==touches_.end()) out.push_back(RawEvent::touch(now,EventType::TouchBegin,t.id,t.x,t.y)); else if(it->second.first!=t.x||it->second.second!=t.y) out.push_back(RawEvent::touch(now,EventType::TouchMove,t.id,t.x,t.y)); cur[t.id]={t.x,t.y}; }
  for(const auto& kv:touches_) if(!cur.count(kv.first)&&!s_.touchCount()) out.push_back(RawEvent::touch(now,EventType::TouchEnd,kv.first,kv.second.first,kv.second.second));
  touches_=cur; }
}
