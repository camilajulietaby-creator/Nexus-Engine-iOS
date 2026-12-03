import UIKit
import MetalKit
import UniformTypeIdentifiers
// Data-driven editor UI. UNVERIFIED: never compiled/run (no macOS/Xcode in the development sandbox).
// Layout: top toolbar (tools, space, undo/redo, menus) · MTKView viewport (real Metal renderer + editor overlay) · bottom panel with tabs.
// Every panel is rendered from JSON produced by the C++ editor core (Editor::panel); every user intent goes through bridge.perform().
final class EditorViewController: UIViewController, MTKViewDelegate, UIDocumentPickerDelegate, UIGestureRecognizerDelegate {
  private var bridge: NXEditorBridge!
  private let mtk = MTKView()
  // Every editor panel of the C++ core has a tab. The first 7 have dedicated builders; the rest use GenericPanels (stats + quick actions).
  private static let allTabs: [(id: String, title: String)] = [
    ("hierarchy", "Hierarchy"), ("inspector", "Inspector"), ("assets", "Assets"), ("materials", "Materials"), ("scene", "Scene"), ("physics", "Physics"),
    ("animation", "Animation"), ("scripting", "Scripting"), ("navigation", "Navigation"), ("audio", "Audio"), ("particles", "Particles"),
    ("terrain", "Terrain"), ("vegetation", "Vegetation"), ("water", "Water"), ("environment", "Environment"),
    ("optimization", "Optimization"), ("performance", "Performance"), ("profiler", "Profiler"), ("console", "Console")]
  private let tabIds = EditorViewController.allTabs.map { $0.id }
  private lazy var tabs = UISegmentedControl(items: EditorViewController.allTabs.map { $0.title })
  private let tabScroll = UIScrollView()
  private let scroll = UIScrollView(); private let form = PropertyForm()
  private let status = UILabel(); private let toolbar = UIStackView()
  private var lastPanel = ""; private var lastTime = CACurrentMediaTime(); private var lastRefresh = 0.0
  private var dragGrabbed = false; private var lastPan = CGPoint.zero

  override func viewDidLoad() {
    super.viewDidLoad(); view.backgroundColor = .systemBackground
    let docs = NSSearchPathForDirectoriesInDomains(.documentDirectory, .userDomainMask, true)[0] + "/NexusProject"
    mtk.device = MTLCreateSystemDefaultDevice(); mtk.preferredFramesPerSecond = 60; mtk.delegate = self
    guard let b = NXEditorBridge(view: mtk, projectPath: docs) else { fatalError("Metal device unavailable") }
    bridge = b
    mtk.translatesAutoresizingMaskIntoConstraints = false; view.addSubview(mtk)
    setupToolbar(); setupPanel(); setupGestures(); layout()
    form.onChange = { [weak self] k, v in self?.propertyChanged(k, v) }
  }
  override var prefersStatusBarHidden: Bool { true }

  // MARK: layout
  private func layout() {
    for v in [toolbar, tabScroll, scroll, status] as [UIView] { v.translatesAutoresizingMaskIntoConstraints = false; view.addSubview(v) }
    let g = view.safeAreaLayoutGuide
    NSLayoutConstraint.activate([
      toolbar.topAnchor.constraint(equalTo: g.topAnchor), toolbar.leadingAnchor.constraint(equalTo: g.leadingAnchor, constant: 8), toolbar.trailingAnchor.constraint(equalTo: g.trailingAnchor, constant: -8),
      mtk.topAnchor.constraint(equalTo: toolbar.bottomAnchor, constant: 4), mtk.leadingAnchor.constraint(equalTo: view.leadingAnchor), mtk.trailingAnchor.constraint(equalTo: view.trailingAnchor),
      mtk.bottomAnchor.constraint(equalTo: tabScroll.topAnchor, constant: -4), mtk.heightAnchor.constraint(greaterThanOrEqualTo: view.heightAnchor, multiplier: 0.35),
      tabScroll.leadingAnchor.constraint(equalTo: g.leadingAnchor, constant: 8), tabScroll.trailingAnchor.constraint(equalTo: g.trailingAnchor, constant: -8), tabScroll.heightAnchor.constraint(equalToConstant: 34),
      tabs.topAnchor.constraint(equalTo: tabScroll.contentLayoutGuide.topAnchor), tabs.bottomAnchor.constraint(equalTo: tabScroll.contentLayoutGuide.bottomAnchor),
      tabs.leadingAnchor.constraint(equalTo: tabScroll.contentLayoutGuide.leadingAnchor), tabs.trailingAnchor.constraint(equalTo: tabScroll.contentLayoutGuide.trailingAnchor),
      tabs.heightAnchor.constraint(equalTo: tabScroll.frameLayoutGuide.heightAnchor),
      scroll.topAnchor.constraint(equalTo: tabScroll.bottomAnchor, constant: 4), scroll.leadingAnchor.constraint(equalTo: g.leadingAnchor, constant: 8), scroll.trailingAnchor.constraint(equalTo: g.trailingAnchor, constant: -8),
      scroll.heightAnchor.constraint(equalTo: view.heightAnchor, multiplier: 0.34),
      status.topAnchor.constraint(equalTo: scroll.bottomAnchor, constant: 2), status.leadingAnchor.constraint(equalTo: g.leadingAnchor, constant: 8),
      status.trailingAnchor.constraint(equalTo: g.trailingAnchor, constant: -8), status.bottomAnchor.constraint(equalTo: g.bottomAnchor),
      form.topAnchor.constraint(equalTo: scroll.contentLayoutGuide.topAnchor), form.bottomAnchor.constraint(equalTo: scroll.contentLayoutGuide.bottomAnchor),
      form.leadingAnchor.constraint(equalTo: scroll.contentLayoutGuide.leadingAnchor), form.trailingAnchor.constraint(equalTo: scroll.contentLayoutGuide.trailingAnchor),
      form.widthAnchor.constraint(equalTo: scroll.frameLayoutGuide.widthAnchor)])
  }
  private func setupPanel() {
    tabs.translatesAutoresizingMaskIntoConstraints = false; tabs.apportionsSegmentWidthsByContent = true; tabScroll.showsHorizontalScrollIndicator = false; tabScroll.addSubview(tabs)
    tabs.selectedSegmentIndex = 0; tabs.addAction(UIAction { [weak self] _ in self?.lastPanel = ""; self?.refreshPanel(force: true) }, for: .valueChanged)
    form.translatesAutoresizingMaskIntoConstraints = false; scroll.addSubview(form); scroll.keyboardDismissMode = .interactive
    status.font = .monospacedSystemFont(ofSize: 10, weight: .regular); status.textColor = .secondaryLabel
  }
  private func setupToolbar() {
    toolbar.axis = .horizontal; toolbar.spacing = 6; toolbar.distribution = .fillProportionally
    for (t, sym) in [("select", "cursorarrow"), ("move", "arrow.up.and.down.and.arrow.left.and.right"), ("rotate", "arrow.triangle.2.circlepath"), ("scale", "arrow.up.left.and.arrow.down.right")] {
      toolbar.addArrangedSubview(iconButton(sym) { [weak self] in _ = self?.bridge.perform("tool.set", args: toJSON(["tool": t])) })
    }
    toolbar.addArrangedSubview(iconButton("globe") { [weak self] in
      let cur = parseJSON(self?.bridge.panelJSON("toolbar") ?? "").str("space"); _ = self?.bridge.perform("space.set", args: toJSON(["space": cur == "global" ? "local" : "global"])) })
    toolbar.addArrangedSubview(iconButton("arrow.uturn.backward") { [weak self] in _ = self?.bridge.perform("edit.undo", args: "{}") })
    toolbar.addArrangedSubview(iconButton("arrow.uturn.forward") { [weak self] in _ = self?.bridge.perform("edit.redo", args: "{}") })
    let menuButton = UIButton(type: .system); menuButton.setImage(UIImage(systemName: "line.3.horizontal"), for: .normal); menuButton.showsMenuAsPrimaryAction = true
    menuButton.menu = UIMenu(children: [UIDeferredMenuElement.uncached { [weak self] done in done(self?.buildMenus() ?? []) }])
    toolbar.addArrangedSubview(menuButton)
  }
  private func iconButton(_ symbol: String, _ action: @escaping () -> Void) -> UIButton {
    let b = UIButton(type: .system); b.setImage(UIImage(systemName: symbol), for: .normal); b.addAction(UIAction { _ in action() }, for: .touchUpInside); return b
  }
  /// Menus come from Editor::menus() (File/Edit/Create/Play/View); actions that need a file picker are intercepted here.
  private func buildMenus() -> [UIMenuElement] {
    guard let arr = try? JSONSerialization.jsonObject(with: Data(bridge.menusJSON().utf8)) as? [JSONObject] else { return [] }
    return arr.map { m in
      UIMenu(title: m.str("menu"), children: m.arr("items").map { it in
        let id = it.str("id"); let a = UIAction(title: it.str("label"), attributes: it.bool("enabled") ? [] : .disabled) { [weak self] _ in self?.run(id) }; return a })
    }
  }
  private func run(_ action: String) {
    if action == "model.import" { pickModel(); return }
    if action == "scene.saveAs" { promptName("Save scene as", "Scenes/NewScene.nxscene") { [weak self] n in self?.report(self?.bridge.perform(action, args: toJSON(["path": n])) ?? "") }; return }
    if action == "scene.load" { promptName("Open scene", "Scenes/Main.nxscene") { [weak self] n in self?.report(self?.bridge.perform(action, args: toJSON(["path": n])) ?? "") }; return }
    report(bridge.perform(action, args: "{}"))
  }
  private func report(_ result: String) {   // surface failures instead of swallowing them (details are also in the Console tab)
    let r = parseJSON(result); if !r.bool("ok"), !r.str("error").isEmpty { let a = UIAlertController(title: "Editor", message: r.str("error"), preferredStyle: .alert); a.addAction(UIAlertAction(title: "OK", style: .default)); present(a, animated: true) }
  }
  private func promptName(_ title: String, _ placeholder: String, _ done: @escaping (String) -> Void) {
    let a = UIAlertController(title: title, message: nil, preferredStyle: .alert); a.addTextField { $0.text = placeholder; $0.autocapitalizationType = .none }
    a.addAction(UIAlertAction(title: "Cancel", style: .cancel)); a.addAction(UIAlertAction(title: "OK", style: .default) { _ in done(a.textFields?.first?.text ?? "") }); present(a, animated: true)
  }

  // MARK: import (file picker -> core copies into <project>/Assets/Models, validates, adds to the scene)
  private func pickModel() {
    var types: [UTType] = [.data]; for e in ["glb", "gltf", "obj"] { if let t = UTType(filenameExtension: e) { types.append(t) } }
    let p = UIDocumentPickerViewController(forOpeningContentTypes: types, asCopy: true); p.delegate = self; present(p, animated: true)
  }
  func documentPicker(_ controller: UIDocumentPickerViewController, didPickDocumentsAt urls: [URL]) {
    for u in urls { report(bridge.perform("model.import", args: toJSON(["path": u.path]))) }   // asCopy: the file lives in our sandbox temp dir
  }

  // MARK: gestures (one finger = orbit / gizmo drag, two fingers = pan, pinch = zoom, tap = select)
  private func setupGestures() {
    let tap = UITapGestureRecognizer(target: self, action: #selector(onTap(_:))); mtk.addGestureRecognizer(tap)
    let one = UIPanGestureRecognizer(target: self, action: #selector(onDrag(_:))); one.maximumNumberOfTouches = 1; mtk.addGestureRecognizer(one)
    let two = UIPanGestureRecognizer(target: self, action: #selector(onTwoPan(_:))); two.minimumNumberOfTouches = 2; two.maximumNumberOfTouches = 2; mtk.addGestureRecognizer(two)
    let pinch = UIPinchGestureRecognizer(target: self, action: #selector(onPinch(_:))); mtk.addGestureRecognizer(pinch)
    two.delegate = self; pinch.delegate = self
  }
  func gestureRecognizer(_ a: UIGestureRecognizer, shouldRecognizeSimultaneouslyWith b: UIGestureRecognizer) -> Bool { true }
  private func px(_ p: CGPoint) -> CGPoint { let s = mtk.contentScaleFactor; return CGPoint(x: p.x * s, y: p.y * s) }
  @objc private func onTap(_ g: UITapGestureRecognizer) { bridge.tap(at: px(g.location(in: mtk)), additive: false) }
  @objc private func onDrag(_ g: UIPanGestureRecognizer) {
    let p = px(g.location(in: mtk))
    switch g.state {
    case .began: dragGrabbed = bridge.dragBegin(at: p); lastPan = p
    case .changed: bridge.dragMove(at: p, delta: CGPoint(x: p.x - lastPan.x, y: p.y - lastPan.y)); lastPan = p
    case .ended, .cancelled, .failed: bridge.dragEnd(); dragGrabbed = false
    default: break
    }
  }
  @objc private func onTwoPan(_ g: UIPanGestureRecognizer) {
    let t = g.translation(in: mtk); g.setTranslation(.zero, in: mtk); let s = Float(mtk.contentScaleFactor); bridge.panDX(Float(t.x) * s, dy: Float(t.y) * s)
  }
  @objc private func onPinch(_ g: UIPinchGestureRecognizer) { bridge.pinch(Float(g.scale)); g.scale = 1 }

  // MARK: MTKViewDelegate
  func mtkView(_ view: MTKView, drawableSizeWillChange size: CGSize) { bridge.drawableSizeWillChange(size) }
  func draw(in view: MTKView) {
    let now = CACurrentMediaTime(); let dt = Float(now - lastTime); lastTime = now
    bridge.frame(withDeltaTime: dt)
    if now - lastRefresh > 0.1 { lastRefresh = now; refreshPanel(force: false) }   // UI refresh at 10 Hz, only rebuilt when the JSON changed
  }

  // MARK: panels
  private var isEditingField: Bool { form.arrangedSubviews.contains { ($0 as? UIStackView)?.arrangedSubviews.contains { $0.isFirstResponder } ?? false } }
  private func refreshPanel(force: Bool) {
    let st = parseJSON(bridge.panelJSON("status"))
    status.text = "objects \(Int(st.num("objects"))) · selected \(Int(st.num("selected"))) · \(st.str("scene"))\(st.bool("dirty") ? " •" : "") · draws \(Int(st.num("drawCalls"))) · errors \(Int(st.num("errors"))) warnings \(Int(st.num("warnings")))"
    let id = tabIds[tabs.selectedSegmentIndex]; let json = bridge.panelJSON(id) ?? ""
    if !force && (json == lastPanel || isEditingField) { return }
    lastPanel = json; let p = parseJSON(json); form.clear()
    switch id {
    case "hierarchy": buildHierarchy(p)
    case "inspector": buildInspector(p)
    case "assets": buildAssets(p)
    case "materials": buildMaterials(p)
    case "scene": buildScene(p)
    case "physics": buildPhysics(p)
    case "console": buildConsole(p)
    default: buildGeneric(id, p)
    }
  }
  /// Remaining panels: quick-action buttons (GenericPanels.quick) followed by every value of the panel JSON, so nothing the core reports is hidden.
  private func buildGeneric(_ id: String, _ p: JSONObject) {
    if p.bool("ok") == false, !p.str("error").isEmpty { form.note(p.str("error"), color: .systemRed) }
    for q in GenericPanels.quick(id) {
      _ = form.button(q.title) { [weak self] in
        guard let self = self else { return }
        if let key = q.askKey {
          self.promptName(q.title, q.placeholder) { v in var a = q.args; a[key] = q.askNumber ? (Double(v) ?? 0) : v; self.act(q.action, a) }
        } else { self.act(q.action, q.args) }
      }
    }
    if let n = GenericPanels.note(id) { form.note(n) }
    GenericPanels.render(p, into: form)
  }
  private func act(_ a: String, _ args: JSONObject = [:]) { report(bridge.perform(a, args: toJSON(args))) }
  private func buildHierarchy(_ p: JSONObject) {
    let rows = p.arr("rows"); if rows.isEmpty { form.note("Empty scene. Use the menu → Create.") }
    for r in rows {
      let id = r["id"] as? NSNumber ?? 0; let sel = r.bool("selected")
      let title = String(repeating: "   ", count: Int(r.num("depth"))) + (r.bool("locked") ? "🔒 " : "") + (r.bool("visible") ? "" : "🚫 ") + r.str("name")
      let row = UIStackView(); row.axis = .horizontal
      let b = UIButton(type: .system); b.setTitle(title, for: .normal); b.contentHorizontalAlignment = .leading; b.titleLabel?.font = .systemFont(ofSize: 14, weight: sel ? .bold : .regular)
      b.addAction(UIAction { [weak self] _ in self?.act("select", ["id": id]) }, for: .touchUpInside)
      row.addArrangedSubview(b)
      let more = UIButton(type: .system); more.setImage(UIImage(systemName: "ellipsis.circle"), for: .normal); more.showsMenuAsPrimaryAction = true
      more.menu = UIMenu(children: [
        UIAction(title: "Rename") { [weak self] _ in self?.promptName("Rename", r.str("name")) { n in self?.act("object.rename", ["id": id, "name": n]) } },
        UIAction(title: r.bool("visible") ? "Hide" : "Show") { [weak self] _ in self?.act("object.setVisible", ["id": id, "value": !r.bool("visible")]) },
        UIAction(title: r.bool("locked") ? "Unlock" : "Lock") { [weak self] _ in self?.act("object.setLocked", ["id": id, "value": !r.bool("locked")]) },
        UIAction(title: "Make child of selection") { [weak self] _ in
          if let pid = (parseJSON(self?.bridge.panelJSON("inspector") ?? "")["id"] as? NSNumber), pid != id { self?.act("object.reparent", ["id": id, "parent": pid]) } },
        UIAction(title: "Unparent") { [weak self] _ in self?.act("object.reparent", ["id": id, "parent": 0]) },
        UIAction(title: "Delete", attributes: .destructive) { [weak self] _ in self?.act("object.delete", ["id": id]) }])
      row.addArrangedSubview(more); form.addArrangedSubview(row)
    }
  }
  private func buildInspector(_ p: JSONObject) {
    if p.bool("empty") { form.note("Nothing selected."); return }
    let id = p["id"] as? NSNumber ?? 0
    form.header(p.str("name") + (p.bool("lockedEffective") ? "  (locked)" : ""))
    let t = p.obj("transform")
    form.header("Transform (\(t.str("space")))")
    for (k, label) in [("position", "Position"), ("rotation", "Rotation°"), ("scale", "Scale")] {
      form.addProperty(["key": "transform." + k, "label": label, "type": "vec3", "value": t[k] ?? [0, 0, 0]])
    }
    for c in p.arr("components") {
      form.header(c.str("name"))
      for pr in c.arr("props") { var q = pr; q["key"] = c.str("name") + "." + pr.str("key"); form.addProperty(q) }
      _ = form.button("Remove \(c.str("name"))") { [weak self] in self?.act("component.remove", ["id": id, "component": c.str("name")]) }
    }
    if let m = p["model"] as? JSONObject { form.note("Model: \(m.str("state")) \(m.str("error"))") }
    if let b = p["bounds"] as? JSONObject, let w = b["world"] as? JSONObject { form.note("World bounds: \(toJSON(w))") }
    form.header("Add component")
    for a in (p["addable"] as? [String] ?? []) { _ = form.button("+ \(a)") { [weak self] in self?.act("component.add", ["id": id, "component": a]) } }
  }
  private func buildAssets(_ p: JSONObject) {
    form.addProperty(["key": "assets.filter", "label": "Filter", "type": "string", "value": p.str("filter")])
    _ = form.button("Import model… (glb / gltf / obj)") { [weak self] in self?.pickModel() }
    for m in p.arr("missing") { form.note("MISSING \(m.str("kind")): \(m.str("path")) (used by \(m.str("usedByName")))", color: .systemRed) }
    for a in p.arr("assets") {
      let kind = a.str("kind"), path = a.str("path")
      let b = form.button("[\(kind)] \(path)  ·  used \(Int(a.num("usedBy")))×") { [weak self] in
        if kind == "model" { self?.act("model.add", ["path": path]) } else if kind == "scene" { self?.act("scene.load", ["path": path]) }
        else if kind == "material" { self?.act("material.assign", ["id": (parseJSON(self?.bridge.panelJSON("inspector") ?? "")["id"] as? NSNumber) ?? 0, "path": path]) } }
      b.titleLabel?.font = .systemFont(ofSize: 13); b.titleLabel?.numberOfLines = 0
    }
    form.note("Tap: model → add to scene · scene → open · material → assign to selection.")
  }
  private func buildMaterials(_ p: JSONObject) {
    let oid = p["objectId"] as? NSNumber ?? 0
    _ = form.button("New material (assign to selection)") { [weak self] in 
      guard let self = self else { return }
      let r = parseJSON(self.bridge.perform("material.create", args: toJSON(["name": "Material"])))
      if r.bool("ok"), oid != 0 { self.act("material.assign", ["id": oid, "path": r.str("path")]) } else { self.report(toJSON(r)) } }
    for m in p.arr("materials") {
      let path = m.str("path"); form.header("\(m.str("source")): \(path)\(m.bool("dirty") ? " •" : "")")
      if m.bool("missing") { form.note("Material file missing", color: .systemRed); continue }
      for pr in m.arr("params") { var q = pr; q["key"] = "mat|\(path)|\(pr.str("key"))"; form.addProperty(q) }
      _ = form.button("Save material") { [weak self] in self?.act("material.save", ["path": path]) }
    }
    for im in p.arr("importedMaterials") {
      _ = form.button("Imported #\(Int(im.num("index"))) \(im.str("name")) → create editable .nxmat\(im.bool("overridden") ? " (overridden)" : "")") { [weak self] in self?.act("material.fromImported", ["id": oid, "index": im["index"] ?? 0]) }
    }
  }
  private func buildScene(_ p: JSONObject) {
    form.header("Scene: \(p.str("name"))")
    for pr in p.arr("settings") { var q = pr; q["key"] = "scn|" + pr.str("key"); form.addProperty(q) }
    form.header("Cameras")
    _ = form.button(p.bool("viewThroughActiveCamera") ? "View: through active camera ✓" : "View: editor camera ✓") { [weak self] in self?.act("view.throughCamera") }
    for c in p.arr("cameras") { _ = form.button("\(c.bool("active") ? "● " : "○ ")\(c.str("name"))") { [weak self] in self?.act("camera.setActive", ["id": c["id"] ?? 0]) } }
  }
  /// Stage 6 (UNVERIFIED, never compiled): play controls, statistics, issues, events, layer names and collision matrix, all driven by the "physics" panel JSON.
  private func buildPhysics(_ p: JSONObject) {
    form.header(p.bool("playing") ? (p.bool("paused") ? "Simulation: paused" : "Simulation: playing") : "Simulation: stopped")
    if p.bool("playing") {
      _ = form.button("Stop") { [weak self] in self?.act("play.stop") }
      _ = form.button(p.bool("paused") ? "Resume" : "Pause") { [weak self] in self?.act("play.pause") }
      if p.bool("paused") { _ = form.button("Step one physics frame") { [weak self] in self?.act("play.step") } }
    } else { _ = form.button("Play") { [weak self] in self?.act("play.start") } }
    _ = form.button(p.bool("showColliders") ? "Collider gizmos ✓" : "Collider gizmos ✗") { [weak self] in self?.act("view.colliders") }
    _ = form.button(p.bool("logEvents") ? "Log events to console ✓" : "Log events to console ✗") { [weak self] in self?.act("physics.logEvents") }
    form.note("colliders \(Int(p.num("colliders"))) · rigidbodies \(Int(p.num("rigidbodies")))")
    let st = (p["stats"] as? JSONObject) ?? [:]
    if p.bool("playing") { form.note("bodies \(Int(st.num("bodies"))) · awake \(Int(st.num("awake"))) · asleep \(Int(st.num("sleeping"))) · pairs \(Int(st.num("pairs"))) · contacts \(Int(st.num("contacts"))) · step \(String(format: "%.2f", st.num("stepMs"))) ms") }
    for i in (p["issues"] as? [String] ?? []) { form.note("⚠︎ \(i)", color: .systemOrange) }
    form.header("Layers")
    let layers = p.arr("layers"); let matrix = (p["matrix"] as? [NSNumber]) ?? []
    for l in layers { let idx = Int(l.num("index")); let name = l.str("name")
      _ = form.button("\(idx): \(name.isEmpty ? "(unnamed)" : name)") { [weak self] in self?.promptName("Layer \(idx) name", name) { n in self?.act("physics.setLayerName", ["layer": idx, "name": n]) } } }
    form.header("Collision matrix (named layers)")
    let named = layers.filter { !$0.str("name").isEmpty }.map { Int($0.num("index")) }
    for a in named { for b in named where b >= a {
      let on = a < matrix.count && ((matrix[a].uint64Value >> UInt64(b)) & 1) == 1
      _ = form.button("\(a) × \(b): \(on ? "collide ✓" : "ignore ✗")") { [weak self] in self?.act("physics.setCollision", ["a": a, "b": b, "value": !on]) } } }
    form.header("Recent events")
    for e in (p["events"] as? [String] ?? []).suffix(20).reversed() { form.note(e) }
  }
  private func buildConsole(_ p: JSONObject) {
    _ = form.button("Clear (\(Int(p.num("errors")))E / \(Int(p.num("warnings")))W)") { [weak self] in self?.act("log.clear") }
    for e in p.arr("entries").reversed() { form.note("[\(e.str("level"))] \(e.str("category")): \(e.str("message"))", color: e.str("level") == "error" ? .systemRed : (e.str("level") == "warning" ? .systemOrange : .secondaryLabel)) }
  }

  /// Routes a form edit to the right action. Keys: "transform.<prop>", "<Component>.<prop>", "mat|path|key", "scn|key", "assets.filter".
  private func propertyChanged(_ key: String, _ value: Any) {
    let sel = (parseJSON(bridge.panelJSON("inspector"))["id"] as? NSNumber) ?? 0
    if key == "assets.filter" { act("assets.filter", ["value": value]) }
    else if key.hasPrefix("mat|") { let p = key.split(separator: "|", omittingEmptySubsequences: false).map(String.init); act("material.setParam", ["path": p[1], "key": p[2], "value": value]) }
    else if key.hasPrefix("scn|") { act("scene.setSetting", ["key": String(key.dropFirst(4)), "value": value]) }
    else if key.hasPrefix("transform.") { act("object.setTransform", ["id": sel, "component": String(key.dropFirst(10)), "value": value]) }
    else if let dot = key.firstIndex(of: ".") { act("component.setProperty", ["id": sel, "component": String(key[..<dot]), "key": String(key[key.index(after: dot)...]), "value": value]) }
    lastPanel = ""
  }
}
