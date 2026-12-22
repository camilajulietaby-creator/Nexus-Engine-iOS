#pragma once
// NEXUS Editor core (Stage 5). C++17, no UI code, no platform dependencies: everything here runs and is tested headless.
// The iOS UI (platform/ios/Editor) is a thin layer that renders the JSON produced by panels()/menus() and sends user intent
// through perform(); the 3D viewport is the real Metal renderer driven through Editor::frame().
//   Editor            facade: selection, commands + undo/redo, scene file operations, project, viewport input, overlay
//   World             (engine/world) the scene data: objects, components, materials, serialisation
//   ActionRegistry    named user actions (menus, toolbar, shortcuts) -> extensible without touching the UI
//   PanelRegistry     named panels (hierarchy, inspector, assets, console, materials, scene settings, toolbar) -> JSON
// The editor depends on the engine; the engine never depends on the editor (docs/EDITOR.md, "Architecture").
#include "EditorCamera.h"
#include "core/Profiler.h"
#include "Gizmo.h"
#include "modeling/EditMesh.h"
#include "PlayerRig.h"
#include "Project.h"
#include "../engine/core/Log.h"
#include "../engine/physics/ScenePhysics.h"
#include "../engine/animation/AnimationSystem.h"
#include "../engine/audio/AudioSystem.h"
#include "../engine/navigation/NavSystem.h"
#include "../engine/particles/ParticleSystem.h"
#include "../engine/terrain/TerrainSystem.h"
#include "../engine/vegetation/VegetationSystem.h"
#include "../engine/vegetation/VegetationPhysics.h"
#include "../engine/water/WaterSystem.h"
#include "../engine/water/BuoyancySystem.h"
#include "../engine/environment/WindSway.h"
#include "../engine/environment/EnvironmentSystem.h"
#include "../engine/environment/QualityBinding.h"
#include "../engine/core/Input.h"
#include "../engine/scripting/ScriptSystem.h"
#include "../engine/scripting/ScriptProject.h"
#include "../engine/world/SceneFile.h"
#include <functional>
#include <map>
#include <memory>
#include <set>
namespace nx::editor {
enum class SelectMode:uint8_t { Replace, Add, Toggle };

struct Action {
  std::string id, label, menu;                                  // menu: "File", "Edit", "Create", ... ("" = not in a menu)
  std::string shortcut;                                         // informational ("cmd+z")
  std::function<Json(const Json&)> run;                         // returns {"ok":bool,...}
  std::function<bool()> enabled;                                // null = always
};
using PanelFn=std::function<Json()>;
struct MaderoAmbient;                                          // editor/MaderoAmbient.h (Madero Express ambient life)

class Editor {
public:
  Editor(World& world);
  ~Editor();
  Editor(const Editor&)=delete; Editor& operator=(const Editor&)=delete;
  World& world(){ return w_; }
  Project& project(){ return project_; }

  // ---------------------------------------------------------------- project / scene
  bool openProject(const std::string& root,std::string* err=nullptr);
  void newScene();
  bool saveScene(const std::string& relPath="",std::string* err=nullptr);        // "" = current path, else Scenes/<name>.nxscene style relative path
  SceneLoadResult loadScene(const std::string& relPath);
  const std::string& scenePath()const{ return scenePath_; }
  bool dirty()const{ return dirty_; }
  const SceneLoadResult& lastLoad()const{ return lastLoad_; }
  std::vector<MissingResource> missingResources(){ return w_.findMissingResources(); }

  // ---------------------------------------------------------------- selection
  void select(ObjectId id,SelectMode m=SelectMode::Replace);
  void selectAll();
  void clearSelection(){ sel_.clear(); w_.touch(); }
  const std::vector<ObjectId>& selection()const{ return sel_; }
  ObjectId primary()const{ return sel_.empty()?0:sel_.back(); }
  bool isSelected(ObjectId id)const;

  // ---------------------------------------------------------------- object commands (all undoable; locked objects are protected)
  ObjectId createEmpty(const std::string& name="Empty",ObjectId parent=0);
  ObjectId createPrimitive(PrimitiveKind k,ObjectId parent=0);
  ObjectId createLight(LightType t,ObjectId parent=0);
  ObjectId createCamera(ObjectId parent=0);
  ObjectId createReflectionProbe(ObjectId parent=0);
  // Physics authoring (Stage 6). A physics object = primitive + Collider (+ Rigidbody when dynamic). All undoable as one step.
  ObjectId createPhysicsPrimitive(PrimitiveKind k,bool dynamic,ObjectId parent=0);   // cube / sphere with Rigidbody + fitted Collider; dynamic=false: static (floor-like)
  ObjectId waterTarget(ObjectId selected);                        // object that receives a Water component: the selection when it is a water object / bare empty, otherwise a NEW object under everything
  void ensureSplashEmitter(); void waterInteract(float dt);                                   // Play: ripples + splashes where the player / dynamic bodies enter or move in water (Water phase 3)
  Vec3 prevPlayerFeet_{}; bool havePrevFeet_=false; ObjectId splashEmitter_=0, bubbleEmitter_=0;
  size_t playPending_=0; float playWait_=0;                        // scenery models still loading at Play start (colliders added when they arrive; the player is held meanwhile)
  size_t addPlayColliders();                                      // Play start: temporary static colliders (Player.autoColliders) on scenery without one; undone by Stop (scene snapshot)
  bool fitCollider(ObjectId id,std::string* err=nullptr);        // refits box / sphere / capsule to the model / mesh bounds (one undo step); mesh and plane follow the geometry on their own
  bool fitColliderImpl(ObjectId id,std::string* err);            // no undo bookkeeping (used by addComponent("Collider") and fitCollider)
  bool addCollider(ObjectId id,const std::string& shape,std::string* err=nullptr);   // "box" | "sphere" | "capsule" | "plane" | "mesh", fitted to the object's bounds
  bool setLayerName(int layer,const std::string& name);                              // scene physics settings (saved with the scene)
  bool setLayerCollision(int a,int b,bool collide);
  ObjectId importModel(const std::string& absSourcePath,std::string* err=nullptr);   // copy into the project, validate, add to the scene
  ObjectId addModel(const std::string& projectRelPath,ObjectId parent=0);            // model already in the project
  bool deleteObject(ObjectId id);
  bool deleteSelected();
  ObjectId duplicateObject(ObjectId id);
  bool rename(ObjectId id,const std::string& name);
  bool setVisible(ObjectId id,bool v);
  bool setLocked(ObjectId id,bool v);                           // allowed on locked objects (that is how they get unlocked)
  bool reparent(ObjectId id,ObjectId parent,int index=-1);      // keeps the world transform
  bool isLocked(ObjectId id)const;                              // the object itself or any ancestor
  // transform: component "position" | "rotation" (Euler degrees, X then Y then Z) | "scale". Scale is always edited in local space.
  bool setTransform(ObjectId id,const std::string& component,Vec3 value,Space space=Space::Local);
  bool setTransformFull(ObjectId id,const Transform& t,Space space);
  bool addComponent(ObjectId id,const std::string& comp,std::string* err=nullptr);
  bool removeComponent(ObjectId id,const std::string& comp);
  bool setProperty(ObjectId id,const std::string& comp,const std::string& key,const Json& v,std::string* err=nullptr);
  bool setActiveCamera(ObjectId id);                            // 0 = editor camera; must be a Camera object
  // grouping: continuous edits (slider drag, gizmo drag) become ONE undo step
  void beginGroup(const std::string& label);
  void endGroup();

  // ---------------------------------------------------------------- materials (.nxmat)
  std::string createMaterial(const std::string& name="Material");                    // new asset in Assets/Materials, returns relative path ("" on failure)
  std::string makeGlass(ObjectId id,int modelMaterialIndex,float opacity,std::string* err);   // new Glass material (translucent) assigned to the object / model material slot; returns its path
  bool assignMaterial(ObjectId id,const std::string& matPath,int modelMaterialIndex=-1);   // MeshRenderer slot, or Model override
  bool setMaterialAsset(const std::string& matPath,const MaterialAsset& a);          // live + undoable
  bool setMaterialParam(const std::string& matPath,const std::string& key,const Json& v,std::string* err=nullptr);
  bool saveMaterial(const std::string& matPath,std::string* err=nullptr){ bool ok=w_.saveMaterialAsset(matPath,err); return ok; }
  std::string materialFromImported(ObjectId id,int materialIndex);                   // new .nxmat seeded from an imported material, assigned as override

  // ---------------------------------------------------------------- undo / redo
  bool undo(); bool redo();
  bool canUndo()const{ return !undo_.empty(); } bool canRedo()const{ return !redo_.empty(); }
  std::string undoLabel()const{ return undo_.empty()?"":undo_.back().label; } std::string redoLabel()const{ return redo_.empty()?"":redo_.back().label; }
  size_t undoDepth()const{ return undo_.size(); }

  // ---------------------------------------------------------------- viewport
  Tool tool=Tool::Move; Space space=Space::Global; SnapSettings snap;
  bool showSkeletons=true, showAllSkeletons=false, animPreview=false, logAnimationEvents=false;   // Stage 7: bone overlay (selected / all animated objects), preview playback outside play mode
  bool showColliders=false, logPhysicsEvents=false;              // collider gizmos (View menu), print physics events to the console
  bool showGrid=true, showAxes=true, showIcons=true, showSelectionBounds=true, viewThroughActiveCamera=false;
  EditorCamera camera;
  void setGpuMs(float ms){ gpuMs_=ms; }   // GPU time of the last completed frame (from the render device); feeds the governor, the HUD and the Performance graph
  void resizeViewport(uint32_t w,uint32_t h);
  // ---- Stage 11: play-mode player (joystick, jump, look, camera modes). All no-ops unless playerActive(). ----
  bool playerActive()const{ return rig_&&rig_->active(); }
  void playerMove(float x,float y){ if(rig_) rig_->setMove(x,y); }
  void playerJump(){ if(rig_) rig_->jump(); }
  void playerLook(float dxPoints,float dyPoints){ if(rig_) rig_->look(dxPoints,dyPoints); }
  void playerZoom(float factor){ if(rig_) rig_->zoom(factor); }
  bool playerSetCamera(const std::string& mode);                // "first" | "second" | "third" | "next"
  Json playerJson()const; Vec3 playerFeet()const{ return rig_?rig_->feet():Vec3{}; } float playerHeading()const{ return rig_?rig_->heading():0.f; }
  // ---- Game HUD + character stats (Ghoul Ward): rules live in EditorHud.cpp; layouts (screens of widgets) are saved in <project>/Hud/hud.json
  struct HudStats { int level=1; double exp=0; int points=0; int focus[4]={0,0,0,0};          // focus: 0 vida, 1 velocidad, 2 dano, 3 resistencia
    float hp=100, hpMax=100, stamina=100, staminaMax=100, hunger=100, essence=0; double yen=0; int rep=0; std::string faction="ghoul"; bool safe=false, sprint=false, dead=false; float combatT=999.f; int deaths=0; std::string weapon; int ammo=-1; float furyT=0.f;
    bool drawn=false; int rc=0, kills=0, form=1; std::map<std::string,int> unlocked; std::map<std::string,int> owned; };   // owned: bought weapons (price > 0); the starter / free ones are always owned   // rc = currency from kills (500/800/1400); form 1 = Ken1 (base kagune, 3 tentacles, free) or 2 = Ken2 (4 tentacles, 30000 RC); unlocked[weapon] = bitmask (bit1 Ken1, bit2 Ken2)
  const HudStats& hudStats()const{ return hud_; }
  void hudTick(float dt);                                       // hunger / stamina / health / essence rules (called every Play frame)
  float hudDamageMult()const; float hudSpeedMult()const; float hudDefense()const; int hudExpNext()const; const char* hudHungerState()const;
  Json hudJson(); Json hudLayoutJson();                         // panel "hud" (stats + screens) and panel "hudLayout" (what the play overlay draws)
  // ---- combat (Ghoul Ward): melee attack, foes (objects named "Enemigo ..."), civilians ("Civil ..."), corpses to eat. Rules in EditorCombat.cpp.
  struct Foe { ObjectId id=0; float hp=40.f, hpMax=40.f, atkCd=0.f; bool dead=false, civilian=false, eaten=false; };
  ObjectId spawnFoe(bool civilian,const Vec3& pos,std::string* err=nullptr);
  Json combatAbility(int slot); float abilityCd(int i)const{ return i>=0&&i<5?abCd_[i]:0.f; }   // slots 1..5: fuerte, barrida, furia, esquiva, bloqueo
  Vec3 strikeOrigin(const std::string& fx,const Vec3& feet,float heading);   // where the weapon effect starts: ghoul effects leave the kagune on the back (feet position otherwise)
  void kagFlare();                                                       // the drawn kagune plays its Flare clip while attacking
  bool lineOfSight(const Vec3& from,const Vec3& to,ObjectId ignoreA=0,ObjectId ignoreB=0);   // false when solid geometry lies between the two points (chest height)
  Json combatGuard(bool down);                                            // hold-to-guard (the touch button sends down=true on press, false on release)
  Json combatAttack(); Json combatEat(); void combatTick(float dt); void combatStart(); Json combatJson();
  // weapons: ghoul kagune (latigo, garras, escudo, puas) / investigator gear (hoja, lanza, pistola, martillo). Stage 1/2 = Ken1 (base, free) / Ken2 (30000 RC). Gauge 100 = special burst.
  std::string weaponsLabel()const; int weaponStage()const;
  Json weaponEquip(); Json kenSet(int stage); Json shopBuy(const std::string& id); bool weaponOwned(const std::string& id)const; static int kenCost(int stage){ return stage==2?30000:0; }
  Json weaponSet(const std::string& id); Json weaponNext(); Json weaponsJson(); Json combatSpecial(); bool addFxModels(std::string* err=nullptr);
  void hudDamage(float raw); void hudAddExp(float amount);
  const std::vector<Foe>& foes()const{ return foes_; }
  bool hudLoadLayout(std::string* err=nullptr); bool hudSaveLayout(std::string* err=nullptr); void hudDefaultLayout();
  Camera viewCamera()const;                                     // the camera used for the next frame (editor or the scene's active camera)
  Ray pickRay(float px,float py)const;                          // screen pixel -> world ray
  ObjectId pick(float px,float py);                             // nearest visible, unlocked object under the pixel (oriented bounding boxes)
  // Gesture API (iPhone: one finger = orbit / gizmo drag, two fingers = pan, pinch = zoom, tap = select).
  void onTap(float px,float py,bool additive=false);
  bool onDragBegin(float px,float py);                          // true when the drag grabbed a gizmo handle
  void onDragMove(float px,float py,float dx,float dy);
  void onDragEnd();
  void onPan(float dx,float dy);
  void onPinch(float scale);                                    // >1 = zoom in
  void onScroll(float dy);
  void focusSelection();
  Handle hoveredHandle()const{ return hover_; }
  bool gizmoDragging()const{ return dragging_!=Handle::None; }
  RenderStats frame(float dt=1.f/60.f);                         // (advance the simulation when playing) + update + build overlay + render one frame
  void update();                                                // world.sync(), asset finalisation, overlay rebuild (no rendering)
  const DebugDraw& overlay()const{ return dd_; }
  // ---- Madero Express gameplay (editor/EditorMaderoMissions.cpp, docs/MADERO_GAMEPLAY.md): inputs the ambient agent feeds + read-outs. Everything else goes through the "madero.*" actions.
  void maderoGullTheft(); void maderoGullReturned(); void maderoBridgeWarning(float seconds); void maderoSetBridgeOpen(bool open); void maderoSetRain(bool on); void maderoBump();
  bool maderoBridgeOpen()const; float maderoClockHours()const; bool maderoShiftActive()const;

  // ---------------------------------------------------------------- play mode (physics simulation, Stage 6)
  // play(): snapshots every object (+ scene settings, active camera and the undo history) and starts the ScenePhysics simulation on the REAL scene.
  // stop(): destroys the simulation and restores the snapshot exactly (ids, hierarchy, transforms, components); everything done while playing is discarded.
  // While playing the scene cannot be saved / replaced. frame(dt) / simulate(dt) advance the simulation unless paused; step() advances one fixed step while paused.
  bool play(std::string* err=nullptr);
  void stop();
  void setPaused(bool p){ if(playing_){ paused_=p; w_.touch(); } }
  bool step();                                                  // one fixed step; only while playing and paused
  bool isPlaying()const{ return playing_; } bool isPaused()const{ return playing_&&paused_; }
  phys::ScenePhysics* simulation(){ return sim_.get(); }
  PlayerRig* playerRig(){ return rig_.get(); }                  // Royale modules read the camera / aim through it
  void setJobSystem(JobSystem* j){ jobs_=j; }                   // optional: parallel narrow phase for the simulation
  // ---------------------------------------------------------------- navigation + audio (Stage 9.1)
  // Play mode frame order: scripts.update -> nav.update -> animation -> physics -> audio.update -> scripts.endFrame. Both systems are created lazily.
  nav::NavSystem& navigationSystem(); audio::AudioSystem& audioSystem();
  size_t bakeNavigation(const AABB& area,std::string* err=nullptr);    // offline bake into the NavMesh using a temporary simulation (stats / validation); play mode re-bakes lazily
  bool attachAudioBackend(std::unique_ptr<audio::IAudioBackend> b,std::string* err=nullptr);   // platform output (iOS: AppleAudioBackend); none = silent mixer
  MaderoAmbient& ambient(); void ambientTick(float dt,bool run);   // Madero ambient life: lazily created, Play-only, inert when the scene has no Madero markers (EditorMaderoAmbient.cpp)
  // ---------------------------------------------------------------- particles (Stage 9.2)
  // Emitters run in Play mode and, with particlePreview, in the editor (autoDestroy never deletes objects in preview). Frame order: ... physics -> particles -> render.
  particles::ParticleSystem& particleSystem();
  bool applyParticlePreset(ObjectId id,const std::string& preset,std::string* err=nullptr);   // creates the component if needed; ONE undo step
  bool setParticlePreview(bool on);
  bool particlePreview()const{ return particlePreview_; }
  // ---------------------------------------------------------------- terrain (Stage 9.2)
  // Data lives in the .nxterrain asset (terrain.save writes it); the component only holds settings. Edits during Play are refused. Brush / paint strokes are one undo step each.
  terrain::TerrainSystem& terrainSystem();
  // Auto-build: grows a grid of terrain tiles (45 x 45 m by default) outwards from the first tile, one tile every `interval` seconds, until the grid is full or Stop is pressed.
  struct AutoBuild { bool active=false,city=false; int cols=3,rows=3,done=0,total=0; float size=45.f,interval=1.5f,acc=0.f; std::string preset="flat",status;
    Vec3 origin{}; std::vector<std::pair<int,int>> pending; std::map<std::pair<int,int>,ObjectId> built; } autoBuild_;
  bool autoBuildStart(const Json& args,std::string* err); void autoBuildStop(const std::string& why); void autoBuildTick(float dt); Json autoBuildJson()const;
  static constexpr int kCityVariants=25;                                    // block_a .. block_y (x, y carry a Meshy landmark with a walk-in room)
  static constexpr int kCityRandomVariants=23;                              // auto-build picks only a..w (the landmarks are heavy: placed by hand)
  // Nexus Modeler (beta). All edits are plain mesh operations; see docs/MODELER_PLAN.md
  ObjectId modelerNew(const std::string& kind,std::string* err=nullptr,const Json& args=Json());                  // box | plane | cylinder -> a new model object (Assets/Models/Modeler/)
  Json modelerOp(const std::string& op,const Json& args);                                  // select/extrude/inset/delete/move/scale/flip/mirror/merge/smooth/undo/redo (on the selected modeled object)
  bool modelerFaceMode=false;                                                              // taps select faces of the modeled object instead of objects
  Json modelerJson();
  int modelerPickFace(float px,float py);                                                  // screen pixel -> face index of the modeled object (-1 = none)
  ObjectId placeHangingSign(int variant,const Vec3& pos,float yawDeg,ObjectId parent,std::string* err=nullptr);   // wall bracket + Chinese sign (WindSway) hanging from its tip; pos / yaw are local to `parent`; the arm points along +Z rotated by yaw
  ObjectId placeProp(const std::string& key,const Vec3& pos,float yawDeg,std::string* err=nullptr);   // a bundled Blender prop (balcony, streetlight, window, fire_escape, vending) copied into the project and placed loose
  bool buildGhoulWard(std::string* err=nullptr);   // starter project scene: 3 x 3 Tokyo-style city, a playable hero at the central crossing, district markers; saved as Scenes/GhoulWard.nxscene
  bool buildPuertoMadero(std::string* err=nullptr);   // Madero Express starter scene (Puerto Madero, Buenos Aires); saved as Scenes/PuertoMadero.nxscene. editor/EditorMadero.cpp
  bool buildNexusPark(std::string* err=nullptr);   // Nexus Park starter scene: 400x400m park/plaza/street walk with weather + day-night; saved as Scenes/NexusPark.nxscene. editor/EditorNexusPark.cpp
  bool buildMaderoRoyale(std::string* err=nullptr);   // Madero Royale (offline battle royale vs bots) arena scene; saved as Scenes/MaderoRoyale.nxscene. editor/EditorRoyaleMap.cpp
  ObjectId placeCityBlock(int variant,const Vec3& corner,std::string* err);   // a 45 x 45 m modern-Tokyo city block (street, sidewalks, buildings, lamps, neon lights) with its corner at `corner`
  ObjectId terrainTarget(ObjectId selected);                      // object that receives a Terrain: a bare empty / existing terrain, otherwise a NEW "Zona N" object (never a component of a character or prop)
  // ---- Nexus Modeler (beta): one EditMesh per modeled object, written to Assets/Models/Modeler/*.obj after every operation
  struct ModelerState{ modeling::EditMesh mesh; std::set<int> faces; std::vector<modeling::EditMesh> undo,redo; std::string name; int rev=0; };
  std::map<ObjectId,ModelerState> modeler_; int nextModelNumber_=1;
  ModelerState* modelerFor(ObjectId id,std::string* err);
  bool modelerCommit(ObjectId id,ModelerState& st,std::string* err);
  bool modelerDrag_=false; modeling::EditMesh modelerDragStart_; Vec3 modelerDragCenter_{};                // gizmo drag of the selected faces (the file is rewritten on release)
  bool modelerGizmoFrame(Vec3& worldCenter);                                                  // selection centre in world space (false when nothing is selected / not in face mode)
  int nextCityNumber_=1; int nextZoneNumber()const;                                      // 1, 2, 3 ...: the first free "Zona N" name
  bool terrainNeighbor(ObjectId id,const std::string& dir,const Json& args,std::string* err);   // new tile "Zona N" next to a terrain (east / west / north / south), stitched to it
  bool terrainJoin(ObjectId id,std::string* err);                 // stitches the terrain to every neighbouring terrain tile that touches it
  bool terrainAction(const std::string& what,const Json& args,std::string* err=nullptr);   // create generate import resample brush paint layerAdd layerSet layerRemove rules save reload
  void updateTerrain(const Camera& cam);
  // ---------------------------------------------------------------- vegetation + water (Stage 9.3)
  // Created lazily when a Vegetation / Water component exists. Run in the editor and in Play (update() after terrain). Wind is global (vegetation settings), driven by time.
  vegetation::VegetationSystem& vegetationSystem(); water::WaterSystem& waterSystem(); environment::EnvironmentSystem& environmentSystem(); bool addEnvironment(ObjectId id,std::string* err=nullptr); bool addBuoyancy(ObjectId id,std::string* err=nullptr); void setEnvironmentPreview(bool on){ envPreview_=on; w_.touch(); } bool environmentPreview()const{ return envPreview_; }
  PerformanceGovernor& governor(){ return gov_; } void setGovernorEnabled(bool on); void setDeviceState(ThermalState t,bool lowPower,int displayMaxFps=-1){ govIn_.thermal=t; govIn_.lowPower=lowPower; if(displayMaxFps>0){ GovernorConfig c=gov_.config(); c.maxFps=displayMaxFps; gov_.setConfig(c); } }
  bool addVegetation(ObjectId id,const std::string& kind,std::string* err=nullptr);     // adds / retargets the component with kind-appropriate defaults, ONE undo step
  bool addBundledTerrainLayer(const Json& args,std::string* err=nullptr);   // copies a bundled ground texture (assets/textures/terrain) into the project and adds it as a terrain layer
  bool addRiverPoint(std::string* err=nullptr);                  // river tool: appends the view centre to the selected river (or starts a new river there); one undo step
  bool removeRiverPoint(std::string* err=nullptr);               // drops the last point of the selected river
  bool fillBasin(float depth,std::string* err=nullptr);          // lake tool: floods the terrain basin under the view centre up to `depth` m above its lowest point there
  bool waterPreset(ObjectId id,const std::string& preset,std::string* err=nullptr);   // lake | sea | pool | pond: adds a Water component if needed and sets size / waves / colours (one undo step)
  bool addWater(ObjectId id,std::string* err=nullptr);
  void updateNature(const Camera& cam);                                                  // terrain + vegetation + water (called by update())                                                  // streams chunks (called by update(); no-op without Terrain components)
  // ---------------------------------------------------------------- animation (Stage 7)
  // Runs in play mode (frame order: animation -> physics -> world.sync -> render) and, with animPreview, in the editor (root motion is never applied outside play mode).
  anim::AnimationSystem& animationSystem();
  std::string bundledAssetsRoot;                                 // the app bundle's read-only assets/ folder (models/, animations/); empty on hosts without one
  std::string exportFBX(ObjectId id,std::string* err=nullptr);   // writes <project>/Exports/<name>.fbx (model + skeleton + skin + every clip incl. the shared library); returns the file path or empty
  ObjectId importBundledCharacter(const std::string& name,std::string* err=nullptr);   // import assets/models/<name> from the bundle
  std::string bundledAnimationLibrary;                           // extra read-only library folder (the app bundle's assets/animations); the project's Assets/Animations is always used
  bool addToAnimationLibrary(const std::string& glb,std::string* err=nullptr);   // copies a rigged GLB into Assets/Animations: its clips become available to every Mixamo-skeleton character
  bool setPlayer(ObjectId id,std::string* err=nullptr);   // makes `id` THE play-mode player: gets the Player component, every other object loses it (PlayerRig drives the first one it finds), one undo step
  ObjectId importCharacter(const std::string& glb,std::string* err=nullptr);  // import a skinned GLB, map its clips onto the humanoid controller (Idle/Walk/Run/Jump), add Model + Animator
  ObjectId createTestCharacter(std::string* err=nullptr);        // procedural skinned humanoid (glTF + humanoid controller) written to Assets/TestCharacter and added to the scene
  bool addAnimator(ObjectId id,std::string* err=nullptr);        // Animator component on an object with a Model (undoable)
  void simulate(float dt);                                      // advance the simulation (when playing and not paused) and update(); frame() calls it
  // ---------------------------------------------------------------- C# scripting (Stage 8)
  // The editor owns an InputState (the platform layer feeds it: setKey / touchBegin ...) and, once a managed runtime is attached, a ScriptSystem. Without a runtime
  // the Scripts components can still be edited (class names + JSON fields) but play mode only logs that scripts did not run. Frame order while playing:
  //   scripts.update -> animation -> physics -> scripts.endFrame (deferred destroys) -> world.sync;  input edges are cleared at the END of a played frame.
  InputState input;
  bool attachScriptRuntime(std::unique_ptr<ManagedRuntime> rt,std::string* err=nullptr);   // not while playing
  bool scriptsAttached()const{ return scripts_&&scripts_->attached(); }
  ScriptSystem* scriptSystem(){ return scripts_.get(); }
  script::ScriptProject& scriptProject(){ return scriptProject_; }
  bool loadScriptAssembly(const std::string& path,std::string* err=nullptr);                // initial load (stopped) or hot reload (playing)
  script::BuildResult buildScripts();                                                       // runs the project build; errors go to the console as "file(line,col): CSxxxx message"
  bool buildAndReloadScripts(std::string* err=nullptr);                                     // build, then load / hot-reload the output assembly when the build succeeded
  std::string createScript(const std::string& className,std::string* err=nullptr);         // Scripts/<Name>.cs from the template
  bool addScript(ObjectId id,const std::string& cls,std::string* err=nullptr);              // undoable
  bool removeScript(ObjectId id,int slot,std::string* err=nullptr);                         // undoable
  bool setScriptEnabled(ObjectId id,int slot,bool on,std::string* err=nullptr);
  bool setScriptField(ObjectId id,int slot,const std::string& field,const Json& v,std::string* err=nullptr);   // validated against the class metadata; pushed to the live instance while playing
  bool captureScriptValues(ObjectId id);                                                    // copies the RUNTIME field values of the object's scripts into the components (so they survive Stop)
  Json scriptingJson();
  // ---------------------------------------------------------------- UI data (JSON) and actions
  Json panel(const std::string& id);                            // "hierarchy","inspector","assets","console","materials","scene","toolbar","status"
  std::vector<std::string> panelIds()const;
  void registerPanel(const std::string& id,PanelFn fn){ panels_[id]=std::move(fn); }
  Json menus()const;                                            // [{"menu":"File","items":[{id,label,shortcut,enabled}]}]
  Json perform(const std::string& action,const Json& args=Json::object());
  void registerAction(Action a);
  const std::map<std::string,Action>& actions()const{ return actions_; }
  void toggleExpanded(ObjectId id){ if(!collapsed_.erase(id)) collapsed_.insert(id); w_.touch(); }
  std::string assetFilter;                                      // substring filter of the asset browser
  uint64_t revision()const{ return w_.revision(); }

private:
  struct Cmd { std::string label; std::function<void()> undo, redo; };
  struct Group { int depth=0; std::string label; std::vector<ObjectState> before; std::map<std::string,MaterialAsset> matBefore; std::vector<ObjectId> order; };
  void push(Cmd c);
  void touch(ObjectId id);
  void touchMaterial(const std::string& path);
  template<class F> bool modify(ObjectId id,const std::string& label,bool allowLocked,F&& fn);
  void pushCreate(const std::string& label,ObjectId root);
  ObjectId finishCreate(ObjectId id,const std::string& label);
  bool guardLocked(ObjectId id,const char* what);
  void registerBuiltinPanels(); void registerBuiltinActions();
  void buildOverlay();
  std::vector<ObjectId> dragTargets()const;
  Json animationJson(); void advanceAnimation(float dt); void runFrame(float dt); void applyCapturedScripts(); ScriptSystem& scriptsRef(); Json scriptFieldsJson(const Object& o,int slot);
  std::unique_ptr<ScriptSystem> scripts_; script::ScriptProject scriptProject_; script::BuildResult lastBuild_; script::ScanResult lastScan_; std::string scriptStartIssue_; std::map<ObjectId,Json> capturedScripts_;
 void drawAnimationGizmos();
  Json profilerJson(); Json historyJson()const; std::vector<float> frameHist_, gpuHist_; float gpuMs_=0.f;   // last 120 frame times in ms (ring-ordered on output) for the Performance / Profiler graph
   void setProfiling(bool on); Json optimizationJson(); bool configureOptimization(const Json& a,std::string* err); Json renderFeaturesJson(); bool configureRenderFeatures(const Json& a,std::string* err); Json navigationJson(); Json audioJson(); Json particlesJson(); Json terrainJson(); Json vegetationJson(); Json waterJson(); Json environmentJson(); std::unique_ptr<environment::EnvironmentSystem> env_; bool envPreview_=false; double envLastT_=0; std::unique_ptr<water::BuoyancySystem> buoy_; std::unique_ptr<environment::WindSwaySystem> sway_; std::unique_ptr<vegetation::VegetationPhysics> vegPhys_; PerformanceGovernor gov_; FrameStats frameStats_{600}; bool profiling_=false; RenderSettings govBase_; bool govOn_=false; GovernorInput govIn_; Json performanceJson(); void updateGovernor(float dt); std::unique_ptr<vegetation::VegetationSystem> veg_; std::unique_ptr<water::WaterSystem> water_; double natureTime_=0; std::unique_ptr<terrain::TerrainSystem> terrain_; nav::CompositeGeometry navGeo_; void bindTerrainNav(nav::NavSystem& n); void terrainSnapshotCmd(ObjectId id,const std::string& label,std::shared_ptr<terrain::Terrain> before); std::unique_ptr<particles::ParticleSystem> particles_; bool particlePreview_=false; void startNavAudio(); void stopNavAudio();
  std::unique_ptr<nav::NavSystem> nav_; std::unique_ptr<audio::AudioSystem> audio_;
  std::unique_ptr<anim::AnimationSystem> anim_;
  Json physicsJson(); Json hierarchyJson(); Json inspectorJson(); Json assetsJson(); Json consoleJson(); Json materialsJson(); Json sceneJson(); Json toolbarJson(); Json statusJson();
  World& w_; Project project_;
  std::vector<ObjectId> sel_; std::vector<Cmd> undo_, redo_; Group group_; bool dirty_=false; std::string scenePath_; SceneLoadResult lastLoad_;
  std::map<std::string,PanelFn> panels_; std::map<std::string,Action> actions_; std::set<ObjectId> collapsed_;
  DebugDraw dd_; uint32_t vw_=1, vh_=1; Gizmo gizmo_; Handle hover_=Handle::None, dragging_=Handle::None;
  struct DragStart { ObjectId id; Transform world, local; };
  std::vector<DragStart> dragStart_; Vec3 dragPivot_{}; Quat dragOrient_{}; bool dragGrouped_=false;
  float tapPx_=0, tapPy_=0; bool inUndo_=false;
  std::vector<Foe> foes_; Vec3 kagRoot_{0,0,0}; float kagBall_=0.f; bool guardHeld_=false, sprintLock_=false; float kagFlareT_=0.f; float attackCd_=0.f, guardT_=0.f, fxT_=0.f, dodgeT_=0.f, abCd_[5]={0,0,0,0,0}; int foeCounter_=0; std::map<std::string,ObjectId> fxIds_, armIds_; ObjectId fxShown_=0, caseId_=0, auraId_=0; float drawT_=0.f, auraT_=0.f, kagT_=0.f;
  HudStats hud_; Json hudScreens_=Json::array(); bool hudLoaded_=false, hudRun_=false;
  std::unique_ptr<PlayerRig> rig_;                              // Play-mode character + camera (only while playing, only when a Player object exists)
  std::shared_ptr<MaderoAmbient> amb_;
  std::unique_ptr<phys::ScenePhysics> sim_; JobSystem* jobs_=nullptr; bool playing_=false, paused_=false, dirtyBeforePlay_=false;
  std::vector<ObjectState> playSnapshot_; SceneSettings playSettings_; ObjectId playCamera_=0; std::vector<Cmd> playUndo_, playRedo_;
  struct MaderoGame; std::shared_ptr<MaderoGame> madero_; void maderoFrame(float dt,bool run); void maderoMergeHud(Json& layout); void registerMaderoActions();   // Madero Express rules (EditorMaderoMissions.cpp)
  struct RoyaleGame; std::shared_ptr<RoyaleGame> royale_; void royaleFrame(float dt,bool run); void royaleMergeHud(Json& layout); void registerRoyaleActions();   // Madero Royale (editor/EditorRoyale*.cpp, docs/ROYALE_DESIGN.md); contract in editor/RoyaleTypes.h
};
bool writeTestCharacterFiles(const std::string& absDir,std::string* err=nullptr);   // procedural test character (TestCharacter.gltf/.bin/.nxcontroller)
}
