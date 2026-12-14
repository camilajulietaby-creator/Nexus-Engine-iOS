#pragma once
// InputSystem (E10): raw events -> InputSnapshot -> ACTIONS. Contexts (named action sets) form a stack (gameplay / menu / vehicle ...).
//  Actions: Button (down / pressed / released), Axis1D (value), Axis2D (value2; composite WASD or a stick). Bindings: Control + scale (+ threshold for buttons driven by an analog control).
//  Axis shaping (applyAxis1D / applyAxis2D): sum bindings -> optional clamp to magnitude 1 -> dead zone (rescaled so output is continuous at the edge) -> upper saturation -> response curve -> sensitivity -> invert.
//  Context stack rules: the TOP context is evaluated first; an action name resolves to the topmost context that defines it. `blocking` contexts hide everything below them (menus); `consume` contexts
//  take the controls they bind away from lower contexts. A context that (re)becomes active LATCHES controls that are already held (and not pressed this very frame) until they are released, so
//  closing a menu with Escape does not instantly re-trigger a gameplay Escape binding. Pressed / released edges of tapped buttons inside one frame are preserved.
//  Rebinding: rebind() with conflict detection (same control already bound in the same context) and a policy; captureNextPress() for "press a key" UIs. Serialization: toJson/fromJson (whole definition,
//  all-or-nothing) and saveBindings/loadBindings (user overrides on top of code-defined actions, all-or-nothing). Text input (IME / keyboard text) is NOT part of this module.
//  Threading: pushEvent() is thread-safe; everything else is main thread only.
#include "InputDevices.h"
#include "InputSnapshot.h"
#include "core/Json.h"
#include <atomic>
#include <map>
#include <memory>
#include <mutex>
#include <set>
namespace nx::input {
struct V2 { float x=0,y=0; };
enum class ActionType:uint8_t { Button=0, Axis1D, Axis2D };
enum class Curve:uint8_t { Linear=0, Squared, Cubic, SmoothStep, Power };
struct AxisSettings {
  float deadZone=0.15f, saturation=1.f, sensitivity=1.f, exponent=2.f;    // deadZone in [0,0.99], saturation in (deadZone,1]; exponent used by Curve::Power
  Curve curve=Curve::Linear; bool invert=false, invertY=false, radial=true, clampInput=true;   // invert: X / the 1D axis; invertY: Y of a 2D axis; radial: one dead zone on the vector length (else per component)
};
float applyAxis1D(float raw,const AxisSettings& s);                      // result in [-sensitivity, sensitivity] when clampInput; NaN / inf -> 0
V2 applyAxis2D(V2 raw,const AxisSettings& s);
struct Binding { Control control; float scale=1.f; float threshold=0.5f; };   // digital controls contribute `scale` while down; analog controls value*scale; Button actions fire when the scaled value >= threshold
struct ActionDef { std::string name; ActionType type=ActionType::Button; std::vector<Binding> bindings, bindingsY; AxisSettings settings; };   // bindingsY: the Y component of an Axis2D (bindings = X)
struct ActionState { bool down=false, pressed=false, released=false; float value=0.f; V2 value2; double downSince=0; };
constexpr size_t kMaxContexts=64, kMaxActionsPerContext=256, kMaxBindingsPerAction=32, kMaxNameLen=64, kMaxQueuedEvents=8192;
struct ConflictInfo { std::string context, action; int slot=0; size_t index=0; };       // slot 0 = bindings, 1 = bindingsY
enum class ConflictPolicy:uint8_t { Reject=0, Replace, Swap, AllowDuplicate };
struct RebindResult { enum Status:uint8_t { Ok=0, Rejected, InvalidTarget, InvalidControl } status=InvalidTarget; ConflictInfo conflict; bool ok()const{ return status==Ok; } };
class InputSystem {
public:
  InputSystem();
  // ---- event sources ----
  void addBackend(IInputBackend* b); void removeBackend(IInputBackend* b); void setVirtualControls(VirtualControls* v){ virtual_=v; }
  void pushEvent(const RawEvent& e);                                       // thread-safe; insane events and overflow beyond kMaxQueuedEvents are dropped (counted)
  uint64_t droppedEvents()const{ return dropped_.load(); }
  void update(double now);                                                 // once per frame: edges cleared, backends polled, events applied, actions evaluated
  const InputSnapshot& snapshot()const{ return snap_; }
  // ---- definition ----
  bool addContext(const std::string& name,bool blocking=false,bool consume=false);
  bool defineAction(const std::string& context,const ActionDef& def);      // false: unknown context / duplicate name / limits / invalid bindings or settings
  bool hasContext(const std::string& name)const; bool hasAction(const std::string& context,const std::string& action)const;
  const ActionDef* actionDef(const std::string& context,const std::string& action)const;
  std::vector<std::string> contextNames()const; std::vector<std::string> actionNames(const std::string& context)const;
  void clearDefinitions();
  // ---- context stack ----
  bool pushContext(const std::string& name);                               // false: unknown or already on the stack
  bool popContext(); bool popContext(const std::string& name); void clearStack(); const std::vector<std::string>& stack()const{ return stack_; }
  // ---- queries (resolved through the stack; unknown / hidden action = default state) ----
  const ActionState& action(const std::string& name)const;
  bool down(const std::string& n)const{ return action(n).down; } bool pressed(const std::string& n)const{ return action(n).pressed; } bool released(const std::string& n)const{ return action(n).released; }
  float value(const std::string& n)const{ return action(n).value; } V2 value2(const std::string& n)const{ return action(n).value2; }
  // ---- rebinding ----
  std::vector<ConflictInfo> findConflicts(const std::string& context,const Control& c,const std::string& exceptAction="",int exceptSlot=0,size_t exceptIndex=(size_t)-1)const;
  RebindResult rebind(const std::string& context,const std::string& action,int slot,size_t index,const Control& c,ConflictPolicy policy=ConflictPolicy::Reject);   // index == size() appends
  bool removeBinding(const std::string& context,const std::string& action,int slot,size_t index);
  bool resetBindings(const std::string& context);                          // back to the bindings the actions were defined with
  bool captureNextPress(Control& out)const;                                // first digital press edge (or analog pad axis beyond 0.6) of THIS frame, deterministic order; for "press a key to bind" UIs
  // ---- serialization ----
  Json toJson()const; bool fromJson(const Json& j,std::string* err=nullptr);             // full definitions; all-or-nothing; keeps the stack entries that still exist
  Json saveBindings()const; bool loadBindings(const Json& j,std::string* err=nullptr);   // bindings only, onto existing actions; all-or-nothing (unknown contexts / actions / type mismatches are errors)
private:
  struct Runtime { ActionState st; bool prevDown=false; };
  struct Action { ActionDef def, defaults; Runtime rt; };
  struct Context { std::string name; bool blocking=false, consume=false; std::vector<Action> actions; bool wasActive=false; std::set<uint32_t> latched; };
  Context* findCtx(const std::string& n); const Context* findCtx(const std::string& n)const; Action* findAct(const std::string& c,const std::string& a);
  void evaluate(); void evalContext(Context& c,std::set<uint32_t>& consumed,bool fresh);
  float bindingValue(const Binding& b)const;
  InputSnapshot snap_; std::vector<IInputBackend*> backends_; VirtualControls* virtual_=nullptr; std::mutex qm_; std::vector<RawEvent> queue_; std::atomic<uint64_t> dropped_{0};
  std::vector<Context> ctx_; std::vector<std::string> stack_; std::map<std::string,ActionState> resolved_; ActionState none_; double now_=0;
};
}
