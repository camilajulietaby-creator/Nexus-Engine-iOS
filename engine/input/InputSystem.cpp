#include "InputSystem.h"
#include <algorithm>
#include <cmath>
namespace nx::input {
static float clampf(float v,float a,float b){ return v<a?a:(v>b?b:v); }
static float shape(float m,const AxisSettings& s){                      // m >= 0 magnitude -> shaped magnitude (dead zone, saturation, curve, sensitivity applied by the caller)
  float dz=clampf(s.deadZone,0.f,.99f), sat=clampf(s.saturation,dz+1e-3f,1.f); if(m<=dz) return 0.f; float t=(m-dz)/(sat-dz); if(s.clampInput) t=std::min(t,1.f);
  switch(s.curve){ case Curve::Squared: t=t*t; break; case Curve::Cubic: t=t*t*t; break; case Curve::SmoothStep: { float u=std::min(t,1.f); t=u*u*(3.f-2.f*u)+(t-u); break; } case Curve::Power: t=std::pow(t,clampf(s.exponent,.1f,8.f)); break; default: break; }
  return t*s.sensitivity; }
float applyAxis1D(float raw,const AxisSettings& s){
  if(!std::isfinite(raw)) return 0.f; float m=std::fabs(raw); if(s.clampInput) m=std::min(m,1.f); float o=shape(m,s); if(raw<0) o=-o; return s.invert?-o:o; }
V2 applyAxis2D(V2 v,const AxisSettings& s){
  if(!std::isfinite(v.x)||!std::isfinite(v.y)) return {};
  if(!s.radial){ AxisSettings a=s; a.invert=false; V2 o{applyAxis1D(v.x,a),applyAxis1D(v.y,a)}; if(s.invert) o.x=-o.x; if(s.invertY) o.y=-o.y; return o; }
  float len=std::sqrt(v.x*v.x+v.y*v.y); if(len<=0.f) return {}; if(s.clampInput&&len>1.f){ v.x/=len; v.y/=len; len=1.f; } float m=shape(len,s); V2 o{v.x/len*m,v.y/len*m}; if(s.invert) o.x=-o.x; if(s.invertY) o.y=-o.y; return o; }
static bool settingsValid(const AxisSettings& s){
  return std::isfinite(s.deadZone)&&std::isfinite(s.saturation)&&std::isfinite(s.sensitivity)&&std::isfinite(s.exponent)&&s.deadZone>=0.f&&s.deadZone<=.99f&&s.saturation>s.deadZone&&s.saturation<=1.f&&s.sensitivity>=0.f&&s.sensitivity<=100.f&&s.exponent>=.1f&&s.exponent<=8.f&&(uint8_t)s.curve<=(uint8_t)Curve::Power; }
static bool bindingsValid(const std::vector<Binding>& v){ if(v.size()>kMaxBindingsPerAction) return false; for(const Binding& b:v) if(!b.control.valid()||!std::isfinite(b.scale)||!std::isfinite(b.threshold)||std::fabs(b.scale)>1000.f||std::fabs(b.threshold)>1000.f) return false; return true; }
static bool defValid(const ActionDef& d){ return !d.name.empty()&&d.name.size()<=kMaxNameLen&&(uint8_t)d.type<=(uint8_t)ActionType::Axis2D&&settingsValid(d.settings)&&bindingsValid(d.bindings)&&bindingsValid(d.bindingsY)&&(d.type==ActionType::Axis2D||d.bindingsY.empty()); }
InputSystem::InputSystem(){}
void InputSystem::addBackend(IInputBackend* b){ if(b&&std::find(backends_.begin(),backends_.end(),b)==backends_.end()) backends_.push_back(b); }
void InputSystem::removeBackend(IInputBackend* b){ backends_.erase(std::remove(backends_.begin(),backends_.end(),b),backends_.end()); }
void InputSystem::pushEvent(const RawEvent& e){ std::lock_guard<std::mutex> l(qm_); if(!eventSane(e)||queue_.size()>=kMaxQueuedEvents){ dropped_++; return; } queue_.push_back(e); }
void InputSystem::update(double now){
  now_=std::isfinite(now)?now:now_; snap_.beginFrame(); std::vector<RawEvent> ev; { std::lock_guard<std::mutex> l(qm_); ev.swap(queue_); }
  for(IInputBackend* b:backends_){ std::vector<RawEvent> tmp; b->poll(now_,tmp); for(const RawEvent& e:tmp){ if(ev.size()>=kMaxQueuedEvents){ dropped_++; continue; } ev.push_back(e); } }
  std::vector<RawEvent> extra;
  for(const RawEvent& e:ev){
    if(virtual_&&eventSane(e)){ extra.clear(); if(e.type==EventType::ResetAll) virtual_->releaseAll(e.time,extra); bool consumed=isTouchEvent(e.type)&&virtual_->process(e,extra); for(const RawEvent& o:extra) snap_.apply(o); if(consumed) continue; }
    snap_.apply(e); }
  evaluate(); }
InputSystem::Context* InputSystem::findCtx(const std::string& n){ for(Context& c:ctx_) if(c.name==n) return &c; return nullptr; }
const InputSystem::Context* InputSystem::findCtx(const std::string& n)const{ for(const Context& c:ctx_) if(c.name==n) return &c; return nullptr; }
InputSystem::Action* InputSystem::findAct(const std::string& c,const std::string& a){ Context* x=findCtx(c); if(!x) return nullptr; for(Action& y:x->actions) if(y.def.name==a) return &y; return nullptr; }
bool InputSystem::addContext(const std::string& name,bool blocking,bool consume){ if(name.empty()||name.size()>kMaxNameLen||ctx_.size()>=kMaxContexts||findCtx(name)) return false; Context c; c.name=name; c.blocking=blocking; c.consume=consume; ctx_.push_back(std::move(c)); return true; }
bool InputSystem::defineAction(const std::string& context,const ActionDef& d){ Context* c=findCtx(context); if(!c||!defValid(d)||c->actions.size()>=kMaxActionsPerContext) return false; for(const Action& a:c->actions) if(a.def.name==d.name) return false; Action a; a.def=d; a.defaults=d; c->actions.push_back(std::move(a)); return true; }
bool InputSystem::hasContext(const std::string& n)const{ return findCtx(n)!=nullptr; }
bool InputSystem::hasAction(const std::string& c,const std::string& a)const{ return actionDef(c,a)!=nullptr; }
const ActionDef* InputSystem::actionDef(const std::string& c,const std::string& a)const{ const Context* x=findCtx(c); if(!x) return nullptr; for(const Action& y:x->actions) if(y.def.name==a) return &y.def; return nullptr; }
std::vector<std::string> InputSystem::contextNames()const{ std::vector<std::string> o; for(const Context& c:ctx_) o.push_back(c.name); return o; }
std::vector<std::string> InputSystem::actionNames(const std::string& n)const{ std::vector<std::string> o; if(const Context* c=findCtx(n)) for(const Action& a:c->actions) o.push_back(a.def.name); return o; }
void InputSystem::clearDefinitions(){ ctx_.clear(); stack_.clear(); resolved_.clear(); }
bool InputSystem::pushContext(const std::string& n){ if(!findCtx(n)||std::find(stack_.begin(),stack_.end(),n)!=stack_.end()) return false; stack_.push_back(n); return true; }
bool InputSystem::popContext(){ if(stack_.empty()) return false; stack_.pop_back(); return true; }
bool InputSystem::popContext(const std::string& n){ auto it=std::find(stack_.begin(),stack_.end(),n); if(it==stack_.end()) return false; stack_.erase(it); return true; }
void InputSystem::clearStack(){ stack_.clear(); }
const ActionState& InputSystem::action(const std::string& n)const{ auto it=resolved_.find(n); return it==resolved_.end()?none_:it->second; }
float InputSystem::bindingValue(const Binding& b)const{ return b.control.digital()?(snap_.down(b.control)?b.scale:0.f):snap_.value(b.control)*b.scale; }
void InputSystem::evalContext(Context& c,std::set<uint32_t>& consumed,bool fresh){
  if(fresh){ c.latched.clear(); for(Action& a:c.actions) if(a.def.type==ActionType::Button) for(const Binding& b:a.def.bindings) if(b.control.digital()&&snap_.down(b.control)&&!snap_.pressed(b.control)) c.latched.insert(b.control.id()); }
  auto usable=[&](const Binding& b){ uint32_t id=b.control.id(); if(consumed.count(id)) return false; auto it=c.latched.find(id); if(it!=c.latched.end()){ if(snap_.down(b.control)) return false; c.latched.erase(it); } return true; };
  for(Action& a:c.actions){ Runtime& r=a.rt; r.prevDown=r.st.down; ActionState s; const ActionDef& d=a.def;
    if(d.type==ActionType::Button){ bool any=false, pe=false, re=false;
      for(const Binding& b:d.bindings){ if(!usable(b)) continue; if(b.control.digital()){ if(snap_.down(b.control)) any=true; if(snap_.pressed(b.control)) pe=true; if(snap_.released(b.control)) re=true; } else if(bindingValue(b)>=b.threshold) any=true; }
      s.down=any; s.pressed=(any&&!r.prevDown)||(!r.prevDown&&pe); s.released=(!any&&r.prevDown)||(!any&&!r.prevDown&&pe&&re); s.value=any?1.f:0.f; s.value2={s.value,0.f}; }
    else if(d.type==ActionType::Axis1D){ float sum=0; for(const Binding& b:d.bindings) if(usable(b)) sum+=bindingValue(b); s.value=applyAxis1D(sum,d.settings); s.value2={s.value,0.f}; s.down=s.value!=0.f; }
    else { V2 raw; for(const Binding& b:d.bindings) if(usable(b)) raw.x+=bindingValue(b); for(const Binding& b:d.bindingsY) if(usable(b)) raw.y+=bindingValue(b); s.value2=applyAxis2D(raw,d.settings); s.value=std::sqrt(s.value2.x*s.value2.x+s.value2.y*s.value2.y); s.down=s.value!=0.f; }
    if(d.type!=ActionType::Button){ s.pressed=s.down&&!r.prevDown; s.released=!s.down&&r.prevDown; }
    s.downSince=s.pressed?now_:r.st.downSince; if(!s.down&&!s.pressed) s.downSince=0; r.st=s; }
  if(c.consume) for(const Action& a:c.actions){ for(const Binding& b:a.def.bindings) consumed.insert(b.control.id()); for(const Binding& b:a.def.bindingsY) consumed.insert(b.control.id()); } }
void InputSystem::evaluate(){
  resolved_.clear(); std::set<uint32_t> consumed; std::set<const Context*> active;
  for(size_t i=stack_.size();i-->0;){ Context* c=findCtx(stack_[i]); if(!c) continue; active.insert(c); evalContext(*c,consumed,!c->wasActive); c->wasActive=true; for(const Action& a:c->actions) resolved_.emplace(a.def.name,a.rt.st); if(c->blocking) break; }
  for(Context& c:ctx_) if(!active.count(&c)){ c.wasActive=false; c.latched.clear(); for(Action& a:c.actions) a.rt=Runtime{}; } }
std::vector<ConflictInfo> InputSystem::findConflicts(const std::string& context,const Control& c,const std::string& exceptAction,int exceptSlot,size_t exceptIndex)const{
  std::vector<ConflictInfo> o; const Context* x=findCtx(context); if(!x) return o;
  for(const Action& a:x->actions) for(int slot=0;slot<2;slot++){ const auto& v=slot?a.def.bindingsY:a.def.bindings; for(size_t i=0;i<v.size();i++){ if(v[i].control!=c) continue; if(a.def.name==exceptAction&&slot==exceptSlot&&i==exceptIndex) continue; o.push_back({context,a.def.name,slot,i}); } }
  return o; }
RebindResult InputSystem::rebind(const std::string& context,const std::string& action,int slot,size_t index,const Control& c,ConflictPolicy policy){
  RebindResult r; Action* a=findAct(context,action); if(!a||(slot!=0&&slot!=1)||(slot==1&&a->def.type!=ActionType::Axis2D)){ r.status=RebindResult::InvalidTarget; return r; }
  if(!c.valid()){ r.status=RebindResult::InvalidControl; return r; } auto& v=slot?a->def.bindingsY:a->def.bindings; if(index>v.size()||(index==v.size()&&v.size()>=kMaxBindingsPerAction)){ r.status=RebindResult::InvalidTarget; return r; }
  std::vector<ConflictInfo> cf=findConflicts(context,c,action,slot,index); const bool append=index==v.size();
  if(!cf.empty()&&policy==ConflictPolicy::Reject){ r.status=RebindResult::Rejected; r.conflict=cf[0]; return r; }
  if(!cf.empty()&&policy==ConflictPolicy::Swap&&(append||cf.size()!=1)){ r.status=RebindResult::Rejected; r.conflict=cf[0]; return r; }
  Control old; float oldScale=1.f; if(append){ Binding b; b.control=c; v.push_back(b); } else { old=v[index].control; v[index].control=c; (void)oldScale; }
  if(policy==ConflictPolicy::Swap&&cf.size()==1){ Action* o=findAct(context,cf[0].action); auto& ov=cf[0].slot?o->def.bindingsY:o->def.bindings; ov[cf[0].index].control=old; }
  else if(policy==ConflictPolicy::Replace){ std::sort(cf.begin(),cf.end(),[](const ConflictInfo& x,const ConflictInfo& y){ return x.index>y.index; });
    for(const ConflictInfo& k:cf){ Action* o=findAct(context,k.action); auto& ov=k.slot?o->def.bindingsY:o->def.bindings; if(k.index<ov.size()) ov.erase(ov.begin()+(long)k.index); } }
  if(!cf.empty()) r.conflict=cf[0]; r.status=RebindResult::Ok; return r; }
bool InputSystem::removeBinding(const std::string& context,const std::string& action,int slot,size_t index){ Action* a=findAct(context,action); if(!a||(slot!=0&&slot!=1)) return false; auto& v=slot?a->def.bindingsY:a->def.bindings; if(index>=v.size()) return false; v.erase(v.begin()+(long)index); return true; }
bool InputSystem::resetBindings(const std::string& context){ Context* c=findCtx(context); if(!c) return false; for(Action& a:c->actions){ a.def.bindings=a.defaults.bindings; a.def.bindingsY=a.defaults.bindingsY; } return true; }
bool InputSystem::captureNextPress(Control& out)const{
  for(int i=1;i<128;i++){ Control c=Control::key((nx::Key)i); if(c.valid()&&snap_.pressed(c)){ out=c; return true; } }
  for(int i=0;i<kMouseButtons;i++){ Control c=Control::mouse((MouseBtn)i); if(snap_.pressed(c)){ out=c; return true; } }
  for(int p=0;p<kMaxPads;p++){ for(int i=0;i<(int)PadBtn::Count;i++){ Control c=Control::pad(p,(PadBtn)i); if(snap_.pressed(c)){ out=c; return true; } } for(int i=0;i<(int)PadAx::Count;i++) if(std::fabs(snap_.padAxis(p,(PadAx)i))>.6f){ out=Control::padAxis(p,(PadAx)i); return true; } }
  for(int i=0;i<kMaxVirtualButtons;i++){ Control c=Control::vbutton(i); if(snap_.pressed(c)){ out=c; return true; } } return false; }
// ---------------------------------------------------------------- serialization
static const char* kCurve[]={"linear","squared","cubic","smoothstep","power"}; static const char* kType[]={"button","axis1d","axis2d"};
static Json bindingsJson(const std::vector<Binding>& v){ Json a=Json::array(); for(const Binding& b:v){ Json o=Json::object(); o.set("control",controlName(b.control)); o.set("scale",b.scale); o.set("threshold",b.threshold); a.push(o); } return a; }
static Json settingsJson(const AxisSettings& s){ Json o=Json::object(); o.set("deadZone",s.deadZone); o.set("saturation",s.saturation); o.set("sensitivity",s.sensitivity); o.set("exponent",s.exponent); o.set("curve",kCurve[(int)s.curve]); o.set("invert",s.invert); o.set("invertY",s.invertY); o.set("radial",s.radial); o.set("clampInput",s.clampInput); return o; }
static bool bad(std::string* err,const std::string& m){ if(err) *err=m; return false; }
static bool numField(const Json& o,const char* k,float& out,std::string* err){ const Json* p=o.find(k); if(!p) return true; if(!p->isNumber()||!std::isfinite(p->asNumber())) return bad(err,std::string("'")+k+"' must be a finite number"); out=p->asFloat(); return std::isfinite(out)||bad(err,std::string("'")+k+"' out of range"); }
static bool boolField(const Json& o,const char* k,bool& out,std::string* err){ const Json* p=o.find(k); if(!p) return true; if(!p->isBool()) return bad(err,std::string("'")+k+"' must be a bool"); out=p->asBool(); return true; }
static bool parseBindings(const Json& a,std::vector<Binding>& out,std::string* err){
  if(!a.isArray()) return bad(err,"bindings must be an array"); if(a.size()>kMaxBindingsPerAction) return bad(err,"too many bindings"); out.clear();
  for(const Json& e:a.items()){ if(!e.isObject()) return bad(err,"binding must be an object"); const Json* c=e.find("control"); if(!c||!c->isString()) return bad(err,"binding.control must be a string"); Binding b; if(!parseControl(c->asString(),b.control)) return bad(err,"unknown control '"+c->asString().substr(0,40)+"'");
    if(!numField(e,"scale",b.scale,err)||!numField(e,"threshold",b.threshold,err)) return false; if(std::fabs(b.scale)>1000.f||std::fabs(b.threshold)>1000.f) return bad(err,"binding scale / threshold out of range"); out.push_back(b); }
  return true; }
static bool parseSettings(const Json& o,AxisSettings& s,std::string* err){
  if(!o.isObject()) return bad(err,"settings must be an object");
  if(!numField(o,"deadZone",s.deadZone,err)||!numField(o,"saturation",s.saturation,err)||!numField(o,"sensitivity",s.sensitivity,err)||!numField(o,"exponent",s.exponent,err)) return false;
  if(!boolField(o,"invert",s.invert,err)||!boolField(o,"invertY",s.invertY,err)||!boolField(o,"radial",s.radial,err)||!boolField(o,"clampInput",s.clampInput,err)) return false;
  if(const Json* c=o.find("curve")){ if(!c->isString()) return bad(err,"curve must be a string"); bool f=false; for(int i=0;i<5;i++) if(c->asString()==kCurve[i]){ s.curve=(Curve)i; f=true; } if(!f) return bad(err,"unknown curve"); }
  return settingsValid(s)||bad(err,"axis settings out of range"); }
Json InputSystem::toJson()const{
  Json root=Json::object(); root.set("version",1); Json cs=Json::array();
  for(const Context& c:ctx_){ Json co=Json::object(); co.set("name",c.name); co.set("blocking",c.blocking); co.set("consume",c.consume); Json as=Json::array();
    for(const Action& a:c.actions){ Json ao=Json::object(); ao.set("name",a.def.name); ao.set("type",kType[(int)a.def.type]); ao.set("settings",settingsJson(a.def.settings)); ao.set("bindings",bindingsJson(a.def.bindings)); if(a.def.type==ActionType::Axis2D) ao.set("bindingsY",bindingsJson(a.def.bindingsY)); as.push(ao); }
    co.set("actions",as); cs.push(co); }
  root.set("contexts",cs); return root; }
bool InputSystem::fromJson(const Json& j,std::string* err){
  if(!j.isObject()) return bad(err,"root must be an object"); if(j["version"].asInt(0)!=1) return bad(err,"unsupported version"); const Json& cs=j["contexts"]; if(!cs.isArray()||cs.size()>kMaxContexts) return bad(err,"contexts must be an array (max 64)");
  std::vector<Context> nc; std::set<std::string> cn;
  for(const Json& co:cs.items()){ if(!co.isObject()||!co["name"].isString()) return bad(err,"context needs a name"); Context c; c.name=co["name"].asString(); if(c.name.empty()||c.name.size()>kMaxNameLen||!cn.insert(c.name).second) return bad(err,"bad / duplicate context name");
    if(!boolField(co,"blocking",c.blocking,err)||!boolField(co,"consume",c.consume,err)) return false; const Json& as=co["actions"]; if(!as.isArray()||as.size()>kMaxActionsPerContext) return bad(err,"actions must be an array (max 256)"); std::set<std::string> an;
    for(const Json& ao:as.items()){ if(!ao.isObject()||!ao["name"].isString()) return bad(err,"action needs a name"); Action a; a.def.name=ao["name"].asString(); if(a.def.name.empty()||a.def.name.size()>kMaxNameLen||!an.insert(a.def.name).second) return bad(err,"bad / duplicate action name");
      const Json& t=ao["type"]; bool f=false; if(t.isString()) for(int i=0;i<3;i++) if(t.asString()==kType[i]){ a.def.type=(ActionType)i; f=true; } if(!f) return bad(err,"unknown action type");
      if(const Json* s=ao.find("settings")) if(!parseSettings(*s,a.def.settings,err)) return false;
      if(const Json* b=ao.find("bindings")) if(!parseBindings(*b,a.def.bindings,err)) return false;
      if(const Json* b=ao.find("bindingsY")){ if(a.def.type!=ActionType::Axis2D) return bad(err,"bindingsY only valid for axis2d"); if(!parseBindings(*b,a.def.bindingsY,err)) return false; }
      if(!defValid(a.def)) return bad(err,"invalid action definition"); a.defaults=a.def; c.actions.push_back(std::move(a)); }
    nc.push_back(std::move(c)); }
  ctx_=std::move(nc); std::vector<std::string> st; for(const std::string& s:stack_) if(findCtx(s)) st.push_back(s); stack_=st; resolved_.clear(); return true; }
Json InputSystem::saveBindings()const{
  Json root=Json::object(); root.set("version",1); Json bs=Json::object();
  for(const Context& c:ctx_){ Json co=Json::object(); for(const Action& a:c.actions){ Json ao=Json::object(); ao.set("bindings",bindingsJson(a.def.bindings)); if(a.def.type==ActionType::Axis2D) ao.set("bindingsY",bindingsJson(a.def.bindingsY)); co.set(a.def.name,ao); } bs.set(c.name,co); }
  root.set("bindings",bs); return root; }
bool InputSystem::loadBindings(const Json& j,std::string* err){
  if(!j.isObject()) return bad(err,"root must be an object"); if(j["version"].asInt(0)!=1) return bad(err,"unsupported version"); const Json& bs=j["bindings"]; if(!bs.isObject()) return bad(err,"'bindings' must be an object");
  struct Plan { Action* a; std::vector<Binding> x, y; bool hasY; }; std::vector<Plan> plan;
  for(const auto& cm:bs.members()){ Context* c=findCtx(cm.first); if(!c) return bad(err,"unknown context '"+cm.first.substr(0,40)+"'"); if(!cm.second.isObject()) return bad(err,"context entry must be an object");
    for(const auto& am:cm.second.members()){ Action* a=nullptr; for(Action& x:c->actions) if(x.def.name==am.first) a=&x; if(!a) return bad(err,"unknown action '"+am.first.substr(0,40)+"'"); if(!am.second.isObject()) return bad(err,"action entry must be an object");
      Plan p{a,{},{},false}; if(const Json* b=am.second.find("bindings")){ if(!parseBindings(*b,p.x,err)) return false; } else p.x=a->def.bindings;
      if(const Json* b=am.second.find("bindingsY")){ if(a->def.type!=ActionType::Axis2D) return bad(err,"bindingsY only valid for axis2d"); if(!parseBindings(*b,p.y,err)) return false; p.hasY=true; } plan.push_back(std::move(p)); } }
  for(Plan& p:plan){ p.a->def.bindings=p.x; if(p.hasY) p.a->def.bindingsY=p.y; } return true; }
}
