import UIKit
import MetalKit
// "Game mode" for projects created from the Madero Express template: title screen, then the scene is built / loaded, Play starts straight away and only the game
// UI is shown (native HUD, touch controls, pause menu). No editor chrome. The same C++ editor core drives everything through NXEditorBridge (actions `play.*`,
// `madero.*`, `hud.screen`, `performance.profile`; panels `status`, `hudLayout`). UNVERIFIED: compiled in CI only, never run on a device.
final class MaderoGameViewController: UIViewController, MTKViewDelegate, UIGestureRecognizerDelegate {
  var onClose: (() -> Void)?
  var onOpenEditor: (() -> Void)?
  /// `play.pause` also abandons the Madero shift today (Editor::maderoFrame is called with run=false while paused), so the pause menu is a "soft" pause
  /// (input zeroed, game keeps running) until the one-line C++ fix lands; flip this flag to freeze the game for real.
  static let realPause = false

  private let projectURL: URL
  private var bridge: NXEditorBridge?
  private let mtk = MTKView()
  private let titleView = MaderoTitleView()
  private let hud = GameHudView()
  private let controls = MaderoControlsView()
  private let pauseMenu = MaderoPauseMenu()
  private var booted = false, started = false, closing = false
  private var lastTime = CACurrentMediaTime(), lastHud = 0.0, lastEvents = 0.0, lookLast = CGPoint.zero

  init(projectURL: URL) { self.projectURL = projectURL; super.init(nibName: nil, bundle: nil) }
  required init?(coder: NSCoder) { fatalError("use init(projectURL:)") }
  override var prefersStatusBarHidden: Bool { true }
  override var prefersHomeIndicatorAutoHidden: Bool { true }
  override var supportedInterfaceOrientations: UIInterfaceOrientationMask { .allButUpsideDown }

  // MARK: lifecycle
  override func viewDidLoad() {
    super.viewDidLoad(); view.backgroundColor = .black
    mtk.device = MTLCreateSystemDefaultDevice(); mtk.preferredFramesPerSecond = 60; mtk.isPaused = true
    mtk.frame = view.bounds; mtk.autoresizingMask = [.flexibleWidth, .flexibleHeight]; view.addSubview(mtk)
    let layers: [UIView] = [controls, hud, pauseMenu, titleView]
    for v in layers { v.frame = view.bounds; v.autoresizingMask = [.flexibleWidth, .flexibleHeight]; view.addSubview(v) }
    hud.nativeMadero = true; hud.isHidden = true; controls.isHidden = true; pauseMenu.isHidden = true
    wireUI(); setupGestures()
    NotificationCenter.default.addObserver(self, selector: #selector(appWentToBackground), name: UIApplication.didEnterBackgroundNotification, object: nil)
  }
  override func viewDidAppear(_ animated: Bool) {
    super.viewDidAppear(animated)
    if booted { return }
    DispatchQueue.main.asyncAfter(deadline: .now() + 0.3) { [weak self] in self?.boot() }   // let the title screen render before the (blocking) scene build
  }
  private func wireUI() {
    titleView.onPlay = { [weak self] in self?.startGame() }
    titleView.onBack = { [weak self] in self?.exitGame(openEditor: false) }
    hud.onAction = { [weak self] a, args in self?.hudAction(a, args) }
    hud.onModalChange = { [weak self] open in self?.modalChanged(open) }
    controls.onMove = { [weak self] x, y in self?.bridge?.playerMoveX(x, y: y) }
    controls.onJump = { [weak self] in self?.bridge?.playerJump() }
    controls.onInteract = { [weak self] in self?.acceptFirstOrder() }
    controls.onOrders = { [weak self] in self?.showScreen("madero.board") }
    controls.onMate = { [weak self] in self?.simpleAction("madero.mate.use") }
    controls.onBike = { [weak self] in self?.simpleAction("madero.bike.toggle") }
    controls.onPause = { [weak self] in self?.showPause() }
    pauseMenu.onResume = { [weak self] in self?.resume() }
    pauseMenu.onShop = { [weak self] in self?.resume(); self?.showScreen("madero.shop") }
    pauseMenu.onCollection = { [weak self] in self?.resume(); self?.showScreen("madero.collection") }
    pauseMenu.onQuality = { [weak self] p in UserDefaults.standard.set(p, forKey: "madero.quality"); self?.applyQuality() }
    pauseMenu.onEditor = { [weak self] in self?.confirm("¿Abrir en el editor?", "Se abandona la jornada en curso.", "Abrir") { self?.exitGame(openEditor: true) } }
    pauseMenu.onExit = { [weak self] in self?.confirm("¿Salir a proyectos?", "Se abandona la jornada en curso (la plata ganada se guarda).", "Salir") { self?.exitGame(openEditor: false) } }
    pauseMenu.setQuality(UserDefaults.standard.string(forKey: "madero.quality") ?? "balanced")
  }

  // MARK: bridge helpers
  private func call(_ action: String, _ args: JSONObject = [:]) -> JSONObject {
    guard let b = bridge else { return [:] }
    let s: String = b.perform(action, args: toJSON(args)); return parseJSON(s)
  }
  private func panel(_ id: String) -> JSONObject {
    guard let b = bridge else { return [:] }
    let s: String = b.panelJSON(id); return parseJSON(s)
  }
  private func alert(_ message: String) {
    let a = UIAlertController(title: "Madero Express", message: message, preferredStyle: .alert); a.addAction(UIAlertAction(title: "OK", style: .default)); present(a, animated: true)
  }
  private func confirm(_ title: String, _ message: String, _ ok: String, _ done: @escaping () -> Void) {
    let a = UIAlertController(title: title, message: message, preferredStyle: .alert)
    a.addAction(UIAlertAction(title: "Cancelar", style: .cancel)); a.addAction(UIAlertAction(title: ok, style: .destructive) { _ in done() }); present(a, animated: true)
  }

  // MARK: boot (build or load the scene) and start
  private func boot() {
    if booted || closing { return }; booted = true
    guard let b = NXEditorBridge(view: mtk, projectPath: projectURL.path) else { titleView.setError("No se pudo iniciar Metal en este dispositivo."); return }
    bridge = b; mtk.delegate = self
    let meta = ProjectStore.meta(projectURL); var built = false
    if meta["template"] as? String == "madero" {
      let r = call("template.madero")
      if r.bool("ok") {
        built = true; _ = call("scene.save")
        ProjectStore.updateMeta(projectURL, ["template": "", "kind": "madero"])
      } else { titleView.setError("No se pudo crear el mapa: " + r.str("error")); mtk.isPaused = false; return }
    } else if let rel = ProjectStore.sceneToResume(projectURL) {
      built = call("scene.load", ["path": rel]).bool("ok")
    }
    if !built {   // no usable scene: build the starter map again
      let r = call("template.madero")
      if !r.bool("ok") { titleView.setError("No se pudo cargar el mapa: " + r.str("error")); mtk.isPaused = false; return }
      _ = call("scene.save")
    }
    let path = panel("scene").str("path"); var kv: JSONObject = ["kind": "madero"]; if !path.isEmpty { kv["lastScene"] = path }
    ProjectStore.updateMeta(projectURL, kv)
    mtk.isPaused = false; titleView.setReady()
  }
  private func startGame() {
    if started || bridge == nil || closing { return }
    let r = call("play.start")
    if !r.bool("ok") { alert(r.str("error").isEmpty ? "No se pudo empezar a jugar." : r.str("error")); return }
    if !panel("status").bool("player") { _ = call("play.stop"); alert("Este mapa no tiene un objeto Jugador. Abrilo en el editor."); return }
    started = true; applyQuality(); UIApplication.shared.isIdleTimerDisabled = true
    hud.isHidden = false; controls.isHidden = false; controls.setActive(true)
    UIView.animate(withDuration: 0.5, animations: { self.titleView.alpha = 0 }) { _ in self.titleView.isHidden = true }
  }
  private func applyQuality() {
    let p = UserDefaults.standard.string(forKey: "madero.quality") ?? "balanced"; _ = call("performance.profile", ["profile": p])
  }

  // MARK: pause / resume / exit
  private func setGamePaused(_ p: Bool) {
    guard MaderoGameViewController.realPause else { return }
    let st = panel("status"); if st.bool("playing") && st.bool("paused") != p { _ = call("play.pause") }
  }
  private func showPause() {
    if !started || closing || !pauseMenu.isHidden { return }
    controls.reset(); bridge?.playerMoveX(0, y: 0); setGamePaused(true)
    pauseMenu.setQuality(UserDefaults.standard.string(forKey: "madero.quality") ?? "balanced")
    pauseMenu.alpha = 0; pauseMenu.isHidden = false; UIView.animate(withDuration: 0.15) { self.pauseMenu.alpha = 1 }
    controls.setActive(false)
  }
  private func resume() {
    if !pauseMenu.isHidden { pauseMenu.isHidden = true }
    if !panel("status").bool("playing") { _ = call("play.start"); applyQuality() }
    setGamePaused(hud.modalOpen); controls.setActive(!hud.modalOpen)
  }
  private func modalChanged(_ open: Bool) {
    if open { controls.setActive(false); bridge?.playerMoveX(0, y: 0); setGamePaused(true) }
    else if pauseMenu.isHidden { controls.setActive(true); setGamePaused(false) }
  }
  private func exitGame(openEditor: Bool) {
    if closing { return }; closing = true
    if started { _ = call("madero.save"); _ = call("play.stop") }
    ProjectStore.updateMeta(projectURL, ["opened": Date().timeIntervalSince1970])
    mtk.isPaused = true; mtk.delegate = nil; view.isUserInteractionEnabled = false
    UIApplication.shared.isIdleTimerDisabled = false
    NotificationCenter.default.removeObserver(self)
    let b = bridge   // released only after the dismissal finished (no frame / gesture can touch the engine any more)
    dismiss(animated: true) { [onClose, onOpenEditor] in
      b?.shutdown(); onClose?(); if openEditor { onOpenEditor?() }
    }
  }
  @objc private func appWentToBackground() { if started && !closing { _ = call("madero.save"); showPause() } }

  // MARK: actions
  private func showScreen(_ id: String) { hudAction("hud.screen", ["id": id, "value": true]) }
  private func simpleAction(_ a: String) { hudAction(a, [:]) }
  private func hudAction(_ a: String, _ args: JSONObject) {
    let r = call(a, args)
    if !r.bool("ok") && !r.str("error").isEmpty { hud.flash(r.str("error")) }
    refreshHud()
  }
  private func acceptFirstOrder() {
    let r = call("madero.accept", ["slot": 1])
    if r.bool("ok") { MaderoHaptics.impact(.medium) } else { hud.flash(r.str("error").isEmpty ? "No hay pedidos para aceptar" : r.str("error")) }
    refreshHud()
  }
  private func refreshHud() {
    if !started || closing { return }
    let st = panel("status")
    if !st.bool("playing") { if pauseMenu.isHidden { showPause() }; return }   // Play ended by itself: offer Reanudar (play.start)
    let layout = panel("hudLayout"); hud.setValues(layout)
    let offer = layout.obj("values").str("offer1"); controls.setOfferAvailable(!offer.isEmpty && !offer.hasPrefix("No hay"))
  }
  private func pollEvents() {
    var seen = Set<String>()
    for e in call("madero.events").arr("events") { let k = e.str("kind"); if !seen.contains(k) { seen.insert(k); MaderoHaptics.handle(k) } }
  }

  // MARK: gestures (one finger = look around; the joystick and buttons are separate views above the viewport)
  private func setupGestures() {
    let one = UIPanGestureRecognizer(target: self, action: #selector(onLook(_:))); one.maximumNumberOfTouches = 1; mtk.addGestureRecognizer(one)
    let pinch = UIPinchGestureRecognizer(target: self, action: #selector(onPinch(_:))); pinch.delegate = self; mtk.addGestureRecognizer(pinch)
  }
  func gestureRecognizer(_ a: UIGestureRecognizer, shouldRecognizeSimultaneouslyWith b: UIGestureRecognizer) -> Bool { true }
  private var inputOpen: Bool { started && !closing && pauseMenu.isHidden && !hud.modalOpen }
  @objc private func onLook(_ g: UIPanGestureRecognizer) {
    guard inputOpen, let b = bridge, b.playerActive() else { return }
    let p = g.location(in: mtk)
    if g.state == .began { lookLast = p } else if g.state == .changed { b.playerLookDX(Float(p.x - lookLast.x), dy: Float(p.y - lookLast.y)); lookLast = p }
  }
  @objc private func onPinch(_ g: UIPinchGestureRecognizer) {
    if inputOpen, let b = bridge, b.playerActive() { b.playerZoom(Float(g.scale)) }
    g.scale = 1
  }

  // MARK: MTKViewDelegate
  func mtkView(_ view: MTKView, drawableSizeWillChange size: CGSize) { bridge?.drawableSizeWillChange(size) }
  func draw(in view: MTKView) {
    guard let b = bridge, !closing else { return }
    let now = CACurrentMediaTime(); let dt = Float(now - lastTime); lastTime = now
    b.frame(withDeltaTime: dt)
    if started && now - lastHud > 0.066 { lastHud = now; refreshHud() }          // HUD ~15 Hz
    if started && now - lastEvents > 0.25 { lastEvents = now; pollEvents() }     // haptics for pickup / delivery / ...
  }
}
