// Madero Express: Puerto Madero (Buenos Aires) scene builder. STUB created by the lead: the map agent replaces the body (see docs/MADERO_DESIGN.md).
#include "Editor.h"
namespace nx::editor {
bool Editor::buildPuertoMadero(std::string* err){
  if(project_.root().empty()){ if(err)*err="open a project first"; return false; }
  newScene(); beginGroup("Madero Express starter"); endGroup();
  return saveScene("Scenes/PuertoMadero.nxscene",err); }
}
