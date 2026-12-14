#include "InputTypes.h"
#include <cmath>
#include <vector>
namespace nx::input {
static const char* kPadBtn[]={"South","East","West","North","LeftShoulder","RightShoulder","Back","Start","Guide","LeftStick","RightStick","DpadUp","DpadDown","DpadLeft","DpadRight"};
static const char* kPadAx[]={"LeftX","LeftY","RightX","RightY","LeftTrigger","RightTrigger"};
static const char* kMouseBtn[]={"Left","Right","Middle","X1","X2"};
static const char* kMouseAx[]={"DeltaX","DeltaY","Scroll","X","Y"};
static const char* kTouch[]={"Any","DeltaX","DeltaY","X","Y"};
static const std::vector<std::string>& keyNames(){
  static const std::vector<std::string> t=[]{ std::vector<std::string> v(128); for(int i=0;i<26;i++) v[(size_t)(1+i)]=std::string(1,(char)('A'+i)); for(int i=0;i<10;i++) v[(size_t)(27+i)]="Num"+std::to_string(i);
    v[40]="Left"; v[41]="Right"; v[42]="Up"; v[43]="Down"; v[50]="Space"; v[51]="Enter"; v[52]="Escape"; v[53]="Tab"; v[54]="Backspace"; v[55]="LeftShift"; v[56]="RightShift"; v[57]="LeftCtrl"; v[58]="RightCtrl"; v[59]="LeftAlt"; v[60]="RightAlt";
    for(int i=0;i<12;i++) v[(size_t)(70+i)]="F"+std::to_string(i+1); return v; }();
  return t; }
const char* keyName(nx::Key k){ size_t i=(size_t)k; if(i==0||i>=128) return nullptr; const std::string& s=keyNames()[i]; return s.empty()?nullptr:s.c_str(); }
bool Control::digital()const{ return kind==ControlKind::Key||kind==ControlKind::MouseButton||kind==ControlKind::PadButton||kind==ControlKind::VirtualButton||(kind==ControlKind::Touch&&code==(uint16_t)TouchCtl::Any); }
bool Control::valid()const{
  switch(kind){ case ControlKind::Key: return device==0&&keyName((nx::Key)code)!=nullptr; case ControlKind::MouseButton: return device==0&&code<kMouseButtons; case ControlKind::MouseAxis: return device==0&&code<(uint16_t)MouseAx::Count;
    case ControlKind::PadButton: return device<kMaxPads&&code<(uint16_t)PadBtn::Count; case ControlKind::PadAxis: return device<kMaxPads&&code<(uint16_t)PadAx::Count; case ControlKind::Touch: return device==0&&code<(uint16_t)TouchCtl::Count;
    case ControlKind::VirtualButton: return device==0&&code<kMaxVirtualButtons; case ControlKind::VirtualAxis: return device==0&&code<kMaxVirtualAxes; default: return false; } }
static bool parseUInt(const std::string& s,size_t from,size_t to,int& out){ if(from>=to||to-from>4) return false; int v=0; for(size_t i=from;i<to;i++){ if(s[i]<'0'||s[i]>'9') return false; v=v*10+(s[i]-'0'); } out=v; return true; }
static int indexOf(const char* const* tbl,int n,const std::string& s){ for(int i=0;i<n;i++) if(s==tbl[i]) return i; return -1; }
std::string controlName(const Control& c){
  switch(c.kind){ case ControlKind::Key: { const char* n=keyName((nx::Key)c.code); return n?std::string("key:")+n:"key:#"+std::to_string(c.code); }
    case ControlKind::MouseButton: return c.code<5?std::string("mouse:")+kMouseBtn[c.code]:"mouse:#"+std::to_string(c.code); case ControlKind::MouseAxis: return c.code<5?std::string("mouseaxis:")+kMouseAx[c.code]:"mouseaxis:#"+std::to_string(c.code);
    case ControlKind::PadButton: return "pad"+std::to_string(c.device)+":"+(c.code<15?kPadBtn[c.code]:("#"+std::to_string(c.code))); case ControlKind::PadAxis: return "pad"+std::to_string(c.device)+"axis:"+(c.code<6?kPadAx[c.code]:("#"+std::to_string(c.code)));
    case ControlKind::Touch: return c.code<5?std::string("touch:")+kTouch[c.code]:"touch:#"+std::to_string(c.code); case ControlKind::VirtualButton: return "vbtn:"+std::to_string(c.code); case ControlKind::VirtualAxis: return "vaxis:"+std::to_string(c.code); default: return "none"; } }
bool parseControl(const std::string& s,Control& out){
  if(s.size()>40) return false; size_t colon=s.find(':'); if(colon==std::string::npos||colon==0) return false; std::string head=s.substr(0,colon), tail=s.substr(colon+1); if(tail.empty()) return false; Control c;
  if(head=="key"){ c.kind=ControlKind::Key; bool f=false; for(int i=1;i<128;i++){ const char* n=keyName((nx::Key)i); if(n&&tail==n){ c.code=(uint16_t)i; f=true; break; } } if(!f) return false; }
  else if(head=="mouse"){ int i=indexOf(kMouseBtn,5,tail); if(i<0) return false; c.kind=ControlKind::MouseButton; c.code=(uint16_t)i; }
  else if(head=="mouseaxis"){ int i=indexOf(kMouseAx,5,tail); if(i<0) return false; c.kind=ControlKind::MouseAxis; c.code=(uint16_t)i; }
  else if(head=="touch"){ int i=indexOf(kTouch,5,tail); if(i<0) return false; c.kind=ControlKind::Touch; c.code=(uint16_t)i; }
  else if(head=="vbtn"||head=="vaxis"){ int v; if(!parseUInt(tail,0,tail.size(),v)) return false; c.kind=head=="vbtn"?ControlKind::VirtualButton:ControlKind::VirtualAxis; c.code=(uint16_t)v; }
  else if(head.size()>=4&&head.compare(0,3,"pad")==0){ bool axis=head.size()>=8&&head.compare(head.size()-4,4,"axis")==0; int dev; if(!parseUInt(head,3,axis?head.size()-4:head.size(),dev)) return false;
    int i=axis?indexOf(kPadAx,6,tail):indexOf(kPadBtn,15,tail); if(i<0) return false; c.kind=axis?ControlKind::PadAxis:ControlKind::PadButton; c.device=(uint8_t)dev; c.code=(uint16_t)i; if(dev>=kMaxPads) return false; }
  else return false;
  if(!c.valid()) return false; out=c; return true; }
bool isTouchEvent(EventType t){ return t==EventType::TouchBegin||t==EventType::TouchMove||t==EventType::TouchEnd||t==EventType::TouchCancel; }
bool eventSane(const RawEvent& e){
  if(!std::isfinite(e.time)||!std::isfinite(e.a)||!std::isfinite(e.b)||(uint8_t)e.type>=(uint8_t)EventType::Count) return false;
  switch(e.type){ case EventType::KeyDown: case EventType::KeyUp: return e.code>0&&e.code<128; case EventType::MouseButtonDown: case EventType::MouseButtonUp: return e.code>=0&&e.code<kMouseButtons;
    case EventType::PadButtonDown: case EventType::PadButtonUp: return e.device<kMaxPads&&e.code>=0&&e.code<(int)PadBtn::Count; case EventType::PadAxis: return e.device<kMaxPads&&e.code>=0&&e.code<(int)PadAx::Count;
    case EventType::PadConnected: case EventType::PadDisconnected: return e.device<kMaxPads; case EventType::VirtualButtonDown: case EventType::VirtualButtonUp: return e.code>=0&&e.code<kMaxVirtualButtons;
    case EventType::VirtualAxis: return e.code>=0&&e.code<kMaxVirtualAxes; default: return true; } }
int standardPadButton(int r){ static const int m[17]={(int)PadBtn::South,(int)PadBtn::East,(int)PadBtn::West,(int)PadBtn::North,(int)PadBtn::LeftShoulder,(int)PadBtn::RightShoulder,-1,-1,(int)PadBtn::Back,(int)PadBtn::Start,(int)PadBtn::LeftStick,(int)PadBtn::RightStick,(int)PadBtn::DpadUp,(int)PadBtn::DpadDown,(int)PadBtn::DpadLeft,(int)PadBtn::DpadRight,(int)PadBtn::Guide}; return r>=0&&r<17?m[r]:-1; }
bool standardPadAxis(int r,float v,PadAx& a,float& out){ if(!std::isfinite(v)) return false; switch(r){ case 0: a=PadAx::LeftX; out=v; return true; case 1: a=PadAx::LeftY; out=-v; return true; case 2: a=PadAx::RightX; out=v; return true; case 3: a=PadAx::RightY; out=-v; return true; default: return false; } }
}
