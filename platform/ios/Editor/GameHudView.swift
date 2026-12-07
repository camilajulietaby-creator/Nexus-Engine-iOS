import UIKit
// In-game HUD drawn from the project's saved layout (Hud/hud.json, owned by the C++ editor core: panel "hudLayout" = screens of widgets + live values).
// Widgets: bar (label + fill), text ({placeholders} filled from the live values), button (calls an editor action). UNVERIFIED on device: compiled in CI only.
final class GameHudView: UIView {
  var onAction: ((String, JSONObject) -> Void)?
  private struct Item { let spec: JSONObject; let view: UIView; let fill: UIView?; let label: UILabel? }
  private var items: [Item] = []; private var signature = ""
  private var tagViews: [UIView] = []   // health bars over foes / civilians (normalised screen positions come from the core, panel "hudLayout".targets)
  override init(frame: CGRect) { super.init(frame: frame); isUserInteractionEnabled = true }
  required init?(coder: NSCoder) { fatalError() }
  override func hitTest(_ point: CGPoint, with event: UIEvent?) -> UIView? { let v = super.hitTest(point, with: event); return v === self ? nil : v }   // touches pass through to the game

  static func color(_ hex: String) -> UIColor {
    var h = hex; if h.hasPrefix("#") { h.removeFirst() }; var v: UInt64 = 0; Scanner(string: h).scanHexInt64(&v)
    return UIColor(red: CGFloat((v >> 16) & 255) / 255, green: CGFloat((v >> 8) & 255) / 255, blue: CGFloat(v & 255) / 255, alpha: 1)
  }
  private func fill(_ t: String, _ vals: JSONObject) -> String {
    var s = t; for (k, v) in vals { let r: String
      if let n = v as? NSNumber { r = n.doubleValue == n.doubleValue.rounded() ? String(Int(n.doubleValue)) : String(format: "%.2f", n.doubleValue) } else { r = "\(v)" }
      s = s.replacingOccurrences(of: "{\(k)}", with: r) }
    return s
  }
  func update(_ layout: JSONObject) {
    let screens = layout.arr("screens").filter { $0.bool("visible") }; let vals = layout.obj("values")
    var specs: [JSONObject] = []; for s in screens { specs += s.arr("widgets").filter { $0.bool("visible") } }
    let sig = specs.map { $0.str("id") + $0.str("type") + $0.str("text") }.joined(separator: "|")
    if sig != signature { rebuild(specs); signature = sig }
    for it in items {
      let t = it.spec.str("type")
      if t == "bar" {
        let cur = vals.num(it.spec.str("bind")), mx = max(vals.num(it.spec.str("max")), 1)
        it.fill?.frame.size.width = max(0, min(1, cur / mx)) * it.view.bounds.width
        it.label?.text = "\(fill(it.spec.str("label"), vals))  \(Int(cur.rounded()))/\(Int(mx))"
      } else if t == "text" { it.label?.text = fill(it.spec.str("text"), vals) }
      else if t == "button", let b = it.view.viewWithTag(9) {
        if let o = b.viewWithTag(11) as? UILabel { let key = it.spec.str("cd"); let rem = key.isEmpty ? 0 : vals.num(key); o.isHidden = rem <= 0.05; o.text = String(format: "%.0f", ceil(rem)); o.frame = b.bounds }
        let nk = it.spec.str("needKey"); if !nk.isEmpty { b.alpha = vals.num(nk) >= it.spec.num("needMin") ? 1 : 0.45 }
      }
    }
    updateTargets(layout.arr("targets"))
    setNeedsLayout()
  }
  private func updateTargets(_ t: [JSONObject]) {
    while tagViews.count < t.count { let v = UIView(); v.backgroundColor = UIColor.black.withAlphaComponent(0.6); v.layer.cornerRadius = 3; v.clipsToBounds = true; v.isUserInteractionEnabled = false
      let f = UIView(); f.tag = 1; v.addSubview(f); addSubview(v); tagViews.append(v) }
    for (i, v) in tagViews.enumerated() {
      if i >= t.count { v.isHidden = true; continue }
      let d = t[i]; v.isHidden = false; let w: CGFloat = 56, h: CGFloat = 7
      v.frame = CGRect(x: CGFloat(d.num("x")) * bounds.width - w / 2, y: CGFloat(d.num("y")) * bounds.height - h / 2, width: w, height: h)
      if let f = v.viewWithTag(1) { f.backgroundColor = d.bool("civil") ? UIColor.systemBlue : UIColor.systemRed; f.frame = CGRect(x: 0, y: 0, width: w * CGFloat(max(0, min(1, d.num("hp") / max(d.num("hpMax"), 1)))), height: h) }
    }
  }
  private func rebuild(_ specs: [JSONObject]) {
    subviews.forEach { $0.removeFromSuperview() }; items = []
    for sp in specs {
      let t = sp.str("type"); let col = GameHudView.color(sp.str("color").isEmpty ? "#ffffff" : sp.str("color")); let v = UIView(); var fillV: UIView?; var lab: UILabel?
      if t == "bar" {
        v.backgroundColor = UIColor.black.withAlphaComponent(0.55); v.layer.cornerRadius = 4; v.clipsToBounds = true
        let f = UIView(); f.backgroundColor = col; v.addSubview(f); fillV = f
        let l = UILabel(); l.font = .systemFont(ofSize: 10, weight: .bold); l.textColor = .white; l.tag = 7; v.addSubview(l); lab = l
      } else if t == "text" {
        let l = UILabel(); l.font = .systemFont(ofSize: 13, weight: .semibold); l.textColor = col; l.numberOfLines = 2; l.layer.shadowColor = UIColor.black.cgColor; l.layer.shadowRadius = 2; l.layer.shadowOpacity = 1; l.layer.shadowOffset = .zero
        l.textAlignment = sp.str("anchor").hasSuffix("Right") ? .right : (sp.str("anchor") == "center" ? .center : .left); v.addSubview(l); lab = l
      } else if t == "button" {
        let b = UIButton(type: .system); b.setTitleColor(.white, for: .normal); b.titleLabel?.numberOfLines = 2; b.titleLabel?.textAlignment = .center; b.tag = 9
        if sp.str("style") == "round" {   // purple round touch button (icon + small caption), optional cooldown overlay / "needs value" dimming
          let icon = sp.str("text"), cap = sp.str("caption"); let t = NSMutableAttributedString(string: icon, attributes: [.font: UIFont.systemFont(ofSize: 18), .foregroundColor: UIColor.white])
          if !cap.isEmpty { t.append(NSAttributedString(string: "\n" + cap, attributes: [.font: UIFont.systemFont(ofSize: 7, weight: .heavy), .foregroundColor: UIColor.white])) }
          b.setAttributedTitle(t, for: .normal); b.backgroundColor = GameHudView.color(sp.str("color").isEmpty ? "#7a3cff" : sp.str("color")).withAlphaComponent(0.88)
          b.layer.borderColor = UIColor.white.withAlphaComponent(0.7).cgColor; b.layer.borderWidth = 1.5; b.layer.cornerRadius = CGFloat(min(sp.num("w"), sp.num("h"))) / 2; b.clipsToBounds = true
          let o = UILabel(); o.tag = 11; o.backgroundColor = UIColor.black.withAlphaComponent(0.6); o.textColor = .white; o.textAlignment = .center; o.font = .monospacedDigitSystemFont(ofSize: 15, weight: .bold); o.isHidden = true; o.isUserInteractionEnabled = false; b.addSubview(o)
        } else { b.setTitle(sp.str("text"), for: .normal); b.titleLabel?.font = .systemFont(ofSize: 14, weight: .bold); b.backgroundColor = UIColor.black.withAlphaComponent(0.65); b.layer.cornerRadius = 8 }
        let action = sp.str("action"), args = sp["args"] as? JSONObject ?? [:]
        if sp.bool("hold") {   // hold button: the action is sent with down=true while the finger is on it and down=false when it lifts, leaves or is cancelled
          var dn = args; dn["down"] = true; var up = args; up["down"] = false
          b.addAction(UIAction { [weak self] _ in self?.onAction?(action, dn) }, for: [.touchDown])
          b.addAction(UIAction { [weak self] _ in self?.onAction?(action, up) }, for: [.touchUpInside, .touchUpOutside, .touchCancel, .touchDragExit])
        } else { b.addAction(UIAction { [weak self] _ in self?.onAction?(action, args) }, for: .touchUpInside) }
        v.addSubview(b)
      }
      addSubview(v); items.append(Item(spec: sp, view: v, fill: fillV, label: lab))
    }
  }
  override func layoutSubviews() {
    super.layoutSubviews(); let W = bounds.width, H = bounds.height, g = safeAreaInsets
    for it in items {
      let sp = it.spec; let w = CGFloat(sp.num("w")), h = CGFloat(sp.num("h")), x = CGFloat(sp.num("x")), y = CGFloat(sp.num("y"))
      var o = CGPoint.zero
      switch sp.str("anchor") {
      case "topRight": o = CGPoint(x: W - g.right + x - w, y: g.top + y)
      case "bottomCenter": o = CGPoint(x: W / 2 + x - w / 2, y: H - g.bottom + y - h)
      case "bottomRight": o = CGPoint(x: W - g.right + x - w, y: H - g.bottom + y - h)
      case "bottomLeft": o = CGPoint(x: g.left + x, y: H - g.bottom + y - h)
      case "center": o = CGPoint(x: W / 2 + x - w / 2, y: H / 2 + y - h / 2)
      default: o = CGPoint(x: g.left + x, y: g.top + y)
      }
      it.view.frame = CGRect(x: o.x, y: o.y, width: w, height: h)
      if let l = it.label { l.frame = it.view.bounds.insetBy(dx: sp.str("type") == "bar" ? 6 : 0, dy: 0) }
      if let b = it.view.viewWithTag(9) { b.frame = it.view.bounds; b.viewWithTag(11)?.frame = b.bounds }
      if sp.str("type") == "bar", let f = it.fill { let vals = lastValues; let mx = max(vals.num(sp.str("max")), 1); f.frame = CGRect(x: 0, y: 0, width: CGFloat(max(0, min(1, vals.num(sp.str("bind")) / mx))) * w, height: h) }
    }
  }
  private var lastValues: JSONObject { stored }
  private var stored: JSONObject = [:]
  func setValues(_ layout: JSONObject) { stored = layout.obj("values"); update(layout) }
}
