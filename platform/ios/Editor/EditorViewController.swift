import UIKit
import MetalKit
import UniformTypeIdentifiers
// Data-driven editor UI. UNVERIFIED: never compiled/run (no macOS/Xcode in the development sandbox).
// Layout ("Nexus Dock"): full-bleed MTKView viewport with floating tool pills; panels live in a dock with an icon rail (bottom sheet in portrait, side panel in landscape).
// Every panel is rendered from JSON produced by the C++ editor core (Editor::panel); every user intent goes through bridge.perform().
final class EditorViewController: UIViewController, MTKViewDelegate, UIDocumentPickerDelegate, UIGestureRecognizerDelegate {
  private var bridge: NXEditorBridge!
  private let mtk = MTKView()
  // Every editor panel of the C++ core has a tab. The first 7 have dedicated builders; the rest use GenericPanels (stats + quick actions).
  private static let allTabs: [(id: String, title: String)] = [
    ("hierarchy", "Hierarchy"), ("inspector", "Inspector"), ("assets", "Assets"), ("materials", "Materials"), ("scene", "Scene"), ("physics", "Physics"),
    ("animation", "Animation"), ("scripting", "Scripting"), ("navigation", "Navigation"), ("audio", "Audio"), ("particles", "Particles"),
    ("terrain", "Terrain"), ("vegetation", "Vegetation"), ("water", "Water"), ("environment", "Environment"),
    ("hud", "HUD"), ("modeler", "Modeler"), ("optimization", "Optimization"), ("performance", "Performance"), ("profiler", "Profiler"), ("console", "Console")]
  private let tabIds = EditorViewController.allTabs.map { $0.id }
  private let scroll = UIScrollView(); private let form = PropertyForm()
  private let status = UILabel()
  private var lastPanel = ""; private var lastTime = CACurrentMediaTime(); private var lastRefresh = 0.0
  private var dragGrabbed = false; private var lastPan = CGPoint.zero

  private let projectURL: URL
  var onClose: (() -> Void)?
  init(projectURL: URL) { self.projectURL = projectURL; super.init(nibName: nil, bundle: nil) }
  required init?(coder: NSCoder) { fatalError("use init(projectURL:)") }

  override func viewDidLoad() {
    super.viewDidLoad(); view.backgroundColor = .systemBackground
    let docs = projectURL.path
    mtk.device = MTLCreateSystemDefaultDevice(); mtk.preferredFramesPerSecond = 60; mtk.delegate = self
    guard let b = NXEditorBridge(view: mtk, projectPath: docs) else { fatalError("Metal device unavailable") }
    bridge = b
    mtk.translatesAutoresizingMaskIntoConstraints = false; view.addSubview(mtk)
    form.onChange = { [weak self] k, v in self?.propertyChanged(k, v) }
    setupToolbar(); setupPanel(); setupGestures(); layout()
    NotificationCenter.default.addObserver(self, selector: #selector(appWentToBackground), name: UIApplication.didEnterBackgroundNotification, object: nil)
    restoreLastScene()
  }
  // MARK: project session (continue where you left off)
  /// Reopens the scene that was open when the project was closed (project.json), or the most recently saved one.
  private func restoreLastScene() {
    if ProjectStore.meta(projectURL)["template"] as? String == "ghoulward" {   // first open of the Ghoul Ward starter: build its scene once
      ProjectStore.updateMeta(projectURL, ["template": ""]); report(bridge.perform("template.ghoulward", args: "{}")); return
    }
    if ProjectStore.meta(projectURL)["template"] as? String == "madero" {   // first open of the Madero Express starter (UNVERIFIED on device)
      ProjectStore.updateMeta(projectURL, ["template": ""]); report(bridge.perform("template.madero", args: "{}")); return
    }
    guard let rel = ProjectStore.sceneToResume(projectURL) else { return }
    report(bridge.perform("scene.load", args: toJSON(["path": rel])))
  }
  /// Saves unsaved work (stopping Play first) and records which scene is open so the project list can resume it.
  private func autosave() {
    guard bridge != nil else { return }
    if parseJSON(bridge.panelJSON("status")).bool("playing") { _ = bridge.perform("play.stop", args: "{}") }
    let st = parseJSON(bridge.panelJSON("status"))
    if st.bool("dirty") && st.num("objects") > 0 { _ = bridge.perform("scene.save", args: "{}") }
    let path = parseJSON(bridge.panelJSON("scene")).str("path")
    var kv: JSONObject = ["opened": Date().timeIntervalSince1970]; if !path.isEmpty { kv["lastScene"] = path }
    ProjectStore.updateMeta(projectURL, kv)
  }
  @objc private func appWentToBackground() { autosave() }
  private func closeProject() {
    autosave(); mtk.isPaused = true; mtk.delegate = nil; view.isUserInteractionEnabled = false
    NotificationCenter.default.removeObserver(self)
    // Release the engine only after the dismissal finished (no frame/gesture can touch it any more), then refresh the project list.
    dismiss(animated: true) { [weak self, onClose] in self?.bridge?.shutdown(); onClose?() }
  }
  override var prefersStatusBarHidden: Bool { true }

  // MARK: layout ("Nexus Dock")
  // Portrait: viewport on top, the dock is a bottom sheet with 3 detents (peek / half / full) and an icon rail. Landscape: viewport on the left,
  // dock on the right with a vertical icon rail. Tools and undo/redo float over the viewport (no toolbar row), status is a small overlay.
  private static let symbols: [String: String] = [
    "hierarchy": "list.bullet.indent", "inspector": "slider.horizontal.3", "assets": "folder", "materials": "paintpalette", "scene": "cube.transparent",
    "physics": "arrow.down.to.line", "animation": "figure.walk", "scripting": "chevron.left.forwardslash.chevron.right", "navigation": "map",
    "audio": "speaker.wave.2", "particles": "sparkles", "terrain": "mountain.2", "vegetation": "leaf", "water": "drop", "environment": "cloud.sun", "modeler": "cube", "hud": "heart.text.square",
    "optimization": "bolt", "performance": "speedometer", "profiler": "chart.xyaxis.line", "console": "terminal"]
  private let dock = UIView(); private let rail = UIScrollView(); private let railStack = UIStackView()
  private let trashButton = UIButton(type: .system)   // delete the selected object right from a Water / Terrain / ... tab
  private let titleLabel = UILabel(); private let grabber = UIView(); private let grabberBar = UIView()
  private let toolsPill = UIVisualEffectView(effect: UIBlurEffect(style: .systemThinMaterialDark))
  private let actionsPill = UIVisualEffectView(effect: UIBlurEffect(style: .systemThinMaterialDark))
  private let toolsBar = UIStackView(); private let actionsBar = UIStackView()
  private var railButtons: [BoxButton] = []; private var toolButtons: [String: BoxButton] = [:]; private var playButton: BoxButton?; private var spaceButton: BoxButton?
  private var selectedTab = 0; private var detent = 1; private var detentBeforeKeyboard: Int? = nil
  private var landscape: Bool? = nil; private var panStartHeight: CGFloat = 0
  private var portraitC: [NSLayoutConstraint] = [], landscapeC: [NSLayoutConstraint] = []
  private var dockHeight: NSLayoutConstraint!, viewportInset: NSLayoutConstraint!
  // Stage 11 play mode: the dock / pills hide, the viewport takes the whole screen and the joystick overlay appears.
  private let overlay = PlayOverlay(); private let gameHud = GameHudView()   // gameHud: the saved HUD screens (HUD tab) drawn over the game
  private var playMode = false, hudOn = false, fps = 60.0, lookLast = CGPoint.zero
  private var mtkTrailingL: NSLayoutConstraint!, mtkTrailingPlay: NSLayoutConstraint!

  private func layout() {
    for v in [dock, toolsPill, actionsPill, status] as [UIView] { v.translatesAutoresizingMaskIntoConstraints = false; view.addSubview(v) }
    for v in [grabber, rail, titleLabel, scroll] as [UIView] { v.translatesAutoresizingMaskIntoConstraints = false; dock.addSubview(v) }
    dock.addSubview(trashButton)
    NSLayoutConstraint.activate([trashButton.trailingAnchor.constraint(equalTo: titleLabel.trailingAnchor), trashButton.centerYAnchor.constraint(equalTo: titleLabel.centerYAnchor),
                                 trashButton.widthAnchor.constraint(equalToConstant: 40), trashButton.heightAnchor.constraint(equalToConstant: 30)])
    grabberBar.translatesAutoresizingMaskIntoConstraints = false; grabberBar.backgroundColor = .tertiaryLabel; grabberBar.layer.cornerRadius = 2; grabber.addSubview(grabberBar)
    rail.addSubview(railStack); railStack.translatesAutoresizingMaskIntoConstraints = false
    dock.backgroundColor = UIColor.secondarySystemBackground.withAlphaComponent(0.97); dock.layer.cornerRadius = 14
    let g = view.safeAreaLayoutGuide
    dockHeight = dock.heightAnchor.constraint(equalToConstant: 300)
    viewportInset = mtk.bottomAnchor.constraint(equalTo: view.bottomAnchor, constant: -300)
    let scrollBottomP = scroll.bottomAnchor.constraint(equalTo: g.bottomAnchor); scrollBottomP.priority = .defaultHigh
    NSLayoutConstraint.activate([   // common
      mtk.topAnchor.constraint(equalTo: view.topAnchor), mtk.leadingAnchor.constraint(equalTo: view.leadingAnchor),
      toolsPill.topAnchor.constraint(equalTo: g.topAnchor, constant: 6), toolsPill.leadingAnchor.constraint(equalTo: g.leadingAnchor, constant: 8),
      actionsPill.topAnchor.constraint(equalTo: g.topAnchor, constant: 6), actionsPill.trailingAnchor.constraint(equalTo: mtk.trailingAnchor, constant: -8),
      status.leadingAnchor.constraint(equalTo: g.leadingAnchor, constant: 8), status.bottomAnchor.constraint(equalTo: mtk.bottomAnchor, constant: -6),
      status.trailingAnchor.constraint(lessThanOrEqualTo: mtk.trailingAnchor, constant: -8),
      railStack.topAnchor.constraint(equalTo: rail.contentLayoutGuide.topAnchor), railStack.bottomAnchor.constraint(equalTo: rail.contentLayoutGuide.bottomAnchor),
      railStack.leadingAnchor.constraint(equalTo: rail.contentLayoutGuide.leadingAnchor), railStack.trailingAnchor.constraint(equalTo: rail.contentLayoutGuide.trailingAnchor),
      form.topAnchor.constraint(equalTo: scroll.contentLayoutGuide.topAnchor), form.bottomAnchor.constraint(equalTo: scroll.contentLayoutGuide.bottomAnchor),
      form.leadingAnchor.constraint(equalTo: scroll.contentLayoutGuide.leadingAnchor), form.trailingAnchor.constraint(equalTo: scroll.contentLayoutGuide.trailingAnchor),
      form.widthAnchor.constraint(equalTo: scroll.frameLayoutGuide.widthAnchor),
      grabberBar.centerXAnchor.constraint(equalTo: grabber.centerXAnchor), grabberBar.centerYAnchor.constraint(equalTo: grabber.centerYAnchor),
      grabberBar.widthAnchor.constraint(equalToConstant: 40), grabberBar.heightAnchor.constraint(equalToConstant: 4)])
    portraitC = [
      mtk.trailingAnchor.constraint(equalTo: view.trailingAnchor), viewportInset,
      dock.leadingAnchor.constraint(equalTo: view.leadingAnchor), dock.trailingAnchor.constraint(equalTo: view.trailingAnchor), dock.bottomAnchor.constraint(equalTo: view.bottomAnchor), dockHeight,
      grabber.topAnchor.constraint(equalTo: dock.topAnchor), grabber.centerXAnchor.constraint(equalTo: dock.centerXAnchor), grabber.widthAnchor.constraint(equalToConstant: 140), grabber.heightAnchor.constraint(equalToConstant: 14),
      rail.topAnchor.constraint(equalTo: grabber.bottomAnchor, constant: 2), rail.leadingAnchor.constraint(equalTo: dock.leadingAnchor, constant: 6),
      rail.trailingAnchor.constraint(equalTo: dock.trailingAnchor, constant: -6), rail.heightAnchor.constraint(equalToConstant: 40),
      railStack.heightAnchor.constraint(equalTo: rail.frameLayoutGuide.heightAnchor),
      titleLabel.topAnchor.constraint(equalTo: rail.bottomAnchor, constant: 2), titleLabel.leadingAnchor.constraint(equalTo: dock.leadingAnchor, constant: 12),
      titleLabel.trailingAnchor.constraint(equalTo: dock.trailingAnchor, constant: -12), titleLabel.heightAnchor.constraint(equalToConstant: 18),
      scroll.topAnchor.constraint(equalTo: titleLabel.bottomAnchor, constant: 2), scroll.leadingAnchor.constraint(equalTo: dock.leadingAnchor, constant: 8),
      scroll.trailingAnchor.constraint(equalTo: dock.trailingAnchor, constant: -8), scrollBottomP]
    let scrollBottomL = scroll.bottomAnchor.constraint(equalTo: g.bottomAnchor, constant: -4); scrollBottomL.priority = .defaultHigh
    mtkTrailingL = mtk.trailingAnchor.constraint(equalTo: dock.leadingAnchor); mtkTrailingPlay = mtk.trailingAnchor.constraint(equalTo: view.trailingAnchor)
    landscapeC = [
      dock.topAnchor.constraint(equalTo: view.topAnchor), dock.bottomAnchor.constraint(equalTo: view.bottomAnchor), dock.trailingAnchor.constraint(equalTo: view.trailingAnchor),
      dock.widthAnchor.constraint(equalTo: view.widthAnchor, multiplier: 0.5),
      mtkTrailingL, mtk.bottomAnchor.constraint(equalTo: view.bottomAnchor),
      rail.leadingAnchor.constraint(equalTo: dock.leadingAnchor, constant: 4), rail.topAnchor.constraint(equalTo: dock.topAnchor, constant: 6),
      rail.bottomAnchor.constraint(equalTo: g.bottomAnchor, constant: -4), rail.widthAnchor.constraint(equalToConstant: 46),
      railStack.widthAnchor.constraint(equalTo: rail.frameLayoutGuide.widthAnchor),
      titleLabel.topAnchor.constraint(equalTo: g.topAnchor, constant: 4), titleLabel.leadingAnchor.constraint(equalTo: rail.trailingAnchor, constant: 8),
      titleLabel.trailingAnchor.constraint(equalTo: g.trailingAnchor, constant: -8), titleLabel.heightAnchor.constraint(equalToConstant: 18),
      scroll.topAnchor.constraint(equalTo: titleLabel.bottomAnchor, constant: 2), scroll.leadingAnchor.constraint(equalTo: rail.trailingAnchor, constant: 8),
      scroll.trailingAnchor.constraint(equalTo: g.trailingAnchor, constant: -8), scrollBottomL]
    let pan = UIPanGestureRecognizer(target: self, action: #selector(onDockPan(_:))); grabber.addGestureRecognizer(pan)
    let tap = UITapGestureRecognizer(target: self, action: #selector(onGrabberTap)); grabber.addGestureRecognizer(tap)
    NotificationCenter.default.addObserver(self, selector: #selector(keyboardChanged(_:)), name: UIResponder.keyboardWillChangeFrameNotification, object: nil)
    NotificationCenter.default.addObserver(self, selector: #selector(keyboardHidden(_:)), name: UIResponder.keyboardWillHideNotification, object: nil)
    overlay.translatesAutoresizingMaskIntoConstraints = false; overlay.isHidden = true; view.addSubview(overlay)
    NSLayoutConstraint.activate([overlay.topAnchor.constraint(equalTo: view.topAnchor), overlay.bottomAnchor.constraint(equalTo: view.bottomAnchor),
                                 overlay.leadingAnchor.constraint(equalTo: view.leadingAnchor), overlay.trailingAnchor.constraint(equalTo: view.trailingAnchor)])
    gameHud.translatesAutoresizingMaskIntoConstraints = false; gameHud.isHidden = true; view.addSubview(gameHud)
    NSLayoutConstraint.activate([gameHud.topAnchor.constraint(equalTo: view.topAnchor), gameHud.bottomAnchor.constraint(equalTo: view.bottomAnchor),
                                 gameHud.leadingAnchor.constraint(equalTo: view.leadingAnchor), gameHud.trailingAnchor.constraint(equalTo: view.trailingAnchor)])
    gameHud.onAction = { [weak self] a, args in self?.act(a, args) }
    overlay.onMove = { [weak self] x, y in self?.bridge.playerMoveX(x, y: y) }
    overlay.onJump = { [weak self] in self?.bridge.playerJump() }
    overlay.onCamera = { [weak self] in self?.act("player.camera", ["mode": "next"]) }
    overlay.onStop = { [weak self] in self?.act("play.stop"); self?.refreshPanel(force: true) }
    overlay.onHUD = { [weak self] in
      guard let self = self else { return }
      self.hudOn.toggle(); self.act("profiler.configure", self.hudOn ? ["enabled": true, "reset": true] : ["enabled": false]); if !self.hudOn { self.overlay.setHUD(nil) } }
    selectTab(0); applyLayout(view.bounds.width > view.bounds.height)
  }
  private func applyLayout(_ ls: Bool) {
    if landscape == ls { return }
    landscape = ls
    NSLayoutConstraint.deactivate(ls ? portraitC : landscapeC); NSLayoutConstraint.activate(ls ? landscapeC : portraitC)
    railStack.axis = ls ? .vertical : .horizontal; grabber.isHidden = ls
    dock.layer.maskedCorners = ls ? [.layerMinXMinYCorner, .layerMinXMaxYCorner] : [.layerMinXMinYCorner, .layerMaxXMinYCorner]
    applyPlayLayout()
  }
  override func viewDidLayoutSubviews() { super.viewDidLayoutSubviews(); applyLayout(view.bounds.width > view.bounds.height) }
  override func viewSafeAreaInsetsDidChange() { super.viewSafeAreaInsetsDidChange(); updateDetent(animated: false) }

  private func applyPlayLayout() {
    if landscape == true { mtkTrailingL.isActive = !playMode; mtkTrailingPlay.isActive = playMode }
    else { mtkTrailingPlay.isActive = false; updateDetent(animated: false) }
  }
  private func setPlayMode(_ on: Bool) {
    if playMode == on { return }
    playMode = on; mtk.preferredFramesPerSecond = on ? 60 : 30   // editing at 30 fps halves GPU load / heat; Play runs at 60
    dock.isHidden = on; toolsPill.isHidden = on; actionsPill.isHidden = on; status.isHidden = on; overlay.isHidden = !on; gameHud.isHidden = !on
    if on { view.endEditing(true) } else { bridge.playerMoveX(0, y: 0); if hudOn { hudOn = false; _ = bridge.perform("profiler.configure", args: toJSON(["enabled": false])); overlay.setHUD(nil) } }
    applyPlayLayout(); view.layoutIfNeeded(); lastPanel = ""
  }
  private func thermalText() -> String {
    switch ProcessInfo.processInfo.thermalState { case .nominal: return "temp ok"; case .fair: return "temp warm"; case .serious: return "temp HIGH (throttling)"; case .critical: return "temp CRITICAL"; @unknown default: return "temp ?" }
  }
  private func hudText(_ st: JSONObject) -> String {
    let fr = parseJSON(bridge.panelJSON("profiler")).obj("frames"), ph = parseJSON(bridge.panelJSON("physics")).obj("stats"), pl = parseJSON(bridge.panelJSON("player"))
    var l1 = String(format: "FPS %.0f", fps)
    if fr.num("frames") > 0 { l1 += String(format: " (avg %.1f, 1%% low %.0f) · %.1f ms (p99 %.1f)", fr.num("avgFps"), fr.num("onePercentLowFps"), fr.num("avgMs"), fr.num("p99Ms")) }
    let l2 = "draws \(Int(st.num("drawCalls"))) · drawn \(Int(st.num("drawn"))) · culled \(Int(st.num("culled"))) · lights \(Int(st.num("lights")))"
    var l3 = String(format: "physics %.2f ms · bodies %ld · awake %ld", ph.num("stepMs"), Int(ph.num("bodies")), Int(ph.num("awake")))
    if pl.bool("active") { l3 += String(format: " · %@ · %.1f m/s · cam %@", pl.bool("grounded") ? "grounded" : "air", pl.num("speed"), pl.str("camera")) }
    let l4 = String(format: "GPU %.1f ms · %.0f%% scale (%dx%d) · passes %d · shadow draws %d · tex %.0f MB · %@", st.num("gpuMs"), st.num("renderScale") * 100, Int(st.num("renderWidth")), Int(st.num("renderHeight")), Int(st.num("passes")), Int(st.num("shadowDrawCalls")), st.num("textureMB"), thermalText())
    return [l1, l2, l3, l4].joined(separator: "\n")
  }
  private func togglePlay() { act(parseJSON(bridge.panelJSON("status")).bool("playing") ? "play.stop" : "play.start"); refreshPanel(force: true) }
  private func detentHeight(_ d: Int) -> CGFloat {
    let b = view.safeAreaInsets.bottom, h = view.bounds.height
    switch d { case 0: return 76 + b; case 1: return max(260, h * 0.42); default: return h * 0.84 }
  }
  private func updateDetent(animated: Bool) {
    guard landscape == false else { return }
    dockHeight.constant = detentHeight(detent)
    viewportInset.constant = playMode ? 0 : -detentHeight(detent == 2 ? 1 : detent)   // full detent overlays the viewport instead of shrinking it to nothing
    if animated { UIView.animate(withDuration: 0.25) { self.view.layoutIfNeeded() } } else { view.layoutIfNeeded() }
  }
  @objc private func onGrabberTap() { detent = detent == 1 ? 2 : 1; updateDetent(animated: true) }
  @objc private func onDockPan(_ g: UIPanGestureRecognizer) {
    switch g.state {
    case .began: panStartHeight = dockHeight.constant
    case .changed:
      dockHeight.constant = min(max(panStartHeight - g.translation(in: view).y, detentHeight(0)), view.bounds.height * 0.9); view.layoutIfNeeded()
    case .ended, .cancelled:
      let projected = dockHeight.constant - g.velocity(in: view).y * 0.15   // a flick carries to the next detent
      detent = (0...2).min { abs(detentHeight($0) - projected) < abs(detentHeight($1) - projected) } ?? 1
      updateDetent(animated: true)
    default: break
    }
  }
  @objc private func keyboardChanged(_ n: Notification) {
    guard let end = (n.userInfo?[UIResponder.keyboardFrameEndUserInfoKey] as? NSValue)?.cgRectValue else { return }
    let overlap = max(0, view.bounds.maxY - end.minY)
    scroll.contentInset.bottom = overlap; scroll.verticalScrollIndicatorInsets.bottom = overlap
    if landscape == false, overlap > 0, detent < 2 { detentBeforeKeyboard = detent; detent = 2; updateDetent(animated: true) }
  }
  @objc private func keyboardHidden(_ n: Notification) {
    scroll.contentInset.bottom = 0; scroll.verticalScrollIndicatorInsets.bottom = 0
    if let d = detentBeforeKeyboard { detent = d; detentBeforeKeyboard = nil; updateDetent(animated: true) }
  }

  private func buildRail() {
    railStack.spacing = 6; rail.showsHorizontalScrollIndicator = false; rail.showsVerticalScrollIndicator = false
    for (i, t) in EditorViewController.allTabs.enumerated() {
      let b = BoxButton(type: .system); b.style(onDark: false, corner: 10)
      b.setImage(UIImage(systemName: EditorViewController.symbols[t.id] ?? "square") ?? UIImage(systemName: "square"), for: .normal)
      b.accessibilityLabel = t.title
      b.widthAnchor.constraint(equalToConstant: 42).isActive = true; b.heightAnchor.constraint(equalToConstant: 38).isActive = true
      b.addAction(UIAction { [weak self] _ in self?.tapTab(i) }, for: .touchUpInside)
      railButtons.append(b); railStack.addArrangedSubview(b)
    }
  }
  /// Tapping an icon selects the panel; tapping it again collapses the dock to the peek height, and any tap while collapsed re-opens it.
  private func tapTab(_ i: Int) {
    if landscape == false {
      if detent == 0 { detent = 1 } else if i == selectedTab { detent = 0 }
      updateDetent(animated: true)
    }
    selectTab(i)
  }
  private func selectTab(_ i: Int) {
    selectedTab = i
    for (k, b) in railButtons.enumerated() { b.isOn = k == i }
    titleLabel.text = EditorViewController.allTabs[i].title.uppercased()
    trashButton.isHidden = !EditorViewController.trashTabs.contains(EditorViewController.allTabs[i].id)
    if railButtons.indices.contains(i) { rail.scrollRectToVisible(railButtons[i].frame.insetBy(dx: -30, dy: -30), animated: true) }
    lastPanel = ""; scroll.setContentOffset(.zero, animated: false); refreshPanel(force: true)
  }
  private func setupPanel() {
    form.translatesAutoresizingMaskIntoConstraints = false; scroll.addSubview(form); scroll.keyboardDismissMode = .interactive
    status.font = .monospacedSystemFont(ofSize: 10, weight: .regular); status.textColor = .white; status.backgroundColor = UIColor.black.withAlphaComponent(0.45)
    status.layer.cornerRadius = 6; status.clipsToBounds = true
    titleLabel.font = .systemFont(ofSize: 11, weight: .semibold); titleLabel.textColor = .secondaryLabel
    trashButton.setImage(UIImage(systemName: "trash"), for: .normal); trashButton.tintColor = .systemRed; trashButton.translatesAutoresizingMaskIntoConstraints = false; trashButton.isHidden = true
    trashButton.accessibilityLabel = "Delete selected"
    trashButton.addAction(UIAction { [weak self] _ in self?.act("edit.delete") }, for: .touchUpInside)   // undoable (Edit > Undo)
    buildRail()
  }
  private func setupToolbar() {
    for bar in [toolsBar, actionsBar] { bar.axis = .horizontal; bar.spacing = 2; bar.translatesAutoresizingMaskIntoConstraints = false }
    toolsBar.addArrangedSubview(iconButton("chevron.left") { [weak self] in self?.closeProject() })   // back to the project list (autosaves)
    for (t, sym) in [("select", "cursorarrow"), ("move", "arrow.up.and.down.and.arrow.left.and.right"), ("rotate", "arrow.triangle.2.circlepath"), ("scale", "arrow.up.left.and.arrow.down.right")] {
      let b = iconButton(sym) { [weak self] in _ = self?.bridge.perform("tool.set", args: toJSON(["tool": t])) }
      toolButtons[t] = b; toolsBar.addArrangedSubview(b)
    }
    let globe = iconButton("globe") { [weak self] in
      let cur = parseJSON(self?.bridge.panelJSON("toolbar") ?? "").str("space"); _ = self?.bridge.perform("space.set", args: toJSON(["space": cur == "global" ? "local" : "global"])) }
    spaceButton = globe; toolsBar.addArrangedSubview(globe)
    let play = iconButton("play.fill") { [weak self] in self?.togglePlay() }
    playButton = play; actionsBar.addArrangedSubview(play)
    actionsBar.addArrangedSubview(iconButton("arrow.uturn.backward") { [weak self] in _ = self?.bridge.perform("edit.undo", args: "{}") })
    actionsBar.addArrangedSubview(iconButton("arrow.uturn.forward") { [weak self] in _ = self?.bridge.perform("edit.redo", args: "{}") })
    let menuButton = iconButton("line.3.horizontal") {}; menuButton.showsMenuAsPrimaryAction = true
    menuButton.menu = UIMenu(children: [UIDeferredMenuElement.uncached { [weak self] done in done(self?.buildMenus() ?? []) }])
    actionsBar.addArrangedSubview(menuButton)
    for (pill, bar) in [(toolsPill, toolsBar), (actionsPill, actionsBar)] {
      pill.overrideUserInterfaceStyle = .dark; pill.layer.cornerRadius = 12; pill.clipsToBounds = true; pill.contentView.addSubview(bar)
      NSLayoutConstraint.activate([bar.topAnchor.constraint(equalTo: pill.contentView.topAnchor, constant: 2), bar.bottomAnchor.constraint(equalTo: pill.contentView.bottomAnchor, constant: -2),
        bar.leadingAnchor.constraint(equalTo: pill.contentView.leadingAnchor, constant: 4), bar.trailingAnchor.constraint(equalTo: pill.contentView.trailingAnchor, constant: -4)])
    }
  }
  private func iconButton(_ symbol: String, _ action: @escaping () -> Void) -> BoxButton {
    let b = BoxButton(type: .system); b.style(onDark: true); b.setImage(UIImage(systemName: symbol), for: .normal)
    b.widthAnchor.constraint(equalToConstant: 38).isActive = true; b.heightAnchor.constraint(equalToConstant: 34).isActive = true
    b.addAction(UIAction { _ in action() }, for: .touchUpInside); return b
  }
  /// Menus come from Editor::menus() (File/Edit/Create/Play/View); actions that need a file picker are intercepted here.
  private func buildMenus() -> [UIMenuElement] {
    guard let arr = try? JSONSerialization.jsonObject(with: Data(bridge.menusJSON().utf8)) as? [JSONObject] else { return [] }
    return arr.map { m in
      UIMenu(title: m.str("menu"), children: m.arr("items").map { it in
        let id = it.str("id"); let a = UIAction(title: it.str("label"), attributes: it.bool("enabled") ? [] : .disabled) { [weak self] _ in self?.run(id) }; return a })
    }
  }
  /// FBX export of the selected model (mesh + skeleton + skin + every clip incl. the shared library) -> share sheet (Files / AirDrop / other apps).
  private func exportFBX() {
    let r = bridge.perform("model.exportFBX", args: "{}") ?? ""; report(r)
    guard let path = parseJSON(r)["path"] as? String else { return }
    let vc = UIActivityViewController(activityItems: [URL(fileURLWithPath: path)], applicationActivities: nil)
    vc.popoverPresentationController?.sourceView = view; vc.popoverPresentationController?.sourceRect = CGRect(x: view.bounds.midX, y: view.bounds.midY, width: 1, height: 1)
    present(vc, animated: true)
  }
  private func run(_ action: String) {
    if action == "model.exportFBX" { exportFBX(); return }
    if action == "model.import" || action == "anim.importCharacter" || action == "anim.addToLibrary" { pickModel(action: action); return }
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
  private var pickAction = "model.import"   // what to do with the picked file (import as model / import as character / add its clips to the library)
  private func pickModel(action: String = "model.import") {
    pickAction = action
    var types: [UTType] = [.data]; for e in ["glb", "gltf", "obj"] { if let t = UTType(filenameExtension: e) { types.append(t) } }
    let p = UIDocumentPickerViewController(forOpeningContentTypes: types, asCopy: true); p.delegate = self; present(p, animated: true)
  }
  func documentPicker(_ controller: UIDocumentPickerViewController, didPickDocumentsAt urls: [URL]) {
    for u in urls { report(bridge.perform(pickAction, args: toJSON(["path": u.path]))) }   // asCopy: the file lives in our sandbox temp dir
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
  @objc private func onTap(_ g: UITapGestureRecognizer) { if playMode { return }; bridge.tap(at: px(g.location(in: mtk)), additive: false) }
  @objc private func onDrag(_ g: UIPanGestureRecognizer) {
    if playMode && bridge.playerActive() {            // one finger = look around (the joystick and buttons are separate views)
      let p = g.location(in: mtk)
      if g.state == .began { lookLast = p } else if g.state == .changed { bridge.playerLookDX(Float(p.x - lookLast.x), dy: Float(p.y - lookLast.y)); lookLast = p }
      return
    }
    let p = px(g.location(in: mtk))
    switch g.state {
    case .began: dragGrabbed = bridge.dragBegin(at: p); lastPan = p
    case .changed: bridge.dragMove(at: p, delta: CGPoint(x: p.x - lastPan.x, y: p.y - lastPan.y)); lastPan = p
    case .ended, .cancelled, .failed: bridge.dragEnd(); dragGrabbed = false
    default: break
    }
  }
  @objc private func onTwoPan(_ g: UIPanGestureRecognizer) {
    if playMode && bridge.playerActive() { return }
    let t = g.translation(in: mtk); g.setTranslation(.zero, in: mtk); let s = Float(mtk.contentScaleFactor); bridge.panDX(Float(t.x) * s, dy: Float(t.y) * s)
  }
  @objc private func onPinch(_ g: UIPinchGestureRecognizer) {
    if playMode && bridge.playerActive() { bridge.playerZoom(Float(g.scale)) } else { bridge.pinch(Float(g.scale)) }
    g.scale = 1
  }

  // MARK: MTKViewDelegate
  func mtkView(_ view: MTKView, drawableSizeWillChange size: CGSize) { bridge.drawableSizeWillChange(size) }
  func draw(in view: MTKView) {
    let now = CACurrentMediaTime(); let dt = Float(now - lastTime); lastTime = now
    if dt > 0 { fps = fps * 0.95 + (1.0 / Double(dt)) * 0.05 }
    bridge.frame(withDeltaTime: dt)
    if now - lastRefresh > 0.1 { lastRefresh = now; refreshPanel(force: false) }   // UI refresh at 10 Hz, only rebuilt when the JSON changed
  }

  // MARK: panels
  private var isEditingField: Bool { form.arrangedSubviews.contains { ($0 as? UIStackView)?.arrangedSubviews.contains { $0.isFirstResponder } ?? false } }
  private func refreshPanel(force: Bool) {
    let st = parseJSON(bridge.panelJSON("status"))
    status.text = " \(projectURL.lastPathComponent) · objects \(Int(st.num("objects"))) · selected \(Int(st.num("selected"))) · \(st.str("scene"))\(st.bool("dirty") ? " •" : "") · draws \(Int(st.num("drawCalls"))) · errors \(Int(st.num("errors"))) warnings \(Int(st.num("warnings"))) "
    let tb = parseJSON(bridge.panelJSON("toolbar")); let curTool = tb.str("tool"); for (t, b) in toolButtons { b.isOn = t == curTool }
    spaceButton?.isOn = tb.str("space") == "global"; playButton?.isOn = st.bool("playing")
    setPlayMode(st.bool("playing"))
    if playMode {
      overlay.configure(hasPlayer: st.bool("player"), camera: st.str("playerCamera"))
      if hudOn { overlay.setHUD(hudText(st)) }
      gameHud.setValues(parseJSON(bridge.panelJSON("hudLayout")))
      return
    }
    let id = tabIds[selectedTab]; let json = bridge.panelJSON(id) ?? ""
    if !EditorViewController.dedicatedPanels.contains(id) { updateLive(id, json); return }   // buttons are built once; only values / graph refresh (a rebuild at 10 Hz swallowed taps)
    if !force && (json == lastPanel || isEditingField) { return }
    liveId = nil; lastPanel = json; let p = parseJSON(json); form.clear()
    switch id {
    case "hierarchy": buildHierarchy(p)
    case "inspector": buildInspector(p)
    case "assets": buildAssets(p)
    case "materials": buildMaterials(p)
    case "scene": buildScene(p)
    case "physics": buildPhysics(p)
    case "console": buildConsole(p)
    default: break
    }
  }
  static let trashTabs: Set<String> = ["terrain", "vegetation", "water", "particles", "environment", "audio"]   // tabs that add objects: a trash button deletes the selection
  static let dedicatedPanels: Set<String> = ["hierarchy", "inspector", "assets", "materials", "scene", "physics", "console"]
  private var liveId: String?; private var liveButtons: [(QuickAction, BoxButton)] = []
  private let liveRows = PropertyForm(); private let liveGraph = PerfGraph(); private let liveSummary = UILabel()
  /// Remaining panels: quick-action buttons (GenericPanels.quick) built ONCE per tab, then every tick only the values below them, the graph and the
  /// on/off state of the buttons are refreshed in place, so a tap is never lost to a rebuild.
  private func updateLive(_ id: String, _ json: String) {
    let p = parseJSON(json)
    if liveId != id || form.arrangedSubviews.isEmpty {
      form.clear(); liveId = id; liveButtons = []
      let graphed = id == "performance" || id == "profiler"
      if graphed { liveSummary.font = .monospacedDigitSystemFont(ofSize: 12, weight: .medium); liveSummary.numberOfLines = 0; form.addArrangedSubview(liveSummary); form.addArrangedSubview(liveGraph) }
      for q in GenericPanels.quick(id) {
        let b = form.button(q.title) { [weak self] in
          guard let self = self else { return }
          if let key = q.askKey { self.promptName(q.title, q.placeholder) { v in var a = q.args; a[key] = q.askNumber ? (Double(v) ?? 0) : v; self.act(q.action, a) } }
          else { self.act(q.action, q.args) }
        }
        if let bb = b as? BoxButton { liveButtons.append((q, bb)) }
      }
      if id == "animation" {
        let chars = (p["bundledCharacters"] as? [Any] ?? []).compactMap { $0 as? String }
        if !chars.isEmpty { form.header("Bundled characters (tap to add to the scene)") }
        for c in chars { _ = form.button("＋ " + c.replacingOccurrences(of: ".glb", with: "")) { [weak self] in self?.act("anim.importBundled", ["name": c]) } }
        form.note("Animation library: every clip below plays on any character with a Mixamo skeleton. Select a character with an Animator to see its own clips.")
      }
      if let n = GenericPanels.note(id) { form.note(n) }
      form.addArrangedSubview(liveRows)
    }
    if let h = p["history"] as? [Any] {
      let s = h.compactMap { ($0 as? NSNumber)?.doubleValue }; let g = (p["gpuHistory"] as? [Any] ?? []).compactMap { ($0 as? NSNumber)?.doubleValue }; liveGraph.set(s, gpu: g)
      let recent = s.suffix(30); let avg = recent.isEmpty ? 0 : recent.reduce(0, +) / Double(recent.count)
      let worst = recent.max() ?? 0
      let gr = g.suffix(30).filter { $0 > 0 }; let gavg = gr.isEmpty ? 0 : gr.reduce(0, +) / Double(gr.count)
      liveSummary.text = String(format: "avg %.1f ms (%.0f fps) · worst %.1f ms · GPU %.1f ms · %@\nlast 30 frames · blue line = GPU time", avg, avg > 0 ? 1000 / avg : 0, worst, gavg, thermalText())
      liveSummary.textColor = avg <= 17.5 ? .systemGreen : (avg <= 34 ? .systemOrange : .systemRed)
    }
    for (q, b) in liveButtons { b.isOn = GenericPanels.isActive(q, p) }
    liveRows.clear()
    if p.bool("ok") == false, !p.str("error").isEmpty { liveRows.note(p.str("error"), color: .systemRed) }
    GenericPanels.render(p, into: liveRows)
  }
  private func act(_ a: String, _ args: JSONObject = [:]) {
    if a == "model.exportFBX" { exportFBX(); return }
    if a == "anim.importCharacter" || a == "anim.addToLibrary" { pickModel(action: a); return }   // these need a file: open the picker first
    report(bridge.perform(a, args: toJSON(args))); refreshPanel(force: false)   // show the result at once
  }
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
    // Texture size limit for imported models (a 4K Meshy model carries 3 x 4096² maps = ~190 MB of RAM): bigger images are shrunk when the model loads.
    let lim = Int(p.num("textureLimit")); form.header("Model textures: " + (lim == 0 ? "no limit (4K+ kept)" : "max \(lim) px"))
    for (t, v) in [("Limit 1K (1024)", 1024), ("Limit 2K (2048)", 2048), ("Limit 4K (4096)", 4096), ("No limit", 0)] {
      _ = form.button((lim == v ? "✓ " : "") + t) { [weak self] in UserDefaults.standard.set(v, forKey: "nexus.textureLimit"); self?.act("assets.textureLimit", ["size": v]) }
    }
    form.note("Applies to models loaded from now on: after changing it, reopen the project so models already loaded are decoded again.")
    for m in p.arr("missing") { form.note("MISSING \(m.str("kind")): \(m.str("path")) (used by \(m.str("usedByName")))", color: .systemRed) }
    // Grouped by kind (models, scenes, materials, the rest) and sorted by file name; one line per asset (name truncated in the middle) so rows never overlap.
    let order = ["model", "scene", "material"]; let titles = ["model": "Models", "scene": "Scenes", "material": "Materials"]; let icons = ["model": "🧊", "scene": "🎬", "material": "🎨"]
    let assets = p.arr("assets"); let kinds = Set(assets.map { $0.str("kind") })
    for kind in order + kinds.subtracting(order).sorted() where kinds.contains(kind) {
      let items = assets.filter { $0.str("kind") == kind }.sorted { ($0.str("path") as NSString).lastPathComponent.localizedCaseInsensitiveCompare(($1.str("path") as NSString).lastPathComponent) == .orderedAscending }
      form.header("\(titles[kind] ?? kind.capitalized) (\(items.count))")
      for a in items {
        let path = a.str("path"); let name = (path as NSString).lastPathComponent; let used = Int(a.num("usedBy"))
        let b = form.button("\(icons[kind] ?? "📄")  \(name)" + (used > 0 ? "   ·  used \(used)×" : "")) { [weak self] in
          if kind == "model" { self?.act("model.add", ["path": path]) } else if kind == "scene" { self?.act("scene.load", ["path": path]) }
          else if kind == "material" { self?.act("material.assign", ["id": (parseJSON(self?.bridge.panelJSON("inspector") ?? "")["id"] as? NSNumber) ?? 0, "path": path]) } }
        b.titleLabel?.font = .systemFont(ofSize: 13); b.titleLabel?.numberOfLines = 1; b.titleLabel?.lineBreakMode = .byTruncatingMiddle
        b.heightAnchor.constraint(equalToConstant: 42).isActive = true; b.accessibilityLabel = path
      }
    }
    form.note("Tap: model → add to scene · scene → open · material → assign to selection.")
  }
  private func buildMaterials(_ p: JSONObject) {
    let oid = p["objectId"] as? NSNumber ?? 0
    _ = form.button("New material (assign to selection)") { [weak self] in 
      guard let self = self else { return }
      let r = parseJSON(self.bridge.perform("material.create", args: toJSON(["name": "Material"])))
      if r.bool("ok"), oid != 0 { self.act("material.assign", ["id": oid, "path": r.str("path")]) } else { self.report(toJSON(r)) } }
    _ = form.button("Glass (see-through) → assign to selection") { [weak self] in self?.act("material.glass", ["id": oid]) }
    for m in p.arr("materials") {
      let path = m.str("path"); form.header("\(m.str("source")): \(path)\(m.bool("dirty") ? " •" : "")")
      if m.bool("missing") { form.note("Material file missing", color: .systemRed); continue }
      for pr in m.arr("params") { var q = pr; q["key"] = "mat|\(path)|\(pr.str("key"))"; form.addProperty(q) }
      _ = form.button("Save material") { [weak self] in self?.act("material.save", ["path": path]) }
    }
    for im in p.arr("importedMaterials") {
      _ = form.button("Imported #\(Int(im.num("index"))) \(im.str("name")) → create editable .nxmat\(im.bool("overridden") ? " (overridden)" : "")") { [weak self] in self?.act("material.fromImported", ["id": oid, "index": im["index"] ?? 0]) }
      _ = form.button("   ↳ make #\(Int(im.num("index"))) glass (transparent)") { [weak self] in self?.act("material.glass", ["id": oid, "index": im["index"] ?? 0]) }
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
    } else {
      _ = form.button("▶ Play (joystick + camera when a Player object exists)") { [weak self] in self?.act("play.start") }
      _ = form.button("Set selected object as Player") { [weak self] in
        guard let self = self else { return }
        let sel = (parseJSON(self.bridge.panelJSON("inspector"))["id"] as? NSNumber) ?? 0
        if sel == 0 { self.form.note("Select your character first (Hierarchy tab).", color: .systemOrange) } else { self.act("component.add", ["id": sel, "component": "Player"]) } }
      _ = form.button("Fit selected object's collider to its model") { [weak self] in
        guard let self = self else { return }
        let sel = (parseJSON(self.bridge.panelJSON("inspector"))["id"] as? NSNumber) ?? 0
        if sel == 0 { self.form.note("Select the object first (Hierarchy tab).", color: .systemOrange) } else { self.act("physics.fitCollider", ["id": sel]) } }
      form.note("Player: the origin can be anywhere (the capsule is fitted to the model bounds). Collider / Rigidbody on it are ignored while playing. Play hides the editor: left joystick moves, drag to look, CAM cycles 1st / 2nd / 3rd person.")
    }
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
