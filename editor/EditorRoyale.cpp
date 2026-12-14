// Madero Royale core (R01): match lifecycle, Editor hooks, status json. STUB by the lead: the R01 agent owns this file.
#include "Editor.h"
#include "RoyaleTypes.h"
namespace nx::editor {
struct Editor::RoyaleGame { royale::Match m; };
void royale::royaleReg(Editor& ed,const char* id,const char* label,std::function<Json(const Json&)> fn){ Action a; a.id=id; a.label=label; a.menu="Royale"; a.run=std::move(fn); ed.registerAction(std::move(a)); }
royale::Match* royale::royaleMatch(Editor& ed){ (void)ed; return nullptr; }   // R01: return the live match
void Editor::royaleFrame(float dt,bool run){ (void)dt; (void)run; }          // R01: matchTick while a match runs, matchStop on stop
void Editor::royaleMergeHud(Json& layout){ (void)layout; }                   // R14 provides royale::hudMerge, R01 forwards
void Editor::registerRoyaleActions(){
  royale_=std::make_shared<RoyaleGame>();
  // R01: register royale.match.start / stop / status here, then the module registrations below
  royale::registerRoyaleInventoryActions(*this); royale::registerRoyaleSquadActions(*this); royale::registerRoyaleMetaActions(*this); royale::registerRoyaleHudActions(*this);
}
namespace royale {
void matchStart(Editor&,Match&,const MatchConfig&){}
void matchStop(Editor&,Match&){}
void matchTick(Editor&,Match&,float){}
Json matchStatus(Editor&,const Match&){ return Json::object(); }
} }
