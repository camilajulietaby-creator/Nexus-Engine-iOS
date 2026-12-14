import UIKit
// Touch controls of the Madero Royale game mode (G06). Left: virtual stick (JoystickView of PlayControls.swift). Right: FIRE (large), AIM, RELOAD, JUMP, CROUCH, SWAP, USE, HEAL, THROW.
// The right half of the screen that is not a button is the look area: handled by RoyaleGameViewController (one-finger pan on the Metal view), so this view only owns the buttons.
// Hold buttons (fire) send `down` true/false; toggles (aim, crouch) send `on`. Sizes in points, all >= 44 (see docs/game/UI.md). UNVERIFIED: compiled in CI only.

final class RoyaleControlsView: PassthroughView {
  var onMove: ((Float, Float) -> Void)?
  var onFire: ((Bool) -> Void)?
  var onAim: ((Bool) -> Void)?
  var onReload: (() -> Void)?
  var onJump: (() -> Void)?
  var onCrouch: ((Bool) -> Void)?
  var onSwap: (() -> Void)?
  var onUse: (() -> Void)?
  var onHeal: (() -> Void)?
  var onThrow: (() -> Void)?
  var onPause: (() -> Void)?
  private let joystick = JoystickView()
  private let fireB = RoundControl(symbol: "scope", caption: "FUEGO", tint: RoyaleColors.danger)
  private let aimB = RoundControl(symbol: "viewfinder", caption: "APUNTAR", tint: MX.cyan)
  private let reloadB = RoundControl(symbol: "arrow.triangle.2.circlepath", caption: "RECARGAR", tint: MX.gold)
  private let jumpB = RoundControl(symbol: "arrow.up", caption: "SALTAR", tint: MX.green)
  private let crouchB = RoundControl(symbol: "arrow.down.to.line", caption: "AGACHAR", tint: MX.orange)
  private let swapB = RoundControl(symbol: "arrow.left.arrow.right", caption: "CAMBIAR", tint: UIColor.white)
  private let useB = RoundControl(symbol: "hand.tap.fill", caption: "USAR", tint: MX.gold)
  private let healB = RoundControl(symbol: "cross.case.fill", caption: "CURAR", tint: MX.green)
  private let throwB = RoundControl(symbol: "circle.hexagongrid.fill", caption: "GRANADA", tint: MX.orange)
  private let pauseB = RoundControl(symbol: "pause.fill", caption: "", tint: UIColor.white)
  private var all: [RoundControl] = []
  private(set) var aimOn = false
  private(set) var crouchOn = false
  private var rawX: Float = 0
  private var rawY: Float = 0

  override init(frame: CGRect) {
    super.init(frame: frame)
    all = [fireB, aimB, reloadB, jumpB, crouchB, swapB, useB, healB, throwB, pauseB]
    joystick.onChange = { [weak self] x, y in self?.stick(x, y) }
    addSubview(joystick)
    for b in all { addSubview(b) }
    fireB.addAction(UIAction { _ in MaderoHaptics.impact(.medium) }, for: .touchDown)
    fireB.addAction(UIAction { [weak self] _ in self?.onFire?(true) }, for: .touchDown)
    fireB.addAction(UIAction { [weak self] _ in self?.onFire?(false) }, for: [.touchUpInside, .touchUpOutside, .touchCancel])
    hook(aimB) { [weak self] in guard let self = self else { return }; self.setAim(!self.aimOn) }
    hook(reloadB) { [weak self] in self?.onReload?() }
    jumpB.addAction(UIAction { _ in MaderoHaptics.impact(.light) }, for: .touchDown)
    jumpB.addAction(UIAction { [weak self] _ in self?.onJump?() }, for: .touchDown)
    hook(crouchB) { [weak self] in guard let self = self else { return }; self.setCrouch(!self.crouchOn) }
    hook(swapB) { [weak self] in self?.onSwap?() }
    hook(useB) { [weak self] in self?.onUse?() }
    hook(healB) { [weak self] in self?.onHeal?() }
    hook(throwB) { [weak self] in self?.onThrow?() }
    hook(pauseB) { [weak self] in self?.onPause?() }
    fireB.accessibilityLabel = "Fuego"; aimB.accessibilityLabel = "Apuntar"; reloadB.accessibilityLabel = "Recargar"; jumpB.accessibilityLabel = "Saltar"; crouchB.accessibilityLabel = "Agacharse"
    swapB.accessibilityLabel = "Cambiar de arma"; useB.accessibilityLabel = "Usar o agarrar"; healB.accessibilityLabel = "Curarse"; throwB.accessibilityLabel = "Tirar granada"; pauseB.accessibilityLabel = "Pausa"
    joystick.isAccessibilityElement = true; joystick.accessibilityLabel = "Palanca de movimiento"
  }
  required init?(coder: NSCoder) { fatalError("not used") }

  private func hook(_ b: RoundControl, _ f: @escaping () -> Void) {
    b.addAction(UIAction { _ in MaderoHaptics.impact(.light) }, for: .touchDown)
    b.addAction(UIAction { _ in f() }, for: .touchUpInside)
  }
  private func stick(_ x: Float, _ y: Float) {
    rawX = x; rawY = y
    let m: Float = min(1, (x * x + y * y).squareRoot())
    if m < 0.08 { onMove?(0, 0); return }
    onMove?(x, y)   // full stick = run, small deflection = walk (PlayerRig walks below 0.6)
  }
  private func setAim(_ on: Bool) { aimOn = on; aimB.isActive = on; onAim?(on) }
  private func setCrouch(_ on: Bool) { crouchOn = on; crouchB.isActive = on; onCrouch?(on) }
  /// Releases everything held (pause, results, phase change).
  func reset() {
    rawX = 0; rawY = 0; onMove?(0, 0); onFire?(false)
    if aimOn { setAim(false) }
    if crouchOn { setCrouch(false) }
  }
  func setActive(_ active: Bool) { if !active { reset() }; joystick.isHidden = !active; for b in all { b.isHidden = !active } }
  /// While in the plane only JUMP (and pause) make sense: the combat buttons are hidden.
  func setPlaneMode(_ plane: Bool) {
    for b in [fireB, aimB, reloadB, crouchB, swapB, useB, healB, throwB] { b.isHidden = plane }
    jumpB.accessibilityLabel = plane ? "Saltar del avión" : "Saltar"
  }

  override func layoutSubviews() {
    super.layoutSubviews()
    let W: CGFloat = bounds.width, H: CGFloat = bounds.height, g: UIEdgeInsets = safeAreaInsets
    let compact: Bool = H < 400
    let js: CGFloat = compact ? 130 : 150
    joystick.frame = CGRect(x: g.left + 24, y: H - g.bottom - 20 - js, width: js, height: js)
    // right cluster, centre of FIRE as anchor (all diameters >= 46 pt)
    let fd: CGFloat = compact ? 78 : 88
    let fx: CGFloat = W - g.right - 24 - fd / 2, fy: CGFloat = H - g.bottom - 24 - fd / 2
    place(fireB, fx, fy, fd)
    place(jumpB, fx - fd / 2 - 38, fy + 10, 62)
    place(aimB, fx, fy - fd / 2 - 40, 58)
    place(reloadB, fx - 74, fy - fd / 2 - 24, 54)
    place(crouchB, fx - fd / 2 - 38 - 68, fy + 22, 54)
    place(swapB, fx - 146, fy - fd / 2 - 76, 48)
    place(useB, fx - 82, fy - fd / 2 - 90, 52)
    place(healB, fx - 4, fy - fd / 2 - 106, 50)
    place(throwB, fx + 0, fy - fd / 2 - 160 + (compact ? 24 : 0), 46)
    pauseB.frame = CGRect(x: W - g.right - 12 - 44, y: g.top + 8, width: 44, height: 44)
  }
  private func place(_ v: UIView, _ cx: CGFloat, _ cy: CGFloat, _ d: CGFloat) { v.frame = CGRect(x: cx - d / 2, y: cy - d / 2, width: d, height: d) }
}
