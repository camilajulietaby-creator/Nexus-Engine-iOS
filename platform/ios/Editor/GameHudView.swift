import UIKit
// In-game HUD drawn from the project's saved layout (Hud/hud.json, owned by the C++ editor core: panel "hudLayout" = screens of widgets + live values + markers).
// Widgets: bar (label + fill), text ({placeholders} filled from the live values), button (calls an editor action). Also draws the projected `markers`
// (Madero order / delivery targets: distance + edge arrows). With `nativeMadero` the Madero main screen is replaced by MaderoStatusView (modern layout) and the other
// Madero screens (board / shop / summary / collection) get a dark backdrop card. UNVERIFIED on device: compiled in CI only.
final class GameHudView: UIView {
  var onAction: ((String, JSONObject) -> Void)?
  var onModalChange: ((Bool) -> Void)?          // a Madero screen (board, shop, summary, collection) opened / closed
  var nativeMadero = false { didSet { setNeedsLayout() } }
  private(set) var modalOpen = false
  private struct Item { let spec: JSONObject; let view: UIView; let fill: UIView?; let label: UILabel? }
  private var items: [Item] = []; private var signature = ""
  private let backdrop = UIView(); private let container = PassthroughView()
  private let status = MaderoStatusView(); private let markersView = MaderoMarkersView()
  private var tagViews: [UIView] = []   // health bars over foes / civilians (normalised screen positions come from the core, panel "hudLayout".targets)
  private var stored: JSONObject = [:]
  private var mainVisible = false

  override init(frame: CGRect) {
    super.init(frame: frame); isUserInteractionEnabled = true
    backdrop.backgroundColor = UIColor(red: 0.03, green: 0.05, blue: 0.10, alpha: 0.82); backdrop.layer.cornerRadius = 16; backdrop.layer.cornerCurve = .continuous; backdrop.isHidden = true
    addSubview(backdrop); addSubview(container); addSubview(status); addSubview(markersView)
    status.isHidden = true
  }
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
  /// Local message in the toast slot (Madero native HUD only).
  func flash(_ text: String) { status.flash(text) }

  func setValues(_ layout: JSONObject) { stored = layout.obj("values"); update(layout) }
  func update(_ layout: JSONObject) {
    let screens = layout.arr("screens").filter { $0.bool("visible") }; let vals = layout.obj("values")
    var specs: [JSONObject] = []; var modal = false; mainVisible = false
    for s in screens {
      let sid = s.str("id")
      if nativeMadero && sid == "madero.main" { mainVisible = true; continue }   // drawn by MaderoStatusView
      if nativeMadero && sid.hasPrefix("madero.") { modal = true }
      specs += s.arr("widgets").filter { $0.bool("visible") }
    }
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
    status.isHidden = !(nativeMadero && mainVisible) || modal
    if nativeMadero && mainVisible { status.update(vals) }
    // projected markers (orders to pick up / deliver): the kind of marker i comes from the text of order line i+1 ("Retirá…", "Entregá…", "¡Gaviota!…")
    var kinds: [Int] = []
    for i in 1...4 { let s = vals.str("ord\(i)"); if s.isEmpty { break }; kinds.append(MaderoParse.tracker(s).kind) }
    let mk = layout.arr("markers")
    markersView.isHidden = modal || mk.isEmpty
    if !mk.isEmpty && !modal { markersView.update(mk, kinds: kinds) }
    updateTargets(layout.arr("targets"))
    if modal != modalOpen { modalOpen = modal; onModalChange?(modal) }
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
    container.subviews.forEach { $0.removeFromSuperview() }; items = []
    for sp in specs {
      let t = sp.str("type"); let col = GameHudView.color(sp.str("color").isEmpty ? "#ffffff" : sp.str("color")); let v = UIView(); var fillV: UIView?; var lab: UILabel?
      if t == "bar" {
        v.backgroundColor = UIColor.black.withAlphaComponent(0.55); v.layer.cornerRadius = 4; v.clipsToBounds = true
        let f = UIView(); f.backgroundColor = col; v.addSubview(f); fillV = f
        let l = UILabel(); l.font = .systemFont(ofSize: 10, weight: .bold); l.textColor = .white; l.tag = 7; v.addSubview(l); lab = l
      } else if t == "text" {
        let l = UILabel(); l.font = .systemFont(ofSize: 13, weight: .semibold); l.textColor = col; l.numberOfLines = max(1, Int(sp.num("h") / 16)); l.adjustsFontSizeToFitWidth = true; l.minimumScaleFactor = 0.7
        l.layer.shadowColor = UIColor.black.cgColor; l.layer.shadowRadius = 2; l.layer.shadowOpacity = 1; l.layer.shadowOffset = .zero
        l.textAlignment = sp.str("anchor").hasSuffix("Right") ? .right : (sp.str("anchor") == "center" ? .center : .left); v.addSubview(l); lab = l
      } else if t == "button" {
        let b = UIButton(type: .system); b.setTitleColor(.white, for: .normal); b.titleLabel?.numberOfLines = 2; b.titleLabel?.textAlignment = .center; b.tag = 9
        if sp.str("style") == "round" {   // purple round touch button (icon + small caption), optional cooldown overlay / "needs value" dimming
          let icon = sp.str("text"), cap = sp.str("caption"); let t = NSMutableAttributedString(string: icon, attributes: [.font: UIFont.systemFont(ofSize: 18), .foregroundColor: UIColor.white])
          if !cap.isEmpty { t.append(NSAttributedString(string: "\n" + cap, attributes: [.font: UIFont.systemFont(ofSize: 7, weight: .heavy), .foregroundColor: UIColor.white])) }
          b.setAttributedTitle(t, for: .normal); b.backgroundColor = GameHudView.color(sp.str("color").isEmpty ? "#7a3cff" : sp.str("color")).withAlphaComponent(0.88)
          b.layer.borderColor = UIColor.white.withAlphaComponent(0.7).cgColor; b.layer.borderWidth = 1.5; b.layer.cornerRadius = CGFloat(min(sp.num("w"), sp.num("h"))) / 2; b.clipsToBounds = true
          let o = UILabel(); o.tag = 11; o.backgroundColor = UIColor.black.withAlphaComponent(0.6); o.textColor = .white; o.textAlignment = .center; o.font = .monospacedDigitSystemFont(ofSize: 15, weight: .bold); o.isHidden = true; o.isUserInteractionEnabled = false; b.addSubview(o)
        } else {
          b.setTitle(sp.str("text"), for: .normal); b.titleLabel?.font = .systemFont(ofSize: 14, weight: .bold)
          if nativeMadero { b.backgroundColor = UIColor(red: 0.16, green: 0.42, blue: 0.85, alpha: 0.95); b.layer.cornerRadius = 10; b.layer.cornerCurve = .continuous }
          else { b.backgroundColor = UIColor.black.withAlphaComponent(0.65); b.layer.cornerRadius = 8 }
        }
        let action = sp.str("action"), args = sp["args"] as? JSONObject ?? [:]
        if sp.bool("hold") {   // hold button: the action is sent with down=true while the finger is on it and down=false when it lifts, leaves or is cancelled
          var dn = args; dn["down"] = true; var up = args; up["down"] = false
          b.addAction(UIAction { [weak self] _ in self?.onAction?(action, dn) }, for: [.touchDown])
          b.addAction(UIAction { [weak self] _ in self?.onAction?(action, up) }, for: [.touchUpInside, .touchUpOutside, .touchCancel, .touchDragExit])
        } else { b.addAction(UIAction { [weak self] _ in self?.onAction?(action, args) }, for: .touchUpInside) }
        v.addSubview(b)
      }
      container.addSubview(v); items.append(Item(spec: sp, view: v, fill: fillV, label: lab))
    }
  }
  override func layoutSubviews() {
    super.layoutSubviews(); let W = bounds.width, H = bounds.height, g = safeAreaInsets
    container.frame = bounds; status.frame = bounds; markersView.frame = bounds
    var box = CGRect.null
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
      it.view.frame = CGRect(x: o.x, y: o.y, width: w, height: h); box = box.union(it.view.frame)
      if let l = it.label { l.frame = it.view.bounds.insetBy(dx: sp.str("type") == "bar" ? 6 : 0, dy: 0) }
      if let b = it.view.viewWithTag(9) { b.frame = it.view.bounds; b.viewWithTag(11)?.frame = b.bounds }
      if sp.str("type") == "bar", let f = it.fill { let vals = stored; let mx = max(vals.num(sp.str("max")), 1); f.frame = CGRect(x: 0, y: 0, width: CGFloat(max(0, min(1, vals.num(sp.str("bind")) / mx))) * w, height: h) }
    }
    if modalOpen && nativeMadero && !box.isNull { backdrop.frame = box.insetBy(dx: -16, dy: -14); backdrop.isHidden = false } else { backdrop.isHidden = true }
    backdrop.isUserInteractionEnabled = !backdrop.isHidden   // a open board / shop swallows touches (no camera look behind it)
  }
}
