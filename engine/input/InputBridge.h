#pragma once
// Adapters between the new input module and the existing nx::InputState (engine/core/Input.h), so neither side is broken:
//  - InputStateBridge: new -> old. sync() REPLACES InputState::beginFrame() + the platform feed for that frame: it calls state.beginFrame() and then feeds keys, mouse, scroll, touches
//    (snapshot ids mapped to InputState slots) and exports named axes: action "Move" (Axis2D) -> "Horizontal" / "Vertical", any Axis1D -> a named axis (InputState::setAxisValue).
//  - InputStateSource: old -> new. An IInputBackend that polls an InputState the existing platform code (NXEngine.mm) already feeds and turns the differences into RawEvents.
#include "InputSystem.h"
#include <map>
namespace nx::input {
class InputStateBridge {
public:
  void exportAxis(const std::string& action,const std::string& axisName){ axes1_[action]=axisName; }
  void exportAxis2D(const std::string& action,const std::string& xName,const std::string& yName){ axes2_[action]={xName,yName}; }
  void sync(const InputSystem& in,nx::InputState& out);
private:
  std::map<std::string,std::string> axes1_; std::map<std::string,std::pair<std::string,std::string>> axes2_; std::map<int64_t,int> touchMap_;
};
class InputStateSource final:public IInputBackend {
public:
  explicit InputStateSource(const nx::InputState& s):s_(s){}
  const char* name()const override{ return "InputState"; }
  void poll(double now,std::vector<RawEvent>& out)override;
private:
  const nx::InputState& s_; std::array<bool,128> keys_{}; std::array<bool,3> mouse_{}; float px_=0,py_=0; bool havePtr_=false; std::map<int,std::pair<float,float>> touches_;
};
}
