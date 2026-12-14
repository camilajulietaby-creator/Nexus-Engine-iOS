import UIKit
// Touch controls of the Madero Express game mode: left virtual joystick (JoystickView from PlayControls.swift), right cluster of buttons
// (jump, sprint toggle, accept order, orders board, mate, bike) and the pause button. Camera look is a one-finger drag on the viewport (MaderoGameViewController).
// Movement scale: the C++ PlayerRig walks up to a stick magnitude of 0.6 and runs above it, so the stick is scaled to <= 0.6 unless "Correr" is on. UNVERIFIED: compiled in CI only.

final class RoundControl: UIButton {
  private let cap = UILabel()
  private let accent: UIColor
  private let hasCaption: Bool
  var isActive = false { didSet { backgroundColor = isActive ? accent.withAlphaComponent(0.85) : UIColor(white: 0, alpha: 0.38) } }
  init(symbol: String, caption: String, tint: UIColor) {
    accent = tint; hasCaption = !caption.isEmpty
    super.init(frame: .zero)
    backgroundColor = UIColor(white: 0, alpha: 0.38); layer.borderWidth = 2; layer.borderColor = tint.withAlphaComponent(0.8).cgColor
    tintColor = .white
    let cfg = UIImage.SymbolConfiguration(pointSize: 21, weight: .bold)
    setImage(UIImage(systemName: symbol, withConfiguration: cfg), for: .normal)
    cap.text = caption; cap.font = UIFont.systemFont(ofSize: 8, weight: .heavy); cap.textColor = .white; cap.textAlignment = .center; cap.isUserInteractionEnabled = false
    cap.adjustsFontSizeToFitWidth = true; cap.minimumScaleFactor = 0.7
    addSubview(cap)
  }
  required init?(coder: NSCoder) { fatalError("not used") }
  override func layoutSubviews() {
    super.layoutSubviews(); layer.cornerRadius = bounds.width / 2
    cap.frame = CGRect(x: 4, y: bounds.height - 20, width: bounds.width - 8, height: 11)
    if hasCaption { imageEdgeInsets = UIEdgeInsets(top: -8, left: 0, bottom: 8, right: 0) }
  }
}

final class MaderoControlsView: PassthroughView {
  var onMove: ((Float, Float) -> Void)?
  var onJump: (() -> Void)?, onInteract: (() -> Void)?, onOrders: (() -> Void)?, onMate: (() -> Void)?, onBike: (() -> Void)?, onPause: (() -> Void)?
  private let joystick = JoystickView()
  private let jumpB = RoundControl(symbol: "arrow.up", caption: "", tint: MX.cyan)
  private let sprintB = RoundControl(symbol: "hare.fill", caption: "CORRER", tint: MX.green)
  private let interactB = RoundControl(symbol: "checkmark", caption: "ACEPTAR", tint: MX.gold)
  private let ordersB = RoundControl(symbol: "map.fill", caption: "PEDIDOS", tint: MX.orange)
  private let mateB = RoundControl(symbol: "cup.and.saucer.fill", caption: "MATE", tint: MX.green)
  private let bikeB = RoundControl(symbol: "bicycle", caption: "BICI", tint: MX.cyan)
  private let pauseB = RoundControl(symbol: "pause.fill", caption: "", tint: UIColor.white)
  private var rawX: Float = 0, rawY: Float = 0
  private(set) var sprintOn = false
  private var all: [UIView] { [joystick, jumpB, sprintB, interactB, ordersB, mateB, bikeB, pauseB] }

  override init(frame: CGRect) {
    super.init(frame: frame)
    joystick.onChange = { [weak self] x, y in self?.joystickChanged(x, y) }
    for v in all { addSubview(v) }
    hook(jumpB, down: true) { [weak self] in self?.onJump?() }
    hook(sprintB, down: false) { [weak self] in guard let self = self else { return }; self.setSprint(!self.sprintOn) }
    hook(interactB, down: false) { [weak self] in self?.onInteract?() }
    hook(ordersB, down: false) { [weak self] in self?.onOrders?() }
    hook(mateB, down: false) { [weak self] in self?.onMate?() }
    hook(bikeB, down: false) { [weak self] in self?.onBike?() }
    hook(pauseB, down: false) { [weak self] in self?.onPause?() }
    jumpB.accessibilityLabel = "Saltar"; pauseB.accessibilityLabel = "Pausa"
  }
  required init?(coder: NSCoder) { fatalError("not used") }

  private func hook(_ b: RoundControl, down: Bool, _ f: @escaping () -> Void) {
    b.addAction(UIAction { _ in MaderoHaptics.impact(.light) }, for: .touchDown)
    b.addAction(UIAction { _ in f() }, for: down ? .touchDown : .touchUpInside)
  }

  // MARK: movement
  private func joystickChanged(_ x: Float, _ y: Float) {
    rawX = x; rawY = y
    if x == 0 && y == 0 && sprintOn { sprintOn = false; sprintB.isActive = false }   // letting go of the stick ends the sprint
    emit()
  }
  private func setSprint(_ on: Bool) { sprintOn = on; sprintB.isActive = on; emit() }
  private func emit() {
    let m = min(1, (rawX * rawX + rawY * rawY).squareRoot())
    if m < 0.08 { onMove?(0, 0); return }
    let target: Float = sprintOn ? 1 : m * 0.6
    onMove?(rawX / m * target, rawY / m * target)
  }
  /// Stops moving and drops the sprint (pause menu, modal screens).
  func reset() { rawX = 0; rawY = 0; sprintOn = false; sprintB.isActive = false; onMove?(0, 0) }
  /// Hides / shows every control (a Madero screen or the pause menu is open).
  func setActive(_ active: Bool) { if !active { reset() }; for v in all { v.isHidden = !active } }
  /// Dims the accept button while there is no offer on the board.
  func setOfferAvailable(_ available: Bool) { interactB.alpha = available ? 1 : 0.5 }

  override func layoutSubviews() {
    super.layoutSubviews()
    let W = bounds.width, H = bounds.height, g = safeAreaInsets
    joystick.frame = CGRect(x: g.left + 24, y: H - g.bottom - 24 - 140, width: 140, height: 140)
    let rx = W - g.right - 24 - 34, ry = H - g.bottom - 24 - 34      // centre of the jump button
    place(jumpB, rx, ry, 68); place(sprintB, rx - 84, ry + 6, 58); place(interactB, rx - 10, ry - 86, 62); place(ordersB, rx - 92, ry - 74, 52)
    place(mateB, rx - 6, ry - 156, 46); place(bikeB, rx - 70, ry - 142, 46)
    pauseB.frame = CGRect(x: W - g.right - 12 - 42, y: g.top + 8, width: 42, height: 42)
  }
  private func place(_ v: UIView, _ cx: CGFloat, _ cy: CGFloat, _ d: CGFloat) { v.frame = CGRect(x: cx - d / 2, y: cy - d / 2, width: d, height: d) }
}
