import UIKit
import MetalKit
// "Game mode" of Madero Royale (G06), modelled on MaderoGameViewController: lobby card -> arena scene built / loaded -> `play.start` -> `royale.match.start` -> HUD + touch
// controls -> results screen. Everything goes through NXEditorBridge: actions `template.royale`, `scene.load`, `play.start`, `play.stop`, `royale.match.*`, `royale.fire` ...
// and `royale.match.status` (the royale.status json, see docs/ROYALE_DESIGN.md). UNVERIFIED: written without a Swift compiler; compiled in CI only, never run on a device.

/// Minimal lobby card (title, status line, Jugar / Volver).
final class RoyaleLobbyView: UIView {
  var onPlay: (() -> Void)?
  var onBack: (() -> Void)?
  private let titleL = MX.label(34, .heavy, MX.gold)
  private let statusL = MX.label(15, .semibold, UIColor(white: 1, alpha: 0.85))
  private let playB = UIButton(type: .system)
  private let backB = UIButton(type: .system)
  override init(frame: CGRect) {
    super.init(frame: frame); backgroundColor = UIColor(red: 0.05, green: 0.07, blue: 0.16, alpha: 1)
    titleL.text = "MADERO ROYALE"; titleL.textAlignment = .center; titleL.adjustsFontSizeToFitWidth = true; titleL.minimumScaleFactor = 0.6
    statusL.textAlignment = .center; statusL.numberOfLines = 2; statusL.text = "Cargando el mapa…"
    playB.setTitle("Cargando…", for: .normal); playB.isEnabled = false; playB.alpha = 0.45
    backB.setTitle("Volver", for: .normal)
    for b in [playB, backB] { b.titleLabel?.font = UIFont.systemFont(ofSize: 19, weight: .bold); b.setTitleColor(.white, for: .normal); b.layer.cornerRadius = 14; b.layer.cornerCurve = .continuous }
    playB.backgroundColor = MX.green; backB.backgroundColor = UIColor(white: 1, alpha: 0.16)
    playB.addTarget(self, action: #selector(tapPlay), for: .touchUpInside); backB.addTarget(self, action: #selector(tapBack), for: .touchUpInside)
    playB.accessibilityLabel = "Jugar"; backB.accessibilityLabel = "Volver"
    for v in [titleL, statusL, playB, backB] as [UIView] { addSubview(v) }
  }
  required init?(coder: NSCoder) { fatalError("not used") }
  @objc private func tapPlay() { onPlay?() }
  @objc private func tapBack() { onBack?() }
  func setReady() { statusL.text = "Tirate en paracaídas, juntá armas y quedate último en pie"; playB.isEnabled = true; playB.alpha = 1; playB.setTitle("Jugar", for: .normal) }
  func setError(_ text: String) { statusL.text = text; playB.isEnabled = false; playB.alpha = 0.45; playB.setTitle("Jugar", for: .normal) }
  override func layoutSubviews() {
    super.layoutSubviews()
    let W: CGFloat = bounds.width, H: CGFloat = bounds.height, g: UIEdgeInsets = safeAreaInsets
    let cw: CGFloat = min(360, W - g.left - g.right - 40); let x: CGFloat = (W - cw) / 2
    let top: CGFloat = max(g.top + 10, (H - 250) / 2)
    titleL.frame = CGRect(x: x, y: top, width: cw, height: 44); statusL.frame = CGRect(x: x, y: top + 54, width: cw, height: 44)
    playB.frame = CGRect(x: x, y: top + 112, width: cw, height: 56); backB.frame = CGRect(x: x, y: top + 180, width: cw, height: 48)
  }
}

final class RoyaleGameViewController: UIViewController, MTKViewDelegate, UIGestureRecognizerDelegate {
  var onClose: (() -> Void)?
  var onOpenEditor: (() -> Void)?
  /// `play.pause` may also end the match (Editor::royaleFrame is called with run=false while paused). Until that is verified the pause menu is "soft":
  /// input is zeroed and the menu is shown but the match keeps running. Flip to true to freeze the game for real.
  static let realPause = false

  private let projectURL: URL
  private var bridge: NXEditorBridge?
  private let mtk = MTKView()
  private let lobby = RoyaleLobbyView()
  private let hud = RoyaleHudView()
  private let controls = RoyaleControlsView()
  private let pauseMenu = MaderoPauseMenu()
  private var booted = false, started = false, closing = false, matchRunning = false
  private var lastTime = CACurrentMediaTime(), lastHud = 0.0, lookLast = CGPoint.zero
  private var status: JSONObject = [:]
  private var matchSeed: UInt32 = 1

  init(projectURL: URL) { self.projectURL = projectURL; super.init(nibName: nil, bundle: nil) }
  required init?(coder: NSCoder) { fatalError("use init(projectURL:)") }
  override var prefersStatusBarHidden: Bool { true }
  override var prefersHomeIndicatorAutoHidden: Bool { true }
  override var supportedInterfaceOrientations: UIInterfaceOrientationMask { .landscape }

  // MARK: lifecycle
  override func viewDidLoad() {
    super.viewDidLoad(); view.backgroundColor = .black
    mtk.device = MTLCreateSystemDefaultDevice(); mtk.preferredFramesPerSecond = 60; mtk.isPaused = true
    mtk.frame = view.bounds; mtk.autoresizingMask = [.flexibleWidth, .flexibleHeight]; view.addSubview(mtk)
    let layers: [UIView] = [controls, hud, pauseMenu, lobby]
    for v in layers { v.frame = view.bounds; v.autoresizingMask = [.flexibleWidth, .flexibleHeight]; view.addSubview(v) }
    hud.isHidden = true; controls.isHidden = true; pauseMenu.isHidden = true
    wireUI(); setupGestures()
    NotificationCenter.default.addObserver(self, selector: #selector(appWentToBackground), name: UIApplication.didEnterBackgroundNotification, object: nil)
  }
  override func viewDidAppear(_ animated: Bool) {
    super.viewDidAppear(animated)
    if booted { return }
    DispatchQueue.main.asyncAfter(deadline: .now() + 0.3) { [weak self] in self?.boot() }
  }
  private func wireUI() {
    lobby.onPlay = { [weak self] in self?.startGame() }
    lobby.onBack = { [weak self] in self?.exitGame(openEditor: false) }
    hud.onAction = { [weak self] a, args in self?.forward(a, args) }
    hud.onResultAgain = { [weak self] in self?.playAgain() }
    hud.onResultExit = { [weak self] in self?.exitGame(openEditor: false) }
    controls.onMove = { [weak self] x, y in self?.bridge?.playerMoveX(x, y: y) }
    controls.onFire = { [weak self] down in self?.simple("royale.fire", ["down": down]) }
    controls.onAim = { [weak self] on in self?.simple("royale.aim", ["on": on]) }
    controls.onReload = { [weak self] in self?.simple("royale.reload", [:]) }
    controls.onJump = { [weak self] in self?.jump() }
    controls.onCrouch = { [weak self] on in self?.simple("royale.crouch", ["on": on]) }
    controls.onSwap = { [weak self] in self?.swapWeapon() }
    controls.onUse = { [weak self] in self?.useNearest() }
    controls.onHeal = { [weak self] in self?.heal() }
    controls.onThrow = { [weak self] in self?.throwGadget() }
    controls.onPause = { [weak self] in self?.showPause() }
    pauseMenu.onResume = { [weak self] in self?.resume() }
    pauseMenu.onShop = { [weak self] in self?.resume() }
    pauseMenu.onCollection = { [weak self] in self?.resume() }
    pauseMenu.onQuality = { [weak self] p in UserDefaults.standard.set(p, forKey: "royale.quality"); self?.applyQuality() }
    pauseMenu.onEditor = { [weak self] in self?.confirm("¿Abrir en el editor?", "Se abandona la partida en curso.", "Abrir") { self?.exitGame(openEditor: true) } }
    pauseMenu.onExit = { [weak self] in self?.confirm("¿Salir de la partida?", "Perdés la partida en curso.", "Salir") { self?.exitGame(openEditor: false) } }
    pauseMenu.setQuality(UserDefaults.standard.string(forKey: "royale.quality") ?? "balanced")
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
  private func simple(_ action: String, _ args: JSONObject) {
    if !started || closing || !matchRunning { return }
    let r = call(action, args)
    if !r.bool("ok") && !r.str("error").isEmpty { hud.flash(r.str("error")) }
  }
  /// Actions raised by the HUD (action id + json string args).
  private func forward(_ action: String, _ args: String) {
    if !started || closing { return }
    let r = call(action, parseJSON(args))
    if !r.bool("ok") && !r.str("error").isEmpty { hud.flash(r.str("error")) }
  }
  private func alert(_ message: String) {
    let a = UIAlertController(title: "Madero Royale", message: message, preferredStyle: .alert); a.addAction(UIAlertAction(title: "OK", style: .default)); present(a, animated: true)
  }
  private func confirm(_ title: String, _ message: String, _ ok: String, _ done: @escaping () -> Void) {
    let a = UIAlertController(title: title, message: message, preferredStyle: .alert)
    a.addAction(UIAlertAction(title: "Cancelar", style: .cancel)); a.addAction(UIAlertAction(title: ok, style: .destructive) { _ in done() }); present(a, animated: true)
  }

  // MARK: boot / start / again
  private func boot() {
    if booted || closing { return }; booted = true
    guard let b = NXEditorBridge(view: mtk, projectPath: projectURL.path) else { lobby.setError("No se pudo iniciar Metal en este dispositivo."); return }
    bridge = b; mtk.delegate = self
    var built = false
    if let rel = ProjectStore.sceneToResume(projectURL) { built = call("scene.load", ["path": rel]).bool("ok") }
    if !built {
      let r = call("template.royale")
      if !r.bool("ok") { lobby.setError("No se pudo crear el mapa: " + r.str("error")); mtk.isPaused = false; return }
      _ = call("scene.save")
    }
    let path = panel("scene").str("path"); var kv: JSONObject = ["kind": "royale"]; if !path.isEmpty { kv["lastScene"] = path }
    ProjectStore.updateMeta(projectURL, kv)
    mtk.isPaused = false; lobby.setReady()
  }
  private func startGame() {
    if started || bridge == nil || closing { return }
    let r = call("play.start")
    if !r.bool("ok") { alert(r.str("error").isEmpty ? "No se pudo empezar a jugar." : r.str("error")); return }
    if !panel("status").bool("player") { _ = call("play.stop"); alert("Este mapa no tiene un objeto Jugador. Abrilo en el editor."); return }
    started = true; applyQuality(); UIApplication.shared.isIdleTimerDisabled = true
    if !startMatch() { _ = call("play.stop"); started = false; UIApplication.shared.isIdleTimerDisabled = false; return }
    hud.isHidden = false; controls.isHidden = false; controls.setActive(true)
    UIView.animate(withDuration: 0.5, animations: { self.lobby.alpha = 0 }) { _ in self.lobby.isHidden = true }
  }
  private func startMatch() -> Bool {
    matchSeed = matchSeed &* 1664525 &+ 1013904223 &+ UInt32(truncatingIfNeeded: Int(Date().timeIntervalSince1970))
    let r = call("royale.match.start", ["seed": Int(matchSeed & 0x7FFFFFFF), "bots": 29, "difficulty": 1, "squadSize": 1])
    if !r.bool("ok") { alert(r.str("error").isEmpty ? "No se pudo empezar la partida." : r.str("error")); return false }
    matchRunning = true; return true
  }
  private func playAgain() {
    if !started || closing { return }
    controls.reset(); _ = call("royale.match.stop"); matchRunning = false
    if startMatch() { controls.setActive(true); status = [:] }
  }
  private func applyQuality() {
    let p = UserDefaults.standard.string(forKey: "royale.quality") ?? "balanced"; _ = call("performance.profile", ["profile": p])
  }

  // MARK: player intents derived from the last status
  private var me: JSONObject { return status.obj("me") }
  private func jump() {
    let phase: String = status.str("phase"); let st: String = me.str("state")
    if phase == "plane" || st == "plane" || st == "falling" || st == "gliding" { simple("royale.jump", [:]) }
    else if let b = bridge, started, matchRunning { b.playerJump() }
  }
  private func swapWeapon() { let active: Int = Int(me.num("active")); simple("royale.switch", ["slot": active == 0 ? 1 : 0]) }
  private func useNearest() {
    let near: [JSONObject] = status.arr("nearby")
    if let first = near.first { simple("royale.pickup", ["index": Int(first.num("index"))]) } else { simple("royale.pickup", [:]) }
  }
  /// Uses the cheapest sensible heal: Venda when hp < 75, else Botiquín, else Mate (kind 2 = ItemKind::Heal, ref = heal type 0 venda / 1 botiquín / 2 mate).
  private func heal() {
    let h: JSONObject = me.obj("heal"); let hp: Double = me.num("hp")
    if h.num("venda") > 0 && hp < 75 { simple("royale.use", ["kind": 2, "ref": 0]) }
    else if h.num("botiquin") > 0 { simple("royale.use", ["kind": 2, "ref": 1]) }
    else if h.num("venda") > 0 { simple("royale.use", ["kind": 2, "ref": 0]) }
    else if h.num("mate") > 0 { simple("royale.use", ["kind": 2, "ref": 2]) }
    else { hud.flash("No tenés con qué curarte") }
  }
  private func throwGadget() {
    let g: JSONObject = me.obj("gadgets"); let keys: [String] = ["frag", "humo", "flash", "barrera"]
    for i in 0..<keys.count where g.num(keys[i]) > 0 { simple("royale.throw", ["gadget": i]); return }
    hud.flash("No tenés granadas")
  }

  // MARK: pause / exit
  private func setGamePaused(_ p: Bool) {
    guard RoyaleGameViewController.realPause else { return }
    let st = panel("status"); if st.bool("playing") && st.bool("paused") != p { _ = call("play.pause") }
  }
  private func showPause() {
    if !started || closing || !pauseMenu.isHidden { return }
    controls.reset(); bridge?.playerMoveX(0, y: 0); setGamePaused(true)
    pauseMenu.setQuality(UserDefaults.standard.string(forKey: "royale.quality") ?? "balanced")
    pauseMenu.alpha = 0; pauseMenu.isHidden = false; UIView.animate(withDuration: 0.15) { self.pauseMenu.alpha = 1 }
    controls.setActive(false)
  }
  private func resume() {
    if !pauseMenu.isHidden { pauseMenu.isHidden = true }
    setGamePaused(false); controls.setActive(status.str("phase") != "ended")
  }
  private func exitGame(openEditor: Bool) {
    if closing { return }; closing = true
    if started { controls.reset(); if matchRunning { _ = call("royale.match.stop") }; _ = call("play.stop") }
    ProjectStore.updateMeta(projectURL, ["opened": Date().timeIntervalSince1970])
    mtk.isPaused = true; mtk.delegate = nil; view.isUserInteractionEnabled = false
    UIApplication.shared.isIdleTimerDisabled = false
    NotificationCenter.default.removeObserver(self)
    let b = bridge
    dismiss(animated: true) { [onClose, onOpenEditor] in
      b?.shutdown(); onClose?(); if openEditor { onOpenEditor?() }
    }
  }
  @objc private func appWentToBackground() { if started && !closing && status.str("phase") != "ended" { showPause() } }

  // MARK: HUD refresh
  private func refreshHud() {
    if !started || closing || !matchRunning { return }
    let s: JSONObject = call("royale.match.status")
    if !s.bool("ok") { return }
    status = s; hud.apply(status: s)
    let phase: String = s.str("phase")
    controls.setPlaneMode(phase == "plane" && pauseMenu.isHidden)
    if phase == "ended" { controls.setActive(false) }
  }

  // MARK: gestures (one finger on the viewport = look; buttons / stick are separate views above it)
  private func setupGestures() {
    let one = UIPanGestureRecognizer(target: self, action: #selector(onLook(_:))); one.maximumNumberOfTouches = 1; mtk.addGestureRecognizer(one)
  }
  func gestureRecognizer(_ a: UIGestureRecognizer, shouldRecognizeSimultaneouslyWith b: UIGestureRecognizer) -> Bool { true }
  private var inputOpen: Bool { started && !closing && matchRunning && pauseMenu.isHidden && status.str("phase") != "ended" }
  @objc private func onLook(_ g: UIPanGestureRecognizer) {
    guard inputOpen, let b = bridge, b.playerActive() else { return }
    let p = g.location(in: mtk)
    if g.state == .began { lookLast = p } else if g.state == .changed { b.playerLookDX(Float(p.x - lookLast.x), dy: Float(p.y - lookLast.y)); lookLast = p }
  }

  // MARK: MTKViewDelegate
  func mtkView(_ view: MTKView, drawableSizeWillChange size: CGSize) { bridge?.drawableSizeWillChange(size) }
  func draw(in view: MTKView) {
    guard let b = bridge, !closing else { return }
    let now = CACurrentMediaTime(); let dt = Float(now - lastTime); lastTime = now
    b.frame(withDeltaTime: dt)
    if started && now - lastHud > 0.066 { lastHud = now; refreshHud() }   // HUD ~15 Hz
  }
}
