import UIKit
// Title / loading screen of Madero Express. Original art drawn in code: sunset gradient, sun, layered skyline of brick warehouses and glass towers,
// a cable-stayed footbridge mast, harbour cranes and the water with the sun's reflection. UNVERIFIED: compiled in CI only, never seen on a device.

private struct LCG {
  var s: UInt32
  mutating func next() -> CGFloat { s = s &* 1664525 &+ 1013904223; return CGFloat((s >> 8) & 0xFFFF) / 65535 }
}

final class MaderoTitleView: UIView {
  var onPlay: (() -> Void)?
  var onBack: (() -> Void)?
  private let sky = CAGradientLayer(), water = CAGradientLayer()
  private let sun = CAShapeLayer(), glow = CAShapeLayer(), far = CAShapeLayer(), near = CAShapeLayer(), rig = CAShapeLayer(), reflection = CAShapeLayer()
  private let titleL = UILabel(), subL = UILabel(), statusL = UILabel()
  private let playB = UIButton(type: .custom), backB = UIButton(type: .system)
  private let spinner = UIActivityIndicatorView(style: .medium)
  private var laidOut = CGSize.zero, lastFont: CGFloat = 0

  override init(frame: CGRect) {
    super.init(frame: frame); backgroundColor = UIColor(red: 0.06, green: 0.05, blue: 0.16, alpha: 1)
    sky.colors = [UIColor(red: 0.10, green: 0.09, blue: 0.30, alpha: 1).cgColor, UIColor(red: 0.42, green: 0.18, blue: 0.48, alpha: 1).cgColor,
                  UIColor(red: 0.92, green: 0.38, blue: 0.36, alpha: 1).cgColor, UIColor(red: 1.0, green: 0.74, blue: 0.38, alpha: 1).cgColor]
    sky.locations = [0, 0.38, 0.72, 1]
    water.colors = [UIColor(red: 0.93, green: 0.50, blue: 0.36, alpha: 1).cgColor, UIColor(red: 0.30, green: 0.18, blue: 0.40, alpha: 1).cgColor, UIColor(red: 0.07, green: 0.08, blue: 0.22, alpha: 1).cgColor]
    water.locations = [0, 0.35, 1]
    sun.fillColor = UIColor(red: 1.0, green: 0.90, blue: 0.62, alpha: 1).cgColor
    glow.fillColor = UIColor(red: 1.0, green: 0.80, blue: 0.45, alpha: 0.28).cgColor
    far.fillColor = UIColor(red: 0.36, green: 0.17, blue: 0.40, alpha: 0.95).cgColor
    near.fillColor = UIColor(red: 0.09, green: 0.06, blue: 0.17, alpha: 1).cgColor
    rig.fillColor = nil; rig.strokeColor = UIColor(red: 0.09, green: 0.06, blue: 0.17, alpha: 1).cgColor; rig.lineWidth = 2; rig.lineCap = .round
    reflection.fillColor = UIColor(red: 1.0, green: 0.85, blue: 0.55, alpha: 0.55).cgColor
    for l in [sky, glow, sun, far, rig, near, water, reflection] as [CALayer] { layer.addSublayer(l) }
    titleL.numberOfLines = 2; titleL.textAlignment = .center; titleL.adjustsFontSizeToFitWidth = true; titleL.minimumScaleFactor = 0.6
    titleL.layer.shadowColor = UIColor.black.cgColor; titleL.layer.shadowOpacity = 0.5; titleL.layer.shadowRadius = 6; titleL.layer.shadowOffset = CGSize(width: 0, height: 2)
    subL.text = "Repartidor en Puerto Madero · Buenos Aires"; subL.font = UIFont.systemFont(ofSize: 14, weight: .semibold); subL.textColor = UIColor(white: 1, alpha: 0.9)
    subL.textAlignment = .center; subL.adjustsFontSizeToFitWidth = true; subL.minimumScaleFactor = 0.7
    statusL.font = UIFont.systemFont(ofSize: 13, weight: .medium); statusL.textColor = UIColor(white: 1, alpha: 0.85); statusL.textAlignment = .center; statusL.numberOfLines = 2
    spinner.color = .white; spinner.hidesWhenStopped = true
    playB.setTitle("Jugar", for: .normal); playB.setTitleColor(UIColor(red: 0.12, green: 0.07, blue: 0.20, alpha: 1), for: .normal)
    playB.titleLabel?.font = UIFont.systemFont(ofSize: 21, weight: .heavy); playB.backgroundColor = MX.gold; playB.layer.cornerRadius = 26; playB.layer.cornerCurve = .continuous
    playB.addAction(UIAction { [weak self] _ in self?.onPlay?() }, for: .touchUpInside)
    backB.setTitle("‹ Proyectos", for: .normal); backB.setTitleColor(UIColor(white: 1, alpha: 0.9), for: .normal); backB.titleLabel?.font = UIFont.systemFont(ofSize: 15, weight: .semibold)
    backB.addAction(UIAction { [weak self] _ in self?.onBack?() }, for: .touchUpInside)
    for v in [titleL, subL, statusL, spinner, playB, backB] as [UIView] { addSubview(v) }
    setLoading("Cargando Puerto Madero…")
  }
  required init?(coder: NSCoder) { fatalError("not used") }

  func setLoading(_ text: String) { statusL.text = text; spinner.startAnimating(); playB.isEnabled = false; playB.alpha = 0.45; playB.setTitle("Cargando…", for: .normal) }
  func setReady() { statusL.text = "Tocá Jugar para empezar la jornada"; spinner.stopAnimating(); playB.isEnabled = true; playB.alpha = 1; playB.setTitle("Jugar", for: .normal) }
  func setError(_ text: String) { statusL.text = text; spinner.stopAnimating(); playB.isEnabled = false; playB.alpha = 0.45; playB.setTitle("Jugar", for: .normal) }

  private func skyline(width: CGFloat, base: CGFloat, minH: CGFloat, maxH: CGFloat, seed: UInt32) -> UIBezierPath {
    let p = UIBezierPath(); var rng = LCG(s: seed); var x: CGFloat = -10
    p.move(to: CGPoint(x: x, y: base))
    while x < width + 10 {
      let w = 20 + rng.next() * 36, h = minH + rng.next() * (maxH - minH)
      p.addLine(to: CGPoint(x: x, y: base - h)); p.addLine(to: CGPoint(x: x + w, y: base - h))
      if rng.next() > 0.8 { p.addLine(to: CGPoint(x: x + w / 2, y: base - h - 14)); p.addLine(to: CGPoint(x: x + w, y: base - h)) }   // roof peak / antenna stub
      x += w
    }
    p.addLine(to: CGPoint(x: x, y: base)); p.close()
    return p
  }

  override func layoutSubviews() {
    super.layoutSubviews()
    let W = bounds.width, H = bounds.height, g = safeAreaInsets
    if W <= 0 || H <= 0 { return }
    let horizon = H * 0.66
    if laidOut != bounds.size {
      laidOut = bounds.size
      CATransaction.begin(); CATransaction.setDisableActions(true)
      sky.frame = CGRect(x: 0, y: 0, width: W, height: horizon + 1); water.frame = CGRect(x: 0, y: horizon, width: W, height: H - horizon)
      let r = min(W, H) * 0.15; let sx = W * 0.62, sy = horizon - r * 0.55
      sun.path = UIBezierPath(ovalIn: CGRect(x: sx - r, y: sy - r, width: 2 * r, height: 2 * r)).cgPath
      glow.path = UIBezierPath(ovalIn: CGRect(x: sx - r * 2, y: sy - r * 2, width: 4 * r, height: 4 * r)).cgPath
      far.path = skyline(width: W, base: horizon, minH: H * 0.04, maxH: H * 0.16, seed: 7).cgPath
      near.path = skyline(width: W, base: horizon + 1, minH: H * 0.02, maxH: H * 0.10, seed: 91).cgPath
      let rp = UIBezierPath()
      let bx = W * 0.26, topY = horizon - H * 0.30, deckY = horizon - 10   // cable-stayed footbridge: tilted mast, deck and cables
      rp.move(to: CGPoint(x: bx, y: horizon)); rp.addLine(to: CGPoint(x: bx + 8, y: topY))
      rp.move(to: CGPoint(x: bx - W * 0.20, y: deckY)); rp.addLine(to: CGPoint(x: bx + W * 0.24, y: deckY))
      for i in 1...6 {
        let d = CGFloat(i) * W * 0.035
        rp.move(to: CGPoint(x: bx + 8, y: topY)); rp.addLine(to: CGPoint(x: bx - d, y: deckY))
        rp.move(to: CGPoint(x: bx + 8, y: topY + 6)); rp.addLine(to: CGPoint(x: bx + 8 + d * 1.1, y: deckY))
      }
      for cx in [W * 0.80, W * 0.90] {   // harbour cranes
        let ch = H * 0.17
        rp.move(to: CGPoint(x: cx, y: horizon)); rp.addLine(to: CGPoint(x: cx, y: horizon - ch)); rp.addLine(to: CGPoint(x: cx - W * 0.05, y: horizon - ch))
        rp.move(to: CGPoint(x: cx, y: horizon - ch)); rp.addLine(to: CGPoint(x: cx + 10, y: horizon - ch + 18))
      }
      rig.path = rp.cgPath
      let rr = UIBezierPath()
      for i in 0..<9 {
        let wv = r * (1.7 - CGFloat(i) * 0.17), yv = horizon + 8 + CGFloat(i) * (H - horizon) * 0.07
        rr.append(UIBezierPath(roundedRect: CGRect(x: sx - wv / 2, y: yv, width: wv, height: 3), cornerRadius: 1.5))
      }
      reflection.path = rr.cgPath
      CATransaction.commit()
    }
    // texts
    let fs = max(32, min(60, min(W * 0.13, H * 0.14)))
    if fs != lastFont {
      lastFont = fs
      let t = NSMutableAttributedString(string: "MADERO\n", attributes: [.font: UIFont.systemFont(ofSize: fs, weight: .black), .foregroundColor: UIColor.white, .kern: 5])
      t.append(NSAttributedString(string: "EXPRESS", attributes: [.font: UIFont.systemFont(ofSize: fs * 0.8, weight: .heavy), .foregroundColor: MX.gold, .kern: 9]))
      titleL.attributedText = t
    }
    let usable = W - g.left - g.right - 32
    titleL.frame = CGRect(x: g.left + 16, y: g.top + H * 0.07, width: usable, height: fs * 2.2)
    subL.frame = CGRect(x: g.left + 16, y: titleL.frame.maxY + 4, width: usable, height: 20)
    let bw: CGFloat = min(240, usable), by = min(H - g.bottom - 96, horizon + (H - horizon) * 0.25)
    playB.frame = CGRect(x: W / 2 - bw / 2, y: by, width: bw, height: 52)
    statusL.frame = CGRect(x: g.left + 16, y: playB.frame.maxY + 8, width: usable, height: 34)
    spinner.center = CGPoint(x: W / 2, y: playB.frame.minY - 18)
    backB.frame = CGRect(x: g.left + 8, y: g.top + 6, width: 110, height: 36)
  }
}
