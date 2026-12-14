#pragma once
// Input devices (E10). Platform back-ends (P01 iOS: UIKit touches / GCController / GCKeyboard / GCMouse; P02 desktop: SDL / Win32 / Cocoa) are INTERFACES here: they implement IInputBackend and
// push RawEvents; they are NOT implemented in this module. Provided here:
//  - ScriptedDevice: deterministic, frame-indexed event script (tests, replays, game bots). No clocks, no randomness: poll() #n emits exactly the events scheduled for frame n.
//  - VirtualControls: on-screen sticks / buttons as LOGICAL devices: they consume touches and emit VirtualAxis / VirtualButton events (so touch-look and the stick never fight over one finger).
#include "InputTypes.h"
#include <map>
#include <vector>
namespace nx::input {
class IInputBackend {
public:
  virtual ~IInputBackend()=default;
  virtual const char* name()const=0;
  virtual void poll(double now,std::vector<RawEvent>& out)=0;      // append every event since the last poll, in order; called once per frame by InputSystem::update (main thread)
};
class ScriptedDevice final:public IInputBackend {
public:
  explicit ScriptedDevice(double frameDt=1.0/60.0):dt_(frameDt>0?frameDt:1.0/60.0){}
  const char* name()const override{ return "scripted"; }
  void poll(double now,std::vector<RawEvent>& out)override;        // emits events with frame <= current frame, then advances the frame counter (`now` is ignored: time = frame * dt)
  // ---- script building (frame = the poll index at which the event is delivered; frame 0 = first poll) ----
  ScriptedDevice& at(uint64_t frame,RawEvent e);
  ScriptedDevice& keyDown(uint64_t f,nx::Key k){ return at(f,RawEvent::key(0,k,true)); } ScriptedDevice& keyUp(uint64_t f,nx::Key k){ return at(f,RawEvent::key(0,k,false)); }
  ScriptedDevice& tap(uint64_t f,nx::Key k,uint64_t holdFrames=1){ keyDown(f,k); return keyUp(f+(holdFrames?holdFrames:1),k); }
  ScriptedDevice& mouseDown(uint64_t f,MouseBtn b){ return at(f,RawEvent::mouseButton(0,b,true)); } ScriptedDevice& mouseUp(uint64_t f,MouseBtn b){ return at(f,RawEvent::mouseButton(0,b,false)); }
  ScriptedDevice& mouseMove(uint64_t f,float x,float y){ return at(f,RawEvent::mouseMove(0,x,y)); }
  ScriptedDevice& padButton(uint64_t f,int pad,PadBtn b,bool down){ return at(f,RawEvent::padButton(0,pad,b,down)); } ScriptedDevice& padAxis(uint64_t f,int pad,PadAx a,float v){ return at(f,RawEvent::padAxis(0,pad,a,v)); }
  ScriptedDevice& touchBegin(uint64_t f,int64_t id,float x,float y){ return at(f,RawEvent::touch(0,EventType::TouchBegin,id,x,y)); } ScriptedDevice& touchMove(uint64_t f,int64_t id,float x,float y){ return at(f,RawEvent::touch(0,EventType::TouchMove,id,x,y)); }
  ScriptedDevice& touchEnd(uint64_t f,int64_t id,float x=0,float y=0){ return at(f,RawEvent::touch(0,EventType::TouchEnd,id,x,y)); }
  ScriptedDevice& vaxis(uint64_t f,int id,float v){ return at(f,RawEvent::vaxis(0,id,v)); } ScriptedDevice& vbutton(uint64_t f,int id,bool down){ return at(f,RawEvent::vbutton(0,id,down)); }
  void rewind(){ frame_=0; next_=0; }                               // replay from the start (the script is kept)
  void clear(){ script_.clear(); rewind(); sorted_=true; }
  uint64_t frame()const{ return frame_; } bool finished()const{ return next_>=script_.size(); } size_t scheduled()const{ return script_.size(); } double frameDt()const{ return dt_; }
private:
  struct Item { uint64_t frame; uint64_t seq; RawEvent e; };
  void sort(); double dt_; std::vector<Item> script_; uint64_t frame_=0, seq_=0; size_t next_=0; bool sorted_=true;
};
struct VirtualStickDef { float x=0,y=0,w=0,h=0; float radius=64.f; bool floating=false; int axisX=0, axisY=1; };      // capture rect (screen px); axes: +X right, +Y up; radius in px for full deflection
struct VirtualButtonDef { float cx=0,cy=0,radius=40.f; int id=0; };
class VirtualControls {
public:
  static constexpr size_t kMaxStick=8, kMaxButton=32;
  bool addStick(const VirtualStickDef& d); bool addButton(const VirtualButtonDef& d); void clear();
  // Feed every raw event first. Touch events that begin inside a stick rect / button circle are CONSUMED (returns true): the caller must not forward them as plain touches.
  // Emitted VirtualAxis / VirtualButton events are appended to `out`.
  bool process(const RawEvent& e,std::vector<RawEvent>& out);
  void releaseAll(double time,std::vector<RawEvent>& out);          // focus loss
  size_t captured()const{ return owner_.size(); }
private:
  struct Owner { bool stick; size_t index; float cx=0,cy=0; };
  std::vector<VirtualStickDef> sticks_; std::vector<VirtualButtonDef> buttons_; std::map<int64_t,Owner> owner_;
};
}
