import UIKit
// Generic rendering + quick actions for the editor panels that have no dedicated builder (animation, scripting, navigation, audio, particles,
// terrain, vegetation, water, environment, optimization, performance, profiler). UNVERIFIED on device: compiled in CI only.
struct QuickAction {
  let title: String, action: String; var args: JSONObject = [:]
  var askKey: String? = nil, placeholder: String = "", askNumber = false
}
enum GenericPanels {
  private static func q(_ t: String, _ a: String, _ args: JSONObject = [:]) -> QuickAction { QuickAction(title: t, action: a, args: args) }
  private static func ask(_ t: String, _ a: String, key: String, placeholder: String, number: Bool = false) -> QuickAction {
    QuickAction(title: t, action: a, askKey: key, placeholder: placeholder, askNumber: number)
  }
  static func note(_ id: String) -> String? {
    switch id {
    case "scripting": return "C# scripts build in the editor core, but there is no .NET runtime on iOS: scripts do not execute on the device."
    case "modeler": return "Nexus Modeler (beta): create a primitive, turn on face select and tap a face, then extrude / inset / move. Edits are rewritten to Assets/Models/Modeler and have their own undo here."
    case "hud": return "HUD: todos los HUDs del juego se guardan en el proyecto (Hud/hud.json) y se ven en Play. Reglas: el Ghoul pierde hambre con el tiempo (más si corre o pelea, menos en zona segura); con hambre baja pega y corre menos; a hambre < 10 pierde vida. Pegar sube la esencia (+daño). Los botones de prueba aplican al personaje. Combate: en Play usá ⚔ Atacar (enemigos \"Enemigo ...\" te persiguen y pegan; \"Civil ...\" huyen) y 🍖 Comer cerca de un cadáver (solo Ghoul)."
    case "navigation", "audio", "particles": return "Play (Physics tab) is required for runtime-only actions; selection-based actions use the selected object."
    case "optimization": return "Antialiasing: FXAA only (MSAA/TAA are not implemented)."
    default: return nil
    }
  }
  static func quick(_ id: String) -> [QuickAction] {
    switch id {
    case "animation":
      return [q("Toggle animation preview", "anim.preview"), q("Toggle skeleton overlay", "anim.skeletons"), q("Toggle all skeletons", "anim.allSkeletons"),
              q("Toggle animation event log", "anim.logEvents"), q("Add Animator to selection", "anim.addAnimator"), q("Create test character", "anim.testCharacter"),
              q("Import character… (glb, Mixamo clips)", "anim.importCharacter"), q("Add animations to library… (glb)", "anim.addToLibrary"),
              q("Export selected as FBX (model + skeleton + all clips)", "model.exportFBX"), q("Use selected as player (Play)", "player.set"), q("Pause / resume animation", "anim.pause"), q("Back to controller", "anim.stopDirect"),
              q("Speed ×0.5", "anim.speed", ["value": 0.5]), q("Speed ×1", "anim.speed", ["value": 1.0]), q("Speed ×2", "anim.speed", ["value": 2.0]),
              q("Global time scale ×1", "anim.timeScale", ["value": 1.0]), q("Global time scale ×0.25", "anim.timeScale", ["value": 0.25])]
    case "scripting":
      return [q("Build scripts", "script.build"), q("Build + reload scripts", "script.reload"), q("Keep runtime script values", "script.captureRuntime"),
              ask("New script…", "script.create", key: "name", placeholder: "MyScript")]
    case "modeler":
      return [q("🏢 New building 6 floors (14×12 m)", "modeler.new", ["kind": "building", "floors": 6, "width": 14, "depth": 12]), q("🏢 New tower 20 floors (18×18 m)", "modeler.new", ["kind": "building", "floors": 20, "width": 18, "depth": 18]), q("🏢 New low building 3 floors (24×14 m)", "modeler.new", ["kind": "building", "floors": 3, "width": 24, "depth": 14]),
              q("🛣 New platform / street tile 45 m", "modeler.new", ["kind": "platform", "size": 45]),
              q("＋ New box", "modeler.new", ["kind": "box"]),
              q("＋ New plane (2×2 grid)", "modeler.new", ["kind": "plane"]),
              q("＋ New cylinder", "modeler.new", ["kind": "cylinder"]),
              q("Face select by tap: on / off", "modeler.faceMode"),
              q("Subdivide selected faces", "modeler.op", ["op": "subdivide"]),
              q("Array ×3 up (stack floors, 3.5 m)", "modeler.op", ["op": "array", "count": 3, "y": 3.5]),
              q("Array ×5 along X (1 m)", "modeler.op", ["op": "array", "count": 5, "x": 1.0]),
              q("Select next face", "modeler.op", ["op": "select", "mode": "next"]),
              q("Select previous face", "modeler.op", ["op": "select", "mode": "prev"]),
              q("Select all", "modeler.op", ["op": "select", "mode": "all"]),
              q("Select none", "modeler.op", ["op": "select", "mode": "none"]),
              q("Invert selection", "modeler.op", ["op": "select", "mode": "invert"]),
              q("Extrude +1 m", "modeler.op", ["op": "extrude", "distance": 1.0]),
              q("Extrude +0.5 m", "modeler.op", ["op": "extrude", "distance": 0.5]),
              q("Extrude +0.2 m", "modeler.op", ["op": "extrude", "distance": 0.2]),
              q("Extrude −0.2 m (cut in)", "modeler.op", ["op": "extrude", "distance": -0.2]),
              q("Inset 0.1", "modeler.op", ["op": "inset", "amount": 0.1]),
              q("Inset 0.25", "modeler.op", ["op": "inset", "amount": 0.25]),
              q("Delete faces", "modeler.op", ["op": "delete"]),
              q("Move up 0.25", "modeler.op", ["op": "move", "y": 0.25]),
              q("Move down 0.25", "modeler.op", ["op": "move", "y": -0.25]),
              q("Move +X 0.25", "modeler.op", ["op": "move", "x": 0.25]),
              q("Move −X 0.25", "modeler.op", ["op": "move", "x": -0.25]),
              q("Move +Z 0.25", "modeler.op", ["op": "move", "z": 0.25]),
              q("Move −Z 0.25", "modeler.op", ["op": "move", "z": -0.25]),
              q("Scale ×1.25", "modeler.op", ["op": "scale", "factor": 1.25]),
              q("Scale ×0.8", "modeler.op", ["op": "scale", "factor": 0.8]),
              q("Flip normals", "modeler.op", ["op": "flip"]),
              q("Mirror X (weld seam)", "modeler.op", ["op": "mirror", "axis": 0]),
              q("Mirror Y", "modeler.op", ["op": "mirror", "axis": 1]),
              q("Mirror Z", "modeler.op", ["op": "mirror", "axis": 2]),
              q("Merge vertices by distance", "modeler.op", ["op": "merge", "eps": 0.001]),
              q("Material: Wall (selected faces)", "modeler.op", ["op": "material", "index": 0]),
              q("Material: Glass (selected faces)", "modeler.op", ["op": "material", "index": 1]),
              q("Material: Glass (lit) (selected faces)", "modeler.op", ["op": "material", "index": 2]),
              q("Material: Trim / roof (selected faces)", "modeler.op", ["op": "material", "index": 3]),
              q("Material: Asphalt (selected faces)", "modeler.op", ["op": "material", "index": 4]),
              q("Material: Pavement (selected faces)", "modeler.op", ["op": "material", "index": 5]),
              q("Material: Wood (selected faces)", "modeler.op", ["op": "material", "index": 6]),
              q("Material: Metal (selected faces)", "modeler.op", ["op": "material", "index": 7]),
              q("↶ Undo (modeler)", "modeler.op", ["op": "undo"]),
              q("↷ Redo (modeler)", "modeler.op", ["op": "redo"])]
    case "hud":
      return [q("👹 Facción: Ghoul (tiene hambre)", "hud.faction", ["value": "ghoul"]), q("🕶 Facción: Investigador", "hud.faction", ["value": "investigator"]),
              q("🍖 Comer (+35 hambre)", "hud.eat", ["amount": 35]), q("🍖 Comer mucho (+100)", "hud.eat", ["amount": 100]), q("☕ Café del refugio (+10)", "hud.eat", ["amount": 10]),
              q("🥊 Pegar un golpe (+esencia)", "hud.hit"), q("💥 Recibir 20 de daño", "hud.damage", ["amount": 20]), q("¥ +100 yen", "hud.yen", ["amount": 100]), q("⭐ +100 EXP", "hud.exp", ["amount": 100]),
              q("➕ Focus: Vida", "hud.spend", ["stat": 0]), q("➕ Focus: Velocidad", "hud.spend", ["stat": 1]), q("➕ Focus: Daño", "hud.spend", ["stat": 2]), q("➕ Focus: Resistencia", "hud.spend", ["stat": 3]),
              q("📋 HUD principal: mostrar / ocultar", "hud.screen", ["id": "main"]), q("☰ Menú Stats/Focus: mostrar / ocultar", "hud.screen", ["id": "menu"]),
              q("Ocultar barra de Hambre", "hud.widget", ["screen": "main", "id": "hunger", "value": false]), q("Mostrar barra de Hambre", "hud.widget", ["screen": "main", "id": "hunger", "value": true]),
              q("Ocultar yenes", "hud.widget", ["screen": "main", "id": "yen", "value": false]), q("Mostrar yenes", "hud.widget", ["screen": "main", "id": "yen", "value": true]),
              q("🔁 Siguiente arma", "weapon.next"), q("✨ Ataque especial (esencia 100)", "combat.special"),
              q("👹 Rinkaku", "weapon.set", ["id": "latigo"]), q("👹 Bikaku", "weapon.set", ["id": "garras"]), q("👹 Koukaku", "weapon.set", ["id": "escudo"]), q("👹 Ukaku", "weapon.set", ["id": "puas"]),
              q("🕶 Quinque Hoja", "weapon.set", ["id": "hoja"]), q("🕶 Quinque Lanza", "weapon.set", ["id": "lanza"]), q("🕶 Quinque Pistola", "weapon.set", ["id": "pistola"]), q("🕶 Quinque Martillo", "weapon.set", ["id": "martillo"]),
              q("⚔ Atacar (en Play)", "combat.attack"), q("🍖 Comer cadáver cercano", "combat.eat"), q("👤 Crear enemigo", "combat.spawn", ["kind": "enemy", "count": 1]), q("🙂 Crear civil", "combat.spawn", ["kind": "civil", "count": 1]),
              q("🌙 Hora: noche 22:00", "environment.time", ["hours": 22.0]), q("🌆 Hora: atardecer 18:30", "environment.time", ["hours": 18.5]), q("☀️ Hora: día 12:00", "environment.time", ["hours": 12.0]),
              q("♻️ Reponer HUDs originales", "hud.preset"), q("🔄 Reiniciar personaje", "hud.reset")]
    case "navigation": return [q("Bake navmesh (check)", "nav.bake")]
    case "audio":
      return [q("Master volume 0", "audio.master", ["value": 0.0]), q("Master volume 0.5", "audio.master", ["value": 0.5]), q("Master volume 1", "audio.master", ["value": 1.0]),
              q("Play selected audio source", "audio.play"), q("Stop selected audio source", "audio.stop")]
    case "particles":
      return ["fire", "smoke", "explosion", "sparks", "magic", "rain", "dust"].map { q("Preset: \($0) (selection)", "particles.preset", ["preset": $0]) }
        + [q("Toggle particle preview", "particles.preview"), q("Burst 30 (selection)", "particles.burst", ["count": 30]),
           q("Play emitter", "particles.play"), q("Stop emitter", "particles.stop")]
    case "terrain":
      return [q("⏹ STOP auto-build", "terrain.autoStop"), q("🏙 Manzana Centro A", "city.block", ["variant": 0]), q("🏙 Manzana Centro B", "city.block", ["variant": 1]), q("🏙 Manzana Centro C", "city.block", ["variant": 2]), q("🏙 Manzana Centro D", "city.block", ["variant": 3]), q("🏙 Torre de Vidrio Escalonada", "city.block", ["variant": 4]), q("🏘 Casas en Hilera", "city.block", ["variant": 5]), q("🏪 Konbini y Departamentos", "city.block", ["variant": 6]), q("🏭 Patio Industrial", "city.block", ["variant": 7]), q("⛩ Santuario Torii", "city.block", ["variant": 8]), q("🅿 Estacionamiento con Rampa", "city.block", ["variant": 9]), q("☕ Cafe Refugio (con interior)", "city.block", ["variant": 10]), q("🏢 Torres Gemelas de Vidrio", "city.block", ["variant": 11]), q("⛲ Plaza de la Fuente", "city.block", ["variant": 12]), q("🏛 Cuartel de Investigadores", "city.block", ["variant": 13]), q("📦 Almacen y Contenedores", "city.block", ["variant": 14]), q("📡 Torre de Radio", "city.block", ["variant": 15]), q("🏟 Estadio del Distrito", "city.block", ["variant": 16]), q("🏮 Mercado Callejero", "city.block", ["variant": 17]), q("🚆 Vias de Tren", "city.block", ["variant": 18]), q("🏗 Obra en Construccion", "city.block", ["variant": 19]), q("⛽ Estacion de Servicio", "city.block", ["variant": 20]), q("🧪 Laboratorio CCG", "city.block", ["variant": 21]), q("🗡 Tienda de Quinques", "city.block", ["variant": 22]), q("🏗 Obra entrable (Meshy)", "city.block", ["variant": 23]), q("🚗 Garaje entrable (Meshy)", "city.block", ["variant": 24]),
              q("🧱 Prop: balcony", "prop.place", ["key": "balcony"]), q("🧱 Prop: streetlight", "prop.place", ["key": "streetlight"]), q("🧱 Prop: window", "prop.place", ["key": "window"]), q("🧱 Prop: fire escape", "prop.place", ["key": "fire_escape"]), q("🧱 Prop: vending machine", "prop.place", ["key": "vending"]),
              q("🏮 Chinese hanging sign (火鍋)", "sign.hanging", ["variant": 0]), q("🏮 Sign (茶樓)", "sign.hanging", ["variant": 1]), q("🏮 Sign (酒家)", "sign.hanging", ["variant": 2]), q("🏮 Sign (麵館)", "sign.hanging", ["variant": 3]), q("🏮 Sign (藥房)", "sign.hanging", ["variant": 4]), q("🏮 Sign (旅館)", "sign.hanging", ["variant": 5]), q("🏮 Sign (金鋪)", "sign.hanging", ["variant": 6]), q("🏮 Sign (夜市)", "sign.hanging", ["variant": 7]),
              q("🏙 Build city 3×3 (grows block by block)", "terrain.autoBuild", ["kind": "city", "cols": 3, "rows": 3]), q("🏙 Build city 4×3", "terrain.autoBuild", ["kind": "city", "cols": 4, "rows": 3]), q("Auto-build 3×3 (45 m tiles, flat)", "terrain.autoBuild", ["cols": 3, "rows": 3, "size": 45]),
              q("Auto-build 4×3 (45 m tiles, flat)", "terrain.autoBuild", ["cols": 4, "rows": 3, "size": 45]), q("Auto-build 5×5 (45 m tiles, flat)", "terrain.autoBuild", ["cols": 5, "rows": 5, "size": 45])] +
             ["mountains", "hills", "plains", "islands", "canyon"].map { q("Landscape: \($0) (selected terrain)", "terrain.generate", ["preset": $0]) } +
             [q("Auto texture (grass, rock, sand, snow)", "terrain.autoTexture"), q("Add rock layer (rocky_terrain_03, 2K)", "terrain.layerBundled", ["file": "rocky_terrain_03_albedo_2k.jpg", "name": "Rock", "tileSize": 8.0]), q("Add rock layer (1K, lighter)", "terrain.layerBundled", ["file": "rocky_terrain_03_albedo_1k.jpg", "name": "Rock", "tileSize": 8.0]),
              q("Erode terrain (80k droplets)", "terrain.erode", ["droplets": 80000]), q("Erode terrain more (250k)", "terrain.erode", ["droplets": 250000]),
              q("Create terrain (Zona 1)", "terrain.create"), q("Add zone → east", "terrain.addZone", ["dir": "east"]), q("Add zone → west", "terrain.addZone", ["dir": "west"]), q("Add zone → north", "terrain.addZone", ["dir": "north"]), q("Add zone → south", "terrain.addZone", ["dir": "south"]), q("Join touching zones", "terrain.join"), q("Generate terrain", "terrain.generate"), q("Add terrain collider", "terrain.collider"),
              q("Paint by rules", "terrain.rules"), q("Save terrain", "terrain.save"), q("Reload terrain", "terrain.reload")]
    case "vegetation":
      return [q("Add vegetation layer (selection)", "vegetation.add"), q("Wind on", "vegetation.wind", ["enabled": true]), q("Wind off", "vegetation.wind", ["enabled": false]),
              q("Wind strength 0", "vegetation.wind", ["strength": 0.0]), q("Wind strength 1", "vegetation.wind", ["strength": 1.0]), q("Wind strength 2", "vegetation.wind", ["strength": 2.0])]
    case "water": return [q("River: add point at view centre", "water.riverPoint"), q("River: remove last point", "water.riverUndo"), q("Fill basin as lake (2 m)", "water.fillBasin", ["depth": 2]), q("Fill basin as lake (5 m)", "water.fillBasin", ["depth": 5])] + ["lake", "sea", "pool", "pond"].map { q("Preset: \($0) (selection)", "water.preset", ["preset": $0]) } + [q("Add water body (selection)", "water.add"), q("Add buoyancy (selection)", "buoyancy.add")]
    case "environment":
      return [q("Add environment (selection)", "environment.add"), q("Toggle environment preview", "environment.preview"), q("Trigger lightning", "environment.lightning")]
        + ["clear", "cloudy", "overcast", "rain", "storm", "snow", "fog"].map { q("Weather: \($0)", "environment.weather", ["weather": $0, "seconds": 3.0]) }
        + [0.0, 6.0, 12.0, 18.0].map { q("Time of day \(Int($0)):00", "environment.time", ["hours": $0]) }
    case "optimization":
      return [q("Occlusion culling on", "render.optimize", ["occlusion": true]), q("Occlusion culling off", "render.optimize", ["occlusion": false]),
              q("BVH on", "render.optimize", ["bvh": true]), q("BVH off", "render.optimize", ["bvh": false]),
              q("LOD on", "render.optimize", ["lod": true]), q("LOD off", "render.optimize", ["lod": false]),
              q("Texture streaming on", "render.optimize", ["streaming": true]), q("Texture streaming off", "render.optimize", ["streaming": false]),
              q("Antialiasing: none", "render.optimize", ["antiAliasing": "none"]), q("Antialiasing: FXAA", "render.optimize", ["antiAliasing": "fxaa"]),
              q("FXAA quality low", "render.optimize", ["aaQuality": "low"]), q("FXAA quality medium", "render.optimize", ["aaQuality": "medium"]), q("FXAA quality high", "render.optimize", ["aaQuality": "high"]),
              q("Render scale 1.0", "render.optimize", ["renderScale": 1.0]), q("Render scale 0.75", "render.optimize", ["renderScale": 0.75]), q("Render scale 0.5", "render.optimize", ["renderScale": 0.5]),
              q("Dynamic resolution on", "render.optimize", ["dynamicResolution": true]), q("Dynamic resolution off", "render.optimize", ["dynamicResolution": false])]
    case "performance":
      return [q("Profile: balanced", "performance.profile", ["profile": "balanced"]), q("Profile: quality", "performance.profile", ["profile": "quality"]),
              q("Profile: performance", "performance.profile", ["profile": "performance"]),
              q("Governor on", "performance.configure", ["enabled": true]), q("Governor off", "performance.configure", ["enabled": false]),
              q("Preferred 30 fps", "performance.configure", ["preferredFps": 30]), q("Preferred 60 fps", "performance.configure", ["preferredFps": 60]),
              q("Simulate thermal: nominal", "performance.device", ["thermal": "nominal"]), q("Simulate thermal: fair", "performance.device", ["thermal": "fair"]),
              q("Simulate thermal: serious", "performance.device", ["thermal": "serious"]), q("Simulate thermal: critical", "performance.device", ["thermal": "critical"]),
              q("Simulate low power on", "performance.device", ["lowPower": true]), q("Simulate low power off", "performance.device", ["lowPower": false])]
    case "profiler":
      return [q("Profiler on", "profiler.configure", ["enabled": true]), q("Profiler off", "profiler.configure", ["enabled": false]),
              q("Reset counters", "profiler.configure", ["reset": true]),
              q("Target 30 fps", "profiler.configure", ["targetFps": 30]), q("Target 60 fps", "profiler.configure", ["targetFps": 60]), q("Target 120 fps", "profiler.configure", ["targetFps": 120])]
    default: return []
    }
  }

  // MARK: JSON → rows
  private static func scalar(_ v: Any) -> String {
    if let s = v as? String { return s }
    if let n = v as? NSNumber {
      if CFGetTypeID(n) == CFBooleanGetTypeID() { return n.boolValue ? "✓" : "✗" }
      return String(format: "%.4g", n.doubleValue)
    }
    if v is NSNull { return "–" }
    return toJSON(v)
  }
  private static func line(_ o: JSONObject) -> String {
    o.keys.sorted().map { k in
      let v = o[k] ?? NSNull()
      if let a = v as? [Any] { return "\(k): " + a.prefix(8).map { scalar($0) }.joined(separator: ",") }
      if v is JSONObject { return "\(k): \(toJSON(v))" }
      return "\(k): \(scalar(v))"
    }.joined(separator: " · ")
  }

  /// First value stored under `key` anywhere in the panel JSON (panels nest their settings in sub-objects).
  private static func find(_ o: JSONObject, _ key: String) -> Any? {
    if let v = o[key] { return v }
    for (_, v) in o { if let d = v as? JSONObject, let r = find(d, key) { return r } }
    return nil
  }
  private static func number(_ x: Any?) -> Double? { if let n = x as? NSNumber { return n.doubleValue }; if let i = x as? Int { return Double(i) }; return x as? Double }
  /// A quick action is "on" when every setting it applies already has that value in the panel JSON (profile == balanced, governor enabled, 60 fps...).
  static func isActive(_ q: QuickAction, _ panel: JSONObject) -> Bool {
    guard q.askKey == nil, !q.args.isEmpty, q.args["reset"] == nil else { return false }
    for (k, v) in q.args {
      guard let cur = find(panel, k) else { return false }
      if let s = v as? String { if (cur as? String) != s { return false } }
      else if let b = v as? Bool { if (cur as? NSNumber)?.boolValue != b { return false } }
      else if let a = number(v), let c = number(cur) { if abs(a - c) > 0.001 { return false } }
      else { return false }
    }
    return true
  }
  static func render(_ o: JSONObject, into f: PropertyForm, depth: Int = 0) {
    for k in o.keys.sorted() where !(k == "history" && depth == 0) {
      guard let v = o[k] else { continue }
      if let d = v as? JSONObject {
        if depth < 3 { f.header(k); render(d, into: f, depth: depth + 1) } else { f.note("\(k): \(toJSON(d))") }
      } else if let a = v as? [JSONObject], !a.isEmpty {
        f.header("\(k) (\(a.count))"); for x in a.prefix(40) { f.note(line(x)) }
      } else if let a = v as? [Any] {
        f.note("\(k): " + (a.isEmpty ? "–" : a.prefix(40).map { scalar($0) }.joined(separator: ", ")),
               color: k == "issues" && !a.isEmpty ? .systemOrange : .secondaryLabel)
      } else { f.note("\(k): \(scalar(v))") }
    }
  }
}
