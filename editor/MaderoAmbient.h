#pragma once
// Madero Express ambient life (docs/MADERO_AMBIENT.md): time of day, weather, swing bridge, seagulls (+ theft), pedestrians, traffic, boats and audio.
// Self-contained: Editor only owns a pointer (Editor::ambient()). Everything is seeded + deterministic and runs from Editor::frame while playing
// (or by calling tick(dt) directly, which is what the tests do). Scene conventions (object names) are listed in the docs; nothing here needs Metal.
#include "Editor.h"
namespace nx::editor {
enum class BridgePhase:uint8_t { Closed, Warning, Opening, Open, Closing };
enum class AmbWeather:uint8_t { Clear, Overcast, Rain };
const char* toString(BridgePhase p); const char* toString(AmbWeather w);
struct WeatherSeg { float start=0, end=0; AmbWeather kind=AmbWeather::Clear; bool storm=false; };
std::vector<WeatherSeg> makeWeatherSchedule(uint32_t seed,float horizonSeconds);   // pure function of the seed: clear -> overcast -> (rain -> overcast ->) clear ...
struct GullEvent { enum Kind:uint8_t { Swoop, Theft, Recovered, Lost } kind=Swoop; int gull=-1; Vec3 at{}; };

struct MaderoAmbient {
  explicit MaderoAmbient(Editor& e,uint32_t seed=20240607u);
  // ---------------------------------------------------------------- configuration (set before the first tick / Play)
  uint32_t seed; bool useModels=true;                          // useModels=false: box proxies only (fast tests)
  int maxPeds=30, gullsPerNest=2, maxLampLights=10;           // maxPeds <= 40 (budget); lamp lights are a pool, never one light per lamp
  float clockHoursPerSec=1.f/150.f; bool autoClock=true;       // internal clock (14 h shift in ~35 min); setTimeOfDay() from the shift clock switches it off
  float bridgePeriodHours=2.f, bridgeOpenSeconds=90.f, bridgeWarnSeconds=30.f, bridgeSwingSeconds=8.f, bridgeMaxAngleDeg=85.f;
  float gullStandStillSeconds=6.f, gullRecoverRadius=2.2f, gullChaseSeconds=12.f; bool audioEnabled=true, musicEnabled=true; float musicVolume=.3f;
  // ---------------------------------------------------------------- callbacks (gameplay / HUD)
  std::function<void()> onGullTheft;                           // a gull took the carried order
  std::function<void(bool recovered)> onGullResolved;          // chase ended: true = the player got the item back, false = lost
  std::function<void(const GullEvent&)> onGull;                // every gull event (swoop, theft, recovered, lost)
  std::function<void()> onBridgeWarning;                       // 30 s before opening
  std::function<void(bool open)> onBridgeChange;               // opening started / bridge closed again
  // ---------------------------------------------------------------- time of day (the shift clock calls setTimeOfDay every frame or when it changes)
  void setTimeOfDay(float hours); float timeOfDay()const{ return hours_; } double absoluteHours()const{ return absH_; }
  void setClockRate(float hoursPerRealSecond){ clockRate_=std::max(0.f,hoursPerRealSecond); rateKnown_=true; }   // optional: lets the bridge predict exactly
  float nightFactor()const{ return night_; } int lampsLit()const{ return lampsLit_; }
  // ---------------------------------------------------------------- weather
  bool setWeather(AmbWeather w); void setWeatherAuto(bool on){ weatherAuto_=on; }
  bool isRaining()const{ return rain_>.25f; } float rainIntensity()const{ return rain_; } float wetness()const{ return wet_; } AmbWeather weather()const{ return weather_; }
  const std::vector<WeatherSeg>& weatherSchedule()const{ return sched_; }
  // ---------------------------------------------------------------- bridge
  bool bridgeOpen()const{ return bphase_==BridgePhase::Opening||bphase_==BridgePhase::Open||bphase_==BridgePhase::Closing; }
  BridgePhase bridgePhase()const{ return bphase_; } float bridgeAngleDeg()const{ return bangle_; } bool bridgeBlocked()const{ return blockOn_; }
  float secondsToNextChange()const;                            // closed: seconds until it starts opening (-1 unknown: the clock is paused); open: seconds until closed
  void bridgeForce(bool open);                                 // debug / scripted: start opening now or start closing now
  // ---------------------------------------------------------------- seagulls
  void setCarrying(bool b){ carrying_=b; } void setIndoors(bool b){ indoors_=b; }     // gameplay: carrying an order / inside a building
  void setPlayerPosition(const Vec3* p){ if(p){ pOver_=*p; havePOver_=true; } else havePOver_=false; }   // tests / cutscenes; default: Editor player feet (or the editor camera)
  bool gullHasItem()const; int gullCount()const{ return (int)gulls_.size(); } int theftCount()const{ return thefts_; } float standStillSeconds()const{ return still_; }
  bool forceGullTheft();                                       // debug: the nearest gull swoops now
  // ---------------------------------------------------------------- audio
  bool playSound(const std::string& name,const Vec3* at=nullptr,float volume=1.f);   // names: see soundNames(); false when unknown / file missing
  static const std::vector<std::string>& soundNames();
  // ---------------------------------------------------------------- queries / actions
  int pedestrianCount()const; int pedestrianPoolSize()const{ return (int)peds_.size(); } int vehicleCount()const{ return (int)veh_.size(); } int boatCount()const{ return (int)boats_.size(); }
  Vec3 pedestrianPosition(int i)const; Vec3 vehiclePosition(int i)const;
  Json status();
  bool active()const{ return active_; }
  // ---------------------------------------------------------------- frame
  void tick(float dt); void shutdown();                        // shutdown: Play stopped (objects created here are gone with the play snapshot); config + callbacks stay

  // ================================================================ internals (public so tests can look, not API)
  struct Chain { std::string key; std::vector<Vec3> pts; std::vector<float> cum; float len=0; bool closed=false; };
  struct Walker { ObjectId id=0; int chain=-1; float s=0, speed=1.3f, lat=0, idle=0, nextIdle=0; int dir=1; bool active=false, walking=true; Vec3 pos{}; };
  struct Vehicle { ObjectId id=0; int route=0; float s=0, v=0, vmax=8, stopT=0, nextStop=0, length=4.5f; bool bus=false; Vec3 pos{}; };
  struct Boat { ObjectId id=0; int chain=-1; float s=0, speed=1.2f, phase=0; int dir=1; };
  enum class GS:uint8_t { Circle, Landing, Landed, Takeoff, Swoop, Flee };
  struct Gull { ObjectId id=0; Vec3 nest{}, pos{}, vel{}, perch{}; GS st=GS::Circle; float ang=0, radius=10, alt=12, omega=.5f, timer=0, chase=0; bool hasItem=false; };
  const std::vector<Gull>& gulls()const{ return gulls_; } const std::vector<Walker>& walkers()const{ return peds_; } const std::vector<Vehicle>& vehicles()const{ return veh_; }
private:
  Editor& ed; World& w;
  uint32_t rs_[8]; float rnd(int stream); float rndr(int stream,float a,float b){ return a+(b-a)*rnd(stream); }
  bool inited_=false, active_=false; float playT_=0;
  // time
  float hours_=18.5f, night_=0, clockRate_=0, lastEnvSet_=-99; double absH_=18.5; bool rateKnown_=false, externalClock_=false; int dayCount_=0; ObjectId envId_=0;
  // weather
  std::vector<WeatherSeg> sched_; AmbWeather weather_=AmbWeather::Clear; bool weatherAuto_=true; float rain_=0, wet_=0, windNow_=1, lightningT_=0; ObjectId rainFx_=0; bool storm_=false;
  // bridge
  ObjectId deck_=0, pivot_=0, blocker_=0; Transform deck0_; Vec3 pivot0_{}; BridgePhase bphase_=BridgePhase::Closed; float openT_=0, bangle_=0; double nextB_=0; bool blockOn_=false, warned_=false;
  // lamps
  struct Lamp { ObjectId id; Vec3 top; int light=-1; }; std::vector<Lamp> lamps_; std::vector<ObjectId> lampLights_; std::vector<int> lightLamp_; float lampT_=0; int lampsLit_=0;
  std::map<std::string,MaterialAsset> glowOrig_; float glowLast_=-1;
  // gulls
  std::vector<Gull> gulls_; std::vector<Vec3> nests_; bool carrying_=false, indoors_=false; float still_=0, theftCd_=0, theftRoll_=0, gullCry_=0, pSpeed_=0; int thefts_=0, thief_=-1; Vec3 pOver_{}, lastP_{}; bool havePOver_=false, haveLastP_=false;
  // crowd
  std::vector<Chain> pedChains_, vehChains_, boatChains_; std::vector<Walker> peds_; std::vector<Vehicle> veh_; std::vector<Boat> boats_; float stepT_=0;
  // audio
  std::map<std::string,ObjectId> ambSrc_; std::set<std::string> missingAudio_;
  // helpers
  void init(); void clearRuntime(); void scan(); void ensureEnvironment(); void applyEnv(bool force); Vec3 playerPos();
  void tickClock(float dt); void tickWeather(float dt); void tickBridge(float dt); void tickLamps(float dt); void tickGulls(float dt); void tickPeds(float dt); void tickTraffic(float dt); void tickBoats(float dt); void tickAudio(float dt);
  void applyBridge(); void setBlock(bool on); void gullEvent(GullEvent::Kind k,int g); void startSwoop(int g); void resolveTheft(int g,bool recovered);
  ObjectId spawnProxy(const std::string& name,PrimitiveKind k,Vec3 scale,const std::string& mat); ObjectId spawnModel(const std::vector<std::string>& glbs,bool character,const std::string& name);
  std::string ensureMaterial(const std::string& rel,float r,float g,float b); std::string ensureAudioFile(const std::string& name); ObjectId ambientSource(const std::string& name,const std::string& clip,bool loop,float vol);
  void collectChains(const std::string& prefix,std::vector<Chain>& out); static Vec3 chainAt(const Chain& c,float s,Vec3* dirOut=nullptr); float pedDensity()const;
  void setAnimWalk(ObjectId id,bool walking,float speed); void setPose(ObjectId id,Vec3 pos,float yaw,float roll=0.f); void setShown(ObjectId id,bool on); std::vector<std::string> modelFiles(const std::string& prefix);
};
}
