import UIKit
// Native Madero Express status HUD (pesos, stars, stamina, clock, goal, bridge warning, mission tracker, toast).
// Data comes from panel "hudLayout".values (see editor/EditorMaderoMissions.cpp `values()`). UNVERIFIED: compiled in CI only, never seen on a device.

struct MaderoTracker { var kind: Int; var title: String; var detail: String; var time: String; var urgent: Bool }   // kind: 0 pickup, 1 delivery, 2 gull chase

enum MaderoParse {
  /// "Retirá en X  120 m ↑  1:23 (se enfría)" -> pieces. Falls back to the whole text as title.
  static func tracker(_ s: String) -> MaderoTracker {
    let kind = s.hasPrefix("Retir") ? 0 : (s.hasPrefix("¡Gaviota") ? 2 : 1)
    let ns = s as NSString
    if let re = try? NSRegularExpression(pattern: "^(.*?)  (\\d+) m (\\S+)  (\\d+:\\d\\d)(.*)$", options: []),
       let m = re.firstMatch(in: s, options: [], range: NSRange(location: 0, length: ns.length)), m.numberOfRanges == 6 {
      let title = ns.substring(with: m.range(at: 1)); let dist = ns.substring(with: m.range(at: 2)); let arrow = ns.substring(with: m.range(at: 3))
      let time = ns.substring(with: m.range(at: 4)); let extra = ns.substring(with: m.range(at: 5)).trimmingCharacters(in: .whitespaces)
      let parts = time.split(separator: ":"); var secs = 999
      if parts.count == 2, let mm = Int(parts[0]), let ss = Int(parts[1]) { secs = mm * 60 + ss }
      return MaderoTracker(kind: kind, title: title, detail: dist + " m " + arrow + (extra.isEmpty ? "" : "  " + extra), time: time, urgent: secs < 30)
    }
    return MaderoTracker(kind: kind, title: s, detail: "", time: "", urgent: false)
  }
  /// Every "$ 1.234" amount of a text, as numbers.
  static func money(_ s: String) -> [Double] {
    guard let re = try? NSRegularExpression(pattern: "\\$ ?(-?[0-9.]+)", options: []) else { return [] }
    let ns = s as NSString; var out: [Double] = []
    for m in re.matches(in: s, options: [], range: NSRange(location: 0, length: ns.length)) {
      let t = ns.substring(with: m.range(at: 1)).replacingOccurrences(of: ".", with: ""); out.append(Double(t) ?? 0)
    }
    return out
  }
}

final class MaderoTrackerRow: UIView {
  private let dot = UIView()
  private let titleL = MX.label(13, .bold, .white)
  private let detailL = MX.label(11, .medium, UIColor(white: 1, alpha: 0.75))
  private let timeL = UILabel()
  init() {
    super.init(frame: .zero)
    backgroundColor = MX.panel; layer.cornerRadius = 10; layer.cornerCurve = .continuous; isUserInteractionEnabled = false
    timeL.font = UIFont.monospacedDigitSystemFont(ofSize: 14, weight: .heavy); timeL.textAlignment = .right; timeL.textColor = .white
    titleL.lineBreakMode = .byTruncatingTail; titleL.adjustsFontSizeToFitWidth = true; titleL.minimumScaleFactor = 0.8
    detailL.lineBreakMode = .byTruncatingTail
    dot.layer.cornerRadius = 4
    addSubview(dot); addSubview(titleL); addSubview(detailL); addSubview(timeL)
  }
  required init?(coder: NSCoder) { fatalError("not used") }
  func configure(_ t: MaderoTracker) {
    dot.backgroundColor = t.kind == 0 ? MX.orange : (t.kind == 2 ? MX.red : MX.green)
    titleL.text = t.title; detailL.text = t.detail; timeL.text = t.time; timeL.textColor = t.urgent ? MX.red : .white
  }
  override func layoutSubviews() {
    super.layoutSubviews(); let w = bounds.width, h = bounds.height
    dot.frame = CGRect(x: 9, y: h / 2 - 4, width: 8, height: 8)
    timeL.frame = CGRect(x: w - 58, y: 0, width: 50, height: h)
    titleL.frame = CGRect(x: 24, y: 4, width: max(10, w - 24 - 60), height: 18)
    detailL.frame = CGRect(x: 24, y: 22, width: max(10, w - 24 - 60), height: 15)
  }
}

final class MaderoPill: UIView {
  let label = MX.label(12, .bold, .white)
  init(color: UIColor) {
    super.init(frame: .zero)
    backgroundColor = color.withAlphaComponent(0.88); layer.cornerRadius = 12; layer.cornerCurve = .continuous; isUserInteractionEnabled = false
    label.textAlignment = .center; label.adjustsFontSizeToFitWidth = true; label.minimumScaleFactor = 0.75; addSubview(label)
  }
  required init?(coder: NSCoder) { fatalError("not used") }
  override func layoutSubviews() { super.layoutSubviews(); label.frame = bounds.insetBy(dx: 8, dy: 0) }
}

final class MaderoStatusView: PassthroughView {
  private let statsCard = MX.card(); private let pesosL = MX.label(19, .heavy, MX.gold); private let starsL = MX.label(13, .semibold, MX.orange)
  private let staminaTrack = UIView(); private let staminaFill = UIView(); private let staminaL = MX.label(10, .heavy, .white); private let mateL = MX.label(11, .medium, UIColor(red: 0.75, green: 0.95, blue: 0.4, alpha: 1))
  private let clockCard = MX.card(); private let clockL = UILabel()
  private let rushPill = MaderoPill(color: MX.orange); private let bridgePill = MaderoPill(color: MX.red)
  private let goalCard = MX.card(); private let goalL = MX.label(12, .semibold, MX.cyan); private let goalTrack = UIView(); private let goalFill = UIView()
  private let toastCard = MX.card(); private let toastL = MX.label(14, .semibold, .white)
  private var rows: [MaderoTrackerRow] = []
  private var staminaRatio: CGFloat = 1, goalRatio: CGFloat = 0
  private var trackers: [MaderoTracker] = []
  private var flashText: String?; private var flashWork: DispatchWorkItem?
  private var serverToast = ""

  override init(frame: CGRect) {
    super.init(frame: frame)
    clockL.font = UIFont.monospacedDigitSystemFont(ofSize: 20, weight: .heavy); clockL.textColor = .white; clockL.textAlignment = .center
    clockL.adjustsFontSizeToFitWidth = true; clockL.minimumScaleFactor = 0.6
    starsL.textAlignment = .right; pesosL.adjustsFontSizeToFitWidth = true; pesosL.minimumScaleFactor = 0.7
    staminaTrack.backgroundColor = UIColor(white: 1, alpha: 0.16); staminaTrack.layer.cornerRadius = 7; staminaTrack.clipsToBounds = true
    staminaFill.backgroundColor = MX.green; staminaTrack.addSubview(staminaFill)
    staminaL.textAlignment = .center; staminaL.text = "AGUANTE"; staminaTrack.addSubview(staminaL)
    statsCard.addSubview(pesosL); statsCard.addSubview(starsL); statsCard.addSubview(staminaTrack); statsCard.addSubview(mateL)
    clockCard.addSubview(clockL)
    goalL.numberOfLines = 2; goalL.adjustsFontSizeToFitWidth = true; goalL.minimumScaleFactor = 0.75
    goalTrack.backgroundColor = UIColor(white: 1, alpha: 0.16); goalTrack.layer.cornerRadius = 3; goalTrack.clipsToBounds = true
    goalFill.backgroundColor = MX.cyan; goalTrack.addSubview(goalFill)
    goalCard.addSubview(goalL); goalCard.addSubview(goalTrack)
    toastL.textAlignment = .center; toastL.numberOfLines = 2; toastL.adjustsFontSizeToFitWidth = true; toastL.minimumScaleFactor = 0.8; toastCard.addSubview(toastL)
    for v in [statsCard, clockCard, goalCard, rushPill, bridgePill, toastCard] as [UIView] { addSubview(v) }
    toastCard.isHidden = true; rushPill.isHidden = true; bridgePill.isHidden = true
  }
  required init?(coder: NSCoder) { fatalError("not used") }

  /// A local message (e.g. an error returned by an action), shown for ~2.5 s in the toast slot.
  func flash(_ text: String) {
    if text.isEmpty { return }
    flashText = text; flashWork?.cancel()
    let w = DispatchWorkItem { [weak self] in self?.flashText = nil; self?.applyToast() }
    flashWork = w; DispatchQueue.main.asyncAfter(deadline: .now() + 2.5, execute: w); applyToast()
  }
  private func applyToast() {
    let t = flashText ?? serverToast; toastL.text = t; toastCard.isHidden = t.isEmpty
  }

  func update(_ vals: JSONObject) {
    pesosL.text = vals.str("pesosText"); starsL.text = vals.str("starsText")
    let mx = max(vals.num("staminaMax"), 1); staminaRatio = CGFloat(max(0, min(1, vals.num("stamina") / mx)))
    staminaFill.backgroundColor = staminaRatio < 0.25 ? MX.red : MX.green
    mateL.text = vals.str("mateText")
    clockL.text = vals.str("clockText")
    let rush = vals.str("rushText"); rushPill.isHidden = rush.isEmpty; rushPill.label.text = rush
    let br = vals.str("bridgeText"); bridgePill.isHidden = br.isEmpty; bridgePill.label.text = br
    let goal = vals.str("goalText"); goalL.text = goal.replacingOccurrences(of: ": ", with: "\n")
    let amounts = MaderoParse.money(goal); goalRatio = (amounts.count >= 2 && amounts[1] > 0) ? CGFloat(max(0, min(1, amounts[0] / amounts[1]))) : 0
    serverToast = vals.str("msg"); applyToast()
    var list: [MaderoTracker] = []
    for i in 1...4 { let s = vals.str("ord\(i)"); if !s.isEmpty { list.append(MaderoParse.tracker(s)) } }
    trackers = list
    setNeedsLayout()
  }

  override func layoutSubviews() {
    super.layoutSubviews()
    let W = bounds.width, H = bounds.height, g = safeAreaInsets
    let wide = W >= 560
    let L = g.left + 12, top = g.top + 8
    let pauseLeft = W - g.right - 12 - 42 - 8      // the pause button lives at the top-right corner (MaderoControlsView)
    statsCard.frame = CGRect(x: L, y: top, width: 196, height: 76)
    pesosL.frame = CGRect(x: 10, y: 6, width: 112, height: 24); starsL.frame = CGRect(x: 118, y: 9, width: 70, height: 18)
    staminaTrack.frame = CGRect(x: 10, y: 36, width: 176, height: 14); staminaL.frame = staminaTrack.bounds
    staminaFill.frame = CGRect(x: 0, y: 0, width: 176 * staminaRatio, height: 14)
    mateL.frame = CGRect(x: 10, y: 54, width: 176, height: 16)
    let goalW: CGFloat = 196, goalH: CGFloat = 58
    var rightBottom = top
    if wide {
      clockCard.frame = CGRect(x: W / 2 - 48, y: top, width: 96, height: 34)
      goalCard.frame = CGRect(x: pauseLeft - goalW, y: top, width: goalW, height: goalH); rightBottom = top + goalH
    } else {
      clockCard.frame = CGRect(x: pauseLeft - 96, y: top, width: 96, height: 34)
      goalCard.frame = CGRect(x: W - g.right - 12 - goalW, y: top + 42, width: goalW, height: goalH); rightBottom = top + 42 + goalH
    }
    clockL.frame = clockCard.bounds.insetBy(dx: 4, dy: 0)
    goalL.frame = CGRect(x: 10, y: 5, width: goalW - 20, height: 36); goalTrack.frame = CGRect(x: 10, y: goalH - 14, width: goalW - 20, height: 6)
    goalFill.frame = CGRect(x: 0, y: 0, width: (goalW - 20) * goalRatio, height: 6)
    // pills (hora pico / puente): under the clock on wide screens, under the goal card on narrow ones
    var py = wide ? clockCard.frame.maxY + 6 : rightBottom + 6
    for p in [rushPill, bridgePill] {
      if p.isHidden { continue }
      let pw = min(max(120, (p.label.text ?? "").size(withAttributes: [NSAttributedString.Key.font: UIFont.systemFont(ofSize: 12, weight: .bold)]).width + 28), wide ? 300 : W - g.left - g.right - 24)
      p.frame = CGRect(x: wide ? W / 2 - pw / 2 : W - g.right - 12 - pw, y: py, width: pw, height: 24); py += 30
    }
    if !wide { rightBottom = max(rightBottom, py) }
    // mission tracker: under the stats card
    let maxRows = H < 420 ? 2 : 4
    let n = min(trackers.count, maxRows)
    while rows.count < n { let r = MaderoTrackerRow(); addSubview(r); rows.append(r) }
    let tw: CGFloat = wide ? 250 : min(W - g.left - g.right - 24, 300)
    var ty = wide ? statsCard.frame.maxY + 8 : max(statsCard.frame.maxY, rightBottom) + 8
    if !wide && rightBottom > statsCard.frame.maxY { ty = rightBottom + 6 }
    for (i, r) in rows.enumerated() {
      if i >= n { r.isHidden = true; continue }
      r.isHidden = false; r.configure(trackers[i]); r.frame = CGRect(x: L, y: ty, width: tw, height: 42); ty += 46
    }
    // toast
    let tW: CGFloat = wide ? max(160, min(380, W - 2 * (g.left + 200))) : W - 40
    let tY: CGFloat = wide ? H - g.bottom - 58 : H - g.bottom - 24 - 140 - 56
    toastCard.frame = CGRect(x: W / 2 - tW / 2, y: tY, width: tW, height: 44); toastL.frame = toastCard.bounds.insetBy(dx: 10, dy: 2)
  }
}
