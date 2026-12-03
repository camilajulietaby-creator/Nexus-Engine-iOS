import UIKit
// Play-mode HUD controls (Stage 11): virtual joystick, jump, camera-mode button, stop, performance overlay.
// UNVERIFIED on device: compiled in CI only. All logic (movement, cameras) lives in the C++ core (editor/PlayerRig); this file only draws and forwards touches.

/// A view that lets touches fall through to whatever is behind it, except where one of its subviews is hit.
class PassthroughView: UIView {
  override func hitTest(_ point: CGPoint, with event: UIEvent?) -> UIView? { let v = super.hitTest(point, with: event); return v === self ? nil : v }
}

final class JoystickView: UIView {
  var onChange: ((Float, Float) -> Void)?                // x right, y up, unit disc
  private let thumb = UIView()
  private var active: UITouch?
  override init(frame: CGRect) {
    super.init(frame: frame); backgroundColor = UIColor(white: 1, alpha: 0.12); layer.borderWidth = 2; layer.borderColor = UIColor(white: 1, alpha: 0.35).cgColor
    thumb.backgroundColor = UIColor(white: 1, alpha: 0.6); thumb.isUserInteractionEnabled = false; addSubview(thumb)
  }
  required init?(coder: NSCoder) { fatalError() }
  override func layoutSubviews() {
    super.layoutSubviews(); layer.cornerRadius = bounds.width / 2
    let t = bounds.width * 0.4; thumb.bounds = CGRect(x: 0, y: 0, width: t, height: t); thumb.layer.cornerRadius = t / 2
    if active == nil { thumb.center = CGPoint(x: bounds.midX, y: bounds.midY) }
  }
  private func update(_ touch: UITouch) {
    let c = CGPoint(x: bounds.midX, y: bounds.midY), p = touch.location(in: self); let r = bounds.width / 2 * 0.7
    var dx = (p.x - c.x) / r, dy = (p.y - c.y) / r; let l = sqrt(dx * dx + dy * dy); if l > 1 { dx /= l; dy /= l }
    thumb.center = CGPoint(x: c.x + dx * r, y: c.y + dy * r); onChange?(Float(dx), Float(-dy))
  }
  private func release() { active = nil; thumb.center = CGPoint(x: bounds.midX, y: bounds.midY); onChange?(0, 0) }
  override func touchesBegan(_ touches: Set<UITouch>, with event: UIEvent?) { if active == nil, let t = touches.first { active = t; update(t) } }
  override func touchesMoved(_ touches: Set<UITouch>, with event: UIEvent?) { if let a = active, touches.contains(a) { update(a) } }
  override func touchesEnded(_ touches: Set<UITouch>, with event: UIEvent?) { if let a = active, touches.contains(a) { release() } }
  override func touchesCancelled(_ touches: Set<UITouch>, with event: UIEvent?) { if let a = active, touches.contains(a) { release() } }
}

final class PlayOverlay: PassthroughView {
  var onMove: ((Float, Float) -> Void)?
  var onJump: (() -> Void)?, onCamera: (() -> Void)?, onStop: (() -> Void)?, onHUD: (() -> Void)?
  private let joystick = JoystickView(), jump = UIButton(type: .system), cam = UIButton(type: .system), stop = UIButton(type: .system), hud = UIButton(type: .system)
  private let hudLabel = UILabel(), hint = UILabel()

  override init(frame: CGRect) {
    super.init(frame: frame)
    joystick.onChange = { [weak self] x, y in self?.onMove?(x, y) }
    style(jump, title: "JUMP", size: 76); jump.addAction(UIAction { [weak self] _ in self?.onJump?() }, for: .touchDown)
    style(cam, title: "CAM 3rd", size: 0); cam.addAction(UIAction { [weak self] _ in self?.onCamera?() }, for: .touchUpInside)
    style(stop, title: "", size: 0); stop.setImage(UIImage(systemName: "stop.fill"), for: .normal); stop.tintColor = .systemRed; stop.accessibilityLabel = "Stop"
    stop.addAction(UIAction { [weak self] _ in self?.onStop?() }, for: .touchUpInside)
    style(hud, title: "", size: 0); hud.setImage(UIImage(systemName: "chart.xyaxis.line"), for: .normal); hud.accessibilityLabel = "Performance overlay"
    hud.addAction(UIAction { [weak self] _ in self?.onHUD?() }, for: .touchUpInside)
    hudLabel.font = .monospacedSystemFont(ofSize: 11, weight: .regular); hudLabel.textColor = .white; hudLabel.numberOfLines = 0; hudLabel.backgroundColor = UIColor.black.withAlphaComponent(0.5)
    hudLabel.layer.cornerRadius = 8; hudLabel.clipsToBounds = true; hudLabel.isHidden = true
    hint.text = "  No Player object. Stop, select your character, Inspector → Add component → Player, then press Play.  "; hint.numberOfLines = 0; hint.textAlignment = .center
    hint.font = .systemFont(ofSize: 13, weight: .medium); hint.textColor = .white; hint.backgroundColor = UIColor.black.withAlphaComponent(0.55); hint.layer.cornerRadius = 8; hint.clipsToBounds = true; hint.isHidden = true
    for v in [joystick, jump, cam, stop, hud, hudLabel, hint] as [UIView] { v.translatesAutoresizingMaskIntoConstraints = false; addSubview(v) }
    let g = safeAreaLayoutGuide
    NSLayoutConstraint.activate([
      joystick.leadingAnchor.constraint(equalTo: g.leadingAnchor, constant: 28), joystick.bottomAnchor.constraint(equalTo: g.bottomAnchor, constant: -28),
      joystick.widthAnchor.constraint(equalToConstant: 140), joystick.heightAnchor.constraint(equalToConstant: 140),
      jump.trailingAnchor.constraint(equalTo: g.trailingAnchor, constant: -32), jump.bottomAnchor.constraint(equalTo: g.bottomAnchor, constant: -44),
      jump.widthAnchor.constraint(equalToConstant: 76), jump.heightAnchor.constraint(equalToConstant: 76),
      stop.trailingAnchor.constraint(equalTo: g.trailingAnchor, constant: -12), stop.topAnchor.constraint(equalTo: g.topAnchor, constant: 8),
      stop.widthAnchor.constraint(equalToConstant: 44), stop.heightAnchor.constraint(equalToConstant: 40),
      hud.trailingAnchor.constraint(equalTo: stop.leadingAnchor, constant: -8), hud.topAnchor.constraint(equalTo: stop.topAnchor),
      hud.widthAnchor.constraint(equalToConstant: 44), hud.heightAnchor.constraint(equalToConstant: 40),
      cam.trailingAnchor.constraint(equalTo: hud.leadingAnchor, constant: -8), cam.topAnchor.constraint(equalTo: stop.topAnchor),
      cam.widthAnchor.constraint(equalToConstant: 96), cam.heightAnchor.constraint(equalToConstant: 40),
      hudLabel.leadingAnchor.constraint(equalTo: g.leadingAnchor, constant: 12), hudLabel.topAnchor.constraint(equalTo: g.topAnchor, constant: 8),
      hudLabel.trailingAnchor.constraint(lessThanOrEqualTo: cam.leadingAnchor, constant: -8),
      hint.centerXAnchor.constraint(equalTo: centerXAnchor), hint.bottomAnchor.constraint(equalTo: g.bottomAnchor, constant: -24),
      hint.widthAnchor.constraint(lessThanOrEqualTo: widthAnchor, multiplier: 0.8)])
  }
  required init?(coder: NSCoder) { fatalError() }
  private func style(_ b: UIButton, title: String, size: CGFloat) {
    b.backgroundColor = UIColor.black.withAlphaComponent(0.45); b.tintColor = .white; b.setTitleColor(.white, for: .normal)
    b.titleLabel?.font = .systemFont(ofSize: 13, weight: .bold); b.setTitle(title, for: .normal); b.layer.cornerRadius = size > 0 ? size / 2 : 10
  }
  /// `hasPlayer`: a Player object is being driven (joystick, jump and camera button are shown); otherwise only stop / performance + a hint.
  func configure(hasPlayer: Bool, camera: String) {
    joystick.isHidden = !hasPlayer; jump.isHidden = !hasPlayer; cam.isHidden = !hasPlayer; hint.isHidden = hasPlayer
    let names = ["first": "1st", "second": "2nd", "third": "3rd"]; cam.setTitle("CAM \(names[camera] ?? camera)", for: .normal)
  }
  func setHUD(_ text: String?) { hudLabel.isHidden = text == nil; if let t = text { hudLabel.text = " " + t.replacingOccurrences(of: "\n", with: " \n ") + " " } }
}
