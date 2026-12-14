#pragma once
// Input module (E10): shared vocabulary. Depends only on engine/core (Input.h for nx::Key / nx::TouchPhase, Json.h elsewhere); never on render / world / editor / platform.
// A Control names ONE physical (or logical) source: a key, a mouse button / axis, a gamepad button / axis, a touch aggregate, or a virtual (on-screen) button / axis.
// Raw events (RawEvent) are what platform back-ends produce; InputSnapshot folds them into per-frame state; ActionMaps bind named actions to Controls.
#include "core/Input.h"
#include <cstdint>
#include <string>
namespace nx::input {
constexpr int kMaxPads=4, kPadButtons=16, kPadAxes=6, kMouseButtons=5, kMaxVirtualButtons=64, kMaxVirtualAxes=64, kMaxTouchPoints=nx::kMaxTouches;
enum class ControlKind:uint8_t { None=0, Key, MouseButton, MouseAxis, PadButton, PadAxis, Touch, VirtualButton, VirtualAxis };
enum class MouseBtn:uint8_t { Left=0, Right, Middle, X1, X2 };
enum class MouseAx:uint8_t { DeltaX=0, DeltaY, Scroll, X, Y, Count };                          // Delta*/Scroll: per-frame sums; X / Y: absolute pointer position
// Standard gamepad layout (W3C "standard" / SDL GameController): face buttons by POSITION, sticks are +X right and +Y UP, triggers 0..1.
enum class PadBtn:uint8_t { South=0, East, West, North, LeftShoulder, RightShoulder, Back, Start, Guide, LeftStick, RightStick, DpadUp, DpadDown, DpadLeft, DpadRight, Count };
enum class PadAx:uint8_t { LeftX=0, LeftY, RightX, RightY, LeftTrigger, RightTrigger, Count };
enum class TouchCtl:uint8_t { Any=0, DeltaX, DeltaY, X, Y, Count };                            // aggregate of the PRIMARY (oldest active) touch; Any = at least one finger down
struct Control {
  ControlKind kind=ControlKind::None; uint8_t device=0; uint16_t code=0;
  bool operator==(const Control& o)const{ return kind==o.kind&&device==o.device&&code==o.code; } bool operator!=(const Control& o)const{ return !(*this==o); }
  bool operator<(const Control& o)const{ return id()<o.id(); }
  uint32_t id()const{ return ((uint32_t)kind<<24)|((uint32_t)device<<16)|code; }
  bool digital()const;                                  // key / button kinds and Touch::Any (down / pressed / released edges exist)
  bool valid()const;                                    // kind known, indices in range
  static Control key(nx::Key k){ return {ControlKind::Key,0,(uint16_t)k}; }
  static Control mouse(MouseBtn b){ return {ControlKind::MouseButton,0,(uint16_t)b}; }
  static Control mouseAxis(MouseAx a){ return {ControlKind::MouseAxis,0,(uint16_t)a}; }
  static Control pad(int idx,PadBtn b){ return {ControlKind::PadButton,(uint8_t)idx,(uint16_t)b}; }
  static Control padAxis(int idx,PadAx a){ return {ControlKind::PadAxis,(uint8_t)idx,(uint16_t)a}; }
  static Control touch(TouchCtl t){ return {ControlKind::Touch,0,(uint16_t)t}; }
  static Control vbutton(int id){ return {ControlKind::VirtualButton,0,(uint16_t)id}; }
  static Control vaxis(int id){ return {ControlKind::VirtualAxis,0,(uint16_t)id}; }
};
std::string controlName(const Control& c);              // "key:W", "mouse:Left", "mouseaxis:DeltaX", "pad0:South", "pad1axis:LeftX", "touch:Any", "vbtn:5", "vaxis:3"
bool parseControl(const std::string& s,Control& out);   // false for anything malformed / out of range (out untouched)
const char* keyName(nx::Key k);                         // nullptr for unnamed codes
enum class EventType:uint8_t { KeyDown=0, KeyUp, MouseButtonDown, MouseButtonUp, MouseMove, MouseDelta, Scroll, PadButtonDown, PadButtonUp, PadAxis, PadConnected, PadDisconnected,
  TouchBegin, TouchMove, TouchEnd, TouchCancel, VirtualButtonDown, VirtualButtonUp, VirtualAxis, ResetAll, Count };
// One raw event. code: key / button / axis index; device: pad index; id: touch id (any int64 the OS gives, e.g. a pointer value); a,b: payload (MouseMove x,y; MouseDelta dx,dy; Scroll a; PadAxis a=value; Touch* x,y; VirtualAxis a=value).
struct RawEvent {
  double time=0; EventType type=EventType::ResetAll; uint8_t device=0; int32_t code=0; int64_t id=0; float a=0, b=0;
  static RawEvent key(double t,nx::Key k,bool down){ RawEvent e; e.time=t; e.type=down?EventType::KeyDown:EventType::KeyUp; e.code=(int32_t)k; return e; }
  static RawEvent mouseButton(double t,MouseBtn b,bool down){ RawEvent e; e.time=t; e.type=down?EventType::MouseButtonDown:EventType::MouseButtonUp; e.code=(int32_t)b; return e; }
  static RawEvent mouseMove(double t,float x,float y){ RawEvent e; e.time=t; e.type=EventType::MouseMove; e.a=x; e.b=y; return e; }
  static RawEvent mouseDelta(double t,float dx,float dy){ RawEvent e; e.time=t; e.type=EventType::MouseDelta; e.a=dx; e.b=dy; return e; }
  static RawEvent scroll(double t,float s){ RawEvent e; e.time=t; e.type=EventType::Scroll; e.a=s; return e; }
  static RawEvent padButton(double t,int pad,PadBtn b,bool down){ RawEvent e; e.time=t; e.type=down?EventType::PadButtonDown:EventType::PadButtonUp; e.device=(uint8_t)pad; e.code=(int32_t)b; return e; }
  static RawEvent padAxis(double t,int pad,PadAx a,float v){ RawEvent e; e.time=t; e.type=EventType::PadAxis; e.device=(uint8_t)pad; e.code=(int32_t)a; e.a=v; return e; }
  static RawEvent padConnect(double t,int pad,bool on){ RawEvent e; e.time=t; e.type=on?EventType::PadConnected:EventType::PadDisconnected; e.device=(uint8_t)pad; return e; }
  static RawEvent touch(double t,EventType ty,int64_t id,float x,float y){ RawEvent e; e.time=t; e.type=ty; e.id=id; e.a=x; e.b=y; return e; }
  static RawEvent vbutton(double t,int id,bool down){ RawEvent e; e.time=t; e.type=down?EventType::VirtualButtonDown:EventType::VirtualButtonUp; e.code=id; return e; }
  static RawEvent vaxis(double t,int id,float v){ RawEvent e; e.time=t; e.type=EventType::VirtualAxis; e.code=id; e.a=v; return e; }
  static RawEvent reset(double t){ RawEvent e; e.time=t; e.type=EventType::ResetAll; return e; }       // focus lost: release everything
};
bool isTouchEvent(EventType t);
bool eventSane(const RawEvent& e);                      // type known, indices in range, payload finite, time finite
// W3C "standard gamepad" raw index -> engine layout (browser / GCController extended profile exporters use this). -1 when unknown.
int standardPadButton(int rawIndex);
bool standardPadAxis(int rawIndex,float rawValue,PadAx& axis,float& value);      // raw Y axes point DOWN: this flips them so +Y is up
}
