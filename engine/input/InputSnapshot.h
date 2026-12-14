#pragma once
// InputSnapshot (E10): the per-frame folded state of every device. Frame protocol: beginFrame() clears one-frame edges / deltas, then apply(event) for every raw event in arrival order.
// Edge semantics: a press and release inside ONE frame yields pressed=true, released=true, down=false (a tap is never lost). Duplicate downs / ups produce no extra edges.
// Touches: up to kMaxTouchPoints concurrent fingers keyed by the OS id; the PRIMARY touch is the oldest active one. Ended / cancelled touches stay visible (phase Ended) for the frame they end in.
// Threading: main thread only.
#include "InputTypes.h"
#include <array>
namespace nx::input {
struct Digital { bool down=false, pressed=false, released=false; double since=0; };       // since: event time of the last transition
struct TouchPoint { int64_t id=0; float x=0,y=0,dx=0,dy=0,startX=0,startY=0; nx::TouchPhase phase=nx::TouchPhase::None; bool began=false; double beganAt=0; uint32_t order=0; };
class InputSnapshot {
public:
  void beginFrame();
  void apply(const RawEvent& e);                         // insane events are ignored (counted in rejected())
  void clear(){ *this=InputSnapshot(); }
  // ---- generic access ----
  bool down(const Control& c)const; bool pressed(const Control& c)const; bool released(const Control& c)const;
  float value(const Control& c)const;                    // digital: 0 / 1; analog: current value (deltas are per-frame sums)
  // ---- keyboard / mouse ----
  bool keyDown(nx::Key k)const{ return key(k).down; } bool keyPressed(nx::Key k)const{ return key(k).pressed; } bool keyReleased(nx::Key k)const{ return key(k).released; }
  bool mouseDown(MouseBtn b)const{ return (size_t)b<kMouseButtons&&mouse_[(size_t)b].down; }
  bool hasMouse()const{ return haveMouse_; } float mouseX()const{ return mx_; } float mouseY()const{ return my_; } float mouseDX()const{ return mdx_; } float mouseDY()const{ return mdy_; } float scroll()const{ return scroll_; }
  // ---- gamepad ----
  bool padConnected(int i)const{ return i>=0&&i<kMaxPads&&padOn_[(size_t)i]; }
  float padAxis(int i,PadAx a)const{ return i>=0&&i<kMaxPads&&(size_t)a<kPadAxes?padAx_[(size_t)i][(size_t)a]:0.f; }
  // ---- touch ----
  int touchCount()const; const TouchPoint* touchAt(int slot)const;                      // slot = index among active touches in start order
  const TouchPoint* touchById(int64_t id)const; const TouchPoint* primaryTouch()const;
  const std::array<TouchPoint,kMaxTouchPoints>& touchSlots()const{ return touch_; }
  // ---- virtual (logical) ----
  float virtualAxis(int id)const{ return id>=0&&id<kMaxVirtualAxes?vax_[(size_t)id]:0.f; }
  // ---- meta ----
  uint64_t frame()const{ return frame_; } double lastEventTime()const{ return lastTime_; } uint64_t applied()const{ return applied_; } uint64_t rejected()const{ return rejected_; }
  const Digital& key(nx::Key k)const{ static const Digital z; size_t i=(size_t)k; return i>0&&i<128?keys_[i]:z; }
  const Digital& padButton(int p,PadBtn b)const{ static const Digital z; return p>=0&&p<kMaxPads&&(size_t)b<kPadButtons?pad_[(size_t)p][(size_t)b]:z; }
  const Digital& virtualButton(int id)const{ static const Digital z; return id>=0&&id<kMaxVirtualButtons?vbtn_[(size_t)id]:z; }
  const Digital& mouseButton(MouseBtn b)const{ static const Digital z; return (size_t)b<kMouseButtons?mouse_[(size_t)b]:z; }
private:
  static void set(Digital& d,bool down,double t){ if(down&&!d.down){ d.pressed=true; d.since=t; } if(!down&&d.down){ d.released=true; d.since=t; } d.down=down; }
  const Digital* digitalOf(const Control& c)const; Digital anyTouch()const; void resetAll(double t);
  TouchPoint* findTouch(int64_t id); void releasePad(int p,double t);
  std::array<Digital,128> keys_{}; std::array<Digital,kMouseButtons> mouse_{}; std::array<std::array<Digital,kPadButtons>,kMaxPads> pad_{}; std::array<Digital,kMaxVirtualButtons> vbtn_{};
  std::array<std::array<float,kPadAxes>,kMaxPads> padAx_{}; std::array<bool,kMaxPads> padOn_{}; std::array<float,kMaxVirtualAxes> vax_{};
  float mx_=0,my_=0,mdx_=0,mdy_=0,scroll_=0; bool haveMouse_=false; std::array<TouchPoint,kMaxTouchPoints> touch_{}; uint32_t touchOrder_=0;
  uint64_t frame_=0, applied_=0, rejected_=0; double lastTime_=0;
};
}
