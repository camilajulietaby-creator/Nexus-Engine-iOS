// Stage 11. UNVERIFIED on a Mac / iPhone: the CI job `ios-app` is the first real compile of this file.
import UIKit
import MetalKit

@main
final class AppDelegate: UIResponder, UIApplicationDelegate {
  var window: UIWindow?
  func application(_ app: UIApplication, didFinishLaunchingWithOptions o: [UIApplication.LaunchOptionsKey: Any]?) -> Bool {
    let w = UIWindow(frame: UIScreen.main.bounds); w.rootViewController = EngineViewController(); w.makeKeyAndVisible(); window = w
    return true
  }
}

final class EngineViewController: UIViewController, MTKViewDelegate {
  private var engine: NXEngine?
  private var mtkTarget = 0
  private var last = CACurrentMediaTime()
  private let hud = UILabel()
  private var moveTouch: UITouch?, lookTouch: UITouch?
  private var moveOrigin = CGPoint.zero, lookPrev = CGPoint.zero
  private var touchIds: [ObjectIdentifier: Int] = [:]          // UITouch -> engine touch slot (reusable input API, readable by scripts / games)
  private let splash = UIView(), splashStatus = UILabel()
  private var splashDone = false
  private var pinchScale: CGFloat = 1

  override func didReceiveMemoryWarning() { super.didReceiveMemoryWarning(); engine?.didReceiveMemoryWarning() }
  override func loadView() { let v = MTKView(frame: .zero); v.isMultipleTouchEnabled = true; view = v }
  override var prefersStatusBarHidden: Bool { true }
  override var supportedInterfaceOrientations: UIInterfaceOrientationMask { .all }   // resize/rotation handled via drawableSizeWillChange

  override func viewDidLoad() {
    super.viewDidLoad()
    let mtk = view as! MTKView
    mtk.preferredFramesPerSecond = UIScreen.main.maximumFramesPerSecond   // 60, or 120 on ProMotion (needs CADisableMinimumFrameDurationOnPhone)
    mtk.delegate = self
    engine = NXEngine(view: mtk)
    engine?.setDisplayMaxFramesPerSecond(UIScreen.main.maximumFramesPerSecond, preferred: UIScreen.main.maximumFramesPerSecond)   // Stage 9.4 governor: 120 only while cool / not in Low Power Mode
    hud.font = .monospacedSystemFont(ofSize: 12, weight: .regular); hud.textColor = .white; hud.numberOfLines = 0
    hud.frame = CGRect(x: 12, y: 44, width: 380, height: 72); view.addSubview(hud)
    if engine == nil { hud.text = "Metal not available on this device" }
    setupSplash()
    let pinch = UIPinchGestureRecognizer(target: self, action: #selector(pinched(_:))); pinch.cancelsTouchesInView = false; view.addGestureRecognizer(pinch)
    let nc = NotificationCenter.default                      // lifecycle: Metal work must stop when the app is not active
    nc.addObserver(self, selector: #selector(willResign), name: UIApplication.willResignActiveNotification, object: nil)
    nc.addObserver(self, selector: #selector(didBackground), name: UIApplication.didEnterBackgroundNotification, object: nil)
    nc.addObserver(self, selector: #selector(didBecomeActive), name: UIApplication.didBecomeActiveNotification, object: nil)
    let tap = UITapGestureRecognizer(target: self, action: #selector(cycleQuality)); tap.numberOfTouchesRequired = 3
    view.addGestureRecognizer(tap)
  }
  private func setupSplash() {
    splash.frame = view.bounds; splash.autoresizingMask = [.flexibleWidth, .flexibleHeight]; splash.backgroundColor = UIColor(white: 0.04, alpha: 1)
    let title = UILabel(); title.text = "NEXUS ENGINE"; title.textColor = .white; title.font = .systemFont(ofSize: 34, weight: .heavy); title.textAlignment = .center
    splashStatus.text = engine == nil ? "Metal no disponible" : "Inicializando motor…"; splashStatus.textColor = UIColor(white: 0.7, alpha: 1); splashStatus.font = .monospacedSystemFont(ofSize: 13, weight: .regular); splashStatus.textAlignment = .center
    let stack = UIStackView(arrangedSubviews: [title, splashStatus]); stack.axis = .vertical; stack.spacing = 10; stack.translatesAutoresizingMaskIntoConstraints = false
    splash.addSubview(stack); NSLayoutConstraint.activate([stack.centerXAnchor.constraint(equalTo: splash.centerXAnchor), stack.centerYAnchor.constraint(equalTo: splash.centerYAnchor), stack.widthAnchor.constraint(equalTo: splash.widthAnchor)])
    view.addSubview(splash)
  }
  @objc private func pinched(_ g: UIPinchGestureRecognizer) {      // pinch out = move forward, in = back (metres)
    switch g.state { case .began: pinchScale = 1
    case .changed: let d = Float(g.scale - pinchScale) * 6; pinchScale = g.scale; engine?.addZoom(d)
    default: break }
  }
  @objc private func willResign() { engine?.pause(); (view as? MTKView)?.isPaused = true }
  @objc private func didBackground() { engine?.pause(); (view as? MTKView)?.isPaused = true }
  @objc private func didBecomeActive() { last = CACurrentMediaTime(); engine?.resume(); (view as? MTKView)?.isPaused = false }
  @objc private func cycleQuality() { engine?.cycleQuality() }   // three-finger tap: Low/Medium/High/Ultra/Super XDR
  func mtkView(_ view: MTKView, drawableSizeWillChange size: CGSize) { engine?.drawableSizeWillChange(size) }
  func draw(in view: MTKView) {
    guard let engine = engine else { return }
    let now = CACurrentMediaTime(); let dt = Float(now - last); last = now
    engine.frame(withDeltaTime: dt)
    if mtkTarget != engine.targetFramesPerSecond { mtkTarget = engine.targetFramesPerSecond; view.preferredFramesPerSecond = mtkTarget }
    hud.text = String(format: "%@ | %.0f fps", engine.statsText, dt > 0 ? 1 / dt : 0)
    if !splashDone && engine.framesRendered >= 3 { splashDone = true; UIView.animate(withDuration: 0.4, animations: { self.splash.alpha = 0 }, completion: { _ in self.splash.removeFromSuperview() }) }
  }

  // Left half: virtual stick (move). Right half: drag to look. Two-finger friendly.
  override func touchesBegan(_ touches: Set<UITouch>, with e: UIEvent?) {
    for t in touches { let p = t.location(in: view)
      let slot = engine?.touchBeganAt(x: Float(p.x), y: Float(p.y)) ?? -1; if slot >= 0 { touchIds[ObjectIdentifier(t)] = slot }
      if p.x < view.bounds.midX, moveTouch == nil { moveTouch = t; moveOrigin = p }
      else if lookTouch == nil { lookTouch = t; lookPrev = p } }
  }
  override func touchesMoved(_ touches: Set<UITouch>, with e: UIEvent?) {
    for t in touches {
      if let slot = touchIds[ObjectIdentifier(t)] { let q = t.location(in: view); engine?.touchMovedId(slot, x: Float(q.x), y: Float(q.y)) }
      if t === moveTouch { let p = t.location(in: view); let r: CGFloat = 60
        let dx = max(-1, min(1, (p.x - moveOrigin.x) / r)), dy = max(-1, min(1, (p.y - moveOrigin.y) / r))
        engine?.setMoveForward(Float(-dy), strafe: Float(dx), up: 0) }
      else if t === lookTouch { let p = t.location(in: view); let s: CGFloat = 0.005
        engine?.addLookDX(Float((p.x - lookPrev.x) * s), dy: Float((p.y - lookPrev.y) * s)); lookPrev = p }
    }
  }
  override func touchesEnded(_ touches: Set<UITouch>, with e: UIEvent?) {
    for t in touches { if let slot = touchIds.removeValue(forKey: ObjectIdentifier(t)) { engine?.touchEndedId(slot, cancelled: t.phase == .cancelled) }
      if t === moveTouch { moveTouch = nil; engine?.setMoveForward(0, strafe: 0, up: 0) } else if t === lookTouch { lookTouch = nil } }
  }
  override func touchesCancelled(_ touches: Set<UITouch>, with e: UIEvent?) { touchesEnded(touches, with: e) }
}
