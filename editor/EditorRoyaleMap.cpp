// Madero Royale arena: Editor::buildMaderoRoyale + marker collection (R11). STUB: the R11 agent owns this file.
#include "Editor.h"
#include "RoyaleTypes.h"
namespace nx::editor {
bool Editor::buildMaderoRoyale(std::string* err){ if(project_.root().empty()){ if(err)*err="open a project first"; return false; } newScene(); beginGroup("Madero Royale arena"); endGroup(); return saveScene("Scenes/MaderoRoyale.nxscene",err); }
namespace royale { void mapCollect(Editor&,Match&){} } }
