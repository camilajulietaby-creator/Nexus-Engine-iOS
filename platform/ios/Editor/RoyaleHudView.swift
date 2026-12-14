import UIKit
// Madero Royale HUD (G06). Reads the JSON of the `royale.status` action (see docs/ROYALE_DESIGN.md and docs/game/UI.md) and draws: minimap, alive / kills, zone timer,
// vitals (hp, armor, helmet), weapon + ammo, heal counts, pickup prompt, kill feed, banners, plane / parachute hint and the results screen. Only displays and forwards intent:
// every button calls `onAction(actionId, argsJsonString)`. UNVERIFIED: written without a Swift compiler, compiled by the macOS CI only.

enum RoyaleColors {
  static func rarity(_ key: String) -> UIColor {
    switch key {
    case "uncommon": return UIColor(red: 0.20, green: 0.78, blue: 0.35, alpha: 1)
    case "rare": return UIColor(red: 0.29, green: 0.64, blue: 1.0, alpha: 1)
    case "epic": return UIColor(red: 0.75, green: 0.35, blue: 0.95, alpha: 1)
    default: return UIColor.white
    }
  }
  static let zone = UIColor(red: 0.39, green: 0.82, blue: 1.0, alpha: 1)
  static let danger = UIColor(red: 1.0, green: 0.27, blue: 0.23, alpha: 1)
}

/// North-up minimap. Coordinates come from `minimap` in the status: u, v in 0...1 (0,0 = north-west corner), zone rings as (u, v, r = fraction of the map width).
final class RoyaleMinimapView: UIView {
  private var minimap: JSONObject = [:]
  private var fwdX: Double = 0
  private var fwdZ: Double = -1
  override init(frame: CGRect) {
    super.init(frame: frame)
    backgroundColor = UIColor(red: 0.04, green: 0.06, blue: 0.12, alpha: 0.62)
    layer.cornerRadius = 12; layer.borderWidth = 1.5; layer.borderColor = UIColor(white: 1, alpha: 0.35).cgColor; clipsToBounds = true
    isUserInteractionEnabled = false; isAccessibilityElement = true; accessibilityLabel = "Minimapa"
  }
  required init?(coder: NSCoder) { fatalError("not used") }
  func update(minimap: JSONObject, fwdX: Double, fwdZ: Double) {
    self.minimap = minimap; self.fwdX = fwdX; self.fwdZ = fwdZ; setNeedsDisplay()
  }
  private func pt(_ u: Double, _ v: Double) -> CGPoint {
    return CGPoint(x: CGFloat(u) * bounds.width, y: CGFloat(v) * bounds.height)
  }
  private func ring(_ c: JSONObject, _ color: UIColor, _ width: CGFloat, _ filled: Bool) {
    if c.isEmpty { return }
    let center: CGPoint = pt(c.num("u"), c.num("v"))
    let r: CGFloat = CGFloat(c.num("r")) * bounds.width
    if r <= 0.5 { return }
    let path = UIBezierPath(arcCenter: center, radius: r, startAngle: 0, endAngle: CGFloat.pi * 2, clockwise: true)
    if filled { color.withAlphaComponent(0.10).setFill(); path.fill() }
    color.setStroke(); path.lineWidth = width; path.stroke()
  }
  override func draw(_ rect: CGRect) {
    if minimap.isEmpty { return }
    ring(minimap.obj("zone"), RoyaleColors.zone, 2, true)
    ring(minimap.obj("nextZone"), UIColor.white, 1.5, false)
    let plane: JSONObject = minimap.obj("plane")
    if plane.bool("active") {
      let a: CGPoint = pt(plane.num("u0"), plane.num("v0")); let b: CGPoint = pt(plane.num("u1"), plane.num("v1"))
      let p = UIBezierPath(); p.move(to: a); p.addLine(to: b); p.lineWidth = 1.5; UIColor(white: 1, alpha: 0.6).setStroke()
      p.setLineDash([4, 4], count: 2, phase: 0); p.stroke()
    }
    let markers: [JSONObject] = minimap.arr("markers")
    for m in markers {
      let kind: String = m.str("kind"); let c: CGPoint = pt(m.num("u"), m.num("v"))
      if kind == "me" { drawMe(c); continue }
      var color: UIColor = UIColor.white; var radius: CGFloat = 2.5
      if kind == "rare" { color = UIColor(red: 0.75, green: 0.35, blue: 0.95, alpha: 1); radius = 3.5 }
      else if kind == "ally" { color = MX.green; radius = 4 }
      else if kind == "downed" { color = RoyaleColors.danger; radius = 4 }
      else if kind == "plane" { color = MX.gold; radius = 5 }
      else { color = UIColor(white: 1, alpha: 0.7) }
      color.setFill(); UIBezierPath(ovalIn: CGRect(x: c.x - radius, y: c.y - radius, width: radius * 2, height: radius * 2)).fill()
    }
  }
  private func drawMe(_ c: CGPoint) {
    // screen direction: east = +x, north = -y (v grows to the south), so a world forward (fx, fz) points to (fx, -fz)
    var dx: Double = fwdX; var dy: Double = -fwdZ; let l: Double = (dx * dx + dy * dy).squareRoot()
    if l < 0.0001 { dx = 0; dy = -1 } else { dx /= l; dy /= l }
    let tip = CGPoint(x: c.x + CGFloat(dx) * 8, y: c.y + CGFloat(dy) * 8)
    let left = CGPoint(x: c.x - CGFloat(dx) * 5 - CGFloat(dy) * 5, y: c.y - CGFloat(dy) * 5 + CGFloat(dx) * 5)
    let right = CGPoint(x: c.x - CGFloat(dx) * 5 + CGFloat(dy) * 5, y: c.y - CGFloat(dy) * 5 - CGFloat(dx) * 5)
    let p = UIBezierPath(); p.move(to: tip); p.addLine(to: left); p.addLine(to: right); p.close()
    MX.gold.setFill(); p.fill(); UIColor.black.setStroke(); p.lineWidth = 1; p.stroke()
  }
}

/// Horizontal bar with a track and a fill (0...1).
final class RoyaleBar: UIView {
  private let fill = UIView()
  private var ratio: CGFloat = 1
  init(color: UIColor) {
    super.init(frame: .zero)
    backgroundColor = UIColor(white: 1, alpha: 0.16); layer.cornerRadius = 5; clipsToBounds = true; isUserInteractionEnabled = false
    fill.backgroundColor = color; addSubview(fill)
  }
  required init?(coder: NSCoder) { fatalError("not used") }
  func set(_ r: Double, color: UIColor?) {
    var v: Double = r; if !(v >= 0) { v = 0 }; if v > 1 { v = 1 }
    ratio = CGFloat(v); if let c = color { fill.backgroundColor = c }; setNeedsLayout()
  }
  override func layoutSubviews() { super.layoutSubviews(); fill.frame = CGRect(x: 0, y: 0, width: bounds.width * ratio, height: bounds.height) }
}

final class RoyaleResultView: UIView {
  var onAgain: (() -> Void)?
  var onExit: (() -> Void)?
  private let dim = UIView(); private let card = UIView()
  private let titleL = MX.label(26, .heavy, MX.gold); private let placeL = MX.label(46, .heavy, .white); private let detailL = MX.label(15, .semibold, UIColor(white: 1, alpha: 0.85))
  private let againB = UIButton(type: .system); private let exitB = UIButton(type: .system)
  override init(frame: CGRect) {
    super.init(frame: frame); overrideUserInterfaceStyle = .dark
    dim.backgroundColor = UIColor(white: 0, alpha: 0.6); addSubview(dim)
    card.backgroundColor = UIColor(red: 0.07, green: 0.09, blue: 0.16, alpha: 0.96); card.layer.cornerRadius = 18; card.layer.cornerCurve = .continuous; addSubview(card)
    titleL.textAlignment = .center; titleL.adjustsFontSizeToFitWidth = true; titleL.minimumScaleFactor = 0.6
    placeL.textAlignment = .center; detailL.textAlignment = .center; detailL.numberOfLines = 2
    for b in [againB, exitB] {
      b.titleLabel?.font = UIFont.systemFont(ofSize: 17, weight: .bold); b.setTitleColor(.white, for: .normal); b.layer.cornerRadius = 12; b.layer.cornerCurve = .continuous
    }
    againB.setTitle("Jugar otra vez", for: .normal); againB.backgroundColor = MX.green
    exitB.setTitle("Salir", for: .normal); exitB.backgroundColor = UIColor(white: 1, alpha: 0.18)
    againB.addTarget(self, action: #selector(tapAgain), for: .touchUpInside); exitB.addTarget(self, action: #selector(tapExit), for: .touchUpInside)
    againB.accessibilityLabel = "Jugar otra vez"; exitB.accessibilityLabel = "Salir al menú"
    for v in [titleL, placeL, detailL, againB, exitB] as [UIView] { card.addSubview(v) }
  }
  required init?(coder: NSCoder) { fatalError("not used") }
  @objc private func tapAgain() { onAgain?() }
  @objc private func tapExit() { onExit?() }
  func show(result: JSONObject) {
    let won: Bool = result.bool("won")
    titleL.text = result.str("title").isEmpty ? (won ? "¡CAMPEÓN DE MADERO!" : "Fin de la partida") : result.str("title")
    titleL.textColor = won ? MX.gold : UIColor.white
    placeL.text = "#" + String(Int(result.num("placement")))
    detailL.text = "Bajas: " + String(Int(result.num("kills"))) + "   XP: " + String(Int(result.num("xp"))) + "   Monedas: " + String(Int(result.num("coins"))) + "\nDuración " + result.str("duration")
    isHidden = false; alpha = 0; UIAccessibility.post(notification: .screenChanged, argument: titleL); UIView.animate(withDuration: 0.25) { self.alpha = 1 }
  }
  override func layoutSubviews() {
    super.layoutSubviews()
    let W: CGFloat = bounds.width, H: CGFloat = bounds.height, g: UIEdgeInsets = safeAreaInsets
    dim.frame = bounds
    let cw: CGFloat = min(380, W - g.left - g.right - 32); let ch: CGFloat = min(300, H - g.top - g.bottom - 16)
    card.frame = CGRect(x: (W - cw) / 2, y: g.top + (H - g.top - g.bottom - ch) / 2, width: cw, height: ch)
    titleL.frame = CGRect(x: 16, y: 14, width: cw - 32, height: 34)
    placeL.frame = CGRect(x: 16, y: 52, width: cw - 32, height: 56)
    detailL.frame = CGRect(x: 16, y: 112, width: cw - 32, height: 44)
    againB.frame = CGRect(x: 16, y: max(166, ch - 124), width: cw - 32, height: 52)
    exitB.frame = CGRect(x: 16, y: max(226, ch - 62), width: cw - 32, height: 48)
  }
}

final class RoyaleHudView: PassthroughView {
  /// (action id, json args string) -> forwarded to the bridge by the view controller.
  var onAction: ((String, String) -> Void)?
  var onResultAgain: (() -> Void)?
  var onResultExit: (() -> Void)?
  private let minimap = RoyaleMinimapView()
  private let aliveCard = MX.card(); private let aliveL = MX.label(15, .heavy, .white); private let killsL = MX.label(13, .semibold, MX.orange)
  private let zoneCard = MX.card(); private let zoneL = MX.label(14, .heavy, RoyaleColors.zone); private let zoneSubL = MX.label(11, .semibold, UIColor(white: 1, alpha: 0.75))
  private let bannerL = MX.label(30, .heavy, MX.gold); private let hintL = MX.label(15, .bold, .white)
  private let vitalsCard = MX.card(); private let hpBar = RoyaleBar(color: MX.green); private let armorBar = RoyaleBar(color: MX.cyan); private let helmetBar = RoyaleBar(color: UIColor(red: 0.75, green: 0.35, blue: 0.95, alpha: 1))
  private let hpL = MX.label(12, .heavy, .white); private let healL = MX.label(11, .semibold, UIColor(white: 1, alpha: 0.85))
  private let weaponCard = MX.card(); private let weaponL = MX.label(14, .heavy, .white); private let ammoL = UILabel(); private let slotL = MX.label(10, .semibold, UIColor(white: 1, alpha: 0.7)); private let progressBar = RoyaleBar(color: MX.gold)
  private let feedL = UILabel(); private let toastL = MX.label(14, .semibold, .white)
  private let pickupStack = UIStackView(); private var pickupButtons: [UIButton] = []
  private let result = RoyaleResultView()
  private var lastNearbySignature = ""
  private var lastEventKeys = Set<String>()
  private var lastPhase = ""
  private var toastWork: DispatchWorkItem?
  private(set) var lastStatus: JSONObject = [:]

  override init(frame: CGRect) {
    super.init(frame: frame)
    aliveL.textAlignment = .center; killsL.textAlignment = .center
    zoneL.textAlignment = .center; zoneSubL.textAlignment = .center; zoneL.adjustsFontSizeToFitWidth = true; zoneL.minimumScaleFactor = 0.6; zoneSubL.adjustsFontSizeToFitWidth = true; zoneSubL.minimumScaleFactor = 0.6
    bannerL.textAlignment = .center; bannerL.adjustsFontSizeToFitWidth = true; bannerL.minimumScaleFactor = 0.5; bannerL.shadowColor = UIColor.black; bannerL.shadowOffset = CGSize(width: 0, height: 1)
    hintL.textAlignment = .center; hintL.adjustsFontSizeToFitWidth = true; hintL.minimumScaleFactor = 0.6; hintL.shadowColor = UIColor.black; hintL.shadowOffset = CGSize(width: 0, height: 1)
    ammoL.font = UIFont.monospacedDigitSystemFont(ofSize: 22, weight: .heavy); ammoL.textColor = UIColor.white; ammoL.textAlignment = .right; ammoL.adjustsFontSizeToFitWidth = true; ammoL.minimumScaleFactor = 0.6
    feedL.font = UIFont.systemFont(ofSize: 12, weight: .semibold); feedL.textColor = UIColor.white; feedL.numberOfLines = 5; feedL.textAlignment = .right
    feedL.shadowColor = UIColor.black; feedL.shadowOffset = CGSize(width: 0, height: 1); feedL.isUserInteractionEnabled = false
    toastL.textAlignment = .center; toastL.alpha = 0; toastL.backgroundColor = MX.panel; toastL.layer.cornerRadius = 10; toastL.clipsToBounds = true
    pickupStack.axis = .vertical; pickupStack.spacing = 6; pickupStack.alignment = .fill
    hpBar.isAccessibilityElement = true; hpBar.accessibilityLabel = "Vida"
    let views: [UIView] = [minimap, aliveCard, aliveL, killsL, zoneCard, zoneL, zoneSubL, bannerL, hintL, vitalsCard, hpBar, armorBar, helmetBar, hpL, healL, weaponCard, weaponL, ammoL, slotL, progressBar, feedL, toastL, pickupStack, result]
    for v in views { addSubview(v) }
    result.isHidden = true
    result.onAgain = { [weak self] in self?.onResultAgain?() }
    result.onExit = { [weak self] in self?.onResultExit?() }
    aliveL.isAccessibilityElement = true; zoneL.isAccessibilityElement = true; bannerL.isAccessibilityElement = true
  }
  required init?(coder: NSCoder) { fatalError("not used") }

  // MARK: status
  /// Applies one `royale.status` json. Missing or wrong-typed fields fall back to neutral values (the JSON helpers never crash).
  func apply(status: JSONObject) {
    lastStatus = status
    let phase: String = status.str("phase"); let me: JSONObject = status.obj("me"); let zone: JSONObject = status.obj("zone"); let texts: JSONObject = status.obj("texts")
    let active: Bool = phase == "plane" || phase == "playing"
    let ended: Bool = phase == "ended"
    minimap.isHidden = !active; aliveCard.isHidden = !active; aliveL.isHidden = !active; killsL.isHidden = !active; zoneCard.isHidden = !active; zoneL.isHidden = !active; zoneSubL.isHidden = !active
    vitalsCard.isHidden = !active; hpBar.isHidden = !active; armorBar.isHidden = !active; helmetBar.isHidden = !active; hpL.isHidden = !active; healL.isHidden = !active
    weaponCard.isHidden = !active; weaponL.isHidden = !active; ammoL.isHidden = !active; slotL.isHidden = !active; feedL.isHidden = !active
    minimap.update(minimap: status.obj("minimap"), fwdX: me.num("fwdX"), fwdZ: me.num("fwdZ"))
    aliveL.text = texts.str("alive").isEmpty ? "Vivos " + String(Int(status.num("alive"))) : texts.str("alive")
    killsL.text = texts.str("kills"); aliveL.accessibilityLabel = aliveL.text
    let zoneText: String = texts.str("zone"); zoneL.text = zoneText
    var sub: String = ""
    if zone.bool("shrinking") { sub = "Cerrando a " + String(Int(zone.num("nextR"))) + " m" }
    else if !zone.bool("finalPhase") { sub = "Próxima zona: " + zone.str("clock") }
    if !zone.bool("inside") && phase == "playing" { sub = "A " + String(Int(zone.num("playerDist"))) + " m de la zona" }
    zoneSubL.text = sub
    zoneL.textColor = (!zone.bool("inside") && phase == "playing") ? RoyaleColors.danger : (zone.bool("warn") ? MX.orange : RoyaleColors.zone)
    zoneL.accessibilityLabel = zoneText + ". " + sub
    bannerL.text = texts.str("banner"); hintL.text = texts.str("hint"); bannerL.accessibilityLabel = bannerL.text
    applyVitals(me)
    applyWeapon(me)
    applyFeed(status.arr("feed"))
    applyNearby(status.arr("nearby"), canPick: phase == "playing" && me.str("state") == "alive")
    handleEvents(status.arr("events"))
    if ended { if result.isHidden { result.show(result: status.obj("result")) } } else { result.isHidden = true }
    if phase != lastPhase { lastPhase = phase; if phase == "plane" { flash("Saltá cuando quieras") } else if phase == "playing" { lastEventKeys.removeAll() } }
    setNeedsLayout()
  }
  private func applyVitals(_ me: JSONObject) {
    let hp: Double = me.num("hp"); let hpMax: Double = max(1, me.num("hpMax"))
    let low: Bool = hp / hpMax < 0.3
    hpBar.set(hp / hpMax, color: low ? RoyaleColors.danger : MX.green)
    let aLvl: Int = Int(me.num("armorLevel")); let hLvl: Int = Int(me.num("helmetLevel"))
    armorBar.set(aLvl > 0 ? me.num("armor") / Double(aLvl * 50) : 0, color: nil); helmetBar.set(hLvl > 0 ? me.num("helmet") / Double(hLvl * 30) : 0, color: nil)
    armorBar.alpha = aLvl > 0 ? 1 : 0.25; helmetBar.alpha = hLvl > 0 ? 1 : 0.25
    var st: String = "Vida " + String(Int(hp.rounded())) + "/" + String(Int(hpMax))
    if me.str("state") == "downed" { st = "¡Caído! " + st }
    hpL.text = st; hpBar.accessibilityValue = st
    let heal: JSONObject = me.obj("heal"); let gad: JSONObject = me.obj("gadgets")
    healL.text = "Vendas " + String(Int(heal.num("venda"))) + "  Botiquines " + String(Int(heal.num("botiquin"))) + "  Mates " + String(Int(heal.num("mate"))) + "   Granadas " + String(Int(gad.num("frag")))
  }
  private func applyWeapon(_ me: JSONObject) {
    let weapons: [JSONObject] = me.arr("weapons"); let activeSlot: Int = Int(me.num("active"))
    var cur: JSONObject = [:]
    for w in weapons where Int(w.num("slot")) == activeSlot { cur = w }
    if cur.isEmpty { weaponL.text = "Sin arma"; weaponL.textColor = UIColor.white; ammoL.text = ""; slotL.text = ""; }
    else {
      weaponL.text = cur.str("name"); weaponL.textColor = RoyaleColors.rarity(cur.str("rarity"))
      ammoL.text = cur.bool("melee") ? "—" : String(Int(cur.num("mag"))) + " / " + String(Int(cur.num("ammoReserve")))
      slotL.text = "Arma " + String(activeSlot + 1) + " de 2"
    }
    ammoL.accessibilityLabel = "Munición " + (ammoL.text ?? "")
    let rl: Double = me.num("reloading"); let us: Double = me.num("using")
    if rl > 0 { progressBar.isHidden = false; progressBar.set(rl, color: MX.gold); slotL.text = "Recargando…" }
    else if us > 0 { progressBar.isHidden = false; progressBar.set(us, color: MX.green); slotL.text = "Usando…" }
    else { progressBar.isHidden = true }
  }
  private func applyFeed(_ feed: [JSONObject]) {
    var lines: [String] = []
    for f in feed { lines.append(f.str("text")) }
    feedL.text = lines.reversed().joined(separator: "\n")   // newest on top
    feedL.accessibilityLabel = "Registro de bajas"
  }
  private func applyNearby(_ nearby: [JSONObject], canPick: Bool) {
    var sig: String = canPick ? "1" : "0"
    for n in nearby { sig += "|" + String(Int(n.num("index"))) + n.str("name") }
    if sig == lastNearbySignature { return }
    lastNearbySignature = sig
    for b in pickupButtons { pickupStack.removeArrangedSubview(b); b.removeFromSuperview() }
    pickupButtons.removeAll()
    if !canPick { return }
    var count: Int = 0
    for n in nearby {
      if count >= 3 { break }
      let b = UIButton(type: .system); let name: String = n.str("name")
      b.setTitle("Agarrar: " + name, for: .normal); b.setTitleColor(RoyaleColors.rarity(n.str("rarity")), for: .normal)
      b.titleLabel?.font = UIFont.systemFont(ofSize: 14, weight: .bold); b.titleLabel?.adjustsFontSizeToFitWidth = true; b.titleLabel?.minimumScaleFactor = 0.7
      b.backgroundColor = MX.panel; b.layer.cornerRadius = 10; b.layer.cornerCurve = .continuous; b.layer.borderWidth = 1.5; b.layer.borderColor = RoyaleColors.rarity(n.str("rarity")).withAlphaComponent(0.8).cgColor
      b.accessibilityLabel = "Agarrar " + name
      let idx: Int = Int(n.num("index"))
      b.addAction(UIAction { [weak self] _ in MaderoHaptics.impact(.light); self?.onAction?("royale.pickup", toJSON(["index": idx])) }, for: .touchUpInside)
      b.heightAnchor.constraint(equalToConstant: 44).isActive = true
      pickupStack.addArrangedSubview(b); pickupButtons.append(b); count += 1
    }
  }
  private func handleEvents(_ events: [JSONObject]) {
    var keys = Set<String>()
    for e in events {
      let key: String = e.str("type") + "|" + String(e.num("t")) + "|" + String(Int(e.num("a"))) + "|" + String(Int(e.num("b")))
      keys.insert(key)
      if lastEventKeys.contains(key) { continue }
      let t: String = e.str("type"); let isMine: Bool = Int(e.num("a")) == 0
      if t == "kill" && isMine { MaderoHaptics.notify(.success); flash("¡Baja!") }
      else if t == "hit" && isMine { MaderoHaptics.impact(.light) }
      else if t == "zone.warn" { MaderoHaptics.notify(.warning); flash("La zona se va a cerrar") }
      else if t == "zone.shrink" { flash("¡La zona se está cerrando!") }
      else if t == "down" && Int(e.num("b")) == 0 { MaderoHaptics.notify(.error); flash("Estás caído") }
    }
    lastEventKeys = keys
  }
  func flash(_ text: String) {
    toastL.text = "  " + text + "  "; toastL.alpha = 1; toastWork?.cancel()
    let w = DispatchWorkItem { [weak self] in UIView.animate(withDuration: 0.3) { self?.toastL.alpha = 0 } }
    toastWork = w; DispatchQueue.main.asyncAfter(deadline: .now() + 1.8, execute: w)
  }

  // MARK: layout (points; see docs/game/UI.md)
  override func layoutSubviews() {
    super.layoutSubviews()
    let W: CGFloat = bounds.width, H: CGFloat = bounds.height, g: UIEdgeInsets = safeAreaInsets
    let compact: Bool = H < 400
    let mm: CGFloat = compact ? 104 : 124
    minimap.frame = CGRect(x: g.left + 12, y: g.top + 8, width: mm, height: mm)
    aliveCard.frame = CGRect(x: g.left + 12, y: g.top + 8 + mm + 6, width: mm, height: 40)
    aliveL.frame = CGRect(x: aliveCard.frame.minX, y: aliveCard.frame.minY + 2, width: mm, height: 20); killsL.frame = CGRect(x: aliveCard.frame.minX, y: aliveCard.frame.minY + 21, width: mm, height: 16)
    let zw: CGFloat = min(260, W - g.left - g.right - 2 * (mm + 70))
    zoneCard.frame = CGRect(x: (W - zw) / 2, y: g.top + 8, width: zw, height: 42)
    zoneL.frame = CGRect(x: zoneCard.frame.minX + 6, y: zoneCard.frame.minY + 3, width: zw - 12, height: 20); zoneSubL.frame = CGRect(x: zoneCard.frame.minX + 6, y: zoneCard.frame.minY + 23, width: zw - 12, height: 15)
    bannerL.frame = CGRect(x: g.left + 40, y: H * 0.28, width: W - g.left - g.right - 80, height: 40)
    hintL.frame = CGRect(x: g.left + 40, y: H * 0.28 + 40, width: W - g.left - g.right - 80, height: 24)
    let cx: CGFloat = W / 2; let bw: CGFloat = min(300, W - g.left - g.right - 2 * 250)   // centre column between the two touch clusters
    let colW: CGFloat = max(180, bw)
    weaponCard.frame = CGRect(x: cx - colW / 2, y: H - g.bottom - 16 - 58, width: colW, height: 58)
    weaponL.frame = CGRect(x: weaponCard.frame.minX + 10, y: weaponCard.frame.minY + 5, width: colW * 0.55, height: 20); slotL.frame = CGRect(x: weaponCard.frame.minX + 10, y: weaponCard.frame.minY + 26, width: colW * 0.55, height: 14)
    ammoL.frame = CGRect(x: weaponCard.frame.minX + colW * 0.5, y: weaponCard.frame.minY + 6, width: colW * 0.5 - 10, height: 28)
    progressBar.frame = CGRect(x: weaponCard.frame.minX + 10, y: weaponCard.frame.maxY - 12, width: colW - 20, height: 6)
    vitalsCard.frame = CGRect(x: cx - colW / 2, y: weaponCard.frame.minY - 6 - 62, width: colW, height: 62)
    hpBar.frame = CGRect(x: vitalsCard.frame.minX + 10, y: vitalsCard.frame.minY + 8, width: colW - 20, height: 12)
    armorBar.frame = CGRect(x: vitalsCard.frame.minX + 10, y: vitalsCard.frame.minY + 24, width: (colW - 26) / 2, height: 8); helmetBar.frame = CGRect(x: armorBar.frame.maxX + 6, y: vitalsCard.frame.minY + 24, width: (colW - 26) / 2, height: 8)
    hpL.frame = CGRect(x: vitalsCard.frame.minX + 10, y: vitalsCard.frame.minY + 34, width: colW - 20, height: 14); healL.frame = CGRect(x: vitalsCard.frame.minX + 10, y: vitalsCard.frame.minY + 47, width: colW - 20, height: 13)
    healL.adjustsFontSizeToFitWidth = true; healL.minimumScaleFactor = 0.6
    feedL.frame = CGRect(x: W - g.right - 12 - 230, y: g.top + 8 + 42 + 8, width: 230, height: 84)
    let ph: CGFloat = CGFloat(pickupButtons.count) * 50
    pickupStack.frame = CGRect(x: cx - 120, y: vitalsCard.frame.minY - 8 - ph, width: 240, height: ph)
    toastL.frame = CGRect(x: cx - 140, y: H * 0.28 + 70, width: 280, height: 30)
    result.frame = bounds
  }
}
