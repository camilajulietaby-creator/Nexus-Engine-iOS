import UIKit
// Draws the projected order/delivery markers of panel "hudLayout".markers: icon + label + distance on the target when it is on screen,
// otherwise the pin is clamped to the screen edge with an arrow pointing at the target (direction from `relativeRad`: 0 = straight ahead, + = right).
// Colours: orange = pick up, green = deliver, red = gull chase. UNVERIFIED: compiled in CI only, never seen on a device.

final class MaderoPin: UIView {
  private let circle = UIView(); private let icon = UIImageView(); private let nameL = UILabel(); private let arrow = CAShapeLayer()
  private var lastKind = -1
  override init(frame: CGRect) {
    super.init(frame: CGRect(x: 0, y: 0, width: 150, height: 62)); isUserInteractionEnabled = false
    circle.frame = CGRect(x: 60, y: 7, width: 30, height: 30); circle.layer.cornerRadius = 15; circle.layer.borderWidth = 2; circle.layer.borderColor = UIColor.white.cgColor
    icon.frame = CGRect(x: 6, y: 6, width: 18, height: 18); icon.tintColor = .white; icon.contentMode = .scaleAspectFit; circle.addSubview(icon)
    nameL.font = UIFont.systemFont(ofSize: 11, weight: .bold); nameL.textColor = .white; nameL.textAlignment = .center
    nameL.backgroundColor = UIColor(white: 0, alpha: 0.55); nameL.layer.cornerRadius = 8; nameL.clipsToBounds = true
    nameL.adjustsFontSizeToFitWidth = true; nameL.minimumScaleFactor = 0.75; nameL.frame = CGRect(x: 0, y: 42, width: 150, height: 17)
    let tri = UIBezierPath(); tri.move(to: CGPoint(x: 0, y: -8)); tri.addLine(to: CGPoint(x: 8, y: 7)); tri.addLine(to: CGPoint(x: -8, y: 7)); tri.close()
    arrow.path = tri.cgPath; arrow.strokeColor = UIColor.white.cgColor; arrow.lineWidth = 1.5
    addSubview(circle); addSubview(nameL); layer.addSublayer(arrow)
  }
  required init?(coder: NSCoder) { fatalError("not used") }
  static func color(_ kind: Int) -> UIColor { kind == 0 ? MX.orange : (kind == 2 ? MX.red : MX.green) }
  /// `arrowAngle`: rotation (radians, clockwise) of the edge arrow, nil when the target is on screen.
  func configure(kind: Int, label: String, distance: Double, arrowAngle: CGFloat?) {
    if kind != lastKind {
      lastKind = kind; let c = MaderoPin.color(kind); circle.backgroundColor = c; arrow.fillColor = c.cgColor
      let name = kind == 0 ? "bag.fill" : (kind == 2 ? "exclamationmark.triangle.fill" : "house.fill")
      icon.image = UIImage(systemName: name)
    }
    nameL.text = " \(label)  ·  \(Int(distance.rounded())) m "
    CATransaction.begin(); CATransaction.setDisableActions(true)
    if let a = arrowAngle {
      arrow.isHidden = false
      arrow.position = CGPoint(x: 75 + sin(a) * 27, y: 22 - cos(a) * 27)
      arrow.setAffineTransform(CGAffineTransform(rotationAngle: a))
    } else { arrow.isHidden = true }
    CATransaction.commit()
  }
}

final class MaderoMarkersView: PassthroughView {
  private var pins: [MaderoPin] = []
  /// `markers`: panel "hudLayout".markers; `kinds[i]` is the kind of marker i (0 pickup, 1 delivery, 2 gull).
  func update(_ markers: [JSONObject], kinds: [Int]) {
    while pins.count < markers.count { let p = MaderoPin(frame: .zero); addSubview(p); pins.append(p) }
    let W = bounds.width, H = bounds.height, g = safeAreaInsets
    let minX = g.left + 40, maxX = W - g.right - 40, minY = g.top + 90, maxY = H - g.bottom - 100
    if maxX <= minX || maxY <= minY { for p in pins { p.isHidden = true }; return }
    let bx = (minX + maxX) / 2, by = (minY + maxY) / 2, hx = (maxX - minX) / 2, hy = (maxY - minY) / 2
    for (i, p) in pins.enumerated() {
      if i >= markers.count { p.isHidden = true; continue }
      let m = markers[i]; let kind = i < kinds.count ? kinds[i] : 1
      p.isHidden = false
      var pt = CGPoint(x: CGFloat(m.num("x")) * W, y: CGFloat(m.num("y")) * H)
      var angle: CGFloat? = nil
      if m.bool("onScreen") {
        pt.x = min(max(pt.x, minX), maxX); pt.y = min(max(pt.y, minY), maxY)
      } else {
        let rel = CGFloat(m.num("relativeRad")); let dx = sin(rel), dy = -cos(rel)
        var t = CGFloat.greatestFiniteMagnitude
        if abs(dx) > 0.0001 { t = min(t, hx / abs(dx)) }
        if abs(dy) > 0.0001 { t = min(t, hy / abs(dy)) }
        if t == CGFloat.greatestFiniteMagnitude { t = 0 }
        pt = CGPoint(x: bx + dx * t, y: by + dy * t); angle = rel
      }
      p.configure(kind: kind, label: m.str("label"), distance: m.num("distance"), arrowAngle: angle)
      p.center = CGPoint(x: pt.x, y: pt.y + 9)
    }
  }
}
