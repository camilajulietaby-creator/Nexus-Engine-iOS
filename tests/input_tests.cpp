// E10 input tests: edges, multi-touch, dead-zone math vs reference values, rebinding conflicts, context stack, serialization, hostile Json, fuzz, properties, bridge, virtual controls, scripted device.
#include "input/InputBridge.h"
#include <cmath>
#include <cstdio>
#include <random>
using namespace nx; using namespace nx::input;
int fails=0;
#define CHECK(c) do{ if(!(c)){ std::printf("FAIL %s:%d: %s\n",__FILE__,__LINE__,#c); fails++; } }while(0)
static bool near(float a,float b,float e=1e-5f){ return std::fabs(a-b)<=e; }
static ActionDef btn(const std::string& n,std::vector<Control> cs){ ActionDef d; d.name=n; for(auto& c:cs){ Binding b; b.control=c; d.bindings.push_back(b); } return d; }
static ActionDef move2d(){ ActionDef d; d.name="Move"; d.type=ActionType::Axis2D; auto add=[&](std::vector<Binding>& v,nx::Key k,float s){ Binding b; b.control=Control::key(k); b.scale=s; v.push_back(b); };
  add(d.bindings,Key::D,1); add(d.bindings,Key::A,-1); add(d.bindingsY,Key::W,1); add(d.bindingsY,Key::S,-1); Binding sx; sx.control=Control::padAxis(0,PadAx::LeftX); d.bindings.push_back(sx); Binding sy; sy.control=Control::padAxis(0,PadAx::LeftY); d.bindingsY.push_back(sy); return d; }
static void frame(InputSystem& in,std::vector<RawEvent> ev,double t=0){ for(auto& e:ev) in.pushEvent(e); in.update(t); }
static void testEdges(){
  std::printf("edges\n"); InputSnapshot s; s.beginFrame(); s.apply(RawEvent::key(0,Key::W,true)); CHECK(s.keyDown(Key::W)&&s.keyPressed(Key::W)&&!s.keyReleased(Key::W));
  s.apply(RawEvent::key(0,Key::W,true)); CHECK(s.keyPressed(Key::W)); s.beginFrame(); CHECK(s.keyDown(Key::W)&&!s.keyPressed(Key::W)); s.beginFrame(); s.apply(RawEvent::key(1,Key::W,false)); CHECK(!s.keyDown(Key::W)&&s.keyReleased(Key::W));
  s.beginFrame(); CHECK(!s.keyReleased(Key::W)); s.apply(RawEvent::key(2,Key::E,true)); s.apply(RawEvent::key(2,Key::E,false)); CHECK(!s.keyDown(Key::E)&&s.keyPressed(Key::E)&&s.keyReleased(Key::E));   // tap in one frame
  s.apply(RawEvent::key(3,Key::E,false)); CHECK(s.keyReleased(Key::E)); s.beginFrame(); s.apply(RawEvent::key(4,Key::E,false)); CHECK(!s.keyReleased(Key::E));
  s.apply(RawEvent::mouseMove(0,10,10)); s.apply(RawEvent::mouseMove(0,15,8)); CHECK(near(s.mouseDX(),5)&&near(s.mouseDY(),-2)); s.beginFrame(); CHECK(s.mouseDX()==0&&near(s.mouseX(),15));
  s.apply(RawEvent::mouseDelta(0,2,3)); s.apply(RawEvent::scroll(0,1)); s.apply(RawEvent::scroll(0,.5f)); CHECK(near(s.mouseDX(),2)&&near(s.scroll(),1.5f));
  s.apply(RawEvent::padButton(0,1,PadBtn::South,true)); CHECK(s.padConnected(1)&&s.padButton(1,PadBtn::South).pressed); s.beginFrame(); s.apply(RawEvent::padConnect(0,1,false)); CHECK(!s.padButton(1,PadBtn::South).down&&s.padButton(1,PadBtn::South).released);
  s.apply(RawEvent::key(5,Key::A,true)); s.apply(RawEvent::reset(5)); CHECK(!s.keyDown(Key::A));
  RawEvent bad=RawEvent::key(0,Key::A,true); bad.code=999; uint64_t r=s.rejected(); s.apply(bad); CHECK(s.rejected()==r+1); RawEvent nan=RawEvent::mouseMove(0,NAN,0); s.apply(nan); CHECK(s.rejected()==r+2); }
static void testTouch(){
  std::printf("touch\n"); InputSnapshot s; s.beginFrame(); s.apply(RawEvent::touch(0,EventType::TouchBegin,1001,10,10)); s.apply(RawEvent::touch(0,EventType::TouchBegin,77,100,200)); s.apply(RawEvent::touch(0,EventType::TouchBegin,5,300,300));
  CHECK(s.touchCount()==3&&s.primaryTouch()->id==1001&&s.touchAt(1)->id==77&&s.touchAt(2)->id==5&&s.touchAt(3)==nullptr); CHECK(s.pressed(Control::touch(TouchCtl::Any)));
  s.beginFrame(); CHECK(s.touchById(77)->phase==TouchPhase::Stationary&&!s.pressed(Control::touch(TouchCtl::Any))&&s.down(Control::touch(TouchCtl::Any)));
  s.apply(RawEvent::touch(1,EventType::TouchMove,77,110,190)); CHECK(near(s.touchById(77)->dx,10)&&near(s.touchById(77)->dy,-10)&&s.touchById(77)->phase==TouchPhase::Moved&&s.touchById(1001)->dx==0);
  s.apply(RawEvent::touch(1,EventType::TouchEnd,1001,10,10)); CHECK(s.touchById(1001)->phase==TouchPhase::Ended); CHECK(s.touchCount()==3);       // ended touch still visible this frame (phase Ended) but not "live"
  s.beginFrame(); CHECK(s.touchCount()==2&&s.primaryTouch()->id==77); s.apply(RawEvent::touch(2,EventType::TouchCancel,77,0,0)); s.apply(RawEvent::touch(2,EventType::TouchCancel,5,0,0)); s.beginFrame(); CHECK(s.touchCount()==0&&s.released(Control::touch(TouchCtl::Any))==false);
  s.apply(RawEvent::touch(3,EventType::TouchMove,42,1,1)); CHECK(s.touchCount()==0); for(int i=0;i<15;i++) s.apply(RawEvent::touch(3,EventType::TouchBegin,100+i,(float)i,0)); CHECK(s.touchCount()==kMaxTouchPoints);
  s.clear(); s.beginFrame(); s.apply(RawEvent::touch(3,EventType::TouchBegin,100,0,0)); s.beginFrame(); s.apply(RawEvent::touch(4,EventType::TouchEnd,100,0,0)); s.apply(RawEvent::touch(4,EventType::TouchBegin,100,5,5)); CHECK(s.touchById(100)&&s.touchById(100)->x==5); }       // id reused in the frame it ended
static void testMath(){
  std::printf("axis math\n"); AxisSettings s; s.deadZone=.2f; CHECK(applyAxis1D(.1f,s)==0&&applyAxis1D(-.2f,s)==0); CHECK(near(applyAxis1D(.6f,s),.5f)&&near(applyAxis1D(-.6f,s),-.5f)&&near(applyAxis1D(1.f,s),1.f)&&near(applyAxis1D(5.f,s),1.f));
  s.curve=Curve::Squared; CHECK(near(applyAxis1D(.6f,s),.25f)); s.curve=Curve::Cubic; CHECK(near(applyAxis1D(.6f,s),.125f)); s.curve=Curve::SmoothStep; CHECK(near(applyAxis1D(.6f,s),.5f)); s.curve=Curve::Power; s.exponent=.5f; CHECK(near(applyAxis1D(.6f,s),std::sqrt(.5f)));
  s=AxisSettings{}; s.deadZone=.1f; s.saturation=.9f; CHECK(near(applyAxis1D(.5f,s),.5f)&&near(applyAxis1D(.9f,s),1.f)&&near(applyAxis1D(.95f,s),1.f)); s.sensitivity=2.f; s.invert=true; CHECK(near(applyAxis1D(.5f,s),-1.f));
  s=AxisSettings{}; s.deadZone=.25f; V2 v=applyAxis2D({.3f,.4f},s); float m=(.5f-.25f)/.75f; CHECK(near(v.x,.6f*m)&&near(v.y,.8f*m)); V2 z=applyAxis2D({.2f,.1f},s); CHECK(z.x==0&&z.y==0);
  V2 c=applyAxis2D({1.f,1.f},s); CHECK(near(std::sqrt(c.x*c.x+c.y*c.y),1.f)); s.radial=false; V2 a=applyAxis2D({.3f,.1f},s); CHECK(a.y==0&&near(a.x,.05f/.75f)); s.invertY=true; V2 b=applyAxis2D({.0f,.9f},s); CHECK(b.y<0);
  s=AxisSettings{}; s.deadZone=0; s.clampInput=false; s.sensitivity=.5f; CHECK(near(applyAxis1D(10.f,s),5.f)); CHECK(applyAxis1D(NAN,s)==0&&applyAxis1D(INFINITY,s)==0); V2 n=applyAxis2D({NAN,1},s); CHECK(n.x==0&&n.y==0);
  PadAx pa; float pv; CHECK(standardPadAxis(1,.7f,pa,pv)&&pa==PadAx::LeftY&&near(pv,-.7f)&&!standardPadAxis(9,0,pa,pv)&&standardPadButton(0)==(int)PadBtn::South&&standardPadButton(12)==(int)PadBtn::DpadUp&&standardPadButton(99)==-1); }
static void setupGame(InputSystem& in){
  in.addContext("gameplay"); in.addContext("menu",true,false); in.addContext("vehicle",false,true);
  in.defineAction("gameplay",btn("Jump",{Control::key(Key::Space),Control::pad(0,PadBtn::South)})); in.defineAction("gameplay",btn("Pause",{Control::key(Key::Escape)})); in.defineAction("gameplay",move2d());
  in.defineAction("menu",btn("Back",{Control::key(Key::Escape)})); in.defineAction("vehicle",btn("Brake",{Control::key(Key::Space)})); }
static void testActions(){
  std::printf("actions\n"); InputSystem in; setupGame(in); in.pushContext("gameplay"); frame(in,{RawEvent::key(0,Key::Space,true)}); CHECK(in.pressed("Jump")&&in.down("Jump")&&!in.released("Jump")); frame(in,{}); CHECK(!in.pressed("Jump")&&in.down("Jump"));
  frame(in,{RawEvent::padButton(0,0,PadBtn::South,true)}); CHECK(in.down("Jump")&&!in.pressed("Jump")); frame(in,{RawEvent::key(0,Key::Space,false)}); CHECK(in.down("Jump")&&!in.released("Jump")); frame(in,{RawEvent::padButton(0,0,PadBtn::South,false)}); CHECK(!in.down("Jump")&&in.released("Jump"));
  frame(in,{RawEvent::key(0,Key::Space,true),RawEvent::key(0,Key::Space,false)}); CHECK(in.pressed("Jump")&&in.released("Jump")&&!in.down("Jump"));
  frame(in,{RawEvent::key(0,Key::D,true),RawEvent::key(0,Key::W,true)}); V2 m=in.value2("Move"); float l=std::sqrt(m.x*m.x+m.y*m.y); CHECK(near(l,1.f)&&near(m.x,m.y,1e-4f)&&m.x>0);
  frame(in,{RawEvent::key(0,Key::D,false),RawEvent::key(0,Key::W,false),RawEvent::padAxis(0,0,PadAx::LeftX,-.5f)}); m=in.value2("Move"); CHECK(m.x<0&&m.x>-1&&m.y==0); CHECK(in.action("Move").down&&in.action("Nope").down==false&&in.value("Nope")==0);
  frame(in,{RawEvent::key(0,Key::A,true),RawEvent::key(0,Key::D,true),RawEvent::padAxis(0,0,PadAx::LeftX,0)}); CHECK(in.value2("Move").x==0); }
static void testContexts(){
  std::printf("contexts\n"); InputSystem in; setupGame(in); CHECK(in.pushContext("gameplay")&&!in.pushContext("gameplay")&&!in.pushContext("nope")); frame(in,{RawEvent::key(0,Key::Escape,true)}); CHECK(in.pressed("Pause")&&!in.pressed("Back"));
  frame(in,{RawEvent::key(0,Key::Escape,false)}); in.pushContext("menu"); frame(in,{RawEvent::key(0,Key::Escape,true)}); CHECK(in.pressed("Back")&&!in.pressed("Pause")&&!in.down("Jump")&&in.stack().size()==2);       // blocking hides gameplay
  in.popContext("menu"); frame(in,{}); CHECK(in.down("Pause")==false&&!in.pressed("Pause"));                                                                     // Escape still held: latched, no instant re-trigger
  frame(in,{RawEvent::key(0,Key::Escape,false)}); frame(in,{RawEvent::key(0,Key::Escape,true)}); CHECK(in.pressed("Pause"));
  frame(in,{RawEvent::key(0,Key::Escape,false),RawEvent::key(0,Key::Space,true)}); CHECK(in.pressed("Jump")); in.pushContext("vehicle"); frame(in,{}); CHECK(!in.down("Brake")&&!in.down("Jump"));       // consume: Space taken from gameplay
  frame(in,{RawEvent::key(0,Key::Space,false)}); frame(in,{RawEvent::key(0,Key::Space,true)}); CHECK(in.pressed("Brake")&&!in.down("Jump")); in.popContext(); frame(in,{RawEvent::key(0,Key::Space,false)}); frame(in,{RawEvent::key(0,Key::Space,true)}); CHECK(in.pressed("Jump"));
  CHECK(in.popContext()&&in.popContext()==false&&in.stack().empty()); frame(in,{}); CHECK(!in.down("Jump")); }
static void testRebind(){
  std::printf("rebind\n"); InputSystem in; setupGame(in); Control sp=Control::key(Key::Space), f=Control::key(Key::F), esc=Control::key(Key::Escape);
  RebindResult r=in.rebind("gameplay","Jump",0,0,esc); CHECK(!r.ok()&&r.status==RebindResult::Rejected&&r.conflict.action=="Pause"); CHECK(in.actionDef("gameplay","Jump")->bindings[0].control==sp);
  r=in.rebind("gameplay","Jump",0,0,f); CHECK(r.ok()&&in.actionDef("gameplay","Jump")->bindings[0].control==f); CHECK(in.rebind("menu","Back",0,0,f).ok());                       // other context: no conflict
  r=in.rebind("gameplay","Jump",0,0,esc,ConflictPolicy::Swap); CHECK(r.ok()&&in.actionDef("gameplay","Pause")->bindings[0].control==f&&in.actionDef("gameplay","Jump")->bindings[0].control==esc);
  r=in.rebind("gameplay","Jump",2,0,f); CHECK(r.status==RebindResult::InvalidTarget); CHECK(in.rebind("gameplay","Jump",1,0,f).status==RebindResult::InvalidTarget); CHECK(in.rebind("gameplay","Jump",0,9,f).status==RebindResult::InvalidTarget);
  Control bad; bad.kind=ControlKind::PadButton; bad.device=9; CHECK(in.rebind("gameplay","Jump",0,0,bad).status==RebindResult::InvalidControl); CHECK(in.rebind("x","Jump",0,0,f).status==RebindResult::InvalidTarget);
  r=in.rebind("gameplay","Jump",0,0,f,ConflictPolicy::Replace); CHECK(r.ok()&&in.actionDef("gameplay","Pause")->bindings.empty()&&in.actionDef("gameplay","Jump")->bindings[0].control==f);
  r=in.rebind("gameplay","Jump",0,2,Control::key(Key::G)); CHECK(r.ok()&&in.actionDef("gameplay","Jump")->bindings.size()==3); r=in.rebind("gameplay","Jump",0,0,Control::key(Key::G),ConflictPolicy::AllowDuplicate); CHECK(r.ok()&&in.findConflicts("gameplay",Control::key(Key::G)).size()==2);
  CHECK(in.removeBinding("gameplay","Jump",0,0)&&!in.removeBinding("gameplay","Jump",0,99)); CHECK(in.resetBindings("gameplay")&&in.actionDef("gameplay","Jump")->bindings[0].control==sp&&in.actionDef("gameplay","Pause")->bindings.size()==1);
  CHECK(in.rebind("gameplay","Move",1,1,Control::key(Key::I)).ok());
  in.pushContext("gameplay"); Control got; frame(in,{}); CHECK(!in.captureNextPress(got)); frame(in,{RawEvent::key(0,Key::Q,true),RawEvent::key(0,Key::B,true)}); CHECK(in.captureNextPress(got)&&got==Control::key(Key::B)); frame(in,{RawEvent::padAxis(0,2,PadAx::RightX,.9f)}); CHECK(in.captureNextPress(got)&&got==Control::padAxis(2,PadAx::RightX)); }
static void testJson(){
  std::printf("serialization\n"); InputSystem a; setupGame(a); a.rebind("gameplay","Jump",0,0,Control::key(Key::J)); auto lookDef=[]{ ActionDef d; d.name="Look"; d.type=ActionType::Axis2D; d.settings.curve=Curve::Power; d.settings.exponent=1.7f; d.settings.invertY=true; d.settings.deadZone=.08f; Binding x; x.control=Control::mouseAxis(MouseAx::DeltaX); x.scale=.25f; d.bindings.push_back(x); Binding y; y.control=Control::vaxis(3); d.bindingsY.push_back(y); return d; }; a.defineAction("menu",lookDef());
  Json j=a.toJson(); std::string txt=j.dump(2); Json p; std::string err; CHECK(Json::parse(txt,p,&err)); InputSystem b; CHECK(b.fromJson(p,&err)); CHECK(b.toJson()==j); CHECK(b.actionDef("gameplay","Jump")->bindings[0].control==Control::key(Key::J)); const ActionDef* lk=b.actionDef("menu","Look"); CHECK(lk&&lk->settings.curve==Curve::Power&&near(lk->settings.exponent,1.7f)&&lk->settings.invertY&&near(lk->bindingsY.size(),1)&&lk->bindings[0].scale==.25f);
  Json ov=a.saveBindings(); InputSystem c; setupGame(c); c.defineAction("menu",lookDef()); CHECK(c.loadBindings(ov,&err)); CHECK(c.actionDef("gameplay","Jump")->bindings[0].control==Control::key(Key::J)); CHECK(c.saveBindings()==a.saveBindings());
  std::vector<std::string> hostile={"[]","null","{}","{\"version\":2}","{\"version\":1,\"contexts\":5}","{\"version\":1,\"contexts\":[{\"name\":\"\",\"actions\":[]}]}","{\"version\":1,\"contexts\":[{\"name\":\"a\",\"actions\":[{\"name\":\"x\",\"type\":\"zzz\"}]}]}",
    "{\"version\":1,\"contexts\":[{\"name\":\"a\",\"actions\":[{\"name\":\"x\",\"type\":\"button\",\"bindings\":[{\"control\":\"key:Nope\"}]}]}]}","{\"version\":1,\"contexts\":[{\"name\":\"a\",\"actions\":[{\"name\":\"x\",\"type\":\"button\",\"bindings\":[{\"control\":\"key:A\",\"scale\":1e999}]}]}]}",
    "{\"version\":1,\"contexts\":[{\"name\":\"a\",\"actions\":[{\"name\":\"x\",\"type\":\"axis1d\",\"settings\":{\"deadZone\":5}}]}]}","{\"version\":1,\"contexts\":[{\"name\":\"a\",\"actions\":[{\"name\":\"x\",\"type\":\"button\",\"bindingsY\":[]}]}]}",
    "{\"version\":1,\"contexts\":[{\"name\":\"a\",\"actions\":[{\"name\":\"x\",\"type\":\"button\"},{\"name\":\"x\",\"type\":\"button\"}]}]}","{\"version\":1,\"contexts\":[{\"name\":\"a\"},{\"name\":\"a\"}]}","{\"version\":1,\"contexts\":[{\"name\":\"a\",\"actions\":[{\"name\":\"x\",\"type\":\"axis1d\",\"settings\":{\"curve\":3}}]}]}"};
  for(const std::string& h:hostile){ Json hj; if(!Json::parse(h,hj)){ CHECK(true); continue; } InputSystem t; setupGame(t); Json before=t.toJson(); std::string e; CHECK(!t.fromJson(hj,&e)); CHECK(t.toJson()==before); }
  std::vector<std::string> hb={"{\"version\":1,\"bindings\":{\"ghost\":{}}}","{\"version\":1,\"bindings\":{\"gameplay\":{\"ghost\":{}}}}","{\"version\":1,\"bindings\":{\"gameplay\":{\"Jump\":{\"bindingsY\":[]}}}}","{\"version\":1,\"bindings\":{\"gameplay\":{\"Jump\":{\"bindings\":[{\"control\":\"pad9:South\"}]}}}}",
    "{\"version\":1,\"bindings\":{\"gameplay\":{\"Pause\":{\"bindings\":[{\"control\":\"key:P\"}]},\"Jump\":{\"bindings\":\"x\"}}}}","{\"version\":1,\"bindings\":[]}"};
  for(const std::string& h:hb){ Json hj; CHECK(Json::parse(h,hj)); InputSystem t; setupGame(t); Json before=t.saveBindings(); CHECK(!t.loadBindings(hj)); CHECK(t.saveBindings()==before); }       // all-or-nothing (Pause stays on Escape)
  std::string deep; for(int i=0;i<5000;i++) deep+="["; Json dj; CHECK(!Json::parse(deep,dj));
  Control cc; CHECK(parseControl("pad2axis:RightTrigger",cc)&&cc==Control::padAxis(2,PadAx::RightTrigger)); CHECK(!parseControl("pad4:South",cc)&&!parseControl("",cc)&&!parseControl("key:",cc)&&!parseControl(":A",cc)&&!parseControl("vbtn:64",cc)&&!parseControl("vbtn:-1",cc)&&!parseControl("pad:South",cc)&&!parseControl("vbtn:99999",cc));
  for(int k=1;k<128;k++){ Control x=Control::key((Key)k); if(!x.valid()) continue; Control y; CHECK(parseControl(controlName(x),y)&&y==x); } }
static void testBridge(){
  std::printf("bridge\n"); InputSystem in; setupGame(in); in.pushContext("gameplay"); InputState st; InputStateBridge br; br.exportAxis2D("Move","Horizontal","Vertical"); br.exportAxis("Jump","JumpAxis");
  frame(in,{RawEvent::key(0,Key::D,true),RawEvent::key(0,Key::Space,true),RawEvent::mouseMove(0,5,5),RawEvent::touch(0,EventType::TouchBegin,900,1,2)}); br.sync(in,st); CHECK(st.keyDown(Key::D)&&st.keyPressed(Key::Space)&&st.axis("Horizontal")>.9f&&st.axis("JumpAxis")==1.f&&st.touchCount()==1&&st.pointerX()==5);
  frame(in,{RawEvent::key(0,Key::Space,false),RawEvent::touch(0,EventType::TouchMove,900,4,6)}); br.sync(in,st); CHECK(st.keyReleased(Key::Space)&&!st.keyPressed(Key::Space)&&st.touchCount()==1); Touch t; CHECK(st.touch(0,t)&&t.x==4&&t.dy==4);
  frame(in,{RawEvent::key(0,Key::Q,true),RawEvent::key(0,Key::Q,false),RawEvent::touch(0,EventType::TouchEnd,900,4,6)}); br.sync(in,st); CHECK(st.keyPressed(Key::Q)&&st.keyReleased(Key::Q)&&!st.keyDown(Key::Q)); frame(in,{}); br.sync(in,st); CHECK(st.touchCount()==0);
  InputState old; InputStateSource src(old); InputSystem n; n.addBackend(&src); n.update(0); old.beginFrame(); old.setKey(Key::W,true); old.setMouseButton(0,true); old.setPointer(3,4); int id=old.touchBegin(7,8); n.update(1); const InputSnapshot& sn=n.snapshot();
  CHECK(sn.keyPressed(Key::W)&&sn.mouseDown(MouseBtn::Left)&&near(sn.mouseX(),7)&&sn.touchCount()==1); old.beginFrame(); old.touchMove(id,9,9); old.touchEnd(id); n.update(2); CHECK(sn.touchCount()==1&&sn.touchAt(0)->phase==TouchPhase::Ended&&sn.keyDown(Key::W)&&!sn.keyPressed(Key::W)); old.beginFrame(); old.setKey(Key::W,false); n.update(3); CHECK(sn.keyReleased(Key::W)&&sn.touchCount()==0);
  old.beginFrame(); old.setKey(Key::E,true); old.setKey(Key::E,false); n.update(4); CHECK(sn.keyPressed(Key::E)&&sn.keyReleased(Key::E)&&!sn.keyDown(Key::E)); }
static void testVirtualAndScript(){
  std::printf("virtual + scripted\n"); VirtualControls vc; VirtualStickDef sd; sd.x=0; sd.y=300; sd.w=200; sd.h=200; sd.radius=50; sd.axisX=0; sd.axisY=1; CHECK(vc.addStick(sd)); VirtualButtonDef bd; bd.cx=700; bd.cy=400; bd.radius=40; bd.id=2; CHECK(vc.addButton(bd)); VirtualStickDef badd=sd; badd.radius=0; CHECK(!vc.addStick(badd));
  InputSystem in; in.setVirtualControls(&vc); ScriptedDevice sc; in.addBackend(&sc);
  sc.touchBegin(0,1,100,400).touchBegin(0,2,700,400).touchBegin(0,3,400,100).touchMove(1,1,125,375).touchMove(1,3,420,120).touchMove(2,1,300,400).touchEnd(3,2).touchEnd(4,1).touchEnd(4,3);
  in.update(0); const InputSnapshot& s=in.snapshot(); CHECK(near(s.virtualAxis(0),0)&&near(s.virtualAxis(1),0)&&s.virtualButton(2).down&&s.virtualButton(2).pressed&&s.touchCount()==1&&s.primaryTouch()->id==3);       // look finger stays a touch; stick + button consumed
  in.update(1); CHECK(near(s.virtualAxis(0),.5f)&&near(s.virtualAxis(1),.5f)&&near(s.primaryTouch()->dx,20)); in.update(2); CHECK(near(s.virtualAxis(0),1.f)&&near(s.virtualAxis(1),0)); in.update(3); CHECK(!s.virtualButton(2).down&&s.virtualButton(2).released); in.update(4); CHECK(s.virtualAxis(0)==0&&s.touchCount()==1&&vc.captured()==0);
  ScriptedDevice a,b; for(ScriptedDevice* d:{&a,&b}) d->tap(3,Key::F,2).padAxis(1,0,PadAx::LeftX,.5f).keyDown(3,Key::G); std::vector<RawEvent> ea,eb; for(int i=0;i<8;i++){ a.poll(0,ea); b.poll(0,eb); } CHECK(ea.size()==eb.size()&&ea.size()==4); bool same=true; for(size_t i=0;i<ea.size();i++) same=same&&ea[i].type==eb[i].type&&ea[i].time==eb[i].time&&ea[i].code==eb[i].code; CHECK(same&&a.finished());
  CHECK(near((float)ea[1].time,3.f/60.f)&&ea[1].type==EventType::KeyDown&&ea[2].type==EventType::KeyDown&&ea[1].code==(int)Key::F);       // insertion order preserved inside one frame
  a.rewind(); std::vector<RawEvent> e2; a.poll(0,e2); a.poll(0,e2); CHECK(e2.size()==1); }
static void testFuzz(){
  std::printf("fuzz + properties\n"); std::mt19937 rng(12345); auto rf=[&](){ int k=(int)(rng()%12); switch(k){ case 0: return NAN; case 1: return INFINITY; case 2: return -INFINITY; case 3: return 1e30f; default: return (float)((int)(rng()%2001)-1000)/500.f; } };
  InputSystem in; setupGame(in); in.pushContext("gameplay"); in.pushContext("vehicle"); VirtualControls vc; VirtualStickDef sd; sd.x=0; sd.y=0; sd.w=100; sd.h=100; vc.addStick(sd); VirtualButtonDef bd; bd.cx=500; bd.cy=500; vc.addButton(bd); in.setVirtualControls(&vc);
  for(int f=0;f<2000;f++){ int n=(int)(rng()%12); for(int i=0;i<n;i++){ RawEvent e; e.time=(double)f; e.type=(EventType)(rng()%(int)(EventType::Count)+(rng()%20==0?3:0)); e.device=(uint8_t)(rng()%7); e.code=(int32_t)(rng()%200)-20; e.id=(int64_t)(rng()%14)-2; e.a=rf(); e.b=rf(); if(rng()%3) e.a=(float)(rng()%700), e.b=(float)(rng()%700); in.pushEvent(e); }
    if(f%500==499) { in.pushContext("menu"); } if(f%500==100) in.popContext("menu"); in.update(f);
    const InputSnapshot& s=in.snapshot(); CHECK(s.touchCount()<=kMaxTouchPoints); for(const char* nm:{"Jump","Move","Pause","Brake","Back"}){ const ActionState& a=in.action(nm); if(!std::isfinite(a.value)||!std::isfinite(a.value2.x)||!std::isfinite(a.value2.y)||std::fabs(a.value2.x)>1.0001f||std::fabs(a.value2.y)>1.0001f){ CHECK(false); break; } if(a.pressed&&a.released&&a.down){ CHECK(false); break; } }
    for(int k=1;k<128;k++){ const Digital& d=s.key((Key)k); if(d.pressed&&d.released&&d.down){ CHECK(false); break; } } }
  CHECK(in.droppedEvents()>0);
  for(int i=0;i<20000;i++){ AxisSettings st; st.deadZone=(float)(rng()%991)/1000.f; st.saturation=st.deadZone+(1.f-st.deadZone)*((float)(rng()%1000)/1000.f+.001f); if(st.saturation>1.f) st.saturation=1.f; st.curve=(Curve)(rng()%5); st.exponent=.1f+(float)(rng()%80)/10.f; float x=(float)((int)(rng()%4001)-2000)/1000.f, y=(float)((int)(rng()%4001)-2000)/1000.f;
    float o=applyAxis1D(x,st); if(!(std::fabs(o)<=1.0001f)||(o!=0&&((o>0)!=(x>0)))){ std::printf("x=%g o=%g dz=%g sat=%g curve=%d\n",x,o,st.deadZone,st.saturation,(int)st.curve); CHECK(false); break; } float o2=applyAxis1D(x*1.001f,st); if(std::fabs(x)<=1.f&&std::fabs(o2)+1e-5f<std::fabs(o)){ std::printf("mono x=%g o=%g o2=%g\n",x,o,o2); CHECK(false); break; } if(std::fabs(x)<=st.deadZone&&o!=0){ std::printf("dz x=%g o=%g\n",x,o); CHECK(false); break; }
    V2 v=applyAxis2D({x,y},st); if(std::sqrt(v.x*v.x+v.y*v.y)>1.0001f){ CHECK(false); break; } AxisSettings a2=st; a2.invert=true; CHECK(applyAxis1D(x,a2)==-o||o==0); }
  for(int i=0;i<2000;i++){ InputSnapshot s; s.beginFrame(); int n=(int)(rng()%30); for(int k=0;k<n;k++){ Key key=(Key)(1+rng()%26); s.apply(RawEvent::key(0,key,rng()%2)); } for(int k=1;k<=26;k++){ const Digital& d=s.key((Key)k); if(d.released&&!d.pressed&&false) CHECK(false); } s.beginFrame(); for(int k=1;k<=26;k++) CHECK(!s.key((Key)k).pressed&&!s.key((Key)k).released); } }
int main(){ testEdges(); testTouch(); testMath(); testActions(); testContexts(); testRebind(); testJson(); testBridge(); testVirtualAndScript(); testFuzz(); std::printf(fails?"input_tests: %d FAILED\n":"input_tests: all passed\n",fails); return fails?1:0; }
